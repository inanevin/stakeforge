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

#include "vg_canvas.hpp"
#include "vg_path.hpp"
#include "core/runtime/ui/glyph_atlas.hpp"
#include "core/common/hashing.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/math/math.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include "core/runtime/resources/shader.hpp"
#include "core/runtime/resources/texture.hpp"

namespace sfg::ui
{

	namespace
	{
		template <bool retain> void update_snapshot_resources(const vg_draw_snapshot_t& snapshot)
		{
			render_resources_t& resources  = render_resources_t::get();
			constexpr auto		texture_op = retain ? &render_resources_t::retain_texture : &render_resources_t::release_texture;
			constexpr auto		shader_op  = retain ? &render_resources_t::retain_shader : &render_resources_t::release_shader;

			for (u32 i = 0; i < snapshot.batch_count; ++i)
				(resources.*shader_op)(snapshot.batches[i].pipeline);

			for (u32 i = 0; i < snapshot.parameter_count; ++i)
			{
				for (const ui_resolved_resource_ref_t& ref : snapshot.parameters[i].constants)
				{
					switch (ref.type)
					{
					case ui_resource_type_e::texture:
						(resources.*texture_op)(ref.texture);
						break;
					case ui_resource_type_e::evictable_texture:
						if (!ref.texture.is_null())
							(resources.*texture_op)(ref.texture);

						break;
					default:
						break;
					}
				}
			}
		}

		struct text_bounds_t
		{
			f32	 min_x	   = 0.0f;
			f32	 min_y	   = 0.0f;
			f32	 max_x	   = 0.0f;
			f32	 max_y	   = 0.0f;
			f32	 advance_x = 0.0f;
			bool valid	   = false;
		};

		inline void snap_rect_px(const vec2f_t& in_min, const vec2f_t& in_max, vec2f_t& out_min, vec2f_t& out_max)
		{
			out_min = {math::round(in_min.x), math::round(in_min.y)};
			out_max = {out_min.x + math::max(0.0f, math::round(in_max.x - in_min.x)), out_min.y + math::max(0.0f, math::round(in_max.y - in_min.y))};
		}

		void apply_vertical_text_bounds(text_bounds_t& bounds, const size_metrics_t& metrics, f32 scale, u32 line_count, bool tight_bounds)
		{
			const f32 line_height	= metrics.line_height_px * scale;
			const f32 metric_height = metrics.ascent_px > metrics.descent_px ? (metrics.ascent_px - metrics.descent_px) * scale : line_height;

			if (!bounds.valid)
			{
				bounds.max_x = math::max(0.0f, bounds.advance_x);
				bounds.min_y = 0.0f;
				bounds.max_y = line_count > 1 ? line_height * static_cast<f32>(line_count - 1) + metric_height : metric_height;
				return;
			}

			if (!tight_bounds || line_count > 1)
			{
				bounds.min_y = 0.0f;
				bounds.max_y = line_count > 1 ? math::max(bounds.max_y, line_height * static_cast<f32>(line_count - 1) + metric_height) : metric_height;
			}
		}

		text_bounds_t measure_text_bounds(const char* text, size_t len, glyph_atlas_t& atlas, const font_runtime_t* font, const size_metrics_t& metrics, u32 px, glyph_raster_mode_e raster_mode, f32 scale, f32 spacing, bool tight_bounds)
		{
			text_bounds_t bounds	 = {};
			vec2f_t		  pen		 = {0.0f, metrics.ascent_px * scale};
			u32			  prev		 = 0;
			u32			  line_count = 1;

			for (size_t i = 0; i < len; ++i)
			{
				const u32 c = static_cast<u8>(text[i]);

				if (c == '\r' && i + 1 < len && text[i + 1] == '\n')
					continue;

				if (c == '\n' || c == '\r')
				{
					bounds.advance_x = math::max(bounds.advance_x, pen.x - (prev != 0 ? spacing : 0.0f));
					pen.x			 = 0.0f;
					pen.y += metrics.line_height_px * scale;
					prev = 0;
					++line_count;
					continue;
				}

				if (prev != 0)
					pen.x += atlas.get_kern_advance(font, prev, c, px) * scale;

				const glyph_entry_t* g = atlas.request_glyph(font, c, px, raster_mode);

				if (g->width > 0 && g->height > 0)
				{
					const f32 quad_left	  = pen.x + g->left_bearing * scale;
					const f32 quad_top	  = pen.y + g->top_bearing * scale;
					const f32 quad_right  = quad_left + static_cast<f32>(g->width) * scale;
					const f32 quad_bottom = quad_top + static_cast<f32>(g->height) * scale;

					if (!bounds.valid)
					{
						bounds.min_x = quad_left;
						bounds.min_y = quad_top;
						bounds.max_x = quad_right;
						bounds.max_y = quad_bottom;
						bounds.valid = true;
					}
					else
					{
						bounds.min_x = math::min(bounds.min_x, quad_left);
						bounds.min_y = math::min(bounds.min_y, quad_top);
						bounds.max_x = math::max(bounds.max_x, quad_right);
						bounds.max_y = math::max(bounds.max_y, quad_bottom);
					}
				}

				pen.x += g->advance_x * scale + spacing;
				prev = c;
			}

			bounds.advance_x = math::max(bounds.advance_x, pen.x - (prev != 0 ? spacing : 0.0f));
			apply_vertical_text_bounds(bounds, metrics, scale, line_count, tight_bounds);

			return bounds;
		}
	}

	vg_vertex_t* vg_canvas_t::take_vertices(vg_draw_t* draw, u32 count)
	{
		SFG_ASSERT(draw->vertex_offset + draw->vertex_count == _vertex_count);

		if (count > _vertex_capacity - _vertex_count)
		{
			SFG_ERR("vertex pool exhausted, requested {0}, remaining {1}", count, _vertex_capacity - _vertex_count);
			return nullptr;
		}

		vg_vertex_t* vertices = _vertex_pool + _vertex_count;
		_vertex_count += count;
		draw->vertex_count += count;

		return vertices;
	}

	vg_index_t* vg_canvas_t::take_indices(vg_draw_t* draw, u32 count)
	{
		SFG_ASSERT(draw->index_offset + draw->index_count == _index_count);

		if (count > _index_capacity - _index_count)
		{
			SFG_ERR("index pool exhausted, requested {0}, remaining {1}", count, _index_capacity - _index_count);
			return nullptr;
		}

		vg_index_t* indices = _index_pool + _index_count;
		_index_count += count;
		draw->index_count += count;

		return indices;
	}

	bool vg_canvas_t::take_geometry(vg_draw_t* draw_buffer, u32 vertex_count, u32 index_count, vg_vertex_t*& vertices, vg_index_t*& indices)
	{
		vertices = take_vertices(draw_buffer, vertex_count);

		if (vertices == nullptr)
			return false;

		indices = take_indices(draw_buffer, index_count);

		if (indices == nullptr)
		{
			_vertex_count -= vertex_count;
			draw_buffer->vertex_count -= vertex_count;
			vertices = nullptr;
			return false;
		}

		return true;
	}

	bool vg_canvas_t::emit_path_solid(vg_draw_t* db, span_t<const vec2f_t> path, const vec4f_t& color, const vec2f_t& min, const vec2f_t& max)
	{
		const f32	 inv_x = (max.x - min.x) > 0.0f ? 1.0f / (max.x - min.x) : 0.0f;
		const f32	 inv_y = (max.y - min.y) > 0.0f ? 1.0f / (max.y - min.y) : 0.0f;
		vg_vertex_t* v	   = take_vertices(db, static_cast<u32>(path.size));

		if (v == nullptr)
			return false;

		for (size_t i = 0; i < path.size; ++i)
		{
			v[i].pos   = path.data[i];
			v[i].color = color;
			v[i].uv.x  = (path.data[i].x - min.x) * inv_x;
			v[i].uv.y  = (path.data[i].y - min.y) * inv_y;
		}

		return true;
	}

