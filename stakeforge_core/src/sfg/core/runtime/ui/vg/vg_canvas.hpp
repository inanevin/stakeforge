/*
This file is a part of stakeforge_engine: https://github.com/inanevin/stakeforge
Copyright [2025-] Inan Evin

Stakeforge is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, version 3 of the License.

Stakeforge is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Stakeforge. If not, see <https://www.gnu.org/licenses/>.

As an additional permission under section 7 of GPLv3, the copyright
holders grant the Stakeforge Game Linking Exception, version 1.0,
in GAME-LINKING-EXCEPTION.md.
*/

#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/span.hpp"
#include "core/data/vector.hpp"
#include "core/runtime/ui/ui_common.hpp"

namespace sfg::ui
{

	/// <summary>[Engine Internal] Intermediate draw command accumulated by <see cref="vg_canvas_t"/> prior to sorting and batching.</summary>
	struct vg_draw_t
	{
		ui_render_state_t		 state		   = {};
		ui_draw_parameters_t	 parameters	   = {};
		render_resource_handle_t pipeline	   = {};
		u32						 variant_flags = 0;
		u32						 draw_order	   = 0;
		u32						 shader_order  = 0;
		u32						 vertex_offset = 0;
		u32						 vertex_count  = 0;
		u32						 index_offset  = 0;
		u32						 index_count   = 0;
	};

	/// <summary>Merged indexed draw batch sharing a single shader pipeline handle within a <see cref="vg_draw_snapshot_t"/>.</summary>
	struct vg_draw_batch_t
	{
		render_resource_handle_t pipeline	  = {};
		u32						 index_offset = 0;
		u32						 index_count  = 0;
		bool					 is_3d		  = false;
	};

	/// <summary>Immutable frame snapshot of batched UI vertices, indices, and draw parameters handed from main thread to <see cref="ui_renderer_t"/>.</summary>
	struct vg_draw_snapshot_t
	{
		const vg_draw_batch_t*		batches			= nullptr;
		const vg_vertex_t*			vertices		= nullptr;
		const vg_index_t*			indices			= nullptr;
		const ui_draw_parameters_t* parameters		= nullptr;
		u32							batch_count		= 0;
		u32							vertex_count	= 0;
		u32							index_count		= 0;
		u32							parameter_count = 0;

		/// <summary>[Engine Internal] Retains all pipeline and texture handles referenced by this snapshot on the main thread.</summary>
		void retain_resources() const;

		/// <summary>[Engine Internal] Releases all pipeline and texture handles retained by <see cref="retain_resources"/> on the main thread.</summary>
		void release_resources() const;
	};

	/// <summary>Memory budgets and initial capacities passed to <see cref="vg_canvas_t::init"/>.</summary>
	struct vg_canvas_config_t
	{
		u64 vertex_pool_budget_bytes	   = 1u << 21;
		u64 index_pool_budget_bytes		   = 1u << 21;
		u32 draw_capacity				   = 4096;
		u32 text_cache_vertex_budget_bytes = 1u << 22;
		u32 text_cache_index_budget_bytes  = 1u << 22;
		u32 clip_stack_initial_capacity	   = 64;
		u32 text_cache_initial_capacity	   = 256;
	};

