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

#include "core/common/size_definitions.hpp"
#include "core/common/type_id.hpp"
#include "core/data/string.hpp"
#include "core/data/vector.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/ui/layout/layout_tree.hpp"
#include "core/runtime/ui/paint/paint.hpp"
#include "core/runtime/ui/ui_common.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
	/// <summary>Maximum null-terminated byte length for an authored widget node name.</summary>
	static inline constexpr u32 WIDGET_NODE_NAME_CAPACITY = 128;

	/// <summary>
	/// Semantic UI control template type for an authored widget tree node.
	/// </summary>
	enum class widget_node_type_e : u8
	{
		invalid,
		container,
		rect,
		text,
		image,
		button,
		checkbox,
		slider,
		progress_bar,
		scroll_area,
	};

	SFG_DEFINE_TYPE_ID(widget_node_type_e);

	/// <summary>
	/// Authored UI widget node definition stored inside a <see cref="widget_def_t"/>.
	/// </summary>
	struct SFG_API widget_node_def_t
	{
		sid_t				guid							= NULL_SID;
		sid_t				parent_guid						= NULL_SID;
		sid_t				first_child_guid				= NULL_SID;
		sid_t				next_sibling_guid				= NULL_SID;
		char				name[WIDGET_NODE_NAME_CAPACITY] = {};
		string_t			text							= {};
		ui::layout_in_t		layout							= {};
		ui::vg_rect_paint_t rect							= {};
		ui::vg_text_style_t text_style						= {};
		vec4f_t				hover_color						= {1.0f, 1.0f, 1.0f, 1.0f};
		vec4f_t				press_color						= {1.0f, 1.0f, 1.0f, 1.0f};
		vec4f_t				focus_color						= {1.0f, 1.0f, 1.0f, 1.0f};
		vec4f_t				disabled_color					= {0.5f, 0.5f, 0.5f, 1.0f};
		resource_handle_t	shader							= NULL_RESOURCE_HANDLE;
		resource_handle_t	texture							= NULL_RESOURCE_HANDLE;
		i32					draw_order_offset				= 0;
		widget_node_type_e	type							= widget_node_type_e::container;
		ui::paint_kind_e	paint_kind						= ui::paint_kind_e::none;
		u8					state_flags						= 0;

		/// <summary>Returns <c>true</c> if two widget node definitions have identical fields.</summary>
		bool operator==(const widget_node_def_t& other) const;

		/// <summary>Returns <c>true</c> if two widget node definitions differ.</summary>
		inline bool operator!=(const widget_node_def_t& other) const
		{
			return !(*this == other);
		}
	};

	/// <summary>
	/// Authored hierarchical UI widget tree cooked into a <see cref="widget_runtime_t"/>, with tree-editing helpers.
	/// </summary>
	struct SFG_API widget_def_t
	{
		vector_t<widget_node_def_t> nodes = {};

		/// <summary>Returns a mutable pointer to the node matching <paramref name="guid"/>, or <c>nullptr</c> if absent.</summary>
		widget_node_def_t* find_node(sid_t guid);

		/// <summary>Returns a const pointer to the node matching <paramref name="guid"/>, or <c>nullptr</c> if absent.</summary>
		const widget_node_def_t* find_node(sid_t guid) const;

		/// <summary>Returns the array index in <see cref="nodes"/> of <paramref name="guid"/>, or <c>-1</c> if absent.</summary>
		i32 find_node_index(sid_t guid) const;

		/// <summary>Returns the GUID of the first root node, or <see cref="NULL_SID"/> if the tree is empty.</summary>
		sid_t get_first_root_guid() const;

		/// <summary>Returns <c>true</c> if <paramref name="guid"/> is nested inside the subtree rooted at <paramref name="ancestor_guid"/>.</summary>
		bool is_descendant_of(sid_t guid, sid_t ancestor_guid) const;

		/// <summary>Attaches <paramref name="node_guid"/> as the last child of <paramref name="parent_guid"/> (or as a root when <see cref="NULL_SID"/>).</summary>
		void attach_node(sid_t node_guid, sid_t parent_guid);

		/// <summary>Unlinks <paramref name="node_guid"/> from its current parent and sibling chain without deleting it.</summary>
		void detach_node(sid_t node_guid);

		/// <summary>Deletes <paramref name="node_guid"/> and all of its descendants from the tree.</summary>
		/// <remarks>Requires an initialized frame allocator on the calling thread.</remarks>
		bool delete_subtree(sid_t node_guid);

		/// <summary>Deep-clones <paramref name="node_guid"/> and its descendants with newly generated GUIDs under the same parent.</summary>
		/// <returns>GUID of the duplicated root node, or <see cref="NULL_SID"/> on failure.</returns>
		sid_t duplicate_subtree(sid_t node_guid);

		/// <summary>Shifts <paramref name="node_guid"/> among its siblings by <paramref name="delta"/> positions.</summary>
		/// <remarks>Requires an initialized frame allocator on the calling thread.</remarks>
		bool move_sibling(sid_t node_guid, i32 delta);

		/// <summary>Creates and attaches a default-configured node of <paramref name="type"/> under <paramref name="parent_guid"/>.</summary>
		/// <returns>GUID of the newly created node.</returns>
		sid_t add_template_node(widget_node_type_e type, sid_t parent_guid);

		/// <summary>Copies <paramref name="name"/> into <paramref name="node"/>'s fixed-size name buffer, truncating if necessary.</summary>
		static void set_node_name(widget_node_def_t& node, const char* name);

		/// <summary>Returns a human-readable display name for <paramref name="type"/>.</summary>
		static const char* node_type_to_display_name(widget_node_type_e type);

		/// <summary>Returns a short compact label tag for <paramref name="type"/> (used in hierarchy badges).</summary>
		static const char* node_type_to_short_tag(widget_node_type_e type);

		/// <summary>Returns <c>true</c> if both widget definitions contain identical node arrays.</summary>
		inline bool operator==(const widget_def_t& other) const
		{
			return nodes == other.nodes;
		}

		/// <summary>Returns <c>true</c> if the two widget definitions differ.</summary>
		inline bool operator!=(const widget_def_t& other) const
		{
			return !(*this == other);
		}
	};

	SFG_DEFINE_TYPE_ID(widget_def_t);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, widget_node_type_e value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, widget_node_type_e& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const widget_node_def_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, widget_node_def_t& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const widget_def_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, widget_def_t& value);
}
