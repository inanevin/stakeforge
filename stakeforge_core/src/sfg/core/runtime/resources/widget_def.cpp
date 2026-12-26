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

#include "core/runtime/resources/widget_def.hpp"

#include "core/common/hashing.hpp"
#include "core/data/frame_vector.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/data/hash_map.hpp"
#include "core/math/color.hpp"
#include "core/math/color_utils.hpp"
#include "core/memory/memory.hpp"
#include "core/vendor/nhlohmann/json.hpp"

#include <cstring>

namespace sfg
{
	namespace
	{
		const char* axis_mode_to_string(ui::axis_mode_e mode)
		{
			switch (mode)
			{
			case ui::axis_mode_e::fixed:
				return "fixed";
			case ui::axis_mode_e::parent_relative:
				return "parent_relative";
			case ui::axis_mode_e::fill:
				return "fill";
			case ui::axis_mode_e::sum_children:
				return "sum_children";
			case ui::axis_mode_e::max_children:
				return "max_children";
			case ui::axis_mode_e::copy_other:
				return "copy_other";
			default:
				return "fixed";
			}
		}

		ui::axis_mode_e axis_mode_from_string(const string_t& text)
		{
			if (text == "parent_relative")
				return ui::axis_mode_e::parent_relative;

			if (text == "fill")
				return ui::axis_mode_e::fill;

			if (text == "sum_children")
				return ui::axis_mode_e::sum_children;

			if (text == "max_children")
				return ui::axis_mode_e::max_children;

			if (text == "copy_other")
				return ui::axis_mode_e::copy_other;

			return ui::axis_mode_e::fixed;
		}

		const char* pos_mode_to_string(ui::pos_mode_e mode)
		{
			switch (mode)
			{
			case ui::pos_mode_e::flow:
				return "flow";
			case ui::pos_mode_e::offset_in_parent:
				return "offset_in_parent";
			case ui::pos_mode_e::relative_in_parent:
				return "relative_in_parent";
			case ui::pos_mode_e::absolute_screen:
				return "absolute_screen";
			default:
				return "flow";
			}
		}

		ui::pos_mode_e pos_mode_from_string(const string_t& text)
		{
			if (text == "offset_in_parent")
				return ui::pos_mode_e::offset_in_parent;

			if (text == "relative_in_parent")
				return ui::pos_mode_e::relative_in_parent;

			if (text == "absolute_screen")
				return ui::pos_mode_e::absolute_screen;

			return ui::pos_mode_e::flow;
		}

		const char* anchor_to_string(ui::anchor_e anchor)
		{
			switch (anchor)
			{
			case ui::anchor_e::start:
				return "start";
			case ui::anchor_e::center:
				return "center";
			case ui::anchor_e::end:
				return "end";
			default:
				return "start";
			}
		}

		ui::anchor_e anchor_from_string(const string_t& text)
		{
			if (text == "center")
				return ui::anchor_e::center;

			if (text == "end")
				return ui::anchor_e::end;

			return ui::anchor_e::start;
		}

		const char* flow_to_string(ui::flow_e flow)
		{
			switch (flow)
			{
			case ui::flow_e::row:
				return "row";
			case ui::flow_e::column:
				return "column";
			default:
				return "none";
			}
		}

		ui::flow_e flow_from_string(const string_t& text)
		{
			if (text == "row")
				return ui::flow_e::row;

			if (text == "column")
				return ui::flow_e::column;

			return ui::flow_e::none;
		}

		const char* clip_mode_to_string(ui::clip_mode_e mode)
		{
			switch (mode)
			{
			case ui::clip_mode_e::cpu_rect:
				return "cpu_rect";
			case ui::clip_mode_e::scissor_rect:
				return "scissor_rect";
			default:
				return "none";
			}
		}

		ui::clip_mode_e clip_mode_from_string(const string_t& text)
		{
			if (text == "cpu_rect")
				return ui::clip_mode_e::cpu_rect;

			if (text == "scissor_rect")
				return ui::clip_mode_e::scissor_rect;

			return ui::clip_mode_e::none;
		}

		const char* paint_kind_to_string(ui::paint_kind_e kind)
		{
			switch (kind)
			{
			case ui::paint_kind_e::rect:
				return "rect";
			case ui::paint_kind_e::text:
				return "text";
			default:
				return "none";
			}
		}

		ui::paint_kind_e paint_kind_from_string(const string_t& text)
		{
			if (text == "rect")
				return ui::paint_kind_e::rect;

			if (text == "text")
				return ui::paint_kind_e::text;

			return ui::paint_kind_e::none;
		}

		const char* gradient_to_string(ui::vg_gradient_e grad)
		{
			switch (grad)
			{
			case ui::vg_gradient_e::horizontal:
				return "horizontal";
			case ui::vg_gradient_e::vertical:
				return "vertical";
			default:
				return "none";
			}
		}

		ui::vg_gradient_e gradient_from_string(const string_t& text)
		{
			if (text == "horizontal")
				return ui::vg_gradient_e::horizontal;

			if (text == "vertical")
				return ui::vg_gradient_e::vertical;

			return ui::vg_gradient_e::none;
		}

		const char* raster_mode_to_string(ui::glyph_raster_mode_e mode)
		{
			switch (mode)
			{
			case ui::glyph_raster_mode_e::grayscale:
				return "grayscale";
			case ui::glyph_raster_mode_e::sdf:
				return "sdf";
			default:
				return "lcd";
			}
		}

		ui::glyph_raster_mode_e raster_mode_from_string(const string_t& text)
		{
			if (text == "grayscale")
				return ui::glyph_raster_mode_e::grayscale;

			if (text == "sdf")
				return ui::glyph_raster_mode_e::sdf;

			return ui::glyph_raster_mode_e::lcd;
		}

		nlohmann::json vec2_to_json(const vec2f_t& v)
		{
			return nlohmann::json::array({v.x, v.y});
		}

		vec2f_t vec2_from_json(const nlohmann::json& j, const char* key, const vec2f_t& def)
		{
			if (!j.contains(key) || !j[key].is_array() || j[key].size() < 2)
				return def;

			return {j[key][0].get<f32>(), j[key][1].get<f32>()};
		}

		nlohmann::json vec4_to_json(const vec4f_t& v)
		{
			return nlohmann::json::array({v.x, v.y, v.z, v.w});
		}

		vec4f_t vec4_from_json(const nlohmann::json& j, const char* key, const vec4f_t& def)
		{
			if (!j.contains(key) || !j[key].is_array() || j[key].size() < 4)
				return def;

			return {j[key][0].get<f32>(), j[key][1].get<f32>(), j[key][2].get<f32>(), j[key][3].get<f32>()};
		}