	bool vg_canvas_t::emit_path_grad(vg_draw_t* db, span_t<const vec2f_t> path, const vec4f_t& color_a, const vec4f_t& color_b, vg_gradient_e dir, const vec2f_t& min, const vec2f_t& max)
	{
		const f32 inv_x = (max.x - min.x) > 0.0f ? 1.0f / (max.x - min.x) : 0.0f;
		const f32 inv_y = (max.y - min.y) > 0.0f ? 1.0f / (max.y - min.y) : 0.0f;

		vg_vertex_t* v = take_vertices(db, static_cast<u32>(path.size));

		if (v == nullptr)
			return false;

		const vec4f_t diff = color_b - color_a;

		for (size_t i = 0; i < path.size; ++i)
		{
			const f32 ux = (path.data[i].x - min.x) * inv_x;
			const f32 uy = (path.data[i].y - min.y) * inv_y;
			const f32 t	 = (dir == vg_gradient_e::horizontal) ? ux : uy;
			v[i].pos	 = path.data[i];
			v[i].color.x = color_a.x + diff.x * t;
			v[i].color.y = color_a.y + diff.y * t;
			v[i].color.z = color_a.z + diff.z * t;
			v[i].color.w = color_a.w + diff.w * t;
			v[i].uv.x	 = ux;
			v[i].uv.y	 = uy;
		}

		return true;
	}

