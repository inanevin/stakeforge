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

#include "editor/ui/widgets/editor_widget_data_table_editor.hpp"

#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_data_table.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_reference.hpp"
#include "editor/ui/widgets/editor_widgets_color_field.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_vec_fields.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
#define DATA_TABLE_KEY_COL_RATIO	0.34f
#define DATA_TABLE_TYPE_COL_WIDTH	84.0f
#define DATA_TABLE_REMOVE_COL_WIDTH 26.0f

		const editor_dropdown_item_t DATA_TABLE_TYPE_FILTER_ITEMS[] = {
			{.text = "All Types", .value = static_cast<u64>(data_table_value_type_e::invalid)},
			{.text = "String", .value = static_cast<u64>(data_table_value_type_e::string)},
			{.text = "Int", .value = static_cast<u64>(data_table_value_type_e::int32)},
			{.text = "Float", .value = static_cast<u64>(data_table_value_type_e::float32)},
			{.text = "Bool", .value = static_cast<u64>(data_table_value_type_e::boolean)},
			{.text = "Color", .value = static_cast<u64>(data_table_value_type_e::color)},
			{.text = "Vec2", .value = static_cast<u64>(data_table_value_type_e::vec2)},
			{.text = "Vec4", .value = static_cast<u64>(data_table_value_type_e::vec4)},
			{.text = "Resource", .value = static_cast<u64>(data_table_value_type_e::resource)},
		};

		const editor_dropdown_item_t DATA_TABLE_ENTRY_TYPE_ITEMS[] = {
			{.text = "String", .value = static_cast<u64>(data_table_value_type_e::string)},
			{.text = "Int", .value = static_cast<u64>(data_table_value_type_e::int32)},
			{.text = "Float", .value = static_cast<u64>(data_table_value_type_e::float32)},
			{.text = "Bool", .value = static_cast<u64>(data_table_value_type_e::boolean)},
			{.text = "Color", .value = static_cast<u64>(data_table_value_type_e::color)},
			{.text = "Vec2", .value = static_cast<u64>(data_table_value_type_e::vec2)},
			{.text = "Vec4", .value = static_cast<u64>(data_table_value_type_e::vec4)},
			{.text = "Resource", .value = static_cast<u64>(data_table_value_type_e::resource)},
		};

		ui::widget_id_t add_column_divider(ui::ui_context_t& ui, ui::widget_id_t parent)
		{
			ui::layout_tree_t&	  tree	= ui.get_tree();
			const editor_theme_t& theme = editor_theme_t::get();

			const ui::widget_id_t divider = ui.allocate_widget();
			ui.set_widget_debug_name(divider, "data_table_col_divider");
			tree.attach(parent, divider);

			ui::layout_in_t& div_in = tree.in(divider);
			div_in.size_mode_x		= ui::axis_mode_e::fixed;
			div_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			div_in.size_value		= {theme.divider_thickness, 1.0f};

			ui.get_paint().set_rect(divider,
									{
										.fill_color_a = theme.color_row_border,
										.fill_color_b = theme.color_row_border,
									});

			return divider;
		}

		ui::widget_id_t add_header_cell(ui::ui_context_t& ui, ui::widget_id_t parent, const char* label, ui::axis_mode_e mode_x, f32 size_x, f32 pad_x)
		{
			ui::layout_tree_t&	  tree	= ui.get_tree();
			const editor_theme_t& theme = editor_theme_t::get();

			const ui::widget_id_t cell = ui.allocate_widget();
			ui.set_widget_debug_name(cell, "data_table_header_cell");
			tree.attach(parent, cell);

			ui::layout_in_t& cell_in = tree.in(cell);
			cell_in.size_mode_x		 = mode_x;
			cell_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
			cell_in.size_value		 = {size_x, 1.0f};
			cell_in.flow			 = ui::flow_e::row;
			cell_in.child_margins	 = {0.0f, pad_x, 0.0f, pad_x};
			cell_in.child_clip_mode	 = ui::clip_mode_e::cpu_rect;

			if (label == nullptr || label[0] == '\0')
				return cell;

			const ui::widget_id_t text = ui.allocate_widget();
			ui.set_widget_debug_name(text, "data_table_header_label");
			tree.attach(cell, text);
			tree.draw_order(text) = tree.draw_order(parent) + 1;

			ui::layout_in_t& text_in = tree.in(text);
			text_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			text_in.pos_value.y		 = 0.5f;
			text_in.anchor_y		 = ui::anchor_e::center;

			ui.set_widget_text(text, label);

			ui.get_paint().set_text(text,
									ui.widget_text(text),
									ui.widget_text_len(text),
									{
										.font		 = theme.font_title_bold,
										.color		 = theme.color_text0,
										.point_size	 = theme.text_default_px_size,
										.spacing	 = 0,
										.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
									});

			return cell;
		}
	}

	void editor_widget_data_table_editor_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "data_table_editor");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		root_in.pos_mode_y		 = ui::pos_mode_e::flow;
		root_in.pos_value		 = vec2f_t::zero;
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value		 = {1.0f, 1.0f};
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;
		root_in.child_margins	 = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};

		ui.set_pre_layout_tick(_root, on_pre_layout_tick, this);

		_fold.init(ui, _root, {.label = "Data Table", .icon = ICON_FRAME, .folded = false});
		tree.set_visible(_fold.get_root(), false, false);

		const ui::widget_id_t body	= _fold.get_body();
		tree.in(body).child_spacing = 0.0f;

		_toolbar_row = ui.allocate_widget();
		ui.set_widget_debug_name(_toolbar_row, "data_table_toolbar");
		tree.attach(body, _toolbar_row);

		ui::layout_in_t& toolbar_in = tree.in(_toolbar_row);
		toolbar_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		toolbar_in.size_mode_y		= ui::axis_mode_e::fixed;
		toolbar_in.size_value		= {1.0f, theme.item_area_height + 4.0f};
		toolbar_in.flow				= ui::flow_e::row;
		toolbar_in.child_spacing	= theme.item_spacing;
		toolbar_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		u8* search_field_ptr = reinterpret_cast<u8*>(&_search_text);

		_search_input.init(ui,
						   _toolbar_row,
						   {
							   .field =
								   {
									   .fields = {.data = &search_field_ptr, .size = 1},
									   .type   = editor_input_field_field_type_e::string,
								   },
							   .callbacks =
								   {
									   .edited	  = on_search_edited,
									   .user_data = this,
								   },
							   .placeholder = "Search keys...",
						   });

		ui::layout_in_t& search_in = tree.in(_search_input.get_root());
		search_in.size_mode_x	   = ui::axis_mode_e::fill;
		search_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_value.y	   = 0.5f;
		search_in.anchor_y		   = ui::anchor_e::center;

		_type_filter_dropdown.init(ui,
								   _toolbar_row,
								   {
									   .items		= DATA_TABLE_TYPE_FILTER_ITEMS,
									   .selected	= on_type_filter_get_selected,
									   .pressed		= on_type_filter_selected,
									   .user_data	= this,
									   .item_count	= static_cast<u16>(std::size(DATA_TABLE_TYPE_FILTER_ITEMS)),
									   .width		= editor_dropdown_width_e::fixed,
									   .pos_y		= editor_dropdown_pos_y_e::center,
									   .fixed_width = 92.0f,
								   });

		_actions_row = ui.allocate_widget();
		ui.set_widget_debug_name(_actions_row, "data_table_actions");
		tree.attach(body, _actions_row);

		ui::layout_in_t& actions_in = tree.in(_actions_row);
		actions_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		actions_in.size_mode_y		= ui::axis_mode_e::fixed;
		actions_in.size_value		= {1.0f, theme.action_button_height + theme.margin_vertical * 2.0f};
		actions_in.flow				= ui::flow_e::row;
		actions_in.child_spacing	= theme.item_spacing;
		actions_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		_add_button.init(ui,
						 _actions_row,
						 {
							 .text	 = "Add Entry",
							 .width	 = {.mode = editor_widget_width_e::fill},
							 .height = theme.action_button_height,
							 .style	 = editor_widget_button_style_e::accent_subtle,
						 });

		ui::layout_in_t& add_in = tree.in(_add_button.get_root());
		add_in.size_mode_x		= ui::axis_mode_e::fill;
		add_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		add_in.pos_value.y		= 0.5f;
		add_in.anchor_y			= ui::anchor_e::center;

		ui::listener_bundle_t add_listener = {};
		add_listener.on_click			   = on_add_button_click;
		add_listener.user_data			   = this;
		ui.get_input().set_listener(_add_button.get_root(), add_listener);

		_clear_button.init(ui,
						   _actions_row,
						   {
							   .text   = "Clear All",
							   .width  = {.mode = editor_widget_width_e::fill},
							   .height = theme.action_button_height,
							   .style  = editor_widget_button_style_e::normal,
						   });

		ui::layout_in_t& clear_in = tree.in(_clear_button.get_root());
		clear_in.size_mode_x	  = ui::axis_mode_e::fill;
		clear_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		clear_in.pos_value.y	  = 0.5f;
		clear_in.anchor_y		  = ui::anchor_e::center;

		ui::listener_bundle_t clear_listener = {};
		clear_listener.on_click				 = on_clear_button_click;
		clear_listener.user_data			 = this;
		ui.get_input().set_listener(_clear_button.get_root(), clear_listener);

		_notice_box = editor_misc_widgets_t::make_notice_box(ui, body, "", editor_notice_severity_e::error, "data_table_notice");
		tree.set_visible(_notice_box.root, false, false);

		init_table_header(ui, body);

		_entries_container = ui.allocate_widget();
		ui.set_widget_debug_name(_entries_container, "data_table_entries");
		tree.attach(body, _entries_container);

		ui::layout_in_t& entries_in = tree.in(_entries_container);
		entries_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		entries_in.size_mode_y		= ui::axis_mode_e::sum_children;
		entries_in.size_value		= {1.0f, 1.0f};
		entries_in.flow				= ui::flow_e::column;
		entries_in.child_spacing	= 0.0f;
	}

	void editor_widget_data_table_editor_t::init_table_header(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		_table_header_row = ui.allocate_widget();
		ui.set_widget_debug_name(_table_header_row, "data_table_table_header");
		tree.attach(parent, _table_header_row);

		ui::layout_in_t& header_in = tree.in(_table_header_row);
		header_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		header_in.size_mode_y	   = ui::axis_mode_e::fixed;
		header_in.size_value	   = {1.0f, theme.fold_header_height};
		header_in.flow			   = ui::flow_e::row;
		header_in.child_spacing	   = 0.0f;

		ui.get_paint().set_rect(_table_header_row,
								{
									.fill_color_a	   = theme.color_frame_light,
									.fill_color_b	   = theme.color_frame_light,
									.outline_color	   = theme.color_row_border,
									.outline_thickness = theme.outline_thickness,
								});

		add_header_cell(ui, _table_header_row, "Key", ui::axis_mode_e::parent_relative, DATA_TABLE_KEY_COL_RATIO, theme.margin_horizontal);
		add_column_divider(ui, _table_header_row);
		add_header_cell(ui, _table_header_row, "Type", ui::axis_mode_e::fixed, DATA_TABLE_TYPE_COL_WIDTH, 6.0f);
		add_column_divider(ui, _table_header_row);
		add_header_cell(ui, _table_header_row, "Value", ui::axis_mode_e::fill, 1.0f, theme.margin_horizontal);
		add_column_divider(ui, _table_header_row);
		add_header_cell(ui, _table_header_row, nullptr, ui::axis_mode_e::fixed, DATA_TABLE_REMOVE_COL_WIDTH, 0.0f);
	}

	void editor_widget_data_table_editor_t::uninit()
	{
		clear_edit();
		clear_rows();

		_clear_button.uninit();
		_add_button.uninit();
		_type_filter_dropdown.uninit();
		_search_input.uninit();
		_fold.uninit();
		_ui->deallocate_widget(_root);

		_data_table.entries.resize(0);
		_edit_previous.entries.resize(0);
		_search_text.clear();
		_ui				   = nullptr;
		_data_table_id	   = NULL_SID;
		_root			   = NULL_WIDGET;
		_toolbar_row	   = NULL_WIDGET;
		_table_header_row  = NULL_WIDGET;
		_entries_container = NULL_WIDGET;
		_actions_row	   = NULL_WIDGET;
		_notice_box		   = {};
		_type_filter	   = data_table_value_type_e::invalid;
		_edit_active	   = false;
		_rows_dirty		   = false;
	}

	void editor_widget_data_table_editor_t::set_data_table(sid_t data_table_id)
	{
		clear_edit();
		clear_rows();
		_data_table.entries.resize(0);
		_data_table_id = NULL_SID;
		_rows_dirty	   = false;

		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(data_table_id);

		if (asset == nullptr || asset->descriptor != "data_table"_hs || asset->embedded_source.empty())
		{
			_ui->get_tree().set_visible(_fold.get_root(), false, false);
			return;
		}

		const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);

		if (parsed.is_discarded() || !parsed.is_object())
		{
			_ui->get_tree().set_visible(_fold.get_root(), false, false);
			return;
		}

		data_table_def_t loaded = {};

		try
		{
			parsed.get_to(loaded);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to parse data table {0}: {1}", data_table_id, error.what());
			_ui->get_tree().set_visible(_fold.get_root(), false, false);
			return;
		}

		const string_t asset_name = file_system_t::get_filename_from_path(asset->runtime.relative_path);
		string_t	   title	  = "Data Table";

		if (!asset_name.empty())
		{
			title += " - ";
			title += asset_name;
		}

		_fold.set_text(title.c_str());

		_data_table_id = data_table_id;
		_data_table	   = std::move(loaded);

		refresh_display();
	}

	void editor_widget_data_table_editor_t::refresh_display()
	{
		if (_data_table_id == NULL_SID)
		{
			_ui->get_tree().set_visible(_fold.get_root(), false, false);
			return;
		}

		_ui->get_tree().set_visible(_fold.get_root(), true, false);
		refresh_validation_notice();
		rebuild_rows();
	}

	void editor_widget_data_table_editor_t::rebuild_rows()
	{
		clear_rows();
		_rows_dirty = false;

		if (_data_table_id == NULL_SID)
			return;

		ui::layout_tree_t&	  tree	= _ui->get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		const editor_widget_callbacks_t edit_callbacks{
			.edit_begin		= on_entry_edit_begin,
			.edited			= on_entry_edited,
			.edit_submitted = on_entry_edit_submitted,
			.user_data		= this,
		};

		_rows.reserve(_data_table.entries.size());

		for (size_t i = 0; i < _data_table.entries.size(); ++i)
		{
			data_table_entry_def_t& entry = _data_table.entries[i];

			if (!matches_filter(entry))
				continue;

			row_widgets_t* row = new row_widgets_t();
			row->owner		   = this;
			row->entry_index   = i;
			row->root		   = _ui->allocate_widget();
			_ui->set_widget_debug_name(row->root, "data_table_entry_row");
			tree.attach(_entries_container, row->root);

			ui::layout_in_t& row_in = tree.in(row->root);
			row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			row_in.size_mode_y		= ui::axis_mode_e::fixed;
			row_in.size_value		= {1.0f, theme.item_area_height};
			row_in.flow				= ui::flow_e::row;
			row_in.child_spacing	= 0.0f;

			const ui::widget_id_t key_cell = _ui->allocate_widget();
			_ui->set_widget_debug_name(key_cell, "data_table_key_cell");
			tree.attach(row->root, key_cell);

			ui::layout_in_t& key_cell_in = tree.in(key_cell);
			key_cell_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
			key_cell_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
			key_cell_in.size_value		 = {DATA_TABLE_KEY_COL_RATIO, 1.0f};
			key_cell_in.flow			 = ui::flow_e::row;
			key_cell_in.child_margins	 = {0.0f, 6.0f, 0.0f, theme.margin_horizontal};

			u8* key_ptr	   = reinterpret_cast<u8*>(&entry.key);
			row->key_input = new editor_input_field_t();

			row->key_input->init(*_ui,
								 key_cell,
								 {
									 .field =
										 {
											 .fields = {.data = &key_ptr, .size = 1},
											 .type	 = editor_input_field_field_type_e::string,
										 },
									 .callbacks	  = edit_callbacks,
									 .placeholder = "key",
								 });

			ui::layout_in_t& key_in = tree.in(row->key_input->get_root());
			key_in.size_mode_x		= ui::axis_mode_e::fill;
			key_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			key_in.pos_value.y		= 0.5f;
			key_in.anchor_y			= ui::anchor_e::center;

			add_column_divider(*_ui, row->root);

			const ui::widget_id_t type_cell = _ui->allocate_widget();
			_ui->set_widget_debug_name(type_cell, "data_table_type_cell");
			tree.attach(row->root, type_cell);

			ui::layout_in_t& type_cell_in = tree.in(type_cell);
			type_cell_in.size_mode_x	  = ui::axis_mode_e::fixed;
			type_cell_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
			type_cell_in.size_value		  = {DATA_TABLE_TYPE_COL_WIDTH, 1.0f};
			type_cell_in.flow			  = ui::flow_e::row;
			type_cell_in.child_margins	  = {0.0f, 4.0f, 0.0f, 4.0f};

			row->type_dropdown = new editor_dropdown_t();

			row->type_dropdown->init(*_ui,
									 type_cell,
									 {
										 .items		 = DATA_TABLE_ENTRY_TYPE_ITEMS,
										 .selected	 = on_row_type_get_selected,
										 .pressed	 = on_row_type_selected,
										 .user_data	 = row,
										 .item_count = static_cast<u16>(std::size(DATA_TABLE_ENTRY_TYPE_ITEMS)),
										 .width		 = editor_dropdown_width_e::parent_relative,
										 .pos_y		 = editor_dropdown_pos_y_e::center,
									 });

			add_column_divider(*_ui, row->root);

			const ui::widget_id_t value_cell = _ui->allocate_widget();
			_ui->set_widget_debug_name(value_cell, "data_table_value_cell");
			tree.attach(row->root, value_cell);

			ui::layout_in_t& value_cell_in = tree.in(value_cell);
			value_cell_in.size_mode_x	   = ui::axis_mode_e::fill;
			value_cell_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
			value_cell_in.size_value	   = {1.0f, 1.0f};
			value_cell_in.flow			   = ui::flow_e::row;
			value_cell_in.child_spacing	   = theme.item_spacing;
			value_cell_in.child_margins	   = {0.0f, 6.0f, 0.0f, 6.0f};

			switch (entry.type)
			{
			case data_table_value_type_e::string: {
				u8* value_ptr	 = reinterpret_cast<u8*>(&entry.string_value);
				row->value_input = new editor_input_field_t();

				row->value_input->init(*_ui,
									   value_cell,
									   {
										   .field =
											   {
												   .fields = {.data = &value_ptr, .size = 1},
												   .type   = editor_input_field_field_type_e::string,
											   },
										   .callbacks	= edit_callbacks,
										   .placeholder = "Value",
									   });

				ui::layout_in_t& input_in = tree.in(row->value_input->get_root());
				input_in.size_mode_x	  = ui::axis_mode_e::fill;
				input_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				input_in.pos_value.y	  = 0.5f;
				input_in.anchor_y		  = ui::anchor_e::center;
				break;
			}
			case data_table_value_type_e::int32: {
				u8* value_ptr	 = reinterpret_cast<u8*>(&entry.int_value);
				row->value_input = new editor_input_field_t();

				row->value_input->init(*_ui,
									   value_cell,
									   {
										   .field =
											   {
												   .fields	   = {.data = &value_ptr, .size = 1},
												   .field_size = sizeof(i32),
												   .type	   = editor_input_field_field_type_e::pod_number,
											   },
										   .callbacks	= edit_callbacks,
										   .placeholder = "0",
										   .increment	= 1.0f,
										   .min_value	= -1.0f,
										   .is_integer	= true,
										   .is_clamped	= false,
									   });

				ui::layout_in_t& input_in = tree.in(row->value_input->get_root());
				input_in.size_mode_x	  = ui::axis_mode_e::fill;
				input_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				input_in.pos_value.y	  = 0.5f;
				input_in.anchor_y		  = ui::anchor_e::center;
				break;
			}
			case data_table_value_type_e::float32: {
				u8* value_ptr	 = reinterpret_cast<u8*>(&entry.float_value);
				row->value_input = new editor_input_field_t();

				row->value_input->init(*_ui,
									   value_cell,
									   {
										   .field =
											   {
												   .fields	   = {.data = &value_ptr, .size = 1},
												   .field_size = sizeof(f32),
												   .type	   = editor_input_field_field_type_e::pod_number,
											   },
										   .callbacks	= edit_callbacks,
										   .placeholder = "0.0",
										   .increment	= 0.05f,
									   });

				ui::layout_in_t& input_in = tree.in(row->value_input->get_root());
				input_in.size_mode_x	  = ui::axis_mode_e::fill;
				input_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				input_in.pos_value.y	  = 0.5f;
				input_in.anchor_y		  = ui::anchor_e::center;
				break;
			}
			case data_table_value_type_e::boolean: {
				u8* value_ptr		= reinterpret_cast<u8*>(&entry.bool_value);
				row->value_checkbox = new editor_checkbox_t();

				row->value_checkbox->init(*_ui,
										  value_cell,
										  {
											  .field	 = {.fields = {.data = &value_ptr, .size = 1}, .field_size = sizeof(bool)},
											  .callbacks = edit_callbacks,
										  });

				ui::layout_in_t& cb_in = tree.in(row->value_checkbox->get_root());
				cb_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
				cb_in.pos_value.y	   = 0.5f;
				cb_in.anchor_y		   = ui::anchor_e::center;
				break;
			}
			case data_table_value_type_e::color: {
				f32* value_ptr	 = &entry.vec4_value.x;
				row->value_color = new editor_color_field_t();

				row->value_color->init(*_ui,
									   value_cell,
									   {
										   .field	  = {.float4_fields = {.data = &value_ptr, .size = 1}},
										   .width	  = {.mode = editor_widget_width_e::fill},
										   .callbacks = edit_callbacks,
									   });

				ui::layout_in_t& color_in = tree.in(row->value_color->get_root());
				color_in.size_mode_x	  = ui::axis_mode_e::fill;
				color_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				color_in.pos_value.y	  = 0.5f;
				color_in.anchor_y		  = ui::anchor_e::center;
				break;
			}
			case data_table_value_type_e::vec2: {
				vec2f_t* value_ptr = &entry.vec2_value;
				row->value_vec2	   = new editor_vec2_field_t();

				row->value_vec2->init(*_ui,
									  value_cell,
									  {
										  .width	 = {.mode = editor_widget_width_e::fill},
										  .field	 = {.fields = {.data = &value_ptr, .size = 1}},
										  .callbacks = edit_callbacks,
									  });

				ui::layout_in_t& vec2_in = tree.in(row->value_vec2->get_root());
				vec2_in.size_mode_x		 = ui::axis_mode_e::fill;
				vec2_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
				vec2_in.pos_value.y		 = 0.5f;
				vec2_in.anchor_y		 = ui::anchor_e::center;
				break;
			}
			case data_table_value_type_e::vec4: {
				vec4f_t* value_ptr = &entry.vec4_value;
				row->value_vec4	   = new editor_vec4_field_t();

				row->value_vec4->init(*_ui,
									  value_cell,
									  {
										  .width	 = {.mode = editor_widget_width_e::fill},
										  .field	 = {.fields = {.data = &value_ptr, .size = 1}},
										  .callbacks = edit_callbacks,
									  });

				ui::layout_in_t& vec4_in = tree.in(row->value_vec4->get_root());
				vec4_in.size_mode_x		 = ui::axis_mode_e::fill;
				vec4_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
				vec4_in.pos_value.y		 = 0.5f;
				vec4_in.anchor_y		 = ui::anchor_e::center;
				break;
			}
			case data_table_value_type_e::resource: {
				u64* value_ptr		= reinterpret_cast<u64*>(&entry.resource_handle);
				row->value_resource = new editor_widget_reference_t();

				row->value_resource->init(*_ui,
										  value_cell,
										  {
											  .callbacks			   = edit_callbacks,
											  .fields				   = {.data = &value_ptr, .size = 1},
											  .type					   = editor_widget_reference_type_e::asset,
											  .allow_any_resource_type = true,
										  });

				ui::layout_in_t& ref_in = tree.in(row->value_resource->get_root());
				ref_in.size_mode_x		= ui::axis_mode_e::fill;
				ref_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
				ref_in.pos_value.y		= 0.5f;
				ref_in.anchor_y			= ui::anchor_e::center;
				break;
			}
			default:
				break;
			}

			add_column_divider(*_ui, row->root);

			const ui::widget_id_t remove_cell = _ui->allocate_widget();
			_ui->set_widget_debug_name(remove_cell, "data_table_remove_cell");
			tree.attach(row->root, remove_cell);

			ui::layout_in_t& remove_cell_in = tree.in(remove_cell);
			remove_cell_in.size_mode_x		= ui::axis_mode_e::fixed;
			remove_cell_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			remove_cell_in.size_value		= {DATA_TABLE_REMOVE_COL_WIDTH, 1.0f};

			row->remove_button = new editor_icon_button_t();

			row->remove_button->init(*_ui,
									 remove_cell,
									 {
										 .icon		 = ICON_CROSS,
										 .tooltip	 = "Remove entry",
										 .on_clicked = on_row_remove_clicked,
										 .user_data	 = row,
										 .size		 = theme.item_height,
										 .icon_size	 = theme.text_small_px_size,
										 .style		 = editor_icon_button_style_e::toolbar,
									 });

			ui::layout_in_t& remove_in = tree.in(row->remove_button->get_root());
			remove_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
			remove_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
			remove_in.pos_value		   = {0.5f, 0.5f};
			remove_in.anchor_x		   = ui::anchor_e::center;
			remove_in.anchor_y		   = ui::anchor_e::center;

			_rows.push_back(row);
		}

		editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, _entries_container);
	}

	void editor_widget_data_table_editor_t::clear_rows()
	{
		for (row_widgets_t* row : _rows)
		{
			if (row->value_input != nullptr)
			{
				row->value_input->uninit();
				delete row->value_input;
			}

			if (row->value_checkbox != nullptr)
			{
				row->value_checkbox->uninit();
				delete row->value_checkbox;
			}

			if (row->value_color != nullptr)
			{
				row->value_color->uninit();
				delete row->value_color;
			}

			if (row->value_vec2 != nullptr)
			{
				row->value_vec2->uninit();
				delete row->value_vec2;
			}

			if (row->value_vec4 != nullptr)
			{
				row->value_vec4->uninit();
				delete row->value_vec4;
			}

			if (row->value_resource != nullptr)
			{
				row->value_resource->uninit();
				delete row->value_resource;
			}

			row->remove_button->uninit();
			delete row->remove_button;

			row->type_dropdown->uninit();
			delete row->type_dropdown;

			row->key_input->uninit();
			delete row->key_input;

			_ui->deallocate_widget(row->root);
			delete row;
		}

		_rows.resize(0);
	}

	void editor_widget_data_table_editor_t::refresh_validation_notice()
	{
		string_t error_message = {};

		for (size_t i = 0; i < _data_table.entries.size(); ++i)
		{
			const data_table_entry_def_t& entry = _data_table.entries[i];

			if (entry.key.empty())
			{
				error_message = "One or more entries have an empty key.";
				break;
			}

			const sid_t key_hash = hashing_t::to_sid(entry.key);

			for (size_t j = 0; j < i; ++j)
			{
				if (hashing_t::to_sid(_data_table.entries[j].key) == key_hash)
				{
					error_message = "Duplicate key: '";
					error_message += entry.key;
					error_message += "'";
					break;
				}
			}

			if (!error_message.empty())
				break;

			if (entry.type == data_table_value_type_e::resource && entry.resource_handle == _data_table_id)
			{
				error_message = "Entry '";
				error_message += entry.key;
				error_message += "' cannot reference this data table itself.";
				break;
			}
		}

		if (error_message.empty())
		{
			_ui->get_tree().set_visible(_notice_box.root, false, false);
			return;
		}

		editor_misc_widgets_t::set_notice_box_text(*_ui, _notice_box, error_message.c_str());
		_ui->get_tree().set_visible(_notice_box.root, true, false);
	}

	void editor_widget_data_table_editor_t::sync_resource_types()
	{
		const editor_asset_manager_t& assets = editor_asset_manager_t::get();

		for (data_table_entry_def_t& entry : _data_table.entries)
		{
			if (entry.type != data_table_value_type_e::resource)
				continue;

			if (entry.resource_handle == NULL_RESOURCE_HANDLE)
			{
				entry.resource_type = resource_type_e::invalid;
				continue;
			}

			const editor_asset_t* asset = assets.find_asset(entry.resource_handle);
			entry.resource_type			= asset != nullptr ? resource_type_from_editor_asset_descriptor(asset->descriptor) : resource_type_e::invalid;
		}
	}

	void editor_widget_data_table_editor_t::begin_edit()
	{
		clear_edit();
		_edit_previous = _data_table;
		_edit_active   = true;
	}

	void editor_widget_data_table_editor_t::submit_edit()
	{
		if (!_edit_active)
			return;

		sync_resource_types();
		editor_command_data_table_edit_t::edit(_data_table_id, _edit_previous, _data_table);
		clear_edit();
		refresh_validation_notice();
	}

	void editor_widget_data_table_editor_t::clear_edit()
	{
		_edit_previous.entries.resize(0);
		_edit_active = false;
	}

	void editor_widget_data_table_editor_t::add_entry()
	{
		if (_data_table_id == NULL_SID)
			return;

		const data_table_def_t previous = _data_table;

		u32		 suffix = static_cast<u32>(_data_table.entries.size()) + 1;
		string_t key	= {};

		for (;;)
		{
			char buffer[32] = {};
			std::snprintf(buffer, sizeof(buffer), "key_%u", suffix);
			key					 = buffer;
			const sid_t key_hash = hashing_t::to_sid(key);

			const auto it = std::find_if(_data_table.entries.begin(), _data_table.entries.end(), [&](const data_table_entry_def_t& entry) { return hashing_t::to_sid(entry.key) == key_hash; });

			if (it == _data_table.entries.end())
				break;

			++suffix;
		}

		data_table_entry_def_t entry = {};
		entry.key					 = std::move(key);
		entry.type					 = _type_filter != data_table_value_type_e::invalid ? _type_filter : data_table_value_type_e::string;

		if (entry.type == data_table_value_type_e::color)
			entry.vec4_value = {1.0f, 1.0f, 1.0f, 1.0f};

		_data_table.entries.push_back(std::move(entry));

		editor_command_data_table_edit_t::edit(_data_table_id, previous, _data_table);
		refresh_validation_notice();
		_rows_dirty = true;
	}

	void editor_widget_data_table_editor_t::clear_all()
	{
		if (_data_table_id == NULL_SID || _data_table.entries.empty())
			return;

		const data_table_def_t previous = _data_table;
		_data_table.entries.resize(0);

		editor_command_data_table_edit_t::edit(_data_table_id, previous, _data_table);
		refresh_validation_notice();
		_rows_dirty = true;
	}

	void editor_widget_data_table_editor_t::remove_entry(size_t entry_index)
	{
		if (_data_table_id == NULL_SID || entry_index >= _data_table.entries.size())
			return;

		const data_table_def_t previous = _data_table;
		_data_table.entries.erase(_data_table.entries.begin() + static_cast<std::ptrdiff_t>(entry_index));

		editor_command_data_table_edit_t::edit(_data_table_id, previous, _data_table);
		refresh_validation_notice();
		_rows_dirty = true;
	}

	void editor_widget_data_table_editor_t::change_entry_type(size_t entry_index, data_table_value_type_e new_type)
	{
		if (_data_table_id == NULL_SID || entry_index >= _data_table.entries.size())
			return;

		if (_data_table.entries[entry_index].type == new_type)
			return;

		const data_table_def_t	previous = _data_table;
		data_table_entry_def_t& entry	 = _data_table.entries[entry_index];
		const string_t			key		 = entry.key;

		entry	   = {};
		entry.key  = key;
		entry.type = new_type;

		if (new_type == data_table_value_type_e::color)
			entry.vec4_value = {1.0f, 1.0f, 1.0f, 1.0f};

		editor_command_data_table_edit_t::edit(_data_table_id, previous, _data_table);
		refresh_validation_notice();
		_rows_dirty = true;
	}

	bool editor_widget_data_table_editor_t::matches_filter(const data_table_entry_def_t& entry) const
	{
		if (_type_filter != data_table_value_type_e::invalid && entry.type != _type_filter)
			return false;

		if (!_search_text.empty() && !string_util::contains_case_insensitive(entry.key.c_str(), entry.key.size(), _search_text.c_str(), _search_text.size()))
			return false;

		return true;
	}

	void editor_widget_data_table_editor_t::on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_data_table_editor_t& editor = *static_cast<editor_widget_data_table_editor_t*>(user_data);

		if (editor._rows_dirty)
			editor.rebuild_rows();
	}

	void editor_widget_data_table_editor_t::on_search_edited(void* user_data)
	{
		static_cast<editor_widget_data_table_editor_t*>(user_data)->_rows_dirty = true;
	}

	void editor_widget_data_table_editor_t::on_type_filter_selected(u16 value, void* user_data)
	{
		editor_widget_data_table_editor_t& editor = *static_cast<editor_widget_data_table_editor_t*>(user_data);
		editor._type_filter						  = static_cast<data_table_value_type_e>(value);
		editor._rows_dirty						  = true;
	}

	u16 editor_widget_data_table_editor_t::on_type_filter_get_selected(void* user_data)
	{
		return static_cast<u16>(static_cast<const editor_widget_data_table_editor_t*>(user_data)->_type_filter);
	}

	void editor_widget_data_table_editor_t::on_add_button_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		static_cast<editor_widget_data_table_editor_t*>(user_data)->add_entry();
	}

	void editor_widget_data_table_editor_t::on_clear_button_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		static_cast<editor_widget_data_table_editor_t*>(user_data)->clear_all();
	}

	void editor_widget_data_table_editor_t::on_entry_edit_begin(void* user_data)
	{
		static_cast<editor_widget_data_table_editor_t*>(user_data)->begin_edit();
	}

	void editor_widget_data_table_editor_t::on_entry_edited(void* user_data)
	{
	}

	void editor_widget_data_table_editor_t::on_entry_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_data_table_editor_t*>(user_data)->submit_edit();
	}

	void editor_widget_data_table_editor_t::on_row_type_selected(u16 value, void* user_data)
	{
		row_widgets_t& row = *static_cast<row_widgets_t*>(user_data);
		row.owner->change_entry_type(row.entry_index, static_cast<data_table_value_type_e>(value));
	}

	u16 editor_widget_data_table_editor_t::on_row_type_get_selected(void* user_data)
	{
		const row_widgets_t& row = *static_cast<const row_widgets_t*>(user_data);

		if (row.entry_index >= row.owner->_data_table.entries.size())
			return static_cast<u16>(data_table_value_type_e::string);

		return static_cast<u16>(row.owner->_data_table.entries[row.entry_index].type);
	}

	void editor_widget_data_table_editor_t::on_row_remove_clicked(bool toggled, void* user_data)
	{
		row_widgets_t& row = *static_cast<row_widgets_t*>(user_data);
		row.owner->remove_entry(row.entry_index);
	}
}