		vec4f_t srgb255(f32 r, f32 g, f32 b, f32 a)
		{
			return color_utils_t::srgb_to_linear(color_t::from255(r, g, b, a)).to_vector();
		}

		void collect_subtree_guids(const widget_def_t& def, sid_t guid, frame_vector_t<sid_t>& out_guids)
		{
			const widget_node_def_t* node = def.find_node(guid);

			if (node == nullptr)
				return;

			out_guids.push_back(guid);

			sid_t child = node->first_child_guid;

			while (child != NULL_SID)
			{
				const widget_node_def_t* child_node = def.find_node(child);

				if (child_node == nullptr)
					break;

				const sid_t next = child_node->next_sibling_guid;
				collect_subtree_guids(def, child, out_guids);
				child = next;
			}
		}

		sid_t clone_subtree_into(widget_def_t& def, const vector_t<widget_node_def_t>& snapshot, sid_t source_guid, bool append_copy_suffix)
		{
			const auto find_snap = [&](sid_t g) -> const widget_node_def_t* {
				for (const widget_node_def_t& n : snapshot)
				{
					if (n.guid == g)
						return &n;
				}

				return nullptr;
			};

			const widget_node_def_t* src = find_snap(source_guid);

			if (src == nullptr)
				return NULL_SID;

			widget_node_def_t copy = *src;
			copy.guid			   = hashing_t::generate_guid64();
			copy.parent_guid	   = NULL_SID;
			copy.first_child_guid  = NULL_SID;
			copy.next_sibling_guid = NULL_SID;

			if (append_copy_suffix)
			{
				string_t new_name = copy.name;
				new_name += "_copy";
				widget_def_t::set_node_name(copy, new_name.c_str());
			}

			const sid_t copy_guid = copy.guid;
			def.nodes.push_back(std::move(copy));

			sid_t child_guid = src->first_child_guid;

			while (child_guid != NULL_SID)
			{
				const widget_node_def_t* child_src = find_snap(child_guid);

				if (child_src == nullptr)
					break;

				const sid_t cloned_child = clone_subtree_into(def, snapshot, child_guid, false);

				if (cloned_child != NULL_SID)
					def.attach_node(cloned_child, copy_guid);

				child_guid = child_src->next_sibling_guid;
			}

			return copy_guid;
		}
	}

	bool widget_node_def_t::operator==(const widget_node_def_t& other) const
	{
		if (guid != other.guid || parent_guid != other.parent_guid || first_child_guid != other.first_child_guid || next_sibling_guid != other.next_sibling_guid || std::strcmp(name, other.name) != 0 || text != other.text || type != other.type ||
			paint_kind != other.paint_kind || draw_order_offset != other.draw_order_offset || state_flags != other.state_flags || shader != other.shader || texture != other.texture)
			return false;

		if (layout.size_value != other.layout.size_value || layout.pos_value != other.layout.pos_value || layout.child_margins != other.layout.child_margins || layout.scroll_offset != other.layout.scroll_offset ||
			layout.child_spacing != other.layout.child_spacing || layout.size_mode_x != other.layout.size_mode_x || layout.size_mode_y != other.layout.size_mode_y || layout.pos_mode_x != other.layout.pos_mode_x ||
			layout.pos_mode_y != other.layout.pos_mode_y || layout.anchor_x != other.layout.anchor_x || layout.anchor_y != other.layout.anchor_y || layout.flow != other.layout.flow || layout.flags != other.layout.flags ||
			layout.child_clip_mode != other.layout.child_clip_mode)
			return false;

		if (rect.fill_color_a != other.rect.fill_color_a || rect.fill_color_b != other.rect.fill_color_b || rect.outline_color != other.rect.outline_color || rect.rounding != other.rect.rounding || rect.outline_thickness != other.rect.outline_thickness ||
			rect.aa_thickness != other.rect.aa_thickness || rect.rounding_segs != other.rect.rounding_segs || rect.gradient != other.rect.gradient || rect.filled != other.rect.filled)
			return false;

		if (text_style.font != other.text_style.font || text_style.color != other.text_style.color || text_style.point_size != other.text_style.point_size || text_style.spacing != other.text_style.spacing ||
			text_style.raster_mode != other.text_style.raster_mode || text_style.flip_uv != other.text_style.flip_uv || text_style.tight_bounds != other.text_style.tight_bounds)
			return false;

		return hover_color == other.hover_color && press_color == other.press_color && focus_color == other.focus_color && disabled_color == other.disabled_color;
	}

	widget_node_def_t* widget_def_t::find_node(sid_t guid)
	{
		if (guid == NULL_SID)
			return nullptr;

		for (widget_node_def_t& node : nodes)
		{
			if (node.guid == guid)
				return &node;
		}

		return nullptr;
	}

	const widget_node_def_t* widget_def_t::find_node(sid_t guid) const
	{
		if (guid == NULL_SID)
			return nullptr;

		for (const widget_node_def_t& node : nodes)
		{
			if (node.guid == guid)
				return &node;
		}

		return nullptr;
	}

	i32 widget_def_t::find_node_index(sid_t guid) const
	{
		if (guid == NULL_SID)
			return -1;

		for (size_t i = 0; i < nodes.size(); ++i)
		{
			if (nodes[i].guid == guid)
				return static_cast<i32>(i);
		}

		return -1;
	}

	sid_t widget_def_t::get_first_root_guid() const
	{
		for (const widget_node_def_t& candidate : nodes)
		{
			if (candidate.parent_guid != NULL_SID)
				continue;

			bool referenced_as_sibling = false;

			for (const widget_node_def_t& other : nodes)
			{
				if (other.parent_guid == NULL_SID && other.next_sibling_guid == candidate.guid)
				{
					referenced_as_sibling = true;
					break;
				}
			}

			if (!referenced_as_sibling)
				return candidate.guid;
		}

		return NULL_SID;
	}

	bool widget_def_t::is_descendant_of(sid_t guid, sid_t ancestor_guid) const
	{
		if (guid == NULL_SID || ancestor_guid == NULL_SID)
			return false;

		sid_t cur = guid;

		for (size_t guard = 0; cur != NULL_SID && guard < nodes.size() + 1; ++guard)
		{
			if (cur == ancestor_guid)
				return true;

			const widget_node_def_t* node = find_node(cur);

			if (node == nullptr)
				return false;

			cur = node->parent_guid;
		}

		return false;
	}

