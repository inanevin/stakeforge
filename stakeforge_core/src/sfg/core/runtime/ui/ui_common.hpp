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

#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include "core/runtime/resources/resource_handle.hpp"

namespace sfg
{
	struct font_runtime_t;
}

namespace sfg::ui
{

	/// <summary>Compact 16-bit identifier referencing a widget node within a <see cref="ui_context_t"/> / <see cref="layout_tree_t"/>.</summary>
	using widget_id_t = u16;

	/// <summary>Sentinel value representing an invalid or unassigned <see cref="widget_id_t"/>.</summary>
#define NULL_WIDGET 0xFFFFu

	/// <summary>Glyph rasterization mode used by <see cref="glyph_atlas_t"/> and text painting.</summary>
	enum class glyph_raster_mode_e : u8
	{
		lcd,
		grayscale,
		sdf,
	};

	/// <summary>Discriminates how a <see cref="ui_resource_ref_t"/> constant slot resolves to a GPU shader constant.</summary>
	enum class ui_resource_type_e : u8
	{
		none,
		gpu_index,
		/// <summary>Frame-in-flight indexed GPU descriptor (<c>gpu_indices[frame_index]</c>).</summary>
		gpu_index_fof,
		texture,
		uint,
		evictable_texture,
		glyph_atlas,
	};

	/// <summary>Clipping strategy applied to a widget subtree's children.</summary>
	enum class clip_mode_e : u8
	{
		none,
		cpu_rect,
		scissor_rect,
	};

	/// <summary>Unresolved shader constant or texture reference attached to a <see cref="ui_render_state_t"/> slot.</summary>
	struct ui_resource_ref_t
	{
		gpu_index_t		   gpu_indices[BACK_BUFFER_COUNT] = {NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX};
		resource_handle_t  handle						  = NULL_RESOURCE_HANDLE;
		ui_resource_type_e type							  = ui_resource_type_e::none;
	};

	/// <summary>Shader pipeline handle and up to 4 custom shader constant/texture bindings for a UI draw call.</summary>
	struct ui_render_state_t
	{
		resource_handle_t pipeline	   = NULL_RESOURCE_HANDLE;
		ui_resource_ref_t constants[4] = {};
	};

	/// <summary>[Engine Internal] Render-thread-safe resource reference resolved from <see cref="ui_resource_ref_t"/> during <see cref="vg_canvas_t::resolve"/>.</summary>
	struct ui_resolved_resource_ref_t
	{
		gpu_index_t				 gpu_indices[BACK_BUFFER_COUNT] = {NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX};
		render_resource_handle_t texture						= {};
		ui_resource_type_e		 type							= ui_resource_type_e::none;
	};

	/// <summary>[Engine Internal] GPU buffer payload describing a world-space UI canvas transform and parameter offset.</summary>
	struct ui_canvas_data_t
	{
		vec2f_t origin			= vec2f_t::zero;
		f32		units_per_pixel = 1.0f;
		u32		entity_index	= 0;
		u32		first_parameter = 0;
	};

	static_assert(sizeof(ui_canvas_data_t) == 20);

	/// <summary>[Engine Internal] Per-draw clip rectangle and resolved shader constants staged into a UI render snapshot.</summary>
	struct ui_draw_parameters_t
	{
		vec4f_t					   clip			= vec4f_t::zero;
		ui_resolved_resource_ref_t constants[4] = {};
		u32						   canvas_index = 0;
	};

	/// <summary>[Engine Internal] GPU-uploaded per-draw parameter struct matching the UI shader structured buffer layout.</summary>
	struct ui_draw_parameters_gpu_t
	{
		vec4f_t		clip		 = vec4f_t::zero;
		gpu_index_t constants[4] = {NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX, NULL_GPU_INDEX};
		u32			canvas_index = 0;
	};

	static_assert(sizeof(ui_draw_parameters_gpu_t) == 36);

	/// <summary>2D UI/vector-graphics vertex emitted by <see cref="vg_canvas_t"/>.</summary>
	struct vg_vertex_t
	{
		vec2f_t pos;
		vec2f_t uv;
		vec4f_t color;
		u32		parameter_index = 0;
	};

	/// <summary>32-bit index type used for UI/vector-graphics geometry buffers.</summary>
	using vg_index_t = u32;

	/// <summary>Color gradient interpolation direction for filled vector shapes.</summary>
	enum class vg_gradient_e : u8
	{
		none,
		horizontal,
		vertical,
	};

	/// <summary>Fill, gradient, corner rounding, outline, and anti-aliasing styling for <see cref="vg_canvas_t::add_rect"/>.</summary>
	struct vg_rect_paint_t
	{
		vec4f_t		  fill_color_a		= {1, 1, 1, 1};
		vec4f_t		  fill_color_b		= {1, 1, 1, 1};
		vec4f_t		  outline_color		= {0, 0, 0, 1};
		f32			  rounding			= 0.0f;
		f32			  outline_thickness = 0.0f;
		f32			  aa_thickness		= 0.0f;
		u16			  rounding_segs		= 0;
		vg_gradient_e gradient			= vg_gradient_e::none;
		bool		  filled			= true;
	};

