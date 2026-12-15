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

#include "core/runtime/resources/widget.hpp"

#include "core/data/istream.hpp"
#include "core/data/ostream.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/runtime/resources/resource_file_system.hpp"
#include "core/runtime/resources/resource_manager.hpp"

#include <cstring>

namespace sfg
{
	const widget_node_runtime_t* widget_runtime_t::find_node(sid_t guid) const
	{
		if (guid == NULL_SID || node_count == 0)
			return nullptr;

		SFG_ASSERT(nodes != nullptr);

		for (u32 i = 0; i < node_count; ++i)
		{
			if (nodes[i].guid == guid)
				return &nodes[i];
		}

		return nullptr;
	}

	const widget_node_runtime_t* widget_runtime_t::find_node_by_name(const char* name) const
	{
		if (name == nullptr || name[0] == '\0' || node_count == 0)
			return nullptr;

		SFG_ASSERT(nodes != nullptr);

		for (u32 i = 0; i < node_count; ++i)
		{
			if (std::strcmp(nodes[i].name, name) == 0)
				return &nodes[i];
		}

		return nullptr;
	}

	sid_t widget_runtime_t::get_first_root_guid() const
	{
		if (node_count == 0)
			return NULL_SID;

		SFG_ASSERT(nodes != nullptr);

		for (u32 i = 0; i < node_count; ++i)
		{
			const widget_node_runtime_t& candidate = nodes[i];

			if (candidate.parent_guid != NULL_SID)
				continue;

			bool referenced_as_sibling = false;

			for (u32 j = 0; j < node_count; ++j)
			{
				const widget_node_runtime_t& other = nodes[j];

				if (other.parent_guid == NULL_SID && other.next_sibling_guid == candidate.guid)
				{
					referenced_as_sibling = true;
					break;
				}
			}

			if (!referenced_as_sibling)
				return candidate.guid;
		}

		for (u32 i = 0; i < node_count; ++i)
		{
			if (nodes[i].parent_guid == NULL_SID)
				return nodes[i].guid;
		}

		return NULL_SID;
	}

	const char* widget_runtime_t::get_node_text(const widget_node_runtime_t& node) const
	{
		if (node.text_length == 0 || string_blob == nullptr || node.text_offset >= string_blob_size)
			return "";

		return string_blob + node.text_offset;
	}

	bool widget_loader_t::load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset)
	{
		ostream_t file_stream = {};

		if (!rfs.read_resource(entry.hash, payload_offset, 0, file_stream))
		{
			SFG_ERR("failed to read widget resource: {0}", entry.hash);
			return false;
		}

		istream_t stream = {};
		stream.open(file_stream.get_raw(), file_stream.get_size());

		u32 node_count		 = 0;
		u32 string_blob_size = 0;
		stream >> node_count;
		stream >> string_blob_size;

		chunk_allocator_t& memory  = ctx.resource_manager.get_memory();
		widget_runtime_t*  runtime = memory.get<widget_runtime_t>(entry.runtime);
		*runtime				   = {};
		runtime->node_count		   = node_count;
		runtime->string_blob_size  = string_blob_size;

		if (node_count > 0)
		{
			widget_node_runtime_t* nodes = nullptr;
			runtime->nodes_chunk		 = memory.allocate<widget_node_runtime_t>(node_count, nodes);
			runtime->nodes				 = nodes;
			stream.read_to_raw(reinterpret_cast<u8*>(nodes), sizeof(widget_node_runtime_t) * node_count);
		}

		if (string_blob_size > 0)
		{
			char* string_blob	  = nullptr;
			runtime->string_chunk = memory.allocate<char>(string_blob_size, string_blob);
			runtime->string_blob  = string_blob;
			stream.read_to_raw(reinterpret_cast<u8*>(string_blob), string_blob_size);
		}

		return true;
	}

	void widget_loader_t::unload(resource_entry_t& entry, resource_context_t& ctx)
	{
		chunk_allocator_t& memory  = ctx.resource_manager.get_memory();
		widget_runtime_t*  runtime = memory.get<widget_runtime_t>(entry.runtime);

		if (runtime->node_count > 0)
			memory.free(runtime->nodes_chunk);

		if (runtime->string_blob_size > 0)
			memory.free(runtime->string_chunk);

		*runtime = {};
	}

	const resource_type_desc_t widget_resource_desc = {
		.type				 = resource_type_e::widget,
		.runtime_size		 = sizeof(widget_runtime_t),
		.runtime_alignment	 = alignof(widget_runtime_t),
		.internals_size		 = sizeof(widget_internals_t),
		.internals_alignment = alignof(widget_internals_t),
		.wire_magic			 = widget_loader_t::WIRE_MAGIC,
		.wire_version		 = widget_loader_t::WIRE_VERSION,
		.load				 = widget_loader_t::load,
		.unload				 = widget_loader_t::unload,
	};
}
