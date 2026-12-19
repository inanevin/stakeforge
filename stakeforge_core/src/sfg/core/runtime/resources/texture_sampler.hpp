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
#include "core/gfx/common/descriptions.hpp"
#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::texture_sampler"/> asset exposing its <see cref="sampler_desc_t"/>.
	/// </summary>
	struct texture_sampler_runtime_t
	{
		sampler_desc_t desc = {};
	};

	/// <summary>
	/// [Engine Internal] Render-thread GPU sampler handle owned by a loaded texture sampler resource.
	/// </summary>
	struct texture_sampler_internals_t
	{
		render_resource_handle_t sampler = {};
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::texture_sampler"/> assets.
	/// </summary>
	class SFG_API texture_sampler_loader_t final
	{
	public:
		texture_sampler_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('S', 'A', 'M', 'P');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads a cooked sampler descriptor and queues GPU sampler creation.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Queues destruction of the GPU sampler handle owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for texture sampler resources.</summary>
	extern SFG_API const resource_type_desc_t texture_sampler_resource_desc;
}