	/// <summary>
	/// Immediate-mode 2D vector-graphics and text tessellator with hierarchical clipping, draw-order sorting, text run caching, and batch snapshot export.
	/// </summary>
	class SFG_API vg_canvas_t final
	{
	public:
		vg_canvas_t() = default;
		~vg_canvas_t();
		vg_canvas_t(const vg_canvas_t&)			   = delete;
		vg_canvas_t& operator=(const vg_canvas_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Allocates vertex, index, and text-cache pools according to <paramref name="cfg"/>.</summary>
		void init(const vg_canvas_config_t& cfg);

		/// <summary>Frees all internal geometry pools and cached text runs.</summary>
		void uninit();

		/// <summary>Resets per-frame vertex/index/draw cursors and pushes the initial <paramref name="screen_clip"/> (x, y, w, h).</summary>
		void frame_begin(const vec4f_t& screen_clip);

		/// <summary>Finalizes the frame and sorts emitted draw commands by draw order and shader order for batching.</summary>
		void frame_end();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Pushes a clip rectangle <paramref name="rect"/> (x, y, w, h) intersected with the current clip onto the CPU or scissor clip stack.</summary>
		void push_clip(const vec4f_t& rect, clip_mode_e mode);

		/// <summary>Pops the top clip rectangle from the clip stack matching <paramref name="mode"/>.</summary>
		void pop_clip(clip_mode_e mode);

		/// <summary>Returns the active GPU scissor clip rectangle (x, y, w, h).</summary>
		vec4f_t current_scissor_clip() const;

		/// <summary>Returns the active CPU-side geometry clip rectangle (x, y, w, h).</summary>
		vec4f_t current_cpu_clip() const;

		/// <summary>Invalidates all cached text runs and bumps the text-run generation counter.</summary>
		void clear_text_cache();

		/// <summary>Measures the pixel bounding box (width, height) of UTF-8 text <paramref name="text"/> (<paramref name="len"/> bytes) using <paramref name="paint"/> without emitting geometry.</summary>
		static vec2f_t measure_text(const char* text, size_t len, const vg_text_paint_t& paint);

		/// <summary>Tessellates and caches glyph quads for <paramref name="text"/>, returning a handle reusable with <see cref="add_text_run"/> until <see cref="clear_text_cache"/>.</summary>
		vg_text_run_handle_t prepare_text(const char* text, size_t len, const vg_text_paint_t& paint);

		/// <summary>Returns the cached pixel dimensions of text run <paramref name="handle"/>.</summary>
		vec2f_t get_text_run_size(vg_text_run_handle_t handle) const;

		/// <summary>Returns true if <paramref name="handle"/> matches the current text cache generation and bounds.</summary>
		bool is_text_run_valid(vg_text_run_handle_t handle) const;

		// -----------------------------------------------------------------------------
		// pipelines
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Resolves resource handles on all recorded draws into render-thread handles using <paramref name="pipeline_variant_flags"/>.</summary>
		void resolve(u32 pipeline_variant_flags = 0);

		// -----------------------------------------------------------------------------
		// paint
		// -----------------------------------------------------------------------------

		/// <summary>Emits a filled and/or outlined (optionally rounded and gradient-shaded) rectangle over [<paramref name="min"/>, <paramref name="max"/>].</summary>
		void add_rect(const vec2f_t& min, const vec2f_t& max, const vg_rect_paint_t& paint, const ui_render_state_t& state, u32 draw_order = 0);

		/// <summary>Emits a stroked line segment from <paramref name="p0"/> to <paramref name="p1"/>.</summary>
		void add_line(const vec2f_t& p0, const vec2f_t& p1, const vg_line_paint_t& paint, const ui_render_state_t& state, u32 draw_order = 0);

		/// <summary>Emits a stroked cubic Bezier curve (<paramref name="p0"/>..<paramref name="p3"/>) tessellated into <paramref name="segments"/> segments.</summary>
		void add_cubic_bezier(const vec2f_t& p0, const vec2f_t& p1, const vec2f_t& p2, const vec2f_t& p3, u32 segments, const vg_line_paint_t& paint, const ui_render_state_t& state, u32 draw_order = 0);

		/// <summary>Emits a filled or stroked circle centered at <paramref name="center"/> with <paramref name="radius"/> pixels.</summary>
		void add_circle(const vec2f_t& center, f32 radius, const vg_circle_paint_t& paint, const ui_render_state_t& state, u32 draw_order = 0);

		/// <summary>Emits a stroked circular arc from <paramref name="start"/> to <paramref name="end"/> radians centered at <paramref name="center"/>.</summary>
		void add_arc(const vec2f_t& center, f32 radius, f32 start, f32 end, const vg_arc_paint_t& paint, const ui_render_state_t& state, u32 draw_order = 0);

		/// <summary>Emits a filled convex polygon defined by <paramref name="path"/> vertices.</summary>
		void add_convex(span_t<const vec2f_t> path, const vg_convex_paint_t& paint, const ui_render_state_t& state, u32 draw_order = 0);

		/// <summary>Emits UTF-8 text <paramref name="text"/> (<paramref name="len"/> bytes) at <paramref name="pos"/>, optionally reusing the internal text run cache when <paramref name="use_cache"/> is true.</summary>
		void add_text(const char* text, size_t len, const vec2f_t& pos, const vg_text_paint_t& paint, const ui_render_state_t& state, u32 draw_order = 0, bool use_cache = true);

		/// <summary>Emits a previously cached text run <paramref name="handle"/> translated to <paramref name="pos"/> and tinted with <paramref name="color"/>.</summary>
		void add_text_run(vg_text_run_handle_t handle, const vec2f_t& pos, const vec4f_t& color, const ui_render_state_t& state, u32 draw_order = 0);

		/// <summary>
		/// [Engine Internal] Copies sorted, batched draw commands, vertices, indices, and draw parameters into caller-owned destination buffers and returns the resulting <see cref="vg_draw_snapshot_t"/>.
		/// </summary>
		vg_draw_snapshot_t copy_frame(vg_draw_batch_t* batches, vg_vertex_t* vertices, vg_index_t* indices, ui_draw_parameters_t* parameters, u32 vertex_base = 0, u32 index_base = 0, u32 parameter_base = 0) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the number of draw entries recorded in the current frame.</summary>
		inline u32 get_draw_count() const
		{
			return static_cast<u32>(_draws.size());
		}

		/// <summary>Returns a read-only view of all vertices emitted in the current frame.</summary>
		inline span_t<const vg_vertex_t> get_vertices() const
		{
			return {_vertex_pool, _vertex_count};
		}

		/// <summary>Returns a read-only view of all indices emitted in the current frame.</summary>
		inline span_t<const vg_index_t> get_indices() const
		{
			return {_index_pool, _index_count};
		}

		/// <summary>Returns the current text-run cache generation counter (incremented whenever <see cref="clear_text_cache"/> runs).</summary>
		inline u32 get_text_run_generation() const
		{
			return _text_run_generation;
		}

	private:
		vg_draw_t*	 begin_draw(u32 draw_order, const ui_render_state_t& state, u32 vertex_count = 0);
		bool		 emit_path_solid(vg_draw_t* db, span_t<const vec2f_t> path, const vec4f_t& color, const vec2f_t& min, const vec2f_t& max);
		bool		 emit_path_grad(vg_draw_t* db, span_t<const vec2f_t> path, const vec4f_t& color_a, const vec4f_t& color_b, vg_gradient_e dir, const vec2f_t& min, const vec2f_t& max);
		bool		 emit_central_solid(vg_draw_t* db, const vec4f_t& color, const vec2f_t& min, const vec2f_t& max);
		bool		 emit_central_grad(vg_draw_t* db, const vec4f_t& color_a, const vec4f_t& color_b, const vec2f_t& min, const vec2f_t& max);
		bool		 emit_path_alpha(vg_draw_t* db, span_t<const vec2f_t> path, u32 source_vtx_base, f32 alpha, const vec2f_t& min, const vec2f_t& max);
		bool		 emit_quad_indices(vg_draw_t* db, u32 base);
		bool		 emit_fan_indices(vg_draw_t* db, u32 ring_base, u32 center_idx, u32 ring_size);
		bool		 emit_strip_indices(vg_draw_t* db, u32 outer_base, u32 inner_base, u32 ring_size);
		bool		 has_cpu_clip() const;
		vec4f_t		 intersect_clip(const vec4f_t& a, const vec4f_t& b) const;
		bool		 clip_rect_to_cpu(vec2f_t& min, vec2f_t& max) const;
		bool		 clip_line_to_cpu(vec2f_t& p0, vec2f_t& p1, f32 thickness) const;
		vg_vertex_t* take_vertices(vg_draw_t* draw_buffer, u32 count);
		vg_index_t*	 take_indices(vg_draw_t* draw_buffer, u32 count);
		bool		 take_geometry(vg_draw_t* draw_buffer, u32 vertex_count, u32 index_count, vg_vertex_t*& vertices, vg_index_t*& indices);
		bool		 emit_open_strip_indices(vg_draw_t* db, u32 outer_base, u32 inner_base, u32 ring_size);

	private:
		struct text_cache_entry_t
		{
			u64		hash		  = 0;
			vec2f_t size		  = vec2f_t::zero;
			u32		vtx_start	  = 0;
			u32		vtx_count	  = 0;
			u32		idx_start	  = 0;
			u32		idx_count	  = 0;
			u32		variant_flags = 0;
		};

		struct clip_entry_t
		{
			vec4f_t rect;
		};

		vector_t<vg_draw_t>			 _draws;
		vector_t<u32>				 _draw_order;
		vector_t<clip_entry_t>		 _scissor_clip_stack;
		vector_t<clip_entry_t>		 _cpu_clip_stack;
		vector_t<text_cache_entry_t> _text_cache;
		vg_vertex_t*				 _vertex_pool				 = nullptr;
		vg_index_t*					 _index_pool				 = nullptr;
		vg_vertex_t*				 _text_cache_vertex_buffer	 = nullptr;
		vg_index_t*					 _text_cache_index_buffer	 = nullptr;
		u32							 _vertex_capacity			 = 0;
		u32							 _vertex_count				 = 0;
		u32							 _index_capacity			 = 0;
		u32							 _index_count				 = 0;
		u32							 _draw_capacity				 = 0;
		u32							 _text_cache_vertex_capacity = 0;
		u32							 _text_cache_vertex_count	 = 0;
		u32							 _text_cache_index_capacity	 = 0;
		u32							 _text_cache_index_count	 = 0;
		u32							 _text_run_generation		 = 1;
	};
}
