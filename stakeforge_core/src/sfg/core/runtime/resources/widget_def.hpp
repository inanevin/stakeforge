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
	static constexpr u32 WIDGET_NODE_NAME_CAPACITY = 128;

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

		bool operator==(const widget_node_def_t& other) const;

		inline bool operator!=(const widget_node_def_t& other) const
		{
			return !(*this == other);
		}
	};

	struct SFG_API widget_def_t
	{
		vector_t<widget_node_def_t> nodes = {};

		widget_node_def_t*		 find_node(sid_t guid);
		const widget_node_def_t* find_node(sid_t guid) const;
		i32						 find_node_index(sid_t guid) const;
		sid_t					 get_first_root_guid() const;
		bool					 is_descendant_of(sid_t guid, sid_t ancestor_guid) const;

		void  attach_node(sid_t node_guid, sid_t parent_guid);
		void  detach_node(sid_t node_guid);
		bool  delete_subtree(sid_t node_guid);
		sid_t duplicate_subtree(sid_t node_guid);
		bool  move_sibling(sid_t node_guid, i32 delta);
		sid_t add_template_node(widget_node_type_e type, sid_t parent_guid);

		static void		   set_node_name(widget_node_def_t& node, const char* name);
		static const char* node_type_to_display_name(widget_node_type_e type);
		static const char* node_type_to_short_tag(widget_node_type_e type);

		inline bool operator==(const widget_def_t& other) const
		{
			return nodes == other.nodes;
		}

		inline bool operator!=(const widget_def_t& other) const
		{
			return !(*this == other);
		}
	};

	SFG_DEFINE_TYPE_ID(widget_def_t);

	SFG_API void to_json(nlohmann::json& j, widget_node_type_e value);
	SFG_API void from_json(const nlohmann::json& j, widget_node_type_e& value);
	SFG_API void to_json(nlohmann::json& j, const widget_node_def_t& value);
	SFG_API void from_json(const nlohmann::json& j, widget_node_def_t& value);
	SFG_API void to_json(nlohmann::json& j, const widget_def_t& value);
	SFG_API void from_json(const nlohmann::json& j, widget_def_t& value);
}