	void widget_def_t::detach_node(sid_t node_guid)
	{
		widget_node_def_t* node = find_node(node_guid);

		if (node == nullptr)
			return;

		const sid_t old_parent = node->parent_guid;
		const sid_t old_next   = node->next_sibling_guid;

		if (old_parent != NULL_SID)
		{
			widget_node_def_t* parent = find_node(old_parent);

			if (parent != nullptr)
			{
				if (parent->first_child_guid == node_guid)
					parent->first_child_guid = old_next;
				else
				{
					sid_t cur = parent->first_child_guid;

					while (cur != NULL_SID)
					{
						widget_node_def_t* cur_node = find_node(cur);

						if (cur_node == nullptr)
							break;

						if (cur_node->next_sibling_guid == node_guid)
						{
							cur_node->next_sibling_guid = old_next;
							break;
						}

						cur = cur_node->next_sibling_guid;
					}
				}
			}
		}
		else
		{
			for (widget_node_def_t& other : nodes)
			{
				if (other.parent_guid == NULL_SID && other.next_sibling_guid == node_guid)
				{
					other.next_sibling_guid = old_next;
					break;
				}
			}
		}

		node->parent_guid		= NULL_SID;
		node->next_sibling_guid = NULL_SID;
	}

	void widget_def_t::attach_node(sid_t node_guid, sid_t parent_guid)
	{
		if (node_guid == NULL_SID || node_guid == parent_guid)
			return;

		if (parent_guid != NULL_SID && is_descendant_of(parent_guid, node_guid))
			return;

		if (find_node(node_guid) == nullptr)
			return;

		detach_node(node_guid);

		if (parent_guid != NULL_SID)
		{
			widget_node_def_t* parent = find_node(parent_guid);

			if (parent == nullptr)
				return;

			if (parent->first_child_guid == NULL_SID)
				parent->first_child_guid = node_guid;
			else
			{
				sid_t cur = parent->first_child_guid;

				while (cur != NULL_SID)
				{
					widget_node_def_t* cur_node = find_node(cur);

					if (cur_node == nullptr)
						break;

					if (cur_node->next_sibling_guid == NULL_SID)
					{
						cur_node->next_sibling_guid = node_guid;
						break;
					}

					cur = cur_node->next_sibling_guid;
				}
			}

			widget_node_def_t* node = find_node(node_guid);
			node->parent_guid		= parent_guid;
			node->next_sibling_guid = NULL_SID;
			return;
		}

		// attach as last root
		sid_t tail_root = NULL_SID;
		sid_t cur		= get_first_root_guid();

		while (cur != NULL_SID)
		{
			if (cur == node_guid)
			{
				cur = find_node(cur)->next_sibling_guid;
				continue;
			}

			tail_root				 = cur;
			widget_node_def_t* cnode = find_node(cur);

			if (cnode == nullptr)
				break;

			cur = cnode->next_sibling_guid;
		}

		if (tail_root != NULL_SID)
			find_node(tail_root)->next_sibling_guid = node_guid;

		widget_node_def_t* node = find_node(node_guid);
		node->parent_guid		= NULL_SID;
		node->next_sibling_guid = NULL_SID;
	}

	bool widget_def_t::delete_subtree(sid_t node_guid)
	{
		if (find_node(node_guid) == nullptr)
			return false;

		frame_vector_t<sid_t> to_remove = {};
		collect_subtree_guids(*this, node_guid, to_remove);
		detach_node(node_guid);

		for (size_t i = nodes.size(); i > 0; --i)
		{
			const sid_t g = nodes[i - 1].guid;

			if (std::find(to_remove.begin(), to_remove.end(), g) != to_remove.end())
				nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(i - 1));
		}

