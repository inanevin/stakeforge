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

#include "core/runtime/resources/texture_sampler.hpp"

#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/log.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/runtime/render/render_resources.hpp"

namespace sfg
{
	bool texture_sampler_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read texture sampler resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};

		stream.open(file_stream.get_raw(), file_stream.get_size());

		chunk_allocator_t&			 mem	   = ctx.resource_manager.get_memory();
		texture_sampler_runtime_t*	 runtime   = mem.get<texture_sampler_runtime_t>(entry.runtime);
		texture_sampler_internals_t* internals = mem.get<texture_sampler_internals_t>(entry.internals);
		*runtime							   = {};
		*internals							   = {};

		if (!reflection_registry_t::get().type_from_stream(type_id_t<sampler_desc_t>::value, &runtime->desc, nullptr, stream))
		{
			SFG_ERR("failed to deserialize texture sampler description: {0}", entry.hash);
			return false;
		}

		sampler_desc_t desc = runtime->desc;

		desc.set_name(mem.get_text(entry.debug_name));
		internals->sampler = render_resources_t::get().enqueue_create_sampler(desc);

		return true;
	}

	void texture_sampler_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t&			 mem	   = ctx.resource_manager.get_memory();
		texture_sampler_internals_t* internals = mem.get<texture_sampler_internals_t>(entry.internals);

		render_resources_t::get().release_sampler(internals->sampler);

		*internals = {};
	}

	const resource_type_desc_t texture_sampler_resource_desc = {
		.type				 = resource_type_e::texture_sampler,
		.runtime_size		 = sizeof(texture_sampler_runtime_t),
		.runtime_alignment	 = alignof(texture_sampler_runtime_t),
		.internals_size		 = sizeof(texture_sampler_internals_t),
		.internals_alignment = alignof(texture_sampler_internals_t),
		.wire_magic			 = texture_sampler_loader_t::WIRE_MAGIC,
		.wire_version		 = texture_sampler_loader_t::WIRE_VERSION,
		.load				 = texture_sampler_loader_t::load,
		.unload				 = texture_sampler_loader_t::unload,
	};
}
