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
#include "core/data/hash_map.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include "core/runtime/ui/ui_common.hpp"

namespace sfg
{
	struct font_runtime_t;
}

namespace sfg::ui
{
	/// <summary>Atlas UV rect, pixel dimensions, and typographic bearing/advance metrics for a single cached glyph.</summary>
	struct glyph_entry_t
	{
		f32 uv_x			= 0.0f;
		f32 uv_y			= 0.0f;
		f32 uv_w			= 0.0f;
		f32 uv_h			= 0.0f;
		i16 atlas_x			= 0;
		i16 atlas_y			= 0;
		i16 width			= 0;
		i16 height			= 0;
		f32 left_bearing	= 0.0f;
		f32 top_bearing		= 0.0f;
		f32 advance_x		= 0.0f;
		u32 last_used_frame = 0;
	};

	/// <summary>Vertical font metrics (in pixels) for a specific font face and pixel size.</summary>
	struct size_metrics_t
	{
		f32 ascent_px	   = 0.0f;
		f32 descent_px	   = 0.0f;
		f32 line_height_px = 0.0f;
		f32 px_height	   = 0.0f;
	};

	/// <summary>[Engine Internal] Texture dimensions and initial hash/shelf capacities for <see cref="glyph_atlas_t"/>.</summary>
	struct glyph_atlas_config_t
	{
		u32 width						 = 4096;
		u32 height						 = 4096;
		u32 glyph_initial_capacity		 = 1024;
		u32 size_metric_initial_capacity = 64;
		u32 shelf_initial_capacity		 = 64;
	};

	/// <summary>
	/// Shelf-packed dynamic GPU glyph atlas rasterizing FreeType glyphs on demand in LCD, grayscale, or SDF modes.
	/// Owned by <see cref="resource_manager_t"/>; glyph/metric query methods are safe for text layout and rendering on the main thread.
	/// </summary>
	class SFG_API glyph_atlas_t final
	{
	public:
		glyph_atlas_t() = default;
		~glyph_atlas_t();
		glyph_atlas_t(const glyph_atlas_t&)			   = delete;
		glyph_atlas_t& operator=(const glyph_atlas_t&) = delete;

		/// <summary>[Engine Internal] Creates the backing GPU atlas texture and reserves internal glyph/shelf tables.</summary>
		void init(const glyph_atlas_config_t& cfg = {});

		/// <summary>[Engine Internal] Releases the backing GPU atlas texture and clears all cached glyph entries.</summary>
		void uninit();

		/// <summary>
		/// Looks up or rasterizes <paramref name="codepoint"/> from <paramref name="font"/> at <paramref name="px_size"/> pixels in <paramref name="mode"/>, uploading new glyphs to the GPU texture.
		/// Returns nullptr if the font/codepoint cannot be rasterized or the atlas is full. Pointer remains valid until <see cref="uninit"/> or map rehash.
		/// </summary>
		const glyph_entry_t* request_glyph(const font_runtime_t* font, u32 codepoint, u32 px_size, glyph_raster_mode_e mode);

		/// <summary>Queries and caches vertical font metrics (ascent, descent, line height) for <paramref name="font"/> at <paramref name="px_size"/> pixels.</summary>
		size_metrics_t request_size_metrics(const font_runtime_t* font, u32 px_size);

		/// <summary>Returns the horizontal kerning adjustment in pixels between <paramref name="prev_cp"/> and <paramref name="next_cp"/> at <paramref name="px_size"/>.</summary>
		f32 get_kern_advance(const font_runtime_t* font, u32 prev_cp, u32 next_cp, u32 px_size) const;

		/// <summary>[Engine Internal] Advances the internal frame counter used to timestamp glyph usage.</summary>
		void tick(u32 frame_index);

		/// <summary>Returns the <see cref="render_resource_handle_t"/> of the backing GPU glyph atlas texture.</summary>
		render_resource_handle_t get_texture() const;

		/// <summary>Returns the atlas texture width in pixels.</summary>
		u32 get_width() const;

		/// <summary>Returns the atlas texture height in pixels.</summary>
		u32 get_height() const;

		/// <summary>Returns true if the atlas texture has been initialized.</summary>
		bool is_initialized() const;

	private:
		struct shelf_t
		{
			i32 y		 = 0;
			i32 height	 = 0;
			i32 x_cursor = 0;
		};

		bool allocate_slot(i32 w, i32 h, i16& out_x, i16& out_y);

	private:
		hash_map_t<u64, glyph_entry_t>	_entries;
		hash_map_t<u64, size_metrics_t> _metrics;
		vector_t<shelf_t>				_shelves;
		render_resource_handle_t		_texture = {};
		u32								_width	 = 0;
		u32								_height	 = 0;
		u32								_frame	 = 0;
	};
}
