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
#include "core/gfx/common/format.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2u16.hpp"
#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Loader callbacks and wire format constants for <see cref="resource_type_e::cubemap"/> assets.
	/// </summary>
	class SFG_API cubemap_loader_t final
	{
	public:
		cubemap_loader_t() = delete;

		static inline constexpr u32 WIRE_MAGIC		 = make_resource_wire_magic('C', 'U', 'B', 'E');
		static inline constexpr u32 WIRE_VERSION	 = 0;
		static inline constexpr u8	FACE_COUNT		 = 6;
		static inline constexpr u8	MAX_MIPS		 = 16;
		static inline constexpr u8	MAX_SUBRESOURCES = FACE_COUNT * MAX_MIPS;

		/// <summary>[Engine Internal] Loads cooked cubemap face/mip data from <paramref name="rfs"/> and queues GPU cubemap upload.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Queues destruction of the GPU cubemap texture owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>
	/// Runtime metadata for a loaded <see cref="resource_type_e::cubemap"/> asset.
	/// </summary>
	struct cubemap_runtime_t
	{
		vec2u16_t size		= vec2u16_t::zero;
		format_e  format	= format_e::undefined;
		u8		  mip_count = 0;
	};

	/// <summary>
	/// [Engine Internal] Render-thread GPU cubemap texture handle owned by a loaded cubemap resource.
	/// </summary>
	struct cubemap_internals_t
	{
		render_resource_handle_t texture = {};
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for cubemap resources.</summary>
	extern SFG_API const resource_type_desc_t cubemap_resource_desc;
}
