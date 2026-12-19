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
#include "core/runtime/resources/curve_def.hpp"
#include "core/memory/chunk_handle.hpp"

namespace sfg
{
	/// <summary>
	/// Runtime lookup-table representation of a cooked <see cref="resource_type_e::curve"/> asset over normalized time <c>[0, 1]</c>.
	/// </summary>
	struct SFG_API curve_runtime_t
	{
		const vec4f_t*		  samples		= nullptr;
		chunk_handle32_t	  samples_chunk = {};
		u32					  sample_count	= 0;
		curve_type_e		  type			= curve_type_e::x;
		curve_interpolation_e interpolation = curve_interpolation_e::linear;

		/// <summary>Samples the baked curve at normalized <paramref name="time"/> in <c>[0, 1]</c> (clamped at endpoints).</summary>
		vec4f_t sample(f32 time) const;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for curve resources.
	/// </summary>
	struct curve_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::curve"/> assets.
	/// </summary>
	class SFG_API curve_loader_t final
	{
	public:
		curve_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('C', 'U', 'R', 'V');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads baked curve sample data from <paramref name="rfs"/> into <paramref name="entry"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases baked curve sample memory owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for curve resources.</summary>
	extern SFG_API const resource_type_desc_t curve_resource_desc;
}
