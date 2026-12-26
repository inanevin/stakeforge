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

#include "core/runtime/resources/prefab.hpp"

#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/log.hpp"

namespace sfg
{
	bool prefab_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t bytes = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, bytes))
			return false;

		istream_t		   stream = {bytes.get_raw(), bytes.get_size()};
		chunk_allocator_t& memory = ctx.resource_manager.get_memory();

		if (!decode(stream, memory, *memory.get<prefab_runtime_t>(entry.runtime), *memory.get<prefab_internals_t>(entry.internals)))
		{
			SFG_ERR("invalid prefab resource {0}", entry.hash);
			return false;
		}

		return true;
	}

	void prefab_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&	mem		  = ctx.resource_manager.get_memory();
		prefab_internals_t* internals = mem.get<prefab_internals_t>(entry.internals);
		mem.free(internals->entities);

		if (internals->components.size != 0)
			mem.free(internals->components);

		if (internals->reference_offsets.size != 0)
			mem.free(internals->reference_offsets);

		mem.free(internals->data);
		*mem.get<prefab_runtime_t>(entry.runtime) = {};
		*internals								  = {};
	}

	const resource_type_desc_t prefab_resource_desc = {
		.type				 = resource_type_e::prefab,
		.runtime_size		 = sizeof(prefab_runtime_t),
		.runtime_alignment	 = alignof(prefab_runtime_t),
		.internals_size		 = sizeof(prefab_internals_t),
		.internals_alignment = alignof(prefab_internals_t),
		.wire_magic			 = prefab_loader_t::WIRE_MAGIC,
		.wire_version		 = prefab_loader_t::WIRE_VERSION,
		.load				 = prefab_loader_t::load,
		.unload				 = prefab_loader_t::unload,
	};
}