	bool vg_canvas_t::emit_central_solid(vg_draw_t* db, const vec4f_t& color, const vec2f_t& min, const vec2f_t& max)
	{
		vg_vertex_t* v = take_vertices(db, 1);

		if (v == nullptr)
			return false;

		v[0].pos   = {(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f};
		v[0].uv	   = {0.5f, 0.5f};
		v[0].color = color;

		return true;
	}

	bool vg_canvas_t::emit_central_grad(vg_draw_t* db, const vec4f_t& color_a, const vec4f_t& color_b, const vec2f_t& min, const vec2f_t& max)
	{
		vg_vertex_t* v = take_vertices(db, 1);

		if (v == nullptr)
			return false;

		v[0].pos   = {(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f};
		v[0].uv	   = {0.5f, 0.5f};
		v[0].color = (color_a + color_b) * 0.5f;

		return true;
	}

	bool vg_canvas_t::emit_path_alpha(vg_draw_t* db, span_t<const vec2f_t> path, u32 source_vtx_base, f32 alpha, const vec2f_t& min, const vec2f_t& max)
	{
		const f32 inv_x = (max.x - min.x) > 0.0f ? 1.0f / (max.x - min.x) : 0.0f;
		const f32 inv_y = (max.y - min.y) > 0.0f ? 1.0f / (max.y - min.y) : 0.0f;

		const vg_vertex_t* source = _vertex_pool + db->vertex_offset + source_vtx_base;
		vg_vertex_t*	   v	  = take_vertices(db, static_cast<u32>(path.size));

		if (v == nullptr)
			return false;

		for (size_t i = 0; i < path.size; ++i)
		{
			v[i].pos	 = path.data[i];
			v[i].color	 = source[i].color;
			v[i].color.w = alpha;
			v[i].uv.x	 = (path.data[i].x - min.x) * inv_x;
			v[i].uv.y	 = (path.data[i].y - min.y) * inv_y;
		}

		return true;
	}

	bool vg_canvas_t::emit_quad_indices(vg_draw_t* db, u32 base)
	{
		vg_index_t* idx = take_indices(db, 6);

		if (idx == nullptr)
			return false;

		idx[0] = static_cast<vg_index_t>(base + 0);
		idx[1] = static_cast<vg_index_t>(base + 1);
		idx[2] = static_cast<vg_index_t>(base + 3);
		idx[3] = static_cast<vg_index_t>(base + 1);
		idx[4] = static_cast<vg_index_t>(base + 2);
		idx[5] = static_cast<vg_index_t>(base + 3);

		return true;
	}

	bool vg_canvas_t::emit_fan_indices(vg_draw_t* db, u32 ring_base, u32 center_idx, u32 ring_size)
	{
		vg_index_t* idx = take_indices(db, ring_size * 3);

		if (idx == nullptr)
			return false;

		for (u32 i = 0; i < ring_size; ++i)
		{
			idx[i * 3 + 0] = static_cast<vg_index_t>(center_idx);
			idx[i * 3 + 1] = static_cast<vg_index_t>(ring_base + i);
			idx[i * 3 + 2] = static_cast<vg_index_t>(ring_base + ((i + 1) % ring_size));
		}

		return true;
	}

	bool vg_canvas_t::emit_strip_indices(vg_draw_t* db, u32 outer_base, u32 inner_base, u32 ring_size)
	{
		vg_index_t* idx = take_indices(db, ring_size * 6);

		if (idx == nullptr)
			return false;

		for (u32 i = 0; i < ring_size; ++i)
		{
			const u32 o0   = outer_base + i;
			const u32 o1   = outer_base + ((i + 1) % ring_size);
			const u32 in0  = inner_base + i;
			const u32 in1  = inner_base + ((i + 1) % ring_size);
			const u32 base = i * 6;
			idx[base + 0]  = static_cast<vg_index_t>(o0);
			idx[base + 1]  = static_cast<vg_index_t>(o1);
			idx[base + 2]  = static_cast<vg_index_t>(in0);
			idx[base + 3]  = static_cast<vg_index_t>(o1);
			idx[base + 4]  = static_cast<vg_index_t>(in1);
			idx[base + 5]  = static_cast<vg_index_t>(in0);
		}

		return true;
	}

	bool vg_canvas_t::emit_open_strip_indices(vg_draw_t* db, u32 outer_base, u32 inner_base, u32 ring_size)
	{
		if (ring_size < 2)
			return true;

		vg_index_t* idx = take_indices(db, (ring_size - 1) * 6);

		if (idx == nullptr)
			return false;

		for (u32 i = 0; i < ring_size - 1; ++i)
		{
			const u32 o0   = outer_base + i;
			const u32 o1   = outer_base + i + 1;
			const u32 in0  = inner_base + i;
			const u32 in1  = inner_base + i + 1;
			const u32 base = i * 6;
			idx[base + 0]  = static_cast<vg_index_t>(o0);
			idx[base + 1]  = static_cast<vg_index_t>(o1);
			idx[base + 2]  = static_cast<vg_index_t>(in0);
			idx[base + 3]  = static_cast<vg_index_t>(o1);
			idx[base + 4]  = static_cast<vg_index_t>(in1);
			idx[base + 5]  = static_cast<vg_index_t>(in0);
		}

		return true;
	}

	vg_canvas_t::~vg_canvas_t()
	{
		SFG_ASSERT(_vertex_pool == nullptr);
	}

	void vg_canvas_t::init(const vg_canvas_config_t& cfg)
	{
		SFG_ASSERT(cfg.vertex_pool_budget_bytes > 0 && cfg.index_pool_budget_bytes > 0 && cfg.draw_capacity > 0);

		const u64 vtx_count = cfg.vertex_pool_budget_bytes / sizeof(vg_vertex_t);
		const u64 idx_count = cfg.index_pool_budget_bytes / sizeof(vg_index_t);

		_vertex_pool	 = static_cast<vg_vertex_t*>(SFG_MALLOC(sizeof(vg_vertex_t) * vtx_count));
		_index_pool		 = static_cast<vg_index_t*>(SFG_MALLOC(sizeof(vg_index_t) * idx_count));
		_vertex_capacity = static_cast<u32>(vtx_count);
		_index_capacity	 = static_cast<u32>(idx_count);
		_draw_capacity	 = cfg.draw_capacity;

		const u64 cache_vtx = cfg.text_cache_vertex_budget_bytes / sizeof(vg_vertex_t);
		const u64 cache_idx = cfg.text_cache_index_budget_bytes / sizeof(vg_index_t);

		_text_cache_vertex_buffer	= static_cast<vg_vertex_t*>(SFG_MALLOC(sizeof(vg_vertex_t) * cache_vtx));
		_text_cache_index_buffer	= static_cast<vg_index_t*>(SFG_MALLOC(sizeof(vg_index_t) * cache_idx));
		_text_cache_vertex_capacity = static_cast<u32>(cache_vtx);
		_text_cache_index_capacity	= static_cast<u32>(cache_idx);

		_draws.reserve(cfg.draw_capacity);
		_draw_order.reserve(cfg.draw_capacity);
		_scissor_clip_stack.reserve(cfg.clip_stack_initial_capacity);
		_cpu_clip_stack.reserve(cfg.clip_stack_initial_capacity);
		_text_cache.reserve(cfg.text_cache_initial_capacity);
	}

	void vg_canvas_t::uninit()
	{
		if (_vertex_pool)
			SFG_FREE(_vertex_pool);

		if (_index_pool)
			SFG_FREE(_index_pool);

		if (_text_cache_vertex_buffer)
			SFG_FREE(_text_cache_vertex_buffer);

		if (_text_cache_index_buffer)
			SFG_FREE(_text_cache_index_buffer);

		_vertex_pool			  = nullptr;
		_index_pool				  = nullptr;
		_text_cache_vertex_buffer = nullptr;
		_text_cache_index_buffer  = nullptr;

		_draws.resize(0);
		_draw_order.resize(0);
		_scissor_clip_stack.resize(0);
		_cpu_clip_stack.resize(0);
		_text_cache.resize(0);

		_vertex_capacity			= 0;
		_vertex_count				= 0;
		_index_capacity				= 0;
		_index_count				= 0;
		_draw_capacity				= 0;
		_text_cache_vertex_capacity = 0;
		_text_cache_vertex_count	= 0;
		_text_cache_index_capacity	= 0;
		_text_cache_index_count		= 0;
		_text_run_generation++;

		if (_text_run_generation == 0)
			_text_run_generation = 1;
	}

	namespace
	{
		render_resource_handle_t resolve_shader(resource_handle_t handle, u32 pipeline_variant_flags)
		{
			if (handle == 0)
				return {};
			const shader_internals_t* internals = resource_manager_t::get().find_internals<shader_internals_t>(handle);
			if (internals == nullptr)
				return {};
			return internals->find_pso(pipeline_variant_flags);
		}

		render_resource_handle_t resolve_texture(resource_handle_t handle)
		{
			if (handle == NULL_RESOURCE_HANDLE)
				return {};

			const texture_internals_t* internals = resource_manager_t::get().find_internals<texture_internals_t>(handle);
			return internals != nullptr ? internals->texture : render_resource_handle_t{};
		}

	}

	void vg_canvas_t::resolve(u32 pipeline_variant_flags)
	{
		for (vg_draw_t& db : _draws)
		{
			SFG_ASSERT(db.state.pipeline != NULL_RESOURCE_HANDLE);
			db.pipeline = resolve_shader(db.state.pipeline, pipeline_variant_flags | db.variant_flags);
			SFG_ASSERT(!db.pipeline.is_null());

			for (u8 i = 0; i < 4; ++i)
			{
				const ui_resource_ref_t&	ref = db.state.constants[i];
				ui_resolved_resource_ref_t& dst = db.parameters.constants[i];
				dst.type						= ref.type;

				if (ref.type == ui_resource_type_e::gpu_index || ref.type == ui_resource_type_e::uint)
				{
					dst.gpu_indices[0] = ref.gpu_indices[0];
				}
				else if (ref.type == ui_resource_type_e::gpu_index_fof)
				{
					for (u8 j = 0; j < BACK_BUFFER_COUNT; ++j)
						dst.gpu_indices[j] = ref.gpu_indices[j];
				}
				else if (ref.type == ui_resource_type_e::evictable_texture)
				{
					dst.texture = resolve_texture(ref.handle);
				}
				else if (ref.type == ui_resource_type_e::texture)
				{
					dst.texture = resolve_texture(ref.handle);
					SFG_ASSERT(!dst.texture.is_null());
				}
				else
				{
					for (u8 j = 0; j < BACK_BUFFER_COUNT; ++j)
						dst.gpu_indices[j] = NULL_GPU_INDEX;

					dst.texture = {};
				}
			}
		}
	}

	void vg_canvas_t::frame_begin(const vec4f_t& screen_clip)
	{
		_draws.resize(0);
		_draw_order.resize(0);
		_scissor_clip_stack.resize(0);
		_cpu_clip_stack.resize(0);

		_vertex_count = 0;
		_index_count  = 0;

		_scissor_clip_stack.push_back({screen_clip});
		_cpu_clip_stack.push_back({screen_clip});
	}

	void vg_canvas_t::frame_end()
	{
		_draw_order.resize(_draws.size());

		for (u32 i = 0; i < _draw_order.size(); ++i)
			_draw_order[i] = i;

		std::sort(_draw_order.begin(), _draw_order.end(), [this](u32 a, u32 b) {
			const vg_draw_t& left  = _draws[a];
			const vg_draw_t& right = _draws[b];

			if (left.draw_order != right.draw_order)
				return left.draw_order < right.draw_order;

			if (left.state.pipeline != right.state.pipeline)
				return left.state.pipeline < right.state.pipeline;

			return left.variant_flags != right.variant_flags ? left.variant_flags < right.variant_flags : a < b;
		});

		u32 group_first = 0;

		for (u32 i = 0; i < _draw_order.size(); ++i)
		{
			vg_draw_t&		 draw  = _draws[_draw_order[i]];
			const vg_draw_t& first = _draws[_draw_order[group_first]];

			if (draw.draw_order != first.draw_order || draw.state.pipeline != first.state.pipeline || draw.variant_flags != first.variant_flags)
				group_first = i;

			draw.shader_order = _draw_order[group_first];
		}

		std::sort(_draw_order.begin(), _draw_order.end(), [this](u32 a, u32 b) {
			const vg_draw_t& left  = _draws[a];
			const vg_draw_t& right = _draws[b];

			if (left.draw_order != right.draw_order)
				return left.draw_order < right.draw_order;

			return left.shader_order != right.shader_order ? left.shader_order < right.shader_order : a < b;
		});
	}

	void vg_canvas_t::push_clip(const vec4f_t& rect, clip_mode_e mode)
	{
		if (mode == clip_mode_e::cpu_rect)
		{
			const vec4f_t base = current_cpu_clip();
			_cpu_clip_stack.push_back({intersect_clip(base, rect)});
		}
		else if (mode == clip_mode_e::scissor_rect)
		{
			const vec4f_t base = current_scissor_clip();
			_scissor_clip_stack.push_back({intersect_clip(base, rect)});
		}
	}

	void vg_canvas_t::pop_clip(clip_mode_e mode)
	{
		if (mode == clip_mode_e::cpu_rect)
		{
			SFG_ASSERT(_cpu_clip_stack.size() > 1);
			_cpu_clip_stack.pop_back();
		}
		else if (mode == clip_mode_e::scissor_rect)
		{
			SFG_ASSERT(_scissor_clip_stack.size() > 1);
			_scissor_clip_stack.pop_back();
		}
	}

	vec4f_t vg_canvas_t::current_scissor_clip() const
	{
		SFG_ASSERT(!_scissor_clip_stack.empty());
		return _scissor_clip_stack.back().rect;
	}

	vec4f_t vg_canvas_t::current_cpu_clip() const
	{
		SFG_ASSERT(!_cpu_clip_stack.empty());
		return _cpu_clip_stack.back().rect;
	}

	bool vg_canvas_t::has_cpu_clip() const
	{
		return _cpu_clip_stack.size() > 1;
	}

	vec4f_t vg_canvas_t::intersect_clip(const vec4f_t& a, const vec4f_t& b) const
	{
		const f32 x = math::max(a.x, b.x);
		const f32 y = math::max(a.y, b.y);
		const f32 r = math::min(a.x + a.z, b.x + b.z);
		const f32 t = math::min(a.y + a.w, b.y + b.w);
		if (r < x || t < y)
			return {0, 0, 0, 0};
		return {x, y, r - x, t - y};
	}

	bool vg_canvas_t::clip_rect_to_cpu(vec2f_t& min, vec2f_t& max) const
	{
		if (!has_cpu_clip())
			return true;

		const vec4f_t clip = current_cpu_clip();
		min.x			   = math::max(min.x, clip.x);
		min.y			   = math::max(min.y, clip.y);
		max.x			   = math::min(max.x, clip.x + clip.z);
		max.y			   = math::min(max.y, clip.y + clip.w);
		return max.x > min.x && max.y > min.y;
	}

	bool vg_canvas_t::clip_line_to_cpu(vec2f_t& p0, vec2f_t& p1, f32 thickness) const
	{
		if (!has_cpu_clip())
			return true;

		const vec4f_t clip	 = current_cpu_clip();
		const vec2f_t bb_min = {math::min(p0.x, p1.x) - thickness, math::min(p0.y, p1.y) - thickness};
		const vec2f_t bb_max = {math::max(p0.x, p1.x) + thickness, math::max(p0.y, p1.y) + thickness};
		if (bb_max.x <= clip.x || bb_max.y <= clip.y || bb_min.x >= clip.x + clip.z || bb_min.y >= clip.y + clip.w)
			return false;

		const vec2f_t delta = p1 - p0;
		f32			  t0	= 0.0f;
		f32			  t1	= 1.0f;

		const auto clip_axis = [&](f32 p, f32 q) {
			if (p == 0.0f)
				return q >= 0.0f;
			const f32 r = q / p;
			if (p < 0.0f)
			{
				if (r > t1)
					return false;
				if (r > t0)
					t0 = r;
			}
			else
			{
				if (r < t0)
					return false;
				if (r < t1)
					t1 = r;
			}
			return true;
		};

		if (!clip_axis(-delta.x, p0.x - clip.x))
			return false;
		if (!clip_axis(delta.x, clip.x + clip.z - p0.x))
			return false;
		if (!clip_axis(-delta.y, p0.y - clip.y))
			return false;
		if (!clip_axis(delta.y, clip.y + clip.w - p0.y))
			return false;

		const vec2f_t original_p0 = p0;
		p0						  = original_p0 + delta * t0;
		p1						  = original_p0 + delta * t1;
		return true;
	}

	vg_draw_t* vg_canvas_t::begin_draw(u32 draw_order, const ui_render_state_t& state, u32 vertex_count)
	{
		if (_draws.size() == _draw_capacity || vertex_count > _vertex_capacity - _vertex_count)
		{
			SFG_ERR("canvas draw or vertex capacity exhausted");
			return nullptr;
		}

		const vec4f_t clip	 = current_scissor_clip();
		const vec4f_t bounds = {
			math::max(0.0f, math::floor(clip.x)),
			math::max(0.0f, math::floor(clip.y)),
			math::max(0.0f, math::ceil(clip.x + clip.z)),
			math::max(0.0f, math::ceil(clip.y + clip.w)),
		};

		_draws.push_back({
			.state		   = state,
			.parameters	   = {.clip = bounds},
			.draw_order	   = draw_order,
			.vertex_offset = _vertex_count,
			.index_offset  = _index_count,
		});

		return &_draws.back();
	}

	vg_draw_snapshot_t vg_canvas_t::copy_frame(vg_draw_batch_t* batches, vg_vertex_t* vertices, vg_index_t* indices, ui_draw_parameters_t* parameters, u32 vertex_base, u32 index_base, u32 parameter_base) const
	{
		vg_draw_snapshot_t snapshot{
			.batches	  = batches,
			.vertices	  = vertices,
			.indices	  = indices,
			.parameters	  = parameters,
			.vertex_count = _vertex_count,
		};
		render_resource_handle_t previous_pipeline = {};

		if (_vertex_count != 0)
			SFG_MEMCPY(vertices, _vertex_pool, _vertex_count * sizeof(vg_vertex_t));

		for (u32 draw_index : _draw_order)
		{
			const vg_draw_t& draw = _draws[draw_index];

			if (draw.index_count == 0)
				continue;

			const u32 parameter_index	= snapshot.parameter_count++;
			parameters[parameter_index] = draw.parameters;

			for (u32 i = 0; i < draw.vertex_count; ++i)
				vertices[draw.vertex_offset + i].parameter_index = parameter_base + parameter_index;

			for (u32 i = 0; i < draw.index_count; ++i)
				indices[snapshot.index_count + i] = _index_pool[draw.index_offset + i] + draw.vertex_offset + vertex_base;

			if (snapshot.batch_count == 0 || previous_pipeline != draw.pipeline)
			{
				batches[snapshot.batch_count++] = {
					.pipeline	  = draw.pipeline,
					.index_offset = index_base + snapshot.index_count,
					.index_count  = draw.index_count,
				};
				previous_pipeline = draw.pipeline;
			}
			else
				batches[snapshot.batch_count - 1].index_count += draw.index_count;

			snapshot.index_count += draw.index_count;
		}

		return snapshot;
	}

	void vg_canvas_t::add_rect(const vec2f_t& min, const vec2f_t& max, const vg_rect_paint_t& paint, const ui_render_state_t& state, u32 draw_order)
	{
		const bool round	= paint.rounding > 0.0f;
		const bool out		= paint.outline_thickness > 0.0f;
		const bool aa		= paint.aa_thickness > 0.0f;
		const bool grad		= paint.gradient != vg_gradient_e::none;
		vec2f_t	   draw_min = vec2f_t::zero;
		vec2f_t	   draw_max = vec2f_t::zero;

		if (!paint.filled && !out)
			return;

		snap_rect_px(min, max, draw_min, draw_max);

		vec2f_t clipped_min = draw_min;
		vec2f_t clipped_max = draw_max;

		if (!clip_rect_to_cpu(clipped_min, clipped_max))
			return;

		if (!round && !out && !aa)
		{
			vg_draw_t* db = begin_draw(draw_order, state, 4);

			if (db == nullptr)
				return;

			const u32 vtx_base = db->vertex_count;
			vec2f_t	  path[4]  = {{clipped_min.x, clipped_min.y}, {clipped_max.x, clipped_min.y}, {clipped_max.x, clipped_max.y}, {clipped_min.x, clipped_max.y}};

			if (grad)
			{
				if (!emit_path_grad(db, {path, 4}, paint.fill_color_a, paint.fill_color_b, paint.gradient, draw_min, draw_max))
					return;
			}
			else
			{
				if (!emit_path_solid(db, {path, 4}, paint.fill_color_a, draw_min, draw_max))
					return;
			}

			if (!emit_quad_indices(db, vtx_base))
				return;

			return;
		}

		frame_vector_t<vec2f_t> fill_path	 = {};
		frame_vector_t<vec2f_t> outline_path = {};
		frame_vector_t<vec2f_t> aa_path		 = {};

		if (round)
			vg_path_rounded_rect(fill_path, draw_min, draw_max, math::max(0.0f, math::round(paint.rounding)), paint.rounding_segs);
		else
			vg_path_sharp_rect(fill_path, draw_min, draw_max);

		if (out)
		{
			f32 thickness = paint.outline_thickness > 0.0f ? math::max(1.0f, math::round(paint.outline_thickness)) : 0.0f;

			if (round)
			{
				const f32 dir = paint.filled ? 1.0f : -1.0f;

				vg_path_expand(outline_path, {fill_path.data(), fill_path.size()}, thickness * dir);
			}
			else if (paint.filled)
			{
				const vec2f_t outline_min = {draw_min.x - thickness, draw_min.y - thickness};
				const vec2f_t outline_max = {draw_max.x + thickness, draw_max.y + thickness};

				vg_path_sharp_rect(outline_path, outline_min, outline_max);
			}
			else
			{
				const f32 max_thickness	  = math::min((draw_max.x - draw_min.x) * 0.5f, (draw_max.y - draw_min.y) * 0.5f);
				thickness				  = math::min(thickness, max_thickness);
				const vec2f_t outline_min = {draw_min.x + thickness, draw_min.y + thickness};
				const vec2f_t outline_max = {draw_max.x - thickness, draw_max.y - thickness};

				vg_path_sharp_rect(outline_path, outline_min, outline_max);
			}
		}

		const frame_vector_t<vec2f_t>& outermost_path = (paint.filled && out) ? outline_path : fill_path;

		if (aa)
			vg_path_expand(aa_path, {outermost_path.data(), outermost_path.size()}, paint.aa_thickness);

		u32 required_vertex_count = 0;

		if (paint.filled)
			required_vertex_count += static_cast<u32>(fill_path.size()) + (round ? 1u : 0u);

		if (out)
			required_vertex_count += static_cast<u32>(fill_path.size() + outline_path.size());

		if (aa)
			required_vertex_count += static_cast<u32>(aa_path.size());

		vg_draw_t* db = begin_draw(draw_order, state, required_vertex_count);

		if (db == nullptr)
			return;

		const u32 fill_vtx_base = db->vertex_count;

		if (paint.filled)
		{
			if (grad)
			{
				if (!emit_path_grad(db, {fill_path.data(), fill_path.size()}, paint.fill_color_a, paint.fill_color_b, paint.gradient, draw_min, draw_max))
					return;
			}
			else
			{
				if (!emit_path_solid(db, {fill_path.data(), fill_path.size()}, paint.fill_color_a, draw_min, draw_max))
					return;
			}

			if (round)
			{
				const u32 center_idx = db->vertex_count;

				if (grad)
				{
					if (!emit_central_grad(db, paint.fill_color_a, paint.fill_color_b, draw_min, draw_max))
						return;
				}
				else
				{
					if (!emit_central_solid(db, paint.fill_color_a, draw_min, draw_max))
						return;
				}

				if (!emit_fan_indices(db, fill_vtx_base, center_idx, static_cast<u32>(fill_path.size())))
					return;
			}
			else
			{
				if (!emit_quad_indices(db, fill_vtx_base))
					return;
			}
		}

		u32 outline_outer_base = UINT32_MAX;

		if (out)
		{
			outline_outer_base = db->vertex_count;

			if (paint.filled)
			{
				if (!emit_path_solid(db, {outline_path.data(), outline_path.size()}, paint.outline_color, draw_min, draw_max))
					return;

				const u32 outline_inner_base = db->vertex_count;

				if (!emit_path_solid(db, {fill_path.data(), fill_path.size()}, paint.outline_color, draw_min, draw_max))
					return;

				if (!emit_strip_indices(db, outline_outer_base, outline_inner_base, static_cast<u32>(fill_path.size())))
					return;
			}
			else
			{
				if (!emit_path_solid(db, {fill_path.data(), fill_path.size()}, paint.outline_color, draw_min, draw_max))
					return;

				const u32 outline_inner_base = db->vertex_count;

				if (!emit_path_solid(db, {outline_path.data(), outline_path.size()}, paint.outline_color, draw_min, draw_max))
					return;

				if (!emit_strip_indices(db, outline_outer_base, outline_inner_base, static_cast<u32>(fill_path.size())))
					return;
			}
		}

		if (aa)
		{
			const u32 outermost_base = out ? outline_outer_base : fill_vtx_base;
			const u32 aa_base		 = db->vertex_count;

			if (!emit_path_alpha(db, {aa_path.data(), aa_path.size()}, outermost_base, 0.0f, draw_min, draw_max))
				return;

			if (!emit_strip_indices(db, aa_base, outermost_base, static_cast<u32>(outermost_path.size())))
				return;
		}
	}

	void vg_canvas_t::add_line(const vec2f_t& p0, const vec2f_t& p1, const vg_line_paint_t& paint, const ui_render_state_t& state, u32 draw_order)
	{
		vec2f_t clipped_p0 = p0;
		vec2f_t clipped_p1 = p1;

		if (!clip_line_to_cpu(clipped_p0, clipped_p1, paint.thickness))
			return;

		const vec2f_t dir = (clipped_p1 - clipped_p0).normalized();
		const vec2f_t n	  = {-dir.y, dir.x};
		const f32	  ht  = paint.thickness * 0.5f;
		const vec2f_t off = {n.x * ht, n.y * ht};

		const vec2f_t bb_min = {math::min(clipped_p0.x, clipped_p1.x) - paint.thickness, math::min(clipped_p0.y, clipped_p1.y) - paint.thickness};
		const vec2f_t bb_max = {math::max(clipped_p0.x, clipped_p1.x) + paint.thickness, math::max(clipped_p0.y, clipped_p1.y) + paint.thickness};

		frame_vector_t<vec2f_t> line_path = {
			{clipped_p0.x - off.x, clipped_p0.y - off.y},
			{clipped_p1.x - off.x, clipped_p1.y - off.y},
			{clipped_p1.x + off.x, clipped_p1.y + off.y},
			{clipped_p0.x + off.x, clipped_p0.y + off.y},
		};
		frame_vector_t<vec2f_t> aa_path = {};

		if (paint.aa_thickness > 0.0f)
			vg_path_expand(aa_path, {line_path.data(), line_path.size()}, paint.aa_thickness);

		const u32  required_vertex_count = paint.aa_thickness > 0.0f ? 8 : 4;
		vg_draw_t* db					 = begin_draw(draw_order, state, required_vertex_count);

		if (db == nullptr)
			return;

		const u32 base = db->vertex_count;

		if (!emit_path_solid(db, {line_path.data(), line_path.size()}, paint.color, bb_min, bb_max))
			return;

		if (!emit_quad_indices(db, base))
			return;

		if (paint.aa_thickness > 0.0f)
		{
			const u32 aa_base = db->vertex_count;

			if (!emit_path_alpha(db, {aa_path.data(), aa_path.size()}, base, 0.0f, bb_min, bb_max))
				return;

			if (!emit_strip_indices(db, aa_base, base, 4))
				return;
		}
	}

	void vg_canvas_t::add_cubic_bezier(const vec2f_t& p0, const vec2f_t& p1, const vec2f_t& p2, const vec2f_t& p3, u32 segments, const vg_line_paint_t& paint, const ui_render_state_t& state, u32 draw_order)
	{
		frame_vector_t<vec2f_t> bezier_path = {};

		vg_path_cubic_bezier(bezier_path, p0, p1, p2, p3, segments);

		for (u32 segment_index = 0; segment_index < segments; ++segment_index)
			add_line(bezier_path[segment_index], bezier_path[segment_index + 1], paint, state, draw_order);
	}

	void vg_canvas_t::add_circle(const vec2f_t& center, f32 radius, const vg_circle_paint_t& paint, const ui_render_state_t& state, u32 draw_order)
	{
		const vec2f_t bb_min	  = {center.x - radius - paint.thickness, center.y - radius - paint.thickness};
		const vec2f_t bb_max	  = {center.x + radius + paint.thickness, center.y + radius + paint.thickness};
		vec2f_t		  clipped_min = bb_min;
		vec2f_t		  clipped_max = bb_max;

		if (!clip_rect_to_cpu(clipped_min, clipped_max))
			return;

		frame_vector_t<vec2f_t> outer_path = {};
		frame_vector_t<vec2f_t> inner_path = {};
		frame_vector_t<vec2f_t> aa_path	   = {};

		vg_path_circle(outer_path, center, radius, paint.segments);

		const u32  path_vertex_count	 = static_cast<u32>(outer_path.size());
		const u32  required_vertex_count = paint.filled ? path_vertex_count + 1 : path_vertex_count * 2;
		vg_draw_t* db					 = begin_draw(draw_order, state, required_vertex_count + (paint.aa_thickness > 0.0f ? path_vertex_count : 0));

		if (db == nullptr)
			return;

		const u32 base = db->vertex_count;

		if (!emit_path_solid(db, {outer_path.data(), outer_path.size()}, paint.color, bb_min, bb_max))
			return;

		if (paint.filled)
		{
			const u32 center_idx = db->vertex_count;

			if (!emit_central_solid(db, paint.color, bb_min, bb_max))
				return;

			if (!emit_fan_indices(db, base, center_idx, paint.segments))
				return;

			if (paint.aa_thickness > 0.0f)
			{
				vg_path_expand(aa_path, {outer_path.data(), outer_path.size()}, paint.aa_thickness);

				const u32 aa_base = db->vertex_count;

				if (!emit_path_alpha(db, {aa_path.data(), aa_path.size()}, base, 0.0f, bb_min, bb_max))
					return;

				if (!emit_strip_indices(db, aa_base, base, paint.segments))
					return;
			}
		}
		else
		{
			vg_path_expand(inner_path, {outer_path.data(), outer_path.size()}, -paint.thickness);

			const u32 inner_base = db->vertex_count;

			if (!emit_path_solid(db, {inner_path.data(), inner_path.size()}, paint.color, bb_min, bb_max))
				return;

			if (!emit_strip_indices(db, base, inner_base, paint.segments))
				return;

			if (paint.aa_thickness > 0.0f)
			{
				vg_path_expand(aa_path, {outer_path.data(), outer_path.size()}, paint.aa_thickness);

				const u32 aa_base = db->vertex_count;

				if (!emit_path_alpha(db, {aa_path.data(), aa_path.size()}, base, 0.0f, bb_min, bb_max))
					return;

				if (!emit_strip_indices(db, aa_base, base, paint.segments))
					return;
			}
		}
	}

	void vg_canvas_t::add_arc(const vec2f_t& center, f32 radius, f32 start, f32 end, const vg_arc_paint_t& paint, const ui_render_state_t& state, u32 draw_order)
	{
		if (radius <= 0.0f || paint.thickness <= 0.0f)
			return;

		const f32 half_thickness  = paint.thickness * 0.5f;
		const f32 outer_radius	  = radius + half_thickness;
		const f32 inner_radius	  = math::max(0.0f, radius - half_thickness);
		const f32 outer_aa_radius = outer_radius + paint.aa_thickness;
		const f32 inner_aa_radius = math::max(0.0f, inner_radius - paint.aa_thickness);

		const vec2f_t bb_min	  = {center.x - outer_aa_radius, center.y - outer_aa_radius};
		const vec2f_t bb_max	  = {center.x + outer_aa_radius, center.y + outer_aa_radius};
		vec2f_t		  clipped_min = bb_min;
		vec2f_t		  clipped_max = bb_max;

		if (!clip_rect_to_cpu(clipped_min, clipped_max))
			return;

		frame_vector_t<vec2f_t> outer_path = {};
		frame_vector_t<vec2f_t> inner_path = {};
		frame_vector_t<vec2f_t> aa_path	   = {};

		vg_path_arc(outer_path, center, outer_radius, start, end, paint.segments);
		vg_path_arc(inner_path, center, inner_radius, start, end, paint.segments);

		const u32  required_vertex_count = static_cast<u32>(outer_path.size() + inner_path.size()) * (paint.aa_thickness > 0.0f ? 2 : 1);
		vg_draw_t* db					 = begin_draw(draw_order, state, required_vertex_count);

		if (db == nullptr)
			return;

		const u32 outer_base = db->vertex_count;

		if (!emit_path_solid(db, {outer_path.data(), outer_path.size()}, paint.color, bb_min, bb_max))
			return;

		const u32 inner_base = db->vertex_count;

		if (!emit_path_solid(db, {inner_path.data(), inner_path.size()}, paint.color, bb_min, bb_max))
			return;

		if (!emit_open_strip_indices(db, outer_base, inner_base, static_cast<u32>(outer_path.size())))
			return;

		const vec2f_t cap_start = outer_path.front() + (inner_path.front() - outer_path.front()) * 0.5f;
		const vec2f_t cap_end	= outer_path.back() + (inner_path.back() - outer_path.back()) * 0.5f;

		if (paint.aa_thickness > 0.0f)
		{
			vg_path_arc(aa_path, center, outer_aa_radius, start, end, paint.segments);

			const u32 outer_aa_base = db->vertex_count;

			if (!emit_path_alpha(db, {aa_path.data(), aa_path.size()}, outer_base, 0.0f, bb_min, bb_max))
				return;

			if (!emit_open_strip_indices(db, outer_aa_base, outer_base, static_cast<u32>(outer_path.size())))
				return;

			vg_path_arc(aa_path, center, inner_aa_radius, start, end, paint.segments);

			const u32 inner_aa_base = db->vertex_count;

			if (!emit_path_alpha(db, {aa_path.data(), aa_path.size()}, inner_base, 0.0f, bb_min, bb_max))
				return;

			if (!emit_open_strip_indices(db, inner_base, inner_aa_base, static_cast<u32>(inner_path.size())))
				return;
		}

		const vg_circle_paint_t cap{
			.color		  = paint.color,
			.aa_thickness = paint.aa_thickness,
			.segments	  = 24,
			.filled		  = true,
		};

		add_circle(cap_start, half_thickness, cap, state, draw_order);
		add_circle(cap_end, half_thickness, cap, state, draw_order);
	}

	void vg_canvas_t::add_convex(span_t<const vec2f_t> path, const vg_convex_paint_t& paint, const ui_render_state_t& state, u32 draw_order)
	{
		if (path.size < 3)
			return;

		vec2f_t bb_min = path.data[0];
		vec2f_t bb_max = path.data[0];

		for (size_t i = 1; i < path.size; ++i)
		{
			bb_min = vec2f_t::min(bb_min, path.data[i]);
			bb_max = vec2f_t::max(bb_max, path.data[i]);
		}

		vec2f_t clipped_min = bb_min;
		vec2f_t clipped_max = bb_max;

		if (!clip_rect_to_cpu(clipped_min, clipped_max))
			return;

		frame_vector_t<vec2f_t> aa_path = {};

		if (paint.aa_thickness > 0.0f)
			vg_path_expand(aa_path, path, paint.aa_thickness);

		const u32  required_vertex_count = static_cast<u32>(path.size) + (paint.aa_thickness > 0.0f ? static_cast<u32>(aa_path.size()) : 0);
		vg_draw_t* db					 = begin_draw(draw_order, state, required_vertex_count);

		if (db == nullptr)
			return;

		const u32 base = db->vertex_count;

		if (paint.gradient != vg_gradient_e::none)
		{
			if (!emit_path_grad(db, path, paint.fill_color_a, paint.fill_color_b, paint.gradient, bb_min, bb_max))
				return;
		}
		else
		{
			if (!emit_path_solid(db, path, paint.fill_color_a, bb_min, bb_max))
				return;
		}

		vg_index_t* idx = take_indices(db, static_cast<u32>((path.size - 2) * 3));

		if (idx == nullptr)
			return;

		for (size_t i = 0; i < path.size - 2; ++i)
		{
			idx[i * 3 + 0] = static_cast<vg_index_t>(base);
			idx[i * 3 + 1] = static_cast<vg_index_t>(base + i + 1);
			idx[i * 3 + 2] = static_cast<vg_index_t>(base + i + 2);
		}

		if (paint.aa_thickness > 0.0f)
		{
			const u32 aa_base = db->vertex_count;

			if (!emit_path_alpha(db, {aa_path.data(), aa_path.size()}, base, 0.0f, bb_min, bb_max))
				return;

			if (!emit_strip_indices(db, aa_base, base, static_cast<u32>(path.size)))
				return;
		}
	}

	vec2f_t vg_canvas_t::measure_text(const char* text, size_t len, const vg_text_paint_t& paint)
	{
		if (!paint.font || !text || len == 0)
			return {0.0f, 0.0f};

		const u32			 px		 = get_text_paint_raster_px(paint);
		glyph_atlas_t&		 atlas	 = resource_manager_t::get().get_glyph_atlas();
		const size_metrics_t metrics = atlas.request_size_metrics(paint.font, px);
		const f32			 scale	 = get_text_paint_draw_scale(paint, px);
		const f32			 spacing = paint.spacing;

		const text_bounds_t bounds = measure_text_bounds(text, len, atlas, paint.font, metrics, px, paint.raster_mode, scale, spacing, paint.tight_bounds);
		return {bounds.valid ? bounds.max_x - bounds.min_x : math::max(0.0f, bounds.advance_x), bounds.max_y - bounds.min_y};
	}

	vg_text_run_handle_t vg_canvas_t::prepare_text(const char* text, size_t len, const vg_text_paint_t& paint)
	{
		if (paint.font == nullptr || text == nullptr || len == 0)
			return {};

		const u64 cache_hash = hashing_t::hash_u64_combine(hashing_t::hash_u64(text, len), paint.font, paint.size_px, paint.raster_px, paint.spacing, paint.raster_mode, paint.flip_uv, paint.tight_bounds);

		for (u32 i = 0; i < static_cast<u32>(_text_cache.size()); ++i)
		{
			if (_text_cache[i].hash == cache_hash)
				return {.index = i, .generation = _text_run_generation};
		}

		const u32 char_count = static_cast<u32>(len);
		u32		  vtx_count	 = char_count * 4;
		u32		  idx_count	 = char_count * 6;

		if (_text_cache_vertex_count + vtx_count > _text_cache_vertex_capacity || _text_cache_index_count + idx_count > _text_cache_index_capacity)
			return {};

		const u32			 px			   = get_text_paint_raster_px(paint);
		glyph_atlas_t&		 atlas		   = resource_manager_t::get().get_glyph_atlas();
		const size_metrics_t metrics	   = atlas.request_size_metrics(paint.font, px);
		const f32			 scale		   = get_text_paint_draw_scale(paint, px);
		const f32			 spacing	   = paint.spacing;
		text_bounds_t		 bounds		   = {};
		vec2f_t				 pen		   = {0.0f, metrics.ascent_px * scale};
		vg_vertex_t*		 verts		   = &_text_cache_vertex_buffer[_text_cache_vertex_count];
		vg_index_t*			 indices	   = &_text_cache_index_buffer[_text_cache_index_count];
		u32					 prev		   = 0;
		u32					 line_count	   = 1;
		u32					 emitted_chars = 0;

		for (u32 i = 0; i < char_count; ++i)
		{
			const u32 c = static_cast<u8>(text[i]);

			if (c == '\r' && i + 1 < char_count && text[i + 1] == '\n')
				continue;

			if (c == '\n' || c == '\r')
			{
				bounds.advance_x = math::max(bounds.advance_x, pen.x - (prev != 0 ? spacing : 0.0f));
				pen.x			 = 0.0f;
				pen.y += metrics.line_height_px * scale;
				prev = 0;
				++line_count;
				continue;
			}

			if (prev != 0)
				pen.x += atlas.get_kern_advance(paint.font, prev, c, px) * scale;

			const glyph_entry_t* glyph		 = atlas.request_glyph(paint.font, c, px, paint.raster_mode);
			const f32			 quad_left	 = pen.x + glyph->left_bearing * scale;
			const f32			 quad_top	 = pen.y + glyph->top_bearing * scale;
			const f32			 quad_right	 = quad_left + static_cast<f32>(glyph->width) * scale;
			const f32			 quad_bottom = quad_top + static_cast<f32>(glyph->height) * scale;

			if (glyph->width > 0 && glyph->height > 0)
			{
				if (!bounds.valid)
				{
					bounds.min_x = quad_left;
					bounds.min_y = quad_top;
					bounds.max_x = quad_right;
					bounds.max_y = quad_bottom;
					bounds.valid = true;
				}
				else
				{
					bounds.min_x = math::min(bounds.min_x, quad_left);
					bounds.min_y = math::min(bounds.min_y, quad_top);
					bounds.max_x = math::max(bounds.max_x, quad_right);
					bounds.max_y = math::max(bounds.max_y, quad_bottom);
				}
			}

			const f32 u0 = glyph->uv_x;
			const f32 u1 = glyph->uv_x + glyph->uv_w;
			const f32 v0 = paint.flip_uv ? glyph->uv_y + glyph->uv_h : glyph->uv_y;
			const f32 v1 = paint.flip_uv ? glyph->uv_y : glyph->uv_y + glyph->uv_h;

			vg_vertex_t& v0_out = verts[emitted_chars * 4 + 0];
			vg_vertex_t& v1_out = verts[emitted_chars * 4 + 1];
			vg_vertex_t& v2_out = verts[emitted_chars * 4 + 2];
			vg_vertex_t& v3_out = verts[emitted_chars * 4 + 3];

			v0_out.pos = {quad_left, quad_top};
			v1_out.pos = {quad_right, quad_top};
			v2_out.pos = {quad_right, quad_bottom};
			v3_out.pos = {quad_left, quad_bottom};

			v0_out.parameter_index = 0;
			v1_out.parameter_index = 0;
			v2_out.parameter_index = 0;
			v3_out.parameter_index = 0;

			v0_out.color = vec4f_t::one;
			v1_out.color = vec4f_t::one;
			v2_out.color = vec4f_t::one;
			v3_out.color = vec4f_t::one;

			v0_out.uv = {u0, v0};
			v1_out.uv = {u1, v0};
			v2_out.uv = {u1, v1};
			v3_out.uv = {u0, v1};

			const u32 base				   = emitted_chars * 4;
			indices[emitted_chars * 6 + 0] = static_cast<vg_index_t>(base + 0);
			indices[emitted_chars * 6 + 1] = static_cast<vg_index_t>(base + 1);
			indices[emitted_chars * 6 + 2] = static_cast<vg_index_t>(base + 3);
			indices[emitted_chars * 6 + 3] = static_cast<vg_index_t>(base + 1);
			indices[emitted_chars * 6 + 4] = static_cast<vg_index_t>(base + 2);
			indices[emitted_chars * 6 + 5] = static_cast<vg_index_t>(base + 3);

			pen.x += glyph->advance_x * scale + spacing;
			prev = c;
			++emitted_chars;
		}

		vtx_count		 = emitted_chars * 4;
		idx_count		 = emitted_chars * 6;
		bounds.advance_x = math::max(bounds.advance_x, pen.x - (prev != 0 ? spacing : 0.0f));
		apply_vertical_text_bounds(bounds, metrics, scale, line_count, paint.tight_bounds);

		for (u32 i = 0; i < vtx_count; ++i)
		{
			verts[i].pos.x -= bounds.min_x;
			verts[i].pos.y -= bounds.min_y;
		}

		const text_cache_entry_t entry{
			.hash		   = cache_hash,
			.size		   = {bounds.valid ? bounds.max_x - bounds.min_x : math::max(0.0f, bounds.advance_x), bounds.max_y - bounds.min_y},
			.vtx_start	   = _text_cache_vertex_count,
			.vtx_count	   = vtx_count,
			.idx_start	   = _text_cache_index_count,
			.idx_count	   = idx_count,
			.variant_flags = paint.raster_mode == glyph_raster_mode_e::lcd ? shader_variant_flags_text_lcd : (paint.raster_mode == glyph_raster_mode_e::sdf ? shader_variant_flags_text_sdf : 0u),
		};

		_text_cache_vertex_count += vtx_count;
		_text_cache_index_count += idx_count;
		_text_cache.push_back(entry);

		return {.index = static_cast<u32>(_text_cache.size() - 1), .generation = _text_run_generation};
	}

	vec2f_t vg_canvas_t::get_text_run_size(vg_text_run_handle_t handle) const
	{
		SFG_ASSERT(is_text_run_valid(handle));
		return _text_cache[handle.index].size;
	}

	bool vg_canvas_t::is_text_run_valid(vg_text_run_handle_t handle) const
	{
		return handle.generation == _text_run_generation && handle.index < _text_cache.size();
	}

	void vg_canvas_t::add_text_run(vg_text_run_handle_t handle, const vec2f_t& pos, const vec4f_t& color, const ui_render_state_t& state, u32 draw_order)
	{
		ui_render_state_t text_state = state;
		text_state.constants[0]		 = {.type = ui_resource_type_e::glyph_atlas};

		SFG_ASSERT(is_text_run_valid(handle));

		const text_cache_entry_t& entry = _text_cache[handle.index];
		vg_draw_t*				  db	= begin_draw(draw_order, text_state, entry.vtx_count);

		if (db == nullptr)
			return;

		db->variant_flags = entry.variant_flags;

		const vec2f_t draw_pos = {math::round(pos.x), math::round(pos.y)};
		const u32	  vtx_base = db->vertex_count;
		vg_vertex_t*  verts	   = nullptr;
		vg_index_t*	  indices  = nullptr;

		if (!take_geometry(db, entry.vtx_count, entry.idx_count, verts, indices))
			return;

		const vg_vertex_t* src_verts = &_text_cache_vertex_buffer[entry.vtx_start];

		if (!has_cpu_clip())
		{
			SFG_MEMCPY(verts, src_verts, entry.vtx_count * sizeof(vg_vertex_t));
			SFG_MEMCPY(indices, &_text_cache_index_buffer[entry.idx_start], entry.idx_count * sizeof(vg_index_t));

			for (u32 i = 0; i < entry.vtx_count; ++i)
			{
				verts[i].pos.x += draw_pos.x;
				verts[i].pos.y += draw_pos.y;
				verts[i].color = color;
			}

			for (u32 i = 0; i < entry.idx_count; ++i)
				indices[i] = static_cast<vg_index_t>(indices[i] + vtx_base);

			return;
		}

		const u32 glyph_count	= entry.vtx_count / 4;
		u32		  emitted_count = 0;

		for (u32 i = 0; i < glyph_count; ++i)
		{
			const vg_vertex_t* glyph_verts = src_verts + i * 4;
			const f32		   quad_left   = glyph_verts[0].pos.x + draw_pos.x;
			const f32		   quad_top	   = glyph_verts[0].pos.y + draw_pos.y;
			const f32		   quad_right  = glyph_verts[2].pos.x + draw_pos.x;
			const f32		   quad_bottom = glyph_verts[2].pos.y + draw_pos.y;
			vec2f_t			   clipped_min = {quad_left, quad_top};
			vec2f_t			   clipped_max = {quad_right, quad_bottom};

			if (!clip_rect_to_cpu(clipped_min, clipped_max))
				continue;

			const f32	 inv_w		= quad_right > quad_left ? 1.0f / (quad_right - quad_left) : 0.0f;
			const f32	 inv_h		= quad_bottom > quad_top ? 1.0f / (quad_bottom - quad_top) : 0.0f;
			const f32	 tx0		= (clipped_min.x - quad_left) * inv_w;
			const f32	 tx1		= (clipped_max.x - quad_left) * inv_w;
			const f32	 ty0		= (clipped_min.y - quad_top) * inv_h;
			const f32	 ty1		= (clipped_max.y - quad_top) * inv_h;
			const f32	 u0			= glyph_verts[0].uv.x;
			const f32	 u1			= glyph_verts[1].uv.x;
			const f32	 v0			= glyph_verts[0].uv.y;
			const f32	 v1			= glyph_verts[3].uv.y;
			const f32	 clipped_u0 = math::lerp(u0, u1, tx0);
			const f32	 clipped_u1 = math::lerp(u0, u1, tx1);
			const f32	 clipped_v0 = math::lerp(v0, v1, ty0);
			const f32	 clipped_v1 = math::lerp(v0, v1, ty1);
			vg_vertex_t* out_verts	= verts + emitted_count * 4;

			out_verts[0] = {.pos = {clipped_min.x, clipped_min.y}, .uv = {clipped_u0, clipped_v0}, .color = color};
			out_verts[1] = {.pos = {clipped_max.x, clipped_min.y}, .uv = {clipped_u1, clipped_v0}, .color = color};
			out_verts[2] = {.pos = {clipped_max.x, clipped_max.y}, .uv = {clipped_u1, clipped_v1}, .color = color};
			out_verts[3] = {.pos = {clipped_min.x, clipped_max.y}, .uv = {clipped_u0, clipped_v1}, .color = color};

			const u32 base				   = vtx_base + emitted_count * 4;
			indices[emitted_count * 6 + 0] = static_cast<vg_index_t>(base + 0);
			indices[emitted_count * 6 + 1] = static_cast<vg_index_t>(base + 1);
			indices[emitted_count * 6 + 2] = static_cast<vg_index_t>(base + 3);
			indices[emitted_count * 6 + 3] = static_cast<vg_index_t>(base + 1);
			indices[emitted_count * 6 + 4] = static_cast<vg_index_t>(base + 2);
			indices[emitted_count * 6 + 5] = static_cast<vg_index_t>(base + 3);
			emitted_count++;
		}

		if (emitted_count == glyph_count)
			return;

		const u32 unused_vertex_count = (glyph_count - emitted_count) * 4;
		const u32 unused_index_count  = (glyph_count - emitted_count) * 6;

		_vertex_count -= unused_vertex_count;
		_index_count -= unused_index_count;
		db->vertex_count -= unused_vertex_count;
		db->index_count -= unused_index_count;
	}

	void vg_canvas_t::add_text(const char* text, size_t len, const vec2f_t& pos, const vg_text_paint_t& paint, const ui_render_state_t& state, u32 draw_order, bool use_cache)
	{
		ui_render_state_t text_state = state;
		text_state.constants[0]		 = {.type = ui_resource_type_e::glyph_atlas};

		if (!paint.font)
		{
			SFG_ERR("vg_canvas: add_text called without font");
			return;
		}

		if (len == 0)
			return;

		if (use_cache)
		{
			const vg_text_run_handle_t handle = prepare_text(text, len, paint);

			if (!handle.is_null())
			{
				add_text_run(handle, pos, paint.color, state, draw_order);
				return;
			}
		}

		const bool cpu_clip				 = has_cpu_clip();
		const u32  required_vertex_count = static_cast<u32>(len) * 4;
		vg_draw_t* db					 = begin_draw(draw_order, text_state, required_vertex_count);

		if (db == nullptr)
			return;

		db->variant_flags = paint.raster_mode == glyph_raster_mode_e::lcd ? shader_variant_flags_text_lcd : (paint.raster_mode == glyph_raster_mode_e::sdf ? shader_variant_flags_text_sdf : 0u);

		const vec2f_t		 draw_pos = {math::round(pos.x), math::round(pos.y)};
		const u32			 px		  = get_text_paint_raster_px(paint);
		glyph_atlas_t&		 atlas	  = resource_manager_t::get().get_glyph_atlas();
		const size_metrics_t metrics  = atlas.request_size_metrics(paint.font, px);
		const f32			 scale	  = get_text_paint_draw_scale(paint, px);
		const f32			 spacing  = paint.spacing;
		const text_bounds_t	 bounds	  = measure_text_bounds(text, len, atlas, paint.font, metrics, px, paint.raster_mode, scale, spacing, paint.tight_bounds);

		const u32 char_count = static_cast<u32>(len);
		const u32 vtx_base	 = db->vertex_count;
		const u32 idx_base	 = db->index_count;

		vg_vertex_t* verts	 = nullptr;
		vg_index_t*	 indices = nullptr;

		if (!take_geometry(db, char_count * 4, char_count * 6, verts, indices))
			return;

		const vec2f_t pen_origin = draw_pos;
		vec2f_t		  pen		 = {pen_origin.x - bounds.min_x, pen_origin.y + metrics.ascent_px * scale - bounds.min_y};

		u32 emitted_chars = 0;
		u32 prev		  = 0;

		for (size_t i = 0; i < len; ++i)
		{
			const u32 c = static_cast<u8>(text[i]);

			if (c == '\r' && i + 1 < len && text[i + 1] == '\n')
				continue;

			if (c == '\n' || c == '\r')
			{
				pen.x = pen_origin.x - bounds.min_x;
				pen.y += metrics.line_height_px * scale;
				prev = 0;
				continue;
			}

			const glyph_entry_t* g = atlas.request_glyph(paint.font, c, px, paint.raster_mode);

			if (prev != 0)
				pen.x += atlas.get_kern_advance(paint.font, prev, c, px) * scale;

			const f32 quad_left	  = pen.x + g->left_bearing * scale;
			const f32 quad_top	  = pen.y + g->top_bearing * scale;
			const f32 quad_right  = quad_left + static_cast<f32>(g->width) * scale;
			const f32 quad_bottom = quad_top + static_cast<f32>(g->height) * scale;

			vec2f_t clipped_min = {quad_left, quad_top};
			vec2f_t clipped_max = {quad_right, quad_bottom};

			const f32 ux	= g->uv_x;
			const f32 uy	= g->uv_y;
			const f32 uw	= g->uv_w;
			const f32 uh	= g->uv_h;
			f32		  u0	= ux;
			f32		  u1	= ux + uw;
			f32		  uv_v0 = paint.flip_uv ? uy + uh : uy;
			f32		  uv_v1 = paint.flip_uv ? uy : uy + uh;

			if (cpu_clip && !clip_rect_to_cpu(clipped_min, clipped_max))
			{
				pen.x += g->advance_x * scale + spacing;
				prev = c;
				continue;
			}

			if (cpu_clip)
			{
				const f32 inv_w	 = (quad_right - quad_left) > 0.0f ? 1.0f / (quad_right - quad_left) : 0.0f;
				const f32 inv_h	 = (quad_bottom - quad_top) > 0.0f ? 1.0f / (quad_bottom - quad_top) : 0.0f;
				const f32 tx0	 = (clipped_min.x - quad_left) * inv_w;
				const f32 tx1	 = (clipped_max.x - quad_left) * inv_w;
				const f32 ty0	 = (clipped_min.y - quad_top) * inv_h;
				const f32 ty1	 = (clipped_max.y - quad_top) * inv_h;
				const f32 old_u0 = u0;
				const f32 old_v0 = uv_v0;
				u0				 = math::lerp(old_u0, u1, tx0);
				u1				 = math::lerp(old_u0, u1, tx1);
				uv_v0			 = math::lerp(old_v0, uv_v1, ty0);
				uv_v1			 = math::lerp(old_v0, uv_v1, ty1);
			}

			vg_vertex_t& v0 = verts[emitted_chars * 4 + 0];
			vg_vertex_t& v1 = verts[emitted_chars * 4 + 1];
			vg_vertex_t& v2 = verts[emitted_chars * 4 + 2];
			vg_vertex_t& v3 = verts[emitted_chars * 4 + 3];

			v0.pos = {clipped_min.x, clipped_min.y};
			v1.pos = {clipped_max.x, clipped_min.y};
			v2.pos = {clipped_max.x, clipped_max.y};
			v3.pos = {clipped_min.x, clipped_max.y};

			v0.color = paint.color;
			v1.color = paint.color;
			v2.color = paint.color;
			v3.color = paint.color;

			v0.uv = {u0, uv_v0};
			v1.uv = {u1, uv_v0};
			v2.uv = {u1, uv_v1};
			v3.uv = {u0, uv_v1};

			const u32 base				   = vtx_base + emitted_chars * 4;
			indices[emitted_chars * 6 + 0] = static_cast<vg_index_t>(base + 0);
			indices[emitted_chars * 6 + 1] = static_cast<vg_index_t>(base + 1);
			indices[emitted_chars * 6 + 2] = static_cast<vg_index_t>(base + 3);
			indices[emitted_chars * 6 + 3] = static_cast<vg_index_t>(base + 1);
			indices[emitted_chars * 6 + 4] = static_cast<vg_index_t>(base + 2);
			indices[emitted_chars * 6 + 5] = static_cast<vg_index_t>(base + 3);

			pen.x += g->advance_x * scale + spacing;
			emitted_chars++;
			prev = c;
		}

		if (emitted_chars != char_count)
		{
			const u32 unused_vertex_count = (char_count - emitted_chars) * 4;
			const u32 unused_index_count  = (char_count - emitted_chars) * 6;

			_vertex_count -= unused_vertex_count;
			_index_count -= unused_index_count;
			db->vertex_count = vtx_base + emitted_chars * 4;
			db->index_count	 = idx_base + emitted_chars * 6;
		}
	}

	void vg_canvas_t::clear_text_cache()
	{
		_text_cache.resize(0);
		_text_cache_vertex_count = 0;
		_text_cache_index_count	 = 0;
		_text_run_generation++;

		if (_text_run_generation == 0)
			_text_run_generation = 1;
	}

	void vg_draw_snapshot_t::retain_resources() const
	{
		update_snapshot_resources<true>(*this);
	}

	void vg_draw_snapshot_t::release_resources() const
	{
		update_snapshot_resources<false>(*this);
	}
}
