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
#include "editor/ui/widgets/outliner/editor_widget_outliner.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/ui/widgets/outliner/editor_widget_outliner_internal.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <cstdio>

namespace sfg
{
	namespace
	{
		void draw_outliner_top_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
			const editor_theme_t&	theme = editor_theme_t::get();
			const ui::layout_out_t& out	  = ui.get_tree().out(id);

			if (out.size.x <= 0.0f || out.size.y <= 0.0f)
				return;

			const u32					draw_order = ui.get_tree().draw_order_const(id);
			const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

			const ui::vg_rect_paint_t border_rect{
				.fill_color_a = theme.color_row_border,
				.fill_color_b = theme.color_row_border,
			};

			canvas.add_rect({out.pos.x, out.pos.y + out.size.y - 1.0f}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, border_rect, state, draw_order);
		}

		void draw_outliner_footer(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
		{
			const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
			const editor_theme_t&	theme = editor_theme_t::get();
			const ui::layout_out_t& out	  = ui.get_tree().out(id);

			if (out.size.x <= 0.0f || out.size.y <= 0.0f)
				return;

			const u32					draw_order = ui.get_tree().draw_order_const(id);
			const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

			const ui::vg_rect_paint_t bg_rect{
				.fill_color_a = theme.color_frame_light,
				.fill_color_b = theme.color_frame_light,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, bg_rect, state, draw_order);

			const ui::vg_rect_paint_t border_rect{
				.fill_color_a = theme.color_row_border,
				.fill_color_b = theme.color_row_border,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + 1.0f}, border_rect, state, draw_order);
		}
	}
	void editor_widget_outliner_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		_ui	  = &ui;
		_root = parent;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;

		_entity_top_row = ui.allocate_widget();
		ui.set_widget_debug_name(_entity_top_row, "entity_top_row");
		tree.attach(_root, _entity_top_row);

		ui::layout_in_t& top_row_in = tree.in(_entity_top_row);
		top_row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		top_row_in.size_mode_y		= ui::axis_mode_e::fixed;
		top_row_in.size_value		= {1.0f, theme.item_area_height};
		top_row_in.flow				= ui::flow_e::row;
		top_row_in.child_spacing	= theme.item_spacing;
		top_row_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_custom(_entity_top_row, draw_outliner_top_row, &ui);

		u8*							data		  = reinterpret_cast<u8*>(&_search_str);
		editor_input_field_config_t search_config = {};
		search_config.placeholder				  = "Search";
		search_config.field						  = {
			.fields = {.data = &data, .size = 1},
			.type	= editor_input_field_field_type_e::string,
		};
		search_config.callbacks.edited	  = on_search_changed;
		search_config.callbacks.user_data = this;
		_search_input.init(ui, _entity_top_row, search_config);

		ui::layout_in_t& search_in = tree.in(_search_input.get_root());
		search_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_value.y	   = 0.5f;
		search_in.anchor_y		   = ui::anchor_e::center;
		search_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		search_in.size_mode_y	   = ui::axis_mode_e::fixed;
		search_in.size_value	   = {1.0f, theme.item_height};

		_entity_list_area = ui.allocate_widget();
		ui.set_widget_debug_name(_entity_list_area, "entity_list_area");
		tree.attach(_root, _entity_list_area);

		ui::layout_in_t& list_in = tree.in(_entity_list_area);
		list_in.flags |= ui::wf_input | ui::wf_focusable | ui::wf_scroll_y;

		list_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		list_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		list_in.size_mode_y		= ui::axis_mode_e::fill;
		list_in.size_value		= {1.0f, 1.0f};
		list_in.flow			= ui::flow_e::column;
		list_in.child_spacing	= 0.0f;
		list_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, 0.0f};

		ui::vg_rect_paint_t list_rect = {};
		list_rect.fill_color_a		  = theme.color_frame;
		list_rect.fill_color_b		  = theme.color_frame;
		paint.set_rect(_entity_list_area, list_rect);

		editor_scrollbar_config_t scrollbar_config = {};
		scrollbar_config.target					   = _entity_list_area;
		scrollbar_config.axes					   = editor_scrollbar_axis_y;
		_scrollbar.init(ui, scrollbar_config);

		ui::listener_bundle_t body_listener = {};
		body_listener.user_data				= this;
		body_listener.on_click				= on_entities_body_clicked;
		body_listener.on_wheel				= on_entities_body_wheel;
		body_listener.on_key				= on_entities_key;
		body_listener.on_focus_gain			= on_entities_focus_gain;
		body_listener.on_focus_lose			= on_entities_focus_lost;
		ui.get_input().set_listener(_entity_list_area, body_listener);

		ui.set_pre_layout_tick(_entity_list_area, on_entity_tree_tick, this);

		_footer = ui.allocate_widget();
		ui.set_widget_debug_name(_footer, "entity_outliner_footer");
		tree.attach(_root, _footer);

		ui::layout_in_t& footer_in = tree.in(_footer);
		footer_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		footer_in.size_mode_y	   = ui::axis_mode_e::fixed;
		footer_in.size_value	   = {1.0f, theme.item_height};
		footer_in.flow			   = ui::flow_e::row;
		footer_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_custom(_footer, draw_outliner_footer, &ui);

		_footer_count_label = ui.allocate_widget();
		ui.set_widget_debug_name(_footer_count_label, "entity_outliner_footer_count");
		tree.attach(_footer, _footer_count_label);
		tree.draw_order(_footer_count_label) = tree.draw_order_const(_footer) + 1;

		ui::layout_in_t& count_in = tree.in(_footer_count_label);
		count_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		count_in.pos_value.y	  = 0.5f;
		count_in.anchor_y		  = ui::anchor_e::center;

		_footer_selected_label = ui.allocate_widget();
		ui.set_widget_debug_name(_footer_selected_label, "entity_outliner_footer_selected");
		tree.attach(_footer, _footer_selected_label);
		tree.draw_order(_footer_selected_label) = tree.draw_order_const(_footer) + 1;

		ui::layout_in_t& selected_in = tree.in(_footer_selected_label);
		selected_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		selected_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		selected_in.pos_value		 = {1.0f, 0.5f};
		selected_in.anchor_x		 = ui::anchor_e::end;
		selected_in.anchor_y		 = ui::anchor_e::center;

		_outliner_items.reserve(ENTITIES_INITIAL_ROW_CAPACITY);
		_outliner_rows.reserve(ENTITIES_INITIAL_ROW_CAPACITY);
		_payload_entities.reserve(ENTITIES_INITIAL_ROW_CAPACITY);

		_command_listener = editor_command_system_t::get().add_listener(on_command_system_event, this);
		editor_payload_controller_t::get().register_listener(on_payload_drop, nullptr, nullptr, this);

		refresh_footer();
	}

	void editor_widget_outliner_t::uninit()
	{
		if (_folder_color_popup != nullptr)
			editor_popup_controller_t::find(*_ui)->close_popup(false);

		editor_command_system_t::get().remove_listener(_command_listener);

		if (!_selection_listener.is_null())
			editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().remove_selection_listener(_selection_listener);

		editor_payload_controller_t::get().unregister_listener(this);
		_search_input.uninit();
		_scrollbar.uninit();

		for (const editor_outliner_row_t& row : _outliner_rows)
		{
			row.disable_button->uninit();
			delete row.disable_button;
		}

		_ui->deallocate_widget(_entity_top_row);
		_ui->deallocate_widget(_entity_list_area);
		_ui->deallocate_widget(_footer);

		_outliner_items.resize(0);
		_outliner_rows.clear();
		_payload_entities.clear();

		_entity_top_row		   = NULL_WIDGET;
		_entity_list_area	   = NULL_WIDGET;
		_footer				   = NULL_WIDGET;
		_footer_count_label	   = NULL_WIDGET;
		_footer_selected_label = NULL_WIDGET;
		_command_listener	   = {};
		_selection_listener	   = {};
		_edit_world			   = {};
		_action_menu_entity	   = NULL_ENTITY_ID;
		_action_menu_folder	   = {};
		_focused_folder		   = {};
		_edit_folder		   = {};
		_entity_generation	   = 0;
		_visibility_generation = 0;
		_visible_entity_count  = 0;

		_root = NULL_WIDGET;
		_ui	  = nullptr;
	}

	void editor_widget_outliner_t::set_edit_world(editor_world_handle_t world)
	{
		if (_edit_world == world)
			return;

		if (!_selection_listener.is_null())
		{
			editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().remove_selection_listener(_selection_listener);
			_selection_listener = {};
		}

		_outliner_items.resize(0);
		_edit_world = world;

		if (!_edit_world.is_null() && _ui != nullptr)
			_selection_listener = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().add_selection_listener(on_selection_changed, this);

		refresh_footer();
	}

	void editor_widget_outliner_t::refresh_footer()
	{
		if (_ui == nullptr || _footer_count_label == NULL_WIDGET || _footer_selected_label == NULL_WIDGET)
			return;

		u32 total_entities = 0;

		for (const editor_outliner_item_t& item : _outliner_items)
		{
			if (item.type == editor_outliner_item_type_e::entity)
				++total_entities;
		}

		u32 selected_count = 0;

		if (!_edit_world.is_null())
			selected_count = static_cast<u32>(editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().get_selected_entities().size);

		char count_text[32]	   = {};
		char selected_text[32] = {};

		std::snprintf(count_text, sizeof(count_text), total_entities == 1 ? "%u entity" : "%u entities", total_entities);
		std::snprintf(selected_text, sizeof(selected_text), "%u selected", selected_count);

		const editor_theme_t& theme = editor_theme_t::get();
		ui::paint_layer_t&	  paint = _ui->get_paint();

		_ui->set_widget_text(_footer_count_label, count_text);

		paint.set_text(_footer_count_label,
					   _ui->widget_text(_footer_count_label),
					   _ui->widget_text_len(_footer_count_label),
					   {.font = theme.font_default, .color = theme.color_text2, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		_ui->set_widget_text(_footer_selected_label, selected_text);

		paint.set_text(_footer_selected_label,
					   _ui->widget_text(_footer_selected_label),
					   _ui->widget_text_len(_footer_selected_label),
					   {.font = theme.font_default, .color = selected_count > 0 ? theme.color_text1 : theme.color_text2, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

}