	/// <summary>Color, stroke thickness, and anti-aliasing fringe width for lines and Bezier curves.</summary>
	struct vg_line_paint_t
	{
		vec4f_t color		 = {1, 1, 1, 1};
		f32		thickness	 = 1.0f;
		f32		aa_thickness = 0.0f;
	};

	/// <summary>Fill/stroke styling and tessellation detail for <see cref="vg_canvas_t::add_circle"/>.</summary>
	struct vg_circle_paint_t
	{
		vec4f_t color = {1, 1, 1, 1};

		/// <summary>Stroke thickness in pixels (used only when <see cref="filled"/> is false).</summary>
		f32 thickness = 1.0f;

		f32	 aa_thickness = 0.0f;
		u32	 segments	  = 32;
		bool filled		  = true;
	};

	/// <summary>Color, stroke thickness, anti-aliasing fringe, and tessellation segments for <see cref="vg_canvas_t::add_arc"/>.</summary>
	struct vg_arc_paint_t
	{
		vec4f_t color		 = {1, 1, 1, 1};
		f32		thickness	 = 1.0f;
		f32		aa_thickness = 0.0f;
		u32		segments	 = 32;
	};

	/// <summary>Fill/gradient and anti-aliasing styling for arbitrary convex polygons via <see cref="vg_canvas_t::add_convex"/>.</summary>
	struct vg_convex_paint_t
	{
		vec4f_t		  fill_color_a = {1, 1, 1, 1};
		vec4f_t		  fill_color_b = {1, 1, 1, 1};
		f32			  aa_thickness = 0.0f;
		vg_gradient_e gradient	   = vg_gradient_e::none;
	};

	/// <summary>High-level font resource handle, point size, spacing, and rasterization options used by <see cref="paint_layer_t"/>.</summary>
	struct vg_text_style_t
	{
		resource_handle_t	font		 = NULL_RESOURCE_HANDLE;
		vec4f_t				color		 = {1, 1, 1, 1};
		f32					point_size	 = 13.0f;
		u8					spacing		 = 0;
		glyph_raster_mode_e raster_mode	 = glyph_raster_mode_e::lcd;
		bool				flip_uv		 = false;
		bool				tight_bounds = false;
	};

	/// <summary>Resolved font pointer and pixel sizing parameters passed directly to <see cref="vg_canvas_t"/> text measurement and drawing routines.</summary>
	struct vg_text_paint_t
	{
		const font_runtime_t* font	= nullptr;
		vec4f_t				  color = {1, 1, 1, 1};

		/// <summary>Rendered display height in logical pixels.</summary>
		f32 size_px = 13.0f;

		/// <summary>Rasterization height in atlas pixels (scaled to <see cref="size_px"/> when drawn).</summary>
		u32 raster_px = 13;

		f32					spacing		 = 0.0f;
		glyph_raster_mode_e raster_mode	 = glyph_raster_mode_e::lcd;
		bool				flip_uv		 = false;
		bool				tight_bounds = false;
	};

	/// <summary>Generational handle to a cached shaped text geometry run inside <see cref="vg_canvas_t"/>.</summary>
	struct vg_text_run_handle_t
	{
		u32 index	   = UINT32_MAX;
		u32 generation = 0;

		/// <summary>Returns true if this handle does not reference a cached text run.</summary>
		inline bool is_null() const
		{
			return index == UINT32_MAX;
		}
	};

	/// <summary>Returns <paramref name="scale"/> if positive, otherwise falls back to 1.0f.</summary>
	inline f32 get_valid_scale(f32 scale)
	{
		return scale > 0.0f ? scale : 1.0f;
	}

	/// <summary>Rounds <paramref name="size_px"/> to the nearest positive integer glyph raster size (clamped to at least 1).</summary>
	inline u32 get_text_raster_px(f32 size_px)
	{
		const i32 px = static_cast<i32>(size_px + 0.5f);
		return px > 0 ? static_cast<u32>(px) : 1;
	}

	/// <summary>Returns <c>paint.raster_px</c> clamped to at least 1.</summary>
	inline u32 get_text_paint_raster_px(const vg_text_paint_t& paint)
	{
		return paint.raster_px > 0 ? paint.raster_px : 1;
	}

	/// <summary>Computes the scale multiplier from rasterized glyph pixel height (<paramref name="raster_px"/>) to display height (<c>paint.size_px</c>).</summary>
	inline f32 get_text_paint_draw_scale(const vg_text_paint_t& paint, u32 raster_px)
	{
		return paint.size_px > 0.0f ? paint.size_px / static_cast<f32>(raster_px) : 1.0f;
	}

}
