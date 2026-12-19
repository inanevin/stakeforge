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
#include "core/data/string.hpp"
#include "core/io/log.hpp"

namespace sfg
{
	bool prefab_loader_t::read_source(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset, chunk_handle32_t& out_source)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read prefab resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};

		stream.open(file_stream.get_raw(), file_stream.get_size());
		string_t prefab_source = {};

		stream >> prefab_source;

		chunk_allocator_t& mem = ctx.resource_manager.get_memory();
		out_source			   = mem.allocate_text(prefab_source.c_str());

		return true;
	}

	bool prefab_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		chunk_handle32_t source = {};

		if (!read_source(entry, ctx, rfs, payload_offset, source))
			return false;

		chunk_allocator_t&	mem		  = ctx.resource_manager.get_memory();
		prefab_internals_t* internals = mem.get<prefab_internals_t>(entry.internals);
		*internals					  = {};
		internals->source			  = source;

		return true;
	}

	void prefab_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&	mem		  = ctx.resource_manager.get_memory();
		prefab_internals_t* internals = mem.get<prefab_internals_t>(entry.internals);
		mem.free(internals->source);
		*internals = {};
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
