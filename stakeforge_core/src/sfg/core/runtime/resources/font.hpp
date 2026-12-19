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

#include "core/runtime/resources/common_resources.hpp"
#include "core/memory/chunk_handle.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::font"/> assets.
	/// </summary>
	class SFG_API font_loader_t final
	{
	public:
		font_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('F', 'O', 'N', 'T');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads a cooked TrueType font payload and initializes its FreeType face.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Destroys the FreeType face and frees font memory chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::font"/> asset, exposing its FreeType face handle and unscaled font metrics.
	/// </summary>
	struct font_runtime_t
	{
		/// <summary>Opaque FreeType <c>FT_Face</c> handle used for glyph rasterization and shaping.</summary>
		void* face = nullptr;

		const u8*		 ttf_data  = nullptr;
		chunk_handle32_t ttf_chunk = {};
		u32				 ttf_size  = 0;
		i32				 ascent	   = 0;
		i32				 descent   = 0;
		i32				 height	   = 0;

		/// <summary>Unique identifier assigned to this loaded face for glyph atlas cache keying.</summary>
		u64 face_id = 0;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for font resources.
	/// </summary>
	struct font_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for font resources.</summary>
	extern SFG_API const resource_type_desc_t font_resource_desc;
}
