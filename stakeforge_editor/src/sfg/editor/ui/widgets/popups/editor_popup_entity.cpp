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

#include "editor_popup_entity.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/data/frame_string.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>

namespace sfg
{
#define PICKER_MAX_WIDTH 520.0f

	void editor_popup_entity_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_popup_entity_config_t& config)
	{
		_ui							= &ui;
		_config						= config;
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "entity_picker");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::fixed;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.flow			 = ui::flow_e::column;

		const ui::widget_id_t label_row = ui.allocate_widget();
		tree.attach(_root, label_row);
		ui::layout_in_t& label_row_in = tree.in(label_row);
		label_row_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		label_row_in.size_mode_y	  = ui::axis_mode_e::fixed;
		label_row_in.size_value		  = {1.0f, theme.item_area_height};

		_label = ui.allocate_widget();
		tree.attach(label_row, _label);
		ui::layout_in_t& label_in = tree.in(_label);
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;
		ui.set_widget_text(_label, "Select an entity");

		paint.set_text(_label, ui.widget_text(_label), ui.widget_text_len(_label), {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		const ui::widget_id_t search_row = ui.allocate_widget();
		tree.attach(_root, search_row);
		ui::layout_in_t& search_row_in = tree.in(search_row);
		search_row_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		search_row_in.size_mode_y	   = ui::axis_mode_e::fixed;
		search_row_in.size_value	   = {1.0f, theme.item_area_height};

		u8* search_field = reinterpret_cast<u8*>(&_search_text);

		_search_input.init(ui,
						   search_row,
						   {
							   .field		   = {.fields = {.data = &search_field, .size = 1}, .type = editor_input_field_field_type_e::string},
							   .callbacks	   = {.edited = on_search_changed, .user_data = this},
							   .placeholder	   = "Search",
							   .escape_pressed = on_search_cancelled,
						   });

		ui::layout_in_t& search_in = tree.in(_search_input.get_root());
		search_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_value.y	   = 0.5f;
		search_in.anchor_y		   = ui::anchor_e::center;
		search_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		search_in.size_mode_y	   = ui::axis_mode_e::fixed;
		search_in.size_value	   = {1.0f, theme.item_height};

		_list = ui.allocate_widget();
		ui.set_widget_debug_name(_list, "entity_picker_list");
		tree.attach(_root, _list);
		ui::layout_in_t& list_in = tree.in(_list);
		list_in.flags			 = ui::wf_visible | ui::wf_input | ui::wf_scroll_y;
		list_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		list_in.size_mode_y		 = ui::axis_mode_e::fixed;
		list_in.size_value		 = {1.0f, theme.item_height};
		list_in.flow			 = ui::flow_e::column;
		list_in.child_clip_mode	 = ui::clip_mode_e::scissor_rect;
		_scrollbar.init(ui, {.target = _list, .axes = editor_scrollbar_axis_y});

		collect_items();
		_desired_width = editor_misc_widgets_t::measure_text_width(ui, ui.widget_text(_label), theme.font_default, theme.text_default_px_size);

		for (const item_t& item : _items)
		{
			const f32 text_width = editor_misc_widgets_t::measure_text_width(ui, item.name.c_str(), theme.font_default, theme.text_default_px_size);
			_desired_width		 = math::max(_desired_width, theme.item_height + theme.item_spacing + text_width + theme.margin_horizontal * 2.0f + theme.outline_thickness * 2.0f);
		}

		filter_items();
		refresh_rows();
		refresh_layout();
		begin_scroll_to_selected();
		ui.set_pre_layout_tick(_root, on_tick, this);
	}

	void editor_popup_entity_t::uninit()
	{
		_scrollbar.uninit();
		_search_input.uninit();
		_ui->deallocate_widget(_root);
		_items.resize(0);
		_filtered_items.resize(0);
		_rows.resize(0);
		_search_text.resize(0);
		_config				   = {};
		_ui					   = nullptr;
		_root				   = NULL_WIDGET;
		_label				   = NULL_WIDGET;
		_list				   = NULL_WIDGET;
		_scroll_pending_frames = 0;
	}

	void editor_popup_entity_t::focus_search()
	{
		_ui->get_input().set_focus(_search_input.get_root(), false);
		_search_input.select_all();
	}

	void editor_popup_entity_t::collect_items()
	{
		_items.resize(0);
		_items.push_back({.name = "None", .guid = NULL_ENTITY_GUID});

		const world_t&				 world		 = editor_world_controller_t::get().get_editor_world(_config.world)->get_world();
		const ecs_component_table_t* alive_table = world.find_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t* guid_table	 = world.find_component_table(type_id_t<component_guid_t>::value);
		const ecs_component_table_t* name_table	 = world.find_component_table(type_id_t<component_name_t>::value);

		const auto*				  links			= world.find_component_table(type_id_t<component_prefab_reference_t>::value);
		ecs_component_table_ref_t table_refs[4] = {
			alive_table->ref(),
			guid_table->ref(),
			name_table->ref(),
		};

		u32 table_count = 3;

		if (_config.filter_type_id != 0)
		{
			const ecs_component_table_t* filter_table = world.find_component_table(_config.filter_type_id);

			if (filter_table == nullptr)
				return;

			table_refs[table_count++] = filter_table->ref();
		}

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = table_count}))
		{
			const auto* ref = links->find_as_const<component_prefab_reference_t>(row.id);

			if (ref != nullptr && !ref->is_root)
				continue;

			const component_guid_t& guid = row.get<component_guid_t>(1);
			const component_name_t& name = row.get<component_name_t>(2);
			_items.push_back({.name = name.text, .guid = guid.guid});
		}
	}

	void editor_popup_entity_t::filter_items()
	{
		_filtered_items.resize(0);
		_filtered_items.reserve(_items.size());
		const char*			 query		 = _search_input.get_text();
		frame_string_t<char> query_lower = query;
		string_util::to_lower(query_lower);

		for (u32 i = 0; i < _items.size(); ++i)
		{
			if (query_lower.empty())
			{
				_filtered_items.push_back(i);
				continue;
			}

			frame_string_t<char> name_lower = _items[i].name.c_str();
			string_util::to_lower(name_lower);

			if (name_lower.find(query_lower.c_str()) != frame_string_t<char>::npos)
				_filtered_items.push_back(i);
		}
	}

	void editor_popup_entity_t::refresh_rows()
	{
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		ui::listener_bundle_t row_listener = {};
		row_listener.user_data			   = this;
		row_listener.on_click			   = on_row_click;
		row_listener.on_key				   = on_row_key;

		_rows.reserve(_filtered_items.size());

		for (size_t i = 0; i < _filtered_items.size(); ++i)
		{
			const item_t& item = _items[_filtered_items[i]];

			if (i >= _rows.size())
			{
				const f32 row_margin = theme.outline_thickness;

				row_t row = {};

				row.root = _ui->allocate_widget();
				_ui->set_widget_debug_name(row.root, "entity_picker_item");
				tree.attach(_list, row.root);
				tree.draw_order(row.root) = tree.draw_order(_list) + 1;

				ui::layout_in_t& row_in = tree.in(row.root);
				row_in.flags			= 0;
				row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
				row_in.size_mode_y		= ui::axis_mode_e::fixed;
				row_in.size_value		= {1.0f, theme.item_height + row_margin * 2.0f};
				row_in.flow				= ui::flow_e::none;
				row_in.child_spacing	= 0.0f;
				row_in.child_margins	= {row_margin, row_margin, row_margin, row_margin};

				const ui::vg_rect_paint_t row_rect{.fill_color_a = vec4f_t::zero, .fill_color_b = vec4f_t::zero};
				paint.set_rect(row.root, row_rect);
				_ui->get_input().set_listener(row.root, row_listener);

				row.inner = _ui->allocate_widget();
				_ui->set_widget_debug_name(row.inner, "entity_picker_item_inner");
				tree.attach(row.root, row.inner);

				ui::layout_in_t& inner_in = tree.in(row.inner);
				inner_in.flags			  = ui::wf_visible;
				inner_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
				inner_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
				inner_in.size_value		  = {1.0f, 1.0f};
				inner_in.flow			  = ui::flow_e::row;
				inner_in.child_spacing	  = theme.item_spacing;
				inner_in.child_margins	  = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

				paint.set_rect(row.inner, row_rect);
				paint.set_hover_color(row.inner, theme.color_panel);
				paint.set_press_color(row.inner, theme.color_frame_light);
				paint.set_focus_color(row.inner, theme.color_accent0);
				paint.set_state_source(row.inner, row.root);

				row.marker = _ui->allocate_widget();
				_ui->set_widget_debug_name(row.marker, "entity_picker_item_selected_marker");
				tree.attach(row.inner, row.marker);

				ui::layout_in_t& marker_in = tree.in(row.marker);
				marker_in.flags			   = ui::wf_visible;
				marker_in.size_mode_x	   = ui::axis_mode_e::fixed;
				marker_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
				marker_in.size_value	   = {theme.item_height, 1.0f};

				row.marker_icon = _ui->allocate_widget();
				_ui->set_widget_debug_name(row.marker_icon, "entity_picker_item_selected_marker_icon");
				tree.attach(row.marker, row.marker_icon);

				ui::layout_in_t& marker_icon_in = tree.in(row.marker_icon);
				marker_icon_in.flags			= ui::wf_visible;
				marker_icon_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
				marker_icon_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
				marker_icon_in.pos_value		= {0.5f, 0.5f};
				marker_icon_in.anchor_x			= ui::anchor_e::center;
				marker_icon_in.anchor_y			= ui::anchor_e::center;
				_ui->set_widget_text(row.marker_icon, ICON_FILLED_CIRCLE);

				paint.set_text(row.marker_icon,
							   _ui->widget_text(row.marker_icon),
							   _ui->widget_text_len(row.marker_icon),
							   {.font = theme.font_icons, .color = vec4f_t::zero, .point_size = theme.icon_default_px_size * 0.75f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});

				row.label = _ui->allocate_widget();
				_ui->set_widget_debug_name(row.label, "entity_picker_item_label");
				tree.attach(row.inner, row.label);

				ui::layout_in_t& label_in = tree.in(row.label);
				label_in.flags			  = ui::wf_visible;
				label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				label_in.pos_value.y	  = 0.5f;
				label_in.anchor_y		  = ui::anchor_e::center;

				_rows.push_back(row);
			}

			row_t& row							  = _rows[i];
			row.guid							  = item.guid;
			paint.def(row.marker_icon).text.color = item.guid == _config.selected ? theme.color_accent0 : vec4f_t::zero;
			tree.in(row.root).flags				  = ui::wf_visible | ui::wf_input | ui::wf_focusable;

			_ui->set_widget_text(row.label, item.name.c_str());

			paint.set_text(row.label,
						   _ui->widget_text(row.label),
						   _ui->widget_text_len(row.label),
						   {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		for (size_t i = _filtered_items.size(); i < _rows.size(); ++i)
			tree.in(_rows[i].root).flags = 0;
	}

	void editor_popup_entity_t::refresh_layout()
	{
		const editor_theme_t& theme = editor_theme_t::get();
		const vec2f_t		  size	= editor_popup_controller_t::calculate_list_size(*_ui, static_cast<u32>(_filtered_items.size()), math::min(_desired_width, PICKER_MAX_WIDTH), theme.item_area_height * 2.0f);
		ui::layout_tree_t&	  tree	= _ui->get_tree();

		if (tree.in_const(_root).size_value.x != size.x)
			tree.in(_root).size_value.x = size.x;

		if (tree.in_const(_list).size_value.y != size.y)
			tree.in(_list).size_value.y = size.y;
	}

	void editor_popup_entity_t::begin_scroll_to_selected()
	{
		_scroll_pending_frames = 0;
		_scrollbar.set_scroll_y_immediate(0.0f);

		for (u32 i = 0; i < _filtered_items.size(); ++i)
		{
			if (_items[_filtered_items[i]].guid == _config.selected)
			{
				_scroll_target		   = i;
				_scroll_pending_frames = 2;
				return;
			}
		}
	}

	void editor_popup_entity_t::activate_row(ui::widget_id_t id)
	{
		const auto it = std::find_if(_rows.begin(), _rows.end(), [id](const row_t& row) { return row.root == id; });
		SFG_ASSERT(it != _rows.end());
		const entity_guid_t guid	  = it->guid;
		const auto			pressed	  = _config.pressed;
		void* const			user_data = _config.user_data;
		editor_popup_controller_t::find(*_ui)->close_popup();

		if (pressed != nullptr)
			pressed(guid, user_data);
	}

	void editor_popup_entity_t::on_row_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_popup_entity_t*>(user_data)->activate_row(id);
	}

	void editor_popup_entity_t::on_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		if (ev.action != ui::key_action_e::press || ev.key != static_cast<u16>(input_code_e::key_return))
			return;

		static_cast<editor_popup_entity_t*>(user_data)->activate_row(id);
	}

	void editor_popup_entity_t::on_search_changed(void* user_data)
	{
		editor_popup_entity_t& popup = *static_cast<editor_popup_entity_t*>(user_data);
		popup.filter_items();
		popup.refresh_rows();
		popup.refresh_layout();
		popup._scroll_pending_frames = 0;
		popup._scrollbar.set_scroll_y_immediate(0.0f);
	}

	void editor_popup_entity_t::on_search_cancelled(void* user_data)
	{
		editor_popup_entity_t& popup = *static_cast<editor_popup_entity_t*>(user_data);
		editor_popup_controller_t::find(*popup._ui)->close_popup();
	}

	void editor_popup_entity_t::on_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_popup_entity_t& popup = *static_cast<editor_popup_entity_t*>(user_data);
		popup.refresh_layout();

		if (popup._scroll_pending_frames == 0)
			return;

		if (--popup._scroll_pending_frames != 0)
			return;

		const editor_theme_t&	theme	   = editor_theme_t::get();
		const ui::layout_out_t& list_out   = ui.get_tree().out(popup._list);
		const f32				scale	   = ui::get_valid_scale(ui.get_ui_scale());
		const f32				viewport   = list_out.size.y / scale;
		const f32				row_height = theme.item_height + theme.outline_thickness * 2.0f;
		const f32				row_center = (static_cast<f32>(popup._scroll_target) + 0.5f) * row_height;
		const f32				target	   = math::clamp(row_center - viewport * 0.5f, 0.0f, list_out.max_scroll.y);
		popup._scrollbar.set_scroll_y_immediate(-target);
	}
}
