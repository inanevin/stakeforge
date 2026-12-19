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

#include "core/runtime/resources/widget_cook.hpp"

#include "core/data/ostream.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/resources/widget.hpp"
#include "core/runtime/resources/widget_def.hpp"

namespace sfg
{
	namespace
	{
		void append_unique_dependency(vector_t<resource_dependency_t>& deps, resource_handle_t handle, resource_type_e type)
		{
			if (handle == NULL_RESOURCE_HANDLE || type == resource_type_e::invalid)
				return;

			for (const resource_dependency_t& dep : deps)
			{
				if (dep.handle == handle && dep.type == type)
					return;
			}

			deps.push_back({
				.handle = handle,
				.type	= type,
			});
		}
	}

	bool widget_cooker_t::cook_from_def(const widget_def_t& def, resource_header_t& out_header, ostream_t& stream)
	{
		vector_t<widget_node_runtime_t> cooked_nodes = {};
		cooked_nodes.reserve(def.nodes.size());

		vector_t<resource_dependency_t> dependencies = {};
		vector_t<char>					string_blob	 = {};

		for (const widget_node_def_t& node : def.nodes)
		{
			widget_node_runtime_t rt = {};
			rt.guid					 = node.guid;
			rt.parent_guid			 = node.parent_guid;
			rt.first_child_guid		 = node.first_child_guid;
			rt.next_sibling_guid	 = node.next_sibling_guid;
			SFG_MEMCPY(rt.name, node.name, sizeof(rt.name));
			rt.name[WIDGET_NODE_NAME_CAPACITY - 1] = '\0';

			rt.layout			 = node.layout;
			rt.rect				 = node.rect;
			rt.text_style		 = node.text_style;
			rt.hover_color		 = node.hover_color;
			rt.press_color		 = node.press_color;
			rt.focus_color		 = node.focus_color;
			rt.disabled_color	 = node.disabled_color;
			rt.shader			 = node.shader;
			rt.texture			 = node.texture;
			rt.draw_order_offset = node.draw_order_offset;
			rt.type				 = node.type;
			rt.paint_kind		 = node.paint_kind;
			rt.state_flags		 = node.state_flags;

			if (!node.text.empty())
			{
				const u32 offset = static_cast<u32>(string_blob.size());
				const u32 length = static_cast<u32>(node.text.size());
				string_blob.resize(static_cast<size_t>(offset) + static_cast<size_t>(length) + 1);
				SFG_MEMCPY(string_blob.data() + offset, node.text.data(), length);
				string_blob[static_cast<size_t>(offset) + static_cast<size_t>(length)] = '\0';
				rt.text_offset														   = offset;
				rt.text_length														   = length;
			}

			append_unique_dependency(dependencies, node.text_style.font, resource_type_e::font);
			append_unique_dependency(dependencies, node.shader, resource_type_e::shader);
			append_unique_dependency(dependencies, node.texture, resource_type_e::texture);

			cooked_nodes.push_back(rt);
		}

		out_header = {
			.type			  = resource_type_e::widget,
			.magic			  = widget_loader_t::WIRE_MAGIC,
			.version		  = widget_loader_t::WIRE_VERSION,
			.dependency_count = static_cast<u32>(dependencies.size()),
		};

		for (const resource_dependency_t& dep : dependencies)
			stream << dep;

		const u32 node_count	   = static_cast<u32>(cooked_nodes.size());
		const u32 string_blob_size = static_cast<u32>(string_blob.size());
		stream << node_count;
		stream << string_blob_size;

		if (node_count > 0)
			stream.write_raw(reinterpret_cast<const u8*>(cooked_nodes.data()), sizeof(widget_node_runtime_t) * node_count);

		if (string_blob_size > 0)
			stream.write_raw(reinterpret_cast<const u8*>(string_blob.data()), string_blob_size);

		return true;
	}
}