		return true;
	}

	sid_t widget_def_t::duplicate_subtree(sid_t node_guid)
	{
		const widget_node_def_t* orig = find_node(node_guid);

		if (orig == nullptr)
			return NULL_SID;

		const sid_t					orig_parent = orig->parent_guid;
		const sid_t					orig_next	= orig->next_sibling_guid;
		vector_t<widget_node_def_t> snapshot	= nodes;
		const sid_t					new_root	= clone_subtree_into(*this, snapshot, node_guid, true);

		if (new_root == NULL_SID)
			return NULL_SID;

		widget_node_def_t* orig_mut	 = find_node(node_guid);
		widget_node_def_t* clone_mut = find_node(new_root);
		clone_mut->parent_guid		 = orig_parent;
		clone_mut->next_sibling_guid = orig_next;
		orig_mut->next_sibling_guid	 = new_root;
		return new_root;
	}

	bool widget_def_t::move_sibling(sid_t node_guid, i32 delta)
	{
		const widget_node_def_t* node = find_node(node_guid);

		if (node == nullptr || delta == 0)
			return false;

		const sid_t			  parent_guid = node->parent_guid;
		frame_vector_t<sid_t> siblings	  = {};
		sid_t				  cur		  = parent_guid != NULL_SID ? find_node(parent_guid)->first_child_guid : get_first_root_guid();

		while (cur != NULL_SID)
		{
			siblings.push_back(cur);
			const widget_node_def_t* cnode = find_node(cur);

			if (cnode == nullptr)
				break;

			cur = cnode->next_sibling_guid;
		}

		i64 idx = -1;

		for (size_t i = 0; i < siblings.size(); ++i)
		{
			if (siblings[i] == node_guid)
			{
				idx = static_cast<i64>(i);
				break;
			}
		}

		const i64 target = idx + delta;

		if (idx < 0 || target < 0 || target >= static_cast<i64>(siblings.size()))
			return false;

		std::swap(siblings[static_cast<size_t>(idx)], siblings[static_cast<size_t>(target)]);

		if (parent_guid != NULL_SID)
			find_node(parent_guid)->first_child_guid = siblings[0];

		for (size_t i = 0; i < siblings.size(); ++i)
		{
			widget_node_def_t* s = find_node(siblings[i]);
			s->next_sibling_guid = (i + 1 < siblings.size()) ? siblings[i + 1] : NULL_SID;
		}

		return true;
	}

	void widget_def_t::set_node_name(widget_node_def_t& node, const char* name)
	{
		SFG_MEMSET(node.name, 0, sizeof(node.name));

		if (name == nullptr || name[0] == '\0')
			return;

		const size_t len  = std::strlen(name);
		const size_t copy = len < (WIDGET_NODE_NAME_CAPACITY - 1) ? len : (WIDGET_NODE_NAME_CAPACITY - 1);
		SFG_MEMCPY(node.name, name, copy);
		node.name[copy] = '\0';
	}

	sid_t widget_def_t::add_template_node(widget_node_type_e type, sid_t parent_guid)
	{
		widget_node_def_t node = {};
		node.guid			   = hashing_t::generate_guid64();
		node.type			   = type;
		node.layout.flags	   = ui::wf_visible;

		inplace_vector_t<widget_node_def_t, 3> extra_children = {};

		switch (type)
		{
		case widget_node_type_e::container: {
			set_node_name(node, "container");
			node.paint_kind			  = ui::paint_kind_e::none;
			node.layout.pos_mode_x	  = ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y	  = ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value	  = {0.5f, 0.5f};
			node.layout.anchor_x	  = ui::anchor_e::center;
			node.layout.anchor_y	  = ui::anchor_e::center;
			node.layout.size_mode_x	  = ui::axis_mode_e::fixed;
			node.layout.size_mode_y	  = ui::axis_mode_e::fixed;
			node.layout.size_value	  = {320.0f, 180.0f};
			node.layout.flow		  = ui::flow_e::column;
			node.layout.child_spacing = 8.0f;
			node.layout.child_margins = {12.0f, 12.0f, 12.0f, 12.0f};
			break;
		}
		case widget_node_type_e::rect: {
			set_node_name(node, "panel");
			node.paint_kind				= ui::paint_kind_e::rect;
			node.layout.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value		= {0.5f, 0.5f};
			node.layout.anchor_x		= ui::anchor_e::center;
			node.layout.anchor_y		= ui::anchor_e::center;
			node.layout.size_mode_x		= ui::axis_mode_e::fixed;
			node.layout.size_mode_y		= ui::axis_mode_e::fixed;
			node.layout.size_value		= {320.0f, 220.0f};
			node.layout.flow			= ui::flow_e::column;
			node.layout.child_spacing	= 10.0f;
			node.layout.child_margins	= {16.0f, 16.0f, 16.0f, 16.0f};
			node.rect.fill_color_a		= srgb255(28.0f, 28.0f, 34.0f, 240.0f);
			node.rect.fill_color_b		= node.rect.fill_color_a;
			node.rect.outline_color		= srgb255(68.0f, 68.0f, 78.0f, 255.0f);
			node.rect.outline_thickness = 1.0f;
			node.rect.rounding			= 6.0f;
			node.rect.rounding_segs		= 8;
			node.rect.aa_thickness		= 1.5f;
			node.rect.filled			= true;
			break;
		}
		case widget_node_type_e::text: {
			set_node_name(node, "label");
			node.paint_kind			   = ui::paint_kind_e::text;
			node.text				   = "Text Label";
			node.layout.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value	   = {0.5f, 0.5f};
			node.layout.anchor_x	   = ui::anchor_e::center;
			node.layout.anchor_y	   = ui::anchor_e::center;
			node.text_style.color	   = srgb255(232.0f, 232.0f, 238.0f, 255.0f);
			node.text_style.point_size = 18.0f;
			break;
		}
		case widget_node_type_e::image: {
			set_node_name(node, "image");
			node.paint_kind			= ui::paint_kind_e::rect;
			node.layout.pos_mode_x	= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y	= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value	= {0.5f, 0.5f};
			node.layout.anchor_x	= ui::anchor_e::center;
			node.layout.anchor_y	= ui::anchor_e::center;
			node.layout.size_mode_x = ui::axis_mode_e::fixed;
			node.layout.size_mode_y = ui::axis_mode_e::fixed;
			node.layout.size_value	= {128.0f, 128.0f};
			node.rect.fill_color_a	= {1.0f, 1.0f, 1.0f, 1.0f};
			node.rect.fill_color_b	= {1.0f, 1.0f, 1.0f, 1.0f};
			node.rect.rounding		= 4.0f;
			node.rect.rounding_segs = 6;
			node.rect.filled		= true;
			break;
		}
		case widget_node_type_e::button: {
			set_node_name(node, "button");
			node.paint_kind				= ui::paint_kind_e::rect;
			node.layout.flags			= ui::wf_visible | ui::wf_input | ui::wf_focusable | ui::wf_key_click;
			node.layout.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value		= {0.5f, 0.5f};
			node.layout.anchor_x		= ui::anchor_e::center;
			node.layout.anchor_y		= ui::anchor_e::center;
			node.layout.size_mode_x		= ui::axis_mode_e::fixed;
			node.layout.size_mode_y		= ui::axis_mode_e::fixed;
			node.layout.size_value		= {240.0f, 40.0f};
			node.rect.fill_color_a		= srgb255(151.0f, 0.0f, 119.0f, 255.0f);
			node.rect.fill_color_b		= node.rect.fill_color_a;
			node.rect.outline_color		= srgb255(210.0f, 40.0f, 175.0f, 255.0f);
			node.rect.outline_thickness = 1.0f;
			node.rect.rounding			= 4.0f;
			node.rect.rounding_segs		= 6;
			node.rect.aa_thickness		= 1.5f;
			node.rect.filled			= true;
			node.state_flags			= ui::psf_has_hover | ui::psf_has_press;
			node.hover_color			= srgb255(180.0f, 20.0f, 145.0f, 255.0f);
			node.press_color			= srgb255(110.0f, 0.0f, 88.0f, 255.0f);

			widget_node_def_t label = {};
			label.guid				= hashing_t::generate_guid64();
			set_node_name(label, "button_label");
			label.type					= widget_node_type_e::text;
			label.paint_kind			= ui::paint_kind_e::text;
			label.text					= "BUTTON";
			label.layout.flags			= ui::wf_visible;
			label.layout.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			label.layout.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			label.layout.pos_value		= {0.5f, 0.5f};
			label.layout.anchor_x		= ui::anchor_e::center;
			label.layout.anchor_y		= ui::anchor_e::center;
			label.text_style.color		= srgb255(240.0f, 240.0f, 245.0f, 255.0f);
			label.text_style.point_size = 16.0f;
			extra_children.push_back(std::move(label));
			break;
		}
		case widget_node_type_e::checkbox: {
			set_node_name(node, "checkbox");
			node.paint_kind			  = ui::paint_kind_e::none;
			node.layout.flags		  = ui::wf_visible | ui::wf_input | ui::wf_focusable | ui::wf_key_click;
			node.layout.pos_mode_x	  = ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y	  = ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value	  = {0.5f, 0.5f};
			node.layout.anchor_x	  = ui::anchor_e::center;
			node.layout.anchor_y	  = ui::anchor_e::center;
			node.layout.size_mode_x	  = ui::axis_mode_e::fixed;
			node.layout.size_mode_y	  = ui::axis_mode_e::fixed;
			node.layout.size_value	  = {140.0f, 24.0f};
			node.layout.flow		  = ui::flow_e::row;
			node.layout.child_spacing = 8.0f;

			widget_node_def_t box = {};
			box.guid			  = hashing_t::generate_guid64();
			set_node_name(box, "checkbox_box");
			box.type				   = widget_node_type_e::rect;
			box.paint_kind			   = ui::paint_kind_e::rect;
			box.layout.flags		   = ui::wf_visible;
			box.layout.pos_mode_x	   = ui::pos_mode_e::flow;
			box.layout.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
			box.layout.pos_value	   = {0.0f, 0.5f};
			box.layout.anchor_y		   = ui::anchor_e::center;
			box.layout.size_mode_x	   = ui::axis_mode_e::fixed;
			box.layout.size_mode_y	   = ui::axis_mode_e::fixed;
			box.layout.size_value	   = {20.0f, 20.0f};
			box.rect.fill_color_a	   = srgb255(36.0f, 36.0f, 44.0f, 255.0f);
			box.rect.fill_color_b	   = box.rect.fill_color_a;
			box.rect.outline_color	   = srgb255(151.0f, 0.0f, 119.0f, 255.0f);
			box.rect.outline_thickness = 1.5f;
			box.rect.rounding		   = 3.0f;
			box.rect.rounding_segs	   = 4;
			box.rect.filled			   = true;

			widget_node_def_t check = {};
			check.guid				= hashing_t::generate_guid64();
			set_node_name(check, "checkbox_check");
			check.type				 = widget_node_type_e::rect;
			check.paint_kind		 = ui::paint_kind_e::rect;
			check.layout.flags		 = ui::wf_visible;
			check.layout.pos_mode_x	 = ui::pos_mode_e::relative_in_parent;
			check.layout.pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
			check.layout.pos_value	 = {0.5f, 0.5f};
			check.layout.anchor_x	 = ui::anchor_e::center;
			check.layout.anchor_y	 = ui::anchor_e::center;
			check.layout.size_mode_x = ui::axis_mode_e::fixed;
			check.layout.size_mode_y = ui::axis_mode_e::fixed;
			check.layout.size_value	 = {12.0f, 12.0f};
			check.rect.fill_color_a	 = srgb255(180.0f, 0.0f, 140.0f, 255.0f);
			check.rect.fill_color_b	 = check.rect.fill_color_a;
			check.rect.rounding		 = 2.0f;
			check.rect.rounding_segs = 4;
			check.rect.filled		 = true;
			check.parent_guid		 = box.guid;

			widget_node_def_t label = {};
			label.guid				= hashing_t::generate_guid64();
			set_node_name(label, "checkbox_label");
			label.type					= widget_node_type_e::text;
			label.paint_kind			= ui::paint_kind_e::text;
			label.text					= "Checkbox";
			label.layout.flags			= ui::wf_visible;
			label.layout.pos_mode_x		= ui::pos_mode_e::flow;
			label.layout.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			label.layout.pos_value		= {0.0f, 0.5f};
			label.layout.anchor_y		= ui::anchor_e::center;
			label.text_style.color		= srgb255(224.0f, 224.0f, 230.0f, 255.0f);
			label.text_style.point_size = 14.0f;

			extra_children.push_back(std::move(box));
			extra_children.push_back(std::move(check));
			extra_children.push_back(std::move(label));
			break;
		}
		case widget_node_type_e::slider: {
			set_node_name(node, "slider");
			node.paint_kind			= ui::paint_kind_e::rect;
			node.layout.flags		= ui::wf_visible | ui::wf_input | ui::wf_focusable;
			node.layout.pos_mode_x	= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y	= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value	= {0.5f, 0.5f};
			node.layout.anchor_x	= ui::anchor_e::center;
			node.layout.anchor_y	= ui::anchor_e::center;
			node.layout.size_mode_x = ui::axis_mode_e::fixed;
			node.layout.size_mode_y = ui::axis_mode_e::fixed;
			node.layout.size_value	= {200.0f, 12.0f};
			node.rect.fill_color_a	= srgb255(44.0f, 44.0f, 52.0f, 255.0f);
			node.rect.fill_color_b	= node.rect.fill_color_a;
			node.rect.rounding		= 6.0f;
			node.rect.rounding_segs = 6;
			node.rect.filled		= true;

			widget_node_def_t fill = {};
			fill.guid			   = hashing_t::generate_guid64();
			set_node_name(fill, "slider_fill");
			fill.type				= widget_node_type_e::rect;
			fill.paint_kind			= ui::paint_kind_e::rect;
			fill.layout.flags		= ui::wf_visible;
			fill.layout.pos_mode_x	= ui::pos_mode_e::relative_in_parent;
			fill.layout.pos_mode_y	= ui::pos_mode_e::relative_in_parent;
			fill.layout.pos_value	= {0.0f, 0.0f};
			fill.layout.size_mode_x = ui::axis_mode_e::parent_relative;
			fill.layout.size_mode_y = ui::axis_mode_e::parent_relative;
			fill.layout.size_value	= {0.5f, 1.0f};
			fill.rect.fill_color_a	= srgb255(151.0f, 0.0f, 119.0f, 255.0f);
			fill.rect.fill_color_b	= fill.rect.fill_color_a;
			fill.rect.rounding		= 6.0f;
			fill.rect.rounding_segs = 6;
			fill.rect.filled		= true;

			widget_node_def_t handle = {};
			handle.guid				 = hashing_t::generate_guid64();
			set_node_name(handle, "slider_handle");
			handle.type					  = widget_node_type_e::rect;
			handle.paint_kind			  = ui::paint_kind_e::rect;
			handle.layout.flags			  = ui::wf_visible;
			handle.layout.pos_mode_x	  = ui::pos_mode_e::relative_in_parent;
			handle.layout.pos_mode_y	  = ui::pos_mode_e::relative_in_parent;
			handle.layout.pos_value		  = {0.5f, 0.5f};
			handle.layout.anchor_x		  = ui::anchor_e::center;
			handle.layout.anchor_y		  = ui::anchor_e::center;
			handle.layout.size_mode_x	  = ui::axis_mode_e::fixed;
			handle.layout.size_mode_y	  = ui::axis_mode_e::fixed;
			handle.layout.size_value	  = {16.0f, 16.0f};
			handle.rect.fill_color_a	  = srgb255(235.0f, 235.0f, 240.0f, 255.0f);
			handle.rect.fill_color_b	  = handle.rect.fill_color_a;
			handle.rect.outline_color	  = srgb255(151.0f, 0.0f, 119.0f, 255.0f);
			handle.rect.outline_thickness = 1.5f;
			handle.rect.rounding		  = 8.0f;
			handle.rect.rounding_segs	  = 8;
			handle.rect.filled			  = true;

			extra_children.push_back(std::move(fill));
			extra_children.push_back(std::move(handle));
			break;
		}
		case widget_node_type_e::progress_bar: {
			set_node_name(node, "progress_bar");
			node.paint_kind				= ui::paint_kind_e::rect;
			node.layout.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value		= {0.5f, 0.5f};
			node.layout.anchor_x		= ui::anchor_e::center;
			node.layout.anchor_y		= ui::anchor_e::center;
			node.layout.size_mode_x		= ui::axis_mode_e::fixed;
			node.layout.size_mode_y		= ui::axis_mode_e::fixed;
			node.layout.size_value		= {240.0f, 16.0f};
			node.layout.child_clip_mode = ui::clip_mode_e::cpu_rect;
			node.rect.fill_color_a		= srgb255(36.0f, 36.0f, 44.0f, 255.0f);
			node.rect.fill_color_b		= node.rect.fill_color_a;
			node.rect.outline_color		= srgb255(74.0f, 74.0f, 86.0f, 255.0f);
			node.rect.outline_thickness = 1.0f;
			node.rect.rounding			= 4.0f;
			node.rect.rounding_segs		= 6;
			node.rect.filled			= true;

			widget_node_def_t fill = {};
			fill.guid			   = hashing_t::generate_guid64();
			set_node_name(fill, "progress_fill");
			fill.type				= widget_node_type_e::rect;
			fill.paint_kind			= ui::paint_kind_e::rect;
			fill.layout.flags		= ui::wf_visible;
			fill.layout.pos_mode_x	= ui::pos_mode_e::relative_in_parent;
			fill.layout.pos_mode_y	= ui::pos_mode_e::relative_in_parent;
			fill.layout.pos_value	= {0.0f, 0.0f};
			fill.layout.size_mode_x = ui::axis_mode_e::parent_relative;
			fill.layout.size_mode_y = ui::axis_mode_e::parent_relative;
			fill.layout.size_value	= {0.65f, 1.0f};
			fill.rect.fill_color_a	= srgb255(151.0f, 0.0f, 119.0f, 255.0f);
			fill.rect.fill_color_b	= srgb255(210.0f, 30.0f, 165.0f, 255.0f);
			fill.rect.gradient		= ui::vg_gradient_e::horizontal;
			fill.rect.rounding		= 4.0f;
			fill.rect.rounding_segs = 6;
			fill.rect.filled		= true;

			extra_children.push_back(std::move(fill));
			break;
		}
		case widget_node_type_e::scroll_area: {
			set_node_name(node, "scroll_area");
			node.paint_kind				= ui::paint_kind_e::rect;
			node.layout.flags			= ui::wf_visible | ui::wf_input | ui::wf_scroll_y;
			node.layout.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			node.layout.pos_value		= {0.5f, 0.5f};
			node.layout.anchor_x		= ui::anchor_e::center;
			node.layout.anchor_y		= ui::anchor_e::center;
			node.layout.size_mode_x		= ui::axis_mode_e::fixed;
			node.layout.size_mode_y		= ui::axis_mode_e::fixed;
			node.layout.size_value		= {300.0f, 240.0f};
			node.layout.flow			= ui::flow_e::column;
			node.layout.child_spacing	= 6.0f;
			node.layout.child_margins	= {8.0f, 8.0f, 8.0f, 8.0f};
			node.layout.child_clip_mode = ui::clip_mode_e::scissor_rect;
			node.rect.fill_color_a		= srgb255(20.0f, 20.0f, 26.0f, 220.0f);
			node.rect.fill_color_b		= node.rect.fill_color_a;
			node.rect.outline_color		= srgb255(58.0f, 58.0f, 68.0f, 255.0f);
			node.rect.outline_thickness = 1.0f;
			node.rect.rounding			= 4.0f;
			node.rect.rounding_segs		= 6;
			node.rect.filled			= true;
			break;
		}
		default:
			set_node_name(node, "widget");
			break;
		}

		if (parent_guid != NULL_SID)
		{
			const widget_node_def_t* parent = find_node(parent_guid);

			if (parent != nullptr && parent->layout.flow != ui::flow_e::none)
			{
				node.layout.pos_mode_x = ui::pos_mode_e::flow;
				node.layout.pos_mode_y = ui::pos_mode_e::flow;
				node.layout.pos_value  = vec2f_t::zero;
				node.layout.anchor_x   = ui::anchor_e::start;
				node.layout.anchor_y   = ui::anchor_e::start;
			}
		}

		const sid_t root_guid = node.guid;
		nodes.push_back(std::move(node));
		attach_node(root_guid, parent_guid);

		for (widget_node_def_t& child : extra_children)
		{
			const sid_t child_guid	 = child.guid;
			const sid_t child_parent = child.parent_guid != NULL_SID ? child.parent_guid : root_guid;
			child.parent_guid		 = NULL_SID;
			nodes.push_back(std::move(child));
			attach_node(child_guid, child_parent);
		}

		return root_guid;
	}

	const char* widget_def_t::node_type_to_display_name(widget_node_type_e type)
	{
		switch (type)
		{
		case widget_node_type_e::container:
			return "Container";
		case widget_node_type_e::rect:
			return "Panel";
		case widget_node_type_e::text:
			return "Text";
		case widget_node_type_e::image:
			return "Image";
		case widget_node_type_e::button:
			return "Button";
		case widget_node_type_e::checkbox:
			return "Checkbox";
		case widget_node_type_e::slider:
			return "Slider";
		case widget_node_type_e::progress_bar:
			return "Progress Bar";
		case widget_node_type_e::scroll_area:
			return "Scroll Area";
		default:
			return "Widget";
		}
	}

	const char* widget_def_t::node_type_to_short_tag(widget_node_type_e type)
	{
		switch (type)
		{
		case widget_node_type_e::container:
			return "[Container]";
		case widget_node_type_e::rect:
			return "[Panel]";
		case widget_node_type_e::text:
			return "[Text]";
		case widget_node_type_e::image:
			return "[Image]";
		case widget_node_type_e::button:
			return "[Button]";
		case widget_node_type_e::checkbox:
			return "[Checkbox]";
		case widget_node_type_e::slider:
			return "[Slider]";
		case widget_node_type_e::progress_bar:
			return "[Progress]";
		case widget_node_type_e::scroll_area:
			return "[Scroll]";
		default:
			return "[Widget]";
		}
	}

	void to_json(nlohmann::json& j, widget_node_type_e value)
	{
		switch (value)
		{
		case widget_node_type_e::container:
			j = "container";
			break;
		case widget_node_type_e::rect:
			j = "rect";
			break;
		case widget_node_type_e::text:
			j = "text";
			break;
		case widget_node_type_e::image:
			j = "image";
			break;
		case widget_node_type_e::button:
			j = "button";
			break;
		case widget_node_type_e::checkbox:
			j = "checkbox";
			break;
		case widget_node_type_e::slider:
			j = "slider";
			break;
		case widget_node_type_e::progress_bar:
			j = "progress_bar";
			break;
		case widget_node_type_e::scroll_area:
			j = "scroll_area";
			break;
		default:
			j = "invalid";
			break;
		}
	}

	void from_json(const nlohmann::json& j, widget_node_type_e& value)
	{
		if (!j.is_string())
		{
			value = widget_node_type_e::container;
			return;
		}

		const string_t& text = j.get_ref<const string_t&>();

		if (text == "container")
			value = widget_node_type_e::container;
		else if (text == "rect")
			value = widget_node_type_e::rect;
		else if (text == "text")
			value = widget_node_type_e::text;
		else if (text == "image")
			value = widget_node_type_e::image;
		else if (text == "button")
			value = widget_node_type_e::button;
		else if (text == "checkbox")
			value = widget_node_type_e::checkbox;
		else if (text == "slider")
			value = widget_node_type_e::slider;
		else if (text == "progress_bar")
			value = widget_node_type_e::progress_bar;
		else if (text == "scroll_area")
			value = widget_node_type_e::scroll_area;
		else
			value = widget_node_type_e::container;
	}

	void to_json(nlohmann::json& j, const widget_node_def_t& value)
	{
		j					   = nlohmann::json::object();
		j["guid"]			   = value.guid;
		j["parent_guid"]	   = value.parent_guid;
		j["first_child_guid"]  = value.first_child_guid;
		j["next_sibling_guid"] = value.next_sibling_guid;
		j["name"]			   = value.name;
		j["type"]			   = value.type;

		if (value.draw_order_offset != 0)
			j["draw_order_offset"] = value.draw_order_offset;

		nlohmann::json flags = nlohmann::json::array();

		if ((value.layout.flags & ui::wf_visible) != 0)
			flags.push_back("visible");

		if ((value.layout.flags & ui::wf_overlay) != 0)
			flags.push_back("overlay");

		if ((value.layout.flags & ui::wf_focusable) != 0)
			flags.push_back("focusable");

		if ((value.layout.flags & ui::wf_input) != 0)
			flags.push_back("input");

		if ((value.layout.flags & ui::wf_scroll_x) != 0)
			flags.push_back("scroll_x");

		if ((value.layout.flags & ui::wf_scroll_y) != 0)
			flags.push_back("scroll_y");

		if ((value.layout.flags & ui::wf_disabled) != 0)
			flags.push_back("disabled");

		if ((value.layout.flags & ui::wf_key_click) != 0)
			flags.push_back("key_click");

		nlohmann::json layout_j	  = nlohmann::json::object();
		layout_j["size_mode_x"]	  = axis_mode_to_string(value.layout.size_mode_x);
		layout_j["size_mode_y"]	  = axis_mode_to_string(value.layout.size_mode_y);
		layout_j["size_value"]	  = vec2_to_json(value.layout.size_value);
		layout_j["pos_mode_x"]	  = pos_mode_to_string(value.layout.pos_mode_x);
		layout_j["pos_mode_y"]	  = pos_mode_to_string(value.layout.pos_mode_y);
		layout_j["pos_value"]	  = vec2_to_json(value.layout.pos_value);
		layout_j["anchor_x"]	  = anchor_to_string(value.layout.anchor_x);
		layout_j["anchor_y"]	  = anchor_to_string(value.layout.anchor_y);
		layout_j["flow"]		  = flow_to_string(value.layout.flow);
		layout_j["child_margins"] = vec4_to_json(value.layout.child_margins);
		layout_j["child_spacing"] = value.layout.child_spacing;
		layout_j["clip_mode"]	  = clip_mode_to_string(value.layout.child_clip_mode);
		layout_j["flags"]		  = std::move(flags);
		j["layout"]				  = std::move(layout_j);

		nlohmann::json paint_j = nlohmann::json::object();
		paint_j["kind"]		   = paint_kind_to_string(value.paint_kind);

		if (value.paint_kind == ui::paint_kind_e::rect)
		{
			paint_j["fill_color_a"]		 = vec4_to_json(value.rect.fill_color_a);
			paint_j["fill_color_b"]		 = vec4_to_json(value.rect.fill_color_b);
			paint_j["outline_color"]	 = vec4_to_json(value.rect.outline_color);
			paint_j["rounding"]			 = value.rect.rounding;
			paint_j["rounding_segs"]	 = value.rect.rounding_segs;
			paint_j["outline_thickness"] = value.rect.outline_thickness;
			paint_j["aa_thickness"]		 = value.rect.aa_thickness;
			paint_j["gradient"]			 = gradient_to_string(value.rect.gradient);
			paint_j["filled"]			 = value.rect.filled;
		}
		else if (value.paint_kind == ui::paint_kind_e::text)
		{
			paint_j["text"]			= value.text;
			paint_j["font"]			= value.text_style.font;
			paint_j["color"]		= vec4_to_json(value.text_style.color);
			paint_j["point_size"]	= value.text_style.point_size;
			paint_j["spacing"]		= value.text_style.spacing;
			paint_j["raster_mode"]	= raster_mode_to_string(value.text_style.raster_mode);
			paint_j["flip_uv"]		= value.text_style.flip_uv;
			paint_j["tight_bounds"] = value.text_style.tight_bounds;
		}

		if ((value.state_flags & ui::psf_has_hover) != 0)
			paint_j["hover_color"] = vec4_to_json(value.hover_color);

		if ((value.state_flags & ui::psf_has_press) != 0)
			paint_j["press_color"] = vec4_to_json(value.press_color);

		if ((value.state_flags & ui::psf_has_focus) != 0)
			paint_j["focus_color"] = vec4_to_json(value.focus_color);

		if ((value.state_flags & ui::psf_has_disabled) != 0)
			paint_j["disabled_color"] = vec4_to_json(value.disabled_color);

		j["paint"] = std::move(paint_j);

		if (value.shader != NULL_RESOURCE_HANDLE || value.texture != NULL_RESOURCE_HANDLE)
		{
			nlohmann::json render_j = nlohmann::json::object();

			if (value.shader != NULL_RESOURCE_HANDLE)
				render_j["shader"] = value.shader;

			if (value.texture != NULL_RESOURCE_HANDLE)
				render_j["texture"] = value.texture;

			j["render"] = std::move(render_j);
		}
	}

	void from_json(const nlohmann::json& j, widget_node_def_t& value)
	{
		value					= {};
		value.guid				= j.value<sid_t>("guid", NULL_SID);
		value.parent_guid		= j.value<sid_t>("parent_guid", NULL_SID);
		value.first_child_guid	= j.value<sid_t>("first_child_guid", NULL_SID);
		value.next_sibling_guid = j.value<sid_t>("next_sibling_guid", NULL_SID);
		value.type				= j.value<widget_node_type_e>("type", widget_node_type_e::container);
		value.draw_order_offset = j.value<i32>("draw_order_offset", 0);

		const string_t name_str = j.value<string_t>("name", string_t{});
		widget_def_t::set_node_name(value, name_str.c_str());

		if (j.contains("layout") && j["layout"].is_object())
		{
			const nlohmann::json& l		 = j["layout"];
			value.layout.size_mode_x	 = axis_mode_from_string(l.value<string_t>("size_mode_x", "fixed"));
			value.layout.size_mode_y	 = axis_mode_from_string(l.value<string_t>("size_mode_y", "fixed"));
			value.layout.size_value		 = vec2_from_json(l, "size_value", vec2f_t::zero);
			value.layout.pos_mode_x		 = pos_mode_from_string(l.value<string_t>("pos_mode_x", "flow"));
			value.layout.pos_mode_y		 = pos_mode_from_string(l.value<string_t>("pos_mode_y", "flow"));
			value.layout.pos_value		 = vec2_from_json(l, "pos_value", vec2f_t::zero);
			value.layout.anchor_x		 = anchor_from_string(l.value<string_t>("anchor_x", "start"));
			value.layout.anchor_y		 = anchor_from_string(l.value<string_t>("anchor_y", "start"));
			value.layout.flow			 = flow_from_string(l.value<string_t>("flow", "none"));
			value.layout.child_margins	 = vec4_from_json(l, "child_margins", vec4f_t::zero);
			value.layout.child_spacing	 = l.value<f32>("child_spacing", 0.0f);
			value.layout.child_clip_mode = clip_mode_from_string(l.value<string_t>("clip_mode", "none"));

			if (l.contains("flags") && l["flags"].is_array())
			{
				value.layout.flags = 0;

				for (const nlohmann::json& f : l["flags"])
				{
					if (!f.is_string())
						continue;

					const string_t& fs = f.get_ref<const string_t&>();

					if (fs == "visible")
						value.layout.flags |= ui::wf_visible;
					else if (fs == "overlay")
						value.layout.flags |= ui::wf_overlay;
					else if (fs == "focusable")
						value.layout.flags |= ui::wf_focusable;
					else if (fs == "input")
						value.layout.flags |= ui::wf_input;
					else if (fs == "scroll_x")
						value.layout.flags |= ui::wf_scroll_x;
					else if (fs == "scroll_y")
						value.layout.flags |= ui::wf_scroll_y;
					else if (fs == "disabled")
						value.layout.flags |= ui::wf_disabled;
					else if (fs == "key_click")
						value.layout.flags |= ui::wf_key_click;
				}
			}
		}

		if (j.contains("paint") && j["paint"].is_object())
		{
			const nlohmann::json& p = j["paint"];
			value.paint_kind		= paint_kind_from_string(p.value<string_t>("kind", "none"));

			if (value.paint_kind == ui::paint_kind_e::rect)
			{
				value.rect.fill_color_a		 = vec4_from_json(p, "fill_color_a", {1.0f, 1.0f, 1.0f, 1.0f});
				value.rect.fill_color_b		 = vec4_from_json(p, "fill_color_b", value.rect.fill_color_a);
				value.rect.outline_color	 = vec4_from_json(p, "outline_color", {0.0f, 0.0f, 0.0f, 1.0f});
				value.rect.rounding			 = p.value<f32>("rounding", 0.0f);
				value.rect.rounding_segs	 = p.value<u16>("rounding_segs", 0);
				value.rect.outline_thickness = p.value<f32>("outline_thickness", 0.0f);
				value.rect.aa_thickness		 = p.value<f32>("aa_thickness", 0.0f);
				value.rect.gradient			 = gradient_from_string(p.value<string_t>("gradient", "none"));
				value.rect.filled			 = p.value<bool>("filled", true);
			}
			else if (value.paint_kind == ui::paint_kind_e::text)
			{
				value.text					  = p.value<string_t>("text", string_t{});
				value.text_style.font		  = p.value<resource_handle_t>("font", NULL_RESOURCE_HANDLE);
				value.text_style.color		  = vec4_from_json(p, "color", {1.0f, 1.0f, 1.0f, 1.0f});
				value.text_style.point_size	  = p.value<f32>("point_size", 14.0f);
				value.text_style.spacing	  = p.value<u8>("spacing", 0);
				value.text_style.raster_mode  = raster_mode_from_string(p.value<string_t>("raster_mode", "lcd"));
				value.text_style.flip_uv	  = p.value<bool>("flip_uv", false);
				value.text_style.tight_bounds = p.value<bool>("tight_bounds", false);
			}

			if (p.contains("hover_color"))
			{
				value.hover_color = vec4_from_json(p, "hover_color", vec4f_t::zero);
				value.state_flags |= ui::psf_has_hover;
			}

			if (p.contains("press_color"))
			{
				value.press_color = vec4_from_json(p, "press_color", vec4f_t::zero);
				value.state_flags |= ui::psf_has_press;
			}

			if (p.contains("focus_color"))
			{
				value.focus_color = vec4_from_json(p, "focus_color", vec4f_t::zero);
				value.state_flags |= ui::psf_has_focus;
			}

			if (p.contains("disabled_color"))
			{
				value.disabled_color = vec4_from_json(p, "disabled_color", vec4f_t::zero);
				value.state_flags |= ui::psf_has_disabled;
			}
		}

		if (j.contains("render") && j["render"].is_object())
		{
			const nlohmann::json& r = j["render"];
			value.shader			= r.value<resource_handle_t>("shader", NULL_RESOURCE_HANDLE);
			value.texture			= r.value<resource_handle_t>("texture", NULL_RESOURCE_HANDLE);
		}
	}

	void to_json(nlohmann::json& j, const widget_def_t& value)
	{
		j		   = nlohmann::json::object();
		j["nodes"] = value.nodes;
	}

	void from_json(const nlohmann::json& j, widget_def_t& value)
	{
		value = {};

		if (j.contains("nodes") && j["nodes"].is_array())
			j["nodes"].get_to(value.nodes);
	}
}
