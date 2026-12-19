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

#include "core/memory/chunk_handle.hpp"
#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/widget_def.hpp"

namespace sfg
{
	/// <summary>
	/// Runtime node record inside a loaded <see cref="widget_runtime_t"/> storing layout, paint, text style, state colors, and tree links.
	/// </summary>
	struct widget_node_runtime_t
	{
		sid_t				guid							= NULL_SID;
		sid_t				parent_guid						= NULL_SID;
		sid_t				first_child_guid				= NULL_SID;
		sid_t				next_sibling_guid				= NULL_SID;
		char				name[WIDGET_NODE_NAME_CAPACITY] = {};
		ui::layout_in_t		layout							= {};
		ui::vg_rect_paint_t rect							= {};
		ui::vg_text_style_t text_style						= {};
		vec4f_t				hover_color						= {1.0f, 1.0f, 1.0f, 1.0f};
		vec4f_t				press_color						= {1.0f, 1.0f, 1.0f, 1.0f};
		vec4f_t				focus_color						= {1.0f, 1.0f, 1.0f, 1.0f};
		vec4f_t				disabled_color					= {0.5f, 0.5f, 0.5f, 1.0f};
		resource_handle_t	shader							= NULL_RESOURCE_HANDLE;
		resource_handle_t	texture							= NULL_RESOURCE_HANDLE;
		u32					text_offset						= 0;
		u32					text_length						= 0;
		i32					draw_order_offset				= 0;
		widget_node_type_e	type							= widget_node_type_e::container;
		ui::paint_kind_e	paint_kind						= ui::paint_kind_e::none;
		u8					state_flags						= 0;
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::widget"/> asset representing an authored UI widget tree.
	/// </summary>
	struct SFG_API widget_runtime_t
	{
		const widget_node_runtime_t* nodes			  = nullptr;
		const char*					 string_blob	  = nullptr;
		chunk_handle32_t			 nodes_chunk	  = {};
		chunk_handle32_t			 string_chunk	  = {};
		u32							 node_count		  = 0;
		u32							 string_blob_size = 0;

		/// <summary>Finds a node by its <paramref name="guid"/>, or returns <c>nullptr</c> if absent.</summary>
		const widget_node_runtime_t* find_node(sid_t guid) const;

		/// <summary>Finds the first node whose name matches <paramref name="name"/>, or returns <c>nullptr</c> if absent.</summary>
		const widget_node_runtime_t* find_node_by_name(const char* name) const;

		/// <summary>Returns the GUID of the first root-level node (parent == <see cref="NULL_SID"/>), or <see cref="NULL_SID"/> if empty.</summary>
		sid_t get_first_root_guid() const;

		/// <summary>Returns the null-terminated text label stored in <see cref="string_blob"/> for <paramref name="node"/> (empty string if none).</summary>
		const char* get_node_text(const widget_node_runtime_t& node) const;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for widget resources.
	/// </summary>
	struct widget_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::widget"/> assets.
	/// </summary>
	class SFG_API widget_loader_t final
	{
	public:
		widget_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('W', 'D', 'G', 'T');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads cooked widget nodes and string blob from <paramref name="rfs"/> into <paramref name="entry"/>.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases node and string-blob memory chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for widget resources.</summary>
	extern SFG_API const resource_type_desc_t widget_resource_desc;
}
