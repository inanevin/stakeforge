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
#include "editor_panel_log.hpp"
#include "editor_log_store.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include <sfg/core/data/frame_string.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define EDITOR_LOG_AUTO_SCROLL_SLOP		1.0f
#define EDITOR_LOG_ROW_PADDING_Y		3.0f
#define EDITOR_LOG_FILTER_BUTTON_HEIGHT 24.0f
#define EDITOR_LOG_SOURCE_SLOT_WIDTH	36.0f
#define EDITOR_LOG_COPIED_FEEDBACK_SECS 2.0f
#define EDITOR_LOG_TIME_TEXT_LENGTH		8

	namespace
	{
		const editor_dropdown_item_t LOG_SOURCE_ITEMS[] = {
			{
				.text  = "All",
				.value = static_cast<u16>(log_source_filter_e::all),
			},
			{
				.text  = "Engine",
				.value = static_cast<u16>(log_source_filter_e::engine),
			},
			{
				.text  = "Game",
				.value = static_cast<u16>(log_source_filter_e::game),
			},
		};

		struct log_filter_spec_t
		{
			const char* icon	= nullptr;
			const char* tooltip = nullptr;
			u8			flag	= 0;
		};

		const log_filter_spec_t LOG_FILTER_SPECS[4] = {
			{
				.icon	 = ICON_ERROR,
				.tooltip = "Errors",
				.flag	 = log_level_filter_err,
			},
			{
				.icon	 = ICON_WARN,
				.tooltip = "Warnings",
				.flag	 = log_level_filter_warn,
			},
			{
				.icon	 = ICON_INFO,
				.tooltip = "Info",
				.flag	 = log_level_filter_info,
			},
			{
				.icon	 = ICON_TRACE,
				.tooltip = "Trace",
				.flag	 = log_level_filter_trace,
			},
		};

		const char* log_source_filter_to_string(log_source_filter_e filter)
		{
			switch (filter)
			{
			case log_source_filter_e::all:
				return "all";
			case log_source_filter_e::engine:
				return "engine";
			case log_source_filter_e::game:
				return "game";
			}

			return "all";
		}

		log_source_filter_e log_source_filter_from_string(const char* value)
		{
			const sid_t id = TO_SID(value);

			if (id == TO_SID("engine") || id == TO_SID("editor"))
				return log_source_filter_e::engine;

			if (id == TO_SID("game"))
				return log_source_filter_e::game;

			return log_source_filter_e::all;
		}

		u8 log_level_to_filter_flag(log_level_e level)
		{
			switch (level)
			{
			case log_level_e::error:
				return log_level_filter_err;
			case log_level_e::warning:
				return log_level_filter_warn;
			case log_level_e::trace:
				return log_level_filter_trace;
			case log_level_e::info:
			case log_level_e::progress:
				return log_level_filter_info;
			}

			return log_level_filter_info;
		}

		u32 log_level_to_filter_index(log_level_e level)
		{
			switch (level)
			{
			case log_level_e::error:
				return 0;
			case log_level_e::warning:
				return 1;
			case log_level_e::info:
			case log_level_e::progress:
				return 2;
			case log_level_e::trace:
				return 3;
			}

			return 2;
		}

		const char* log_level_to_icon(log_level_e level)
		{
			switch (level)
			{
			case log_level_e::error:
				return ICON_ERROR;
			case log_level_e::warning:
				return ICON_WARN;
			case log_level_e::trace:
				return ICON_TRACE;
			case log_level_e::info:
			case log_level_e::progress:
				return ICON_INFO;
			}

			return ICON_INFO;
		}

		vec4f_t log_level_to_icon_color(log_level_e level, const editor_theme_t& theme)
		{
			switch (level)
			{
			case log_level_e::error:
				return theme.color_accent_err;
			case log_level_e::warning:
				return theme.color_accent_warn;
			case log_level_e::trace:
				return theme.color_accent1;
			case log_level_e::info:
			case log_level_e::progress:
				return theme.color_text0;
			}

			return theme.color_text0;
		}

		vec4f_t log_level_to_message_color(log_level_e level, const editor_theme_t& theme)
		{
			switch (level)
			{
			case log_level_e::error:
				return theme.color_accent_err_light;
			case log_level_e::warning:
				return theme.color_accent_warn;
			case log_level_e::trace:
				return theme.color_accent1_light;
			case log_level_e::info:
			case log_level_e::progress:
				return theme.color_text0;
			}

			return theme.color_text0;
		}

		void get_filter_active_colors(u8 spec_index, const editor_theme_t& theme, vec4f_t& out_fill, vec4f_t& out_outline, vec4f_t& out_hover, vec4f_t& out_icon, vec4f_t& out_text)
		{
			switch (spec_index)
			{
			case 0:
				out_fill	= {theme.color_accent_err.x, theme.color_accent_err.y, theme.color_accent_err.z, 0.14f};
				out_outline = {theme.color_accent_err.x, theme.color_accent_err.y, theme.color_accent_err.z, 0.48f};
				out_hover	= {theme.color_accent_err.x, theme.color_accent_err.y, theme.color_accent_err.z, 0.24f};
				out_icon	= theme.color_accent_err;
				out_text	= theme.color_accent_err_light;
				return;
			case 1:
				out_fill	= {theme.color_accent_warn.x, theme.color_accent_warn.y, theme.color_accent_warn.z, 0.12f};
				out_outline = {theme.color_accent_warn.x, theme.color_accent_warn.y, theme.color_accent_warn.z, 0.45f};
				out_hover	= {theme.color_accent_warn.x, theme.color_accent_warn.y, theme.color_accent_warn.z, 0.22f};
				out_icon	= theme.color_accent_warn;
				out_text	= theme.color_accent_warn;
				return;
			case 2:
				out_fill	= {theme.color_text0.x, theme.color_text0.y, theme.color_text0.z, 0.08f};
				out_outline = theme.color_panel_light2;
				out_hover	= {theme.color_text0.x, theme.color_text0.y, theme.color_text0.z, 0.14f};
				out_icon	= theme.color_text0;
				out_text	= theme.color_text0;
				return;
			case 3:
				out_fill	= {theme.color_accent1.x, theme.color_accent1.y, theme.color_accent1.z, 0.12f};
				out_outline = {theme.color_accent1.x, theme.color_accent1.y, theme.color_accent1.z, 0.44f};
				out_hover	= {theme.color_accent1.x, theme.color_accent1.y, theme.color_accent1.z, 0.22f};
				out_icon	= theme.color_accent1;
				out_text	= theme.color_accent1;
				return;
			}

			out_fill	= theme.color_frame_light;
			out_outline = theme.color_outline_light;
			out_hover	= theme.color_panel_light;
			out_icon	= theme.color_text0;
			out_text	= theme.color_text0;
		}
	}

	editor_panel_log_t::editor_panel_log_t()
	{
		set_type(EDITOR_PANEL_TYPE_LOG);
		refresh_title();
		set_icon(ICON_PEN);
	}

	void editor_panel_log_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);

		ui::layout_tree_t&	  tree		 = ui.get_tree();
		ui::paint_layer_t&	  paint		 = ui.get_paint();
		const editor_theme_t& theme		 = editor_theme_t::get();
		const f32			  bar_height = theme.action_button_height + theme.margin_vertical * 2.0f;

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;
		root_in.child_margins	 = vec4f_t::zero;

		_top_row = ui.allocate_widget();
		ui.set_widget_debug_name(_top_row, "log_top_row");
		tree.attach(_root, _top_row);

		ui::layout_in_t& top_in = tree.in(_top_row);
		top_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		top_in.size_mode_y		= ui::axis_mode_e::fixed;
		top_in.size_value		= {1.0f, bar_height};
		top_in.flow				= ui::flow_e::row;
		top_in.child_spacing	= theme.item_spacing;
		top_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		const ui::vg_rect_paint_t top_rect{
			.fill_color_a = theme.color_frame_light,
			.fill_color_b = theme.color_frame_light,
		};

		paint.set_rect(_top_row, top_rect);

		_top_divider = editor_dividers_t::add_divider_hor(ui, _root, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_top_divider, "log_top_divider");

		_source_dropdown.init(ui,
							  _top_row,
							  {
								  .items	   = LOG_SOURCE_ITEMS,
								  .selected	   = get_selected_source,
								  .pressed	   = on_source_pressed,
								  .user_data   = this,
								  .item_count  = static_cast<u16>(sizeof(LOG_SOURCE_ITEMS) / sizeof(LOG_SOURCE_ITEMS[0])),
								  .width	   = editor_dropdown_width_e::fixed,
								  .pos_y	   = editor_dropdown_pos_y_e::center,
								  .fixed_width = theme.item_width,
							  });

		editor_dividers_t::add_rail_divider(ui, _top_row, "log_toolbar_left_divider");

		u8* search_field = reinterpret_cast<u8*>(&_search_text);

		_search_input.init(ui,
						   _top_row,
						   {
							   .field =
								   {
									   .fields = {.data = &search_field, .size = 1},
									   .type   = editor_input_field_field_type_e::string,
								   },
							   .callbacks	= {.edited = on_search_changed, .user_data = this},
							   .placeholder = "Search logs...",
						   });

		ui::layout_in_t& search_in = tree.in(_search_input.get_root());
		search_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		search_in.pos_value.y	   = 0.5f;
		search_in.anchor_y		   = ui::anchor_e::center;
		search_in.size_mode_x	   = ui::axis_mode_e::fill;
		search_in.size_mode_y	   = ui::axis_mode_e::fixed;
		search_in.size_value	   = {1.0f, theme.item_height};

		const u32 top_order = tree.draw_order(_top_row);

		for (u32 i = 0; i < FILTER_BUTTON_COUNT; ++i)
		{
			log_filter_button_t& button = _filter_buttons[i];
			button.panel				= this;
			button.flag					= LOG_FILTER_SPECS[i].flag;
			button.spec_index			= static_cast<u8>(i);
			button.count				= UINT32_MAX;

			button.root = ui.allocate_widget();
			ui.set_widget_debug_name(button.root, "log_filter_button");
			tree.attach(_top_row, button.root);

			ui::layout_in_t& btn_in = tree.in(button.root);
			btn_in.flags			= ui::wf_visible | ui::wf_input;
			btn_in.size_mode_x		= ui::axis_mode_e::sum_children;
			btn_in.size_mode_y		= ui::axis_mode_e::fixed;
			btn_in.size_value		= {0.0f, EDITOR_LOG_FILTER_BUTTON_HEIGHT};
			btn_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			btn_in.pos_value.y		= 0.5f;
			btn_in.anchor_y			= ui::anchor_e::center;
			btn_in.flow				= ui::flow_e::row;
			btn_in.child_spacing	= 5.0f;
			btn_in.child_margins	= {0.0f, 8.0f, 0.0f, 7.0f};

			ui.get_input().set_listener(button.root, {.on_click = on_filter_clicked, .user_data = &button});

			const editor_tooltip_desc_t tooltip{.text = LOG_FILTER_SPECS[i].tooltip};
			editor_tooltip_controller_t::find(ui)->set_tooltip(button.root, tooltip);

			button.icon = ui.allocate_widget();
			ui.set_widget_debug_name(button.icon, "log_filter_button_icon");
			tree.attach(button.root, button.icon);
			tree.draw_order(button.icon) = top_order + 1;

			ui::layout_in_t& icon_in = tree.in(button.icon);
			icon_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			icon_in.pos_value.y		 = 0.5f;
			icon_in.anchor_y		 = ui::anchor_e::center;
			ui.set_widget_text(button.icon, LOG_FILTER_SPECS[i].icon);

			button.count_label = ui.allocate_widget();
			ui.set_widget_debug_name(button.count_label, "log_filter_button_count");
			tree.attach(button.root, button.count_label);
			tree.draw_order(button.count_label) = top_order + 1;

			ui::layout_in_t& count_in = tree.in(button.count_label);
			count_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			count_in.pos_value.y	  = 0.5f;
			count_in.anchor_y		  = ui::anchor_e::center;

			refresh_filter_button(button, 0);
		}

		editor_dividers_t::add_rail_divider(ui, _top_row, "log_toolbar_right_divider");

		editor_icon_button_config_t clear_config = {};
		clear_config.style						 = editor_icon_button_style_e::rail;
		clear_config.icon						 = ICON_TRASH;
		clear_config.tooltip					 = "Clear";
		clear_config.on_clicked					 = on_clear_pressed;
		clear_config.user_data					 = this;
		clear_config.size						 = EDITOR_LOG_FILTER_BUTTON_HEIGHT;
		clear_config.icon_size					 = theme.text_big_px_size;
		_clear_button.init(ui, _top_row, clear_config);

		_body = ui.allocate_widget();
		ui.set_widget_debug_name(_body, "log_body");
		tree.attach(_root, _body);

		ui::layout_in_t& body_in = tree.in(_body);
		body_in.flags			 = ui::wf_visible | ui::wf_input | ui::wf_scroll_x | ui::wf_scroll_y;
		body_in.child_clip_mode	 = ui::clip_mode_e::scissor_rect;
		body_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		body_in.size_mode_y		 = ui::axis_mode_e::fill;
		body_in.size_value		 = {1.0f, 1.0f};
		body_in.flow			 = ui::flow_e::column;
		body_in.child_spacing	 = 0.0f;
		body_in.child_margins	 = vec4f_t::zero;

		paint.set_rect(_body, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});
		_scrollbar.init(ui, {.target = _body, .axes = editor_scrollbar_axis_xy});

		_body_click_area = ui.allocate_widget();
		ui.set_widget_debug_name(_body_click_area, "log_body_click_area");
		tree.attach(_body, _body_click_area);
		tree.draw_order(_body_click_area) = tree.draw_order(_body) + 1;

		ui::layout_in_t& click_area_in = tree.in(_body_click_area);
		click_area_in.flags			   = ui::wf_visible | ui::wf_input | ui::wf_overlay;
		click_area_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		click_area_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		click_area_in.pos_value		   = vec2f_t::zero;
		click_area_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		click_area_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		click_area_in.size_value	   = {1.0f, 1.0f};
		ui.get_input().set_listener(_body_click_area, {.on_click = on_log_body_clicked, .user_data = this});

		const editor_status_footer_t footer = editor_misc_widgets_t::make_status_footer(ui, _root, "log_footer");
		_footer								= footer.root;
		_footer_count_label					= footer.left_label;
		_footer_status_label				= footer.right_label;

		_copied_feedback_timer = 0.0f;
		refresh_footer_status();

		_rows.init(editor_log_store_t::RECORD_CAPACITY);
		_rows.resize(editor_log_store_t::RECORD_CAPACITY);
		_filter_dirty = true;
		ui.set_pre_layout_tick(_body, on_log_tick, this);
		refresh_rows();
	}

	void editor_panel_log_t::uninit()
	{
		_scrollbar.uninit();

		for (log_filter_button_t& button : _filter_buttons)
		{
			if (button.root != NULL_WIDGET)
				editor_tooltip_controller_t::find(*_ui)->clear_tooltip(button.root);

			button = {};
		}

		_clear_button.uninit();
		_search_input.uninit();
		_source_dropdown.uninit();

		_rows.uninit();
		_revision			   = 0;
		_top_row			   = NULL_WIDGET;
		_top_divider		   = NULL_WIDGET;
		_body				   = NULL_WIDGET;
		_body_click_area	   = NULL_WIDGET;
		_footer				   = NULL_WIDGET;
		_footer_count_label	   = NULL_WIDGET;
		_footer_status_label   = NULL_WIDGET;
		_copied_feedback_timer = 0.0f;
		_filter_dirty		   = true;

		editor_panel_t::uninit();
	}

	void editor_panel_log_t::serialize(nlohmann::json& j) const
	{
		j					  = nlohmann::json::object();
		j["source_type"]	  = log_source_filter_to_string(_source_filter);
		j["log_filter_flags"] = static_cast<u32>(_log_filter_flags);
	}

	void editor_panel_log_t::deserialize(const nlohmann::json& j)
	{
		const string_t source_type = j.value<string_t>("source_type", "all");
		_source_filter			   = log_source_filter_from_string(source_type.c_str());
		_log_filter_flags		   = static_cast<u8>(j.value<u32>("log_filter_flags", static_cast<u32>(log_level_filter_all)));
	}

	void editor_panel_log_t::make_visible(bool visible)
	{
		_is_visible	  = visible;
		_filter_dirty = true;
		editor_panel_t::make_visible(visible);

		if (!visible)
			_source_dropdown.close();
	}

	void editor_panel_log_t::refresh_rows()
	{
		if (!_is_visible)
			return;

		const editor_log_store_t& store			  = editor_log_store_t::get();
		const bool				  history_changed = _revision != store.get_revision();

		if (!history_changed && !_filter_dirty)
			return;

		const bool scroll_to_end								= history_changed && is_scrolled_to_end();
		bool	   visible[editor_log_store_t::RECORD_CAPACITY] = {};
		u32		   level_counts[FILTER_BUTTON_COUNT]			= {};
		u32		   total_for_source								= 0;
		u32		   visible_count								= 0;

		for (u32 i = 0; i < store.get_record_count(); ++i)
		{
			const editor_log_record_t& record = store.get_record(i);
			const char*				   text	  = store.get_text(record);
			const u32				   slot	  = store.get_record_slot(i);
			log_row_t&				   row	  = _rows[slot];

			if (is_source_visible(record))
			{
				++total_for_source;
				++level_counts[log_level_to_filter_index(record.level)];
			}

			const bool changed		  = row.sequence != record.sequence;
			bool	   matches_filter = row.visible;

			if (changed || _filter_dirty)
				matches_filter = is_record_visible(record, text);

			if (!matches_filter)
			{
				row.sequence = record.sequence;
				continue;
			}

			visible[slot]	   = true;
			const bool created = row.root == NULL_WIDGET;

			if (created)
				create_row(row);

			row.row_index = visible_count++;

			if (changed || !row.visible)
				update_row(row, record, text);

			if (!created && (changed || _filter_dirty))
			{
				ui::layout_tree_t& tree = _ui->get_tree();
				tree.attach(_body, row.root);
				tree.draw_order(row.root) = tree.draw_order(_body) + 2;
			}

			set_row_visible(row, true);
		}

		for (u32 i = 0; i < editor_log_store_t::RECORD_CAPACITY; ++i)
		{
			log_row_t& row = _rows[i];

			if (visible[i] || !row.visible)
				continue;

			set_row_visible(row, false);
			_ui->clear_widget_text(row.text);
		}

		for (u32 i = 0; i < FILTER_BUTTON_COUNT; ++i)
			refresh_filter_button(_filter_buttons[i], level_counts[i]);

		refresh_footer_count(visible_count, total_for_source);

		_revision	  = store.get_revision();
		_filter_dirty = false;

		if (scroll_to_end)
			_scrollbar.scroll_to_end_y();
	}

	void editor_panel_log_t::create_row(log_row_t& row)
	{
		ui::ui_context_t&	  ui	= *_ui;
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		row.panel = this;

		row.root = ui.allocate_widget();
		ui.set_widget_debug_name(row.root, "log_row");
		tree.attach(_body, row.root);
		const u32 row_order		  = tree.draw_order(_body) + 2;
		tree.draw_order(row.root) = row_order;

		ui::layout_in_t& row_in = tree.in(row.root);
		row_in.size_mode_x		= ui::axis_mode_e::sum_children;
		row_in.size_mode_y		= ui::axis_mode_e::max_children;
		row_in.flow				= ui::flow_e::row;
		row_in.child_spacing	= 8.0f;
		row_in.child_margins	= {EDITOR_LOG_ROW_PADDING_Y, 10.0f, EDITOR_LOG_ROW_PADDING_Y, 10.0f};
		paint.set_custom(row.root, draw_log_row, &row);
		ui.get_input().set_listener(row.root, {.on_click = on_log_row_clicked, .user_data = &row});

		row.meta = ui.allocate_widget();
		ui.set_widget_debug_name(row.meta, "log_row_meta");
		tree.attach(row.root, row.meta);

		ui::layout_in_t& meta_in = tree.in(row.meta);
		meta_in.size_mode_x		 = ui::axis_mode_e::sum_children;
		meta_in.size_mode_y		 = ui::axis_mode_e::max_children;
		meta_in.flow			 = ui::flow_e::row;
		meta_in.child_spacing	 = 8.0f;

		row.icon = ui.allocate_widget();
		ui.set_widget_debug_name(row.icon, "log_row_icon");
		tree.attach(row.meta, row.icon);
		tree.draw_order(row.icon) = row_order + 1;

		ui::layout_in_t& icon_in = tree.in(row.icon);
		icon_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		icon_in.pos_value.y		 = 0.5f;
		icon_in.anchor_y		 = ui::anchor_e::center;
		paint.set_text(row.icon, nullptr, 0, {.font = theme.font_icons, .color = theme.color_text0, .point_size = theme.icon_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});

		row.timestamp = ui.allocate_widget();
		ui.set_widget_debug_name(row.timestamp, "log_row_timestamp");
		tree.attach(row.meta, row.timestamp);
		tree.draw_order(row.timestamp) = row_order + 1;

		ui::layout_in_t& ts_in = tree.in(row.timestamp);
		ts_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		ts_in.pos_value.y	   = 0.5f;
		ts_in.anchor_y		   = ui::anchor_e::center;
		paint.set_text(row.timestamp, nullptr, 0, {.font = theme.font_default_mono, .color = theme.color_text2, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		row.source_slot = ui.allocate_widget();
		ui.set_widget_debug_name(row.source_slot, "log_row_source_slot");
		tree.attach(row.meta, row.source_slot);

		ui::layout_in_t& source_slot_in = tree.in(row.source_slot);
		source_slot_in.size_mode_x		= ui::axis_mode_e::fixed;
		source_slot_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		source_slot_in.size_value		= {EDITOR_LOG_SOURCE_SLOT_WIDTH, 1.0f};

		row.source_text = ui.allocate_widget();
		ui.set_widget_debug_name(row.source_text, "log_row_source_text");
		tree.attach(row.source_slot, row.source_text);
		tree.draw_order(row.source_text) = row_order + 1;

		ui::layout_in_t& source_text_in = tree.in(row.source_text);
		source_text_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		source_text_in.pos_value.y		= 0.5f;
		source_text_in.anchor_y			= ui::anchor_e::center;
		paint.set_text(row.source_text, nullptr, 0, {.font = theme.font_default_mono, .color = theme.color_text1, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		row.text = ui.allocate_widget();
		ui.set_widget_debug_name(row.text, "log_row_text");
		tree.attach(row.root, row.text);
		tree.draw_order(row.text) = row_order + 1;

		paint.set_text(row.text, nullptr, 0, {.font = theme.font_default_mono, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_panel_log_t::update_row(log_row_t& row, const editor_log_record_t& record, const char* text)
	{
		const std::time_t timestamp	 = static_cast<std::time_t>(record.timestamp);
		std::tm			  local_time = {};
#ifdef SFG_PLATFORM_WINDOWS
		const bool time_valid = localtime_s(&local_time, &timestamp) == 0;
#else
		const bool time_valid = localtime_r(&timestamp, &local_time) != nullptr;
#endif
		char time_buf[EDITOR_LOG_TIME_TEXT_LENGTH + 1] = "--:--:--";

		if (time_valid)
		{
			const size_t written = std::strftime(time_buf, sizeof(time_buf), "%H:%M:%S", &local_time);
			SFG_ASSERT(written == EDITOR_LOG_TIME_TEXT_LENGTH);
		}
		else
			SFG_ERR("failed to convert log timestamp {0}", record.timestamp);

		const editor_theme_t& theme = editor_theme_t::get();
		ui::paint_layer_t&	  paint = _ui->get_paint();

		paint.def(row.icon).text.color = log_level_to_icon_color(record.level, theme);
		paint.def(row.text).text.color = log_level_to_message_color(record.level, theme);
		_ui->set_widget_text(row.icon, log_level_to_icon(record.level));
		_ui->set_widget_text(row.timestamp, time_buf, EDITOR_LOG_TIME_TEXT_LENGTH);

		const bool is_game = record.source == log_source_e::game;

		paint.def(row.source_text).text.color = is_game ? theme.color_button_accent_text : theme.color_text1;
		_ui->set_widget_text(row.source_text, is_game ? "GAME" : "ENG");

		u32 text_size = record.text_size;

		while (text_size > 0 && (text[text_size - 1] == '\n' || text[text_size - 1] == '\r'))
			--text_size;

		if (record.truncated)
		{
			frame_string_t<char> display_text = {};
			display_text.reserve(text_size + 12);
			display_text.append(text, text_size);
			display_text += " [truncated]";
			_ui->set_widget_text(row.text, display_text.c_str(), static_cast<u32>(display_text.size()));
		}
		else
			_ui->set_widget_text(row.text, text, text_size);

		row.level	 = record.level;
		row.source	 = record.source;
		row.sequence = record.sequence;
	}

	void editor_panel_log_t::set_row_visible(log_row_t& row, bool visible)
	{
		if (row.visible == visible)
			return;

		ui::layout_tree_t& tree		   = _ui->get_tree();
		const u16		   child_flags = visible ? ui::wf_visible : 0;
		tree.in(row.root).flags		   = visible ? ui::wf_visible | ui::wf_input : 0;
		tree.in(row.meta).flags		   = child_flags;
		tree.in(row.icon).flags		   = child_flags;
		tree.in(row.timestamp).flags   = child_flags;
		tree.in(row.source_slot).flags = child_flags;
		tree.in(row.source_text).flags = child_flags;
		tree.in(row.text).flags		   = child_flags;
		row.visible					   = visible;
	}

	void editor_panel_log_t::refresh_filter_button(log_filter_button_t& button, u32 count)
	{
		const editor_theme_t& theme	 = editor_theme_t::get();
		ui::paint_layer_t&	  paint	 = _ui->get_paint();
		const bool			  active = (_log_filter_flags & button.flag) != 0;

		vec4f_t fill	= theme.color_frame_light;
		vec4f_t outline = theme.color_panel_light;
		vec4f_t hover	= theme.color_panel_light;
		vec4f_t icon	= theme.color_panel_light2;
		vec4f_t text	= icon;

		if (active)
			get_filter_active_colors(button.spec_index, theme, fill, outline, hover, icon, text);

		const ui::vg_rect_paint_t rect{
			.fill_color_a	   = fill,
			.fill_color_b	   = fill,
			.outline_color	   = outline,
			.rounding		   = theme.item_rounding,
			.outline_thickness = theme.outline_thickness,
		};

		paint.set_rect(button.root, rect);
		paint.set_hover_color(button.root, hover);
		paint.set_press_color(button.root, theme.color_frame);

		paint.set_text(button.icon,
					   _ui->widget_text(button.icon),
					   _ui->widget_text_len(button.icon),
					   {.font = theme.font_icons, .color = icon, .point_size = theme.icon_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});

		if (button.count != count)
		{
			char count_buf[16] = {};
			std::snprintf(count_buf, sizeof(count_buf), "%u", count);
			_ui->set_widget_text(button.count_label, count_buf);
			button.count = count;
		}

		paint.set_text(button.count_label,
					   _ui->widget_text(button.count_label),
					   _ui->widget_text_len(button.count_label),
					   {.font = theme.font_default_mono, .color = text, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_panel_log_t::refresh_footer_count(u32 visible_count, u32 total_count)
	{
		const editor_theme_t&	  theme	  = editor_theme_t::get();
		const editor_log_store_t& store	  = editor_log_store_t::get();
		const u64				  dropped = store.get_dropped_count();
		char					  buf[96] = {};

		if (visible_count == total_count)
		{
			if (dropped > 0)
				std::snprintf(buf, sizeof(buf), total_count == 1 ? "%u log  |  %llu dropped" : "%u logs  |  %llu dropped", total_count, static_cast<unsigned long long>(dropped));
			else
				std::snprintf(buf, sizeof(buf), total_count == 1 ? "%u log" : "%u logs", total_count);
		}
		else
		{
			if (dropped > 0)
				std::snprintf(buf, sizeof(buf), "%u / %u logs  |  %llu dropped", visible_count, total_count, static_cast<unsigned long long>(dropped));
			else
				std::snprintf(buf, sizeof(buf), "%u / %u logs", visible_count, total_count);
		}

		_ui->set_widget_text(_footer_count_label, buf);

		_ui->get_paint().set_text(_footer_count_label,
								  _ui->widget_text(_footer_count_label),
								  _ui->widget_text_len(_footer_count_label),
								  {.font = theme.font_default, .color = theme.color_text2, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_panel_log_t::refresh_footer_status()
	{
		const editor_theme_t& theme	 = editor_theme_t::get();
		const bool			  copied = _copied_feedback_timer > 0.0f;

		_ui->set_widget_text(_footer_status_label, copied ? "Copied to clipboard" : "Click row to copy");

		_ui->get_paint().set_text(_footer_status_label,
								  _ui->widget_text(_footer_status_label),
								  _ui->widget_text_len(_footer_status_label),
								  {.font = theme.font_default, .color = copied ? theme.color_accent1 : theme.color_text2, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_panel_log_t::copy_row_text(const log_row_t& row)
	{
		const char* text = _ui->widget_text(row.text);

		if (text == nullptr)
			return;

		process_t::push_clipboard(text);
		_copied_feedback_timer = EDITOR_LOG_COPIED_FEEDBACK_SECS;
		refresh_footer_status();
	}

	bool editor_panel_log_t::is_source_visible(const editor_log_record_t& record) const
	{
		if (_source_filter == log_source_filter_e::engine && record.source != log_source_e::engine)
			return false;

		if (_source_filter == log_source_filter_e::game && record.source != log_source_e::game)
			return false;

		return true;
	}

	bool editor_panel_log_t::is_record_visible(const editor_log_record_t& record, const char* text) const
	{
		if (!is_source_visible(record))
			return false;

		if ((_log_filter_flags & log_level_to_filter_flag(record.level)) == 0)
			return false;

		if (_search_text.empty())
			return true;

		return string_util::contains_case_insensitive(text, record.text_size, _search_text.c_str(), _search_text.size());
	}

	bool editor_panel_log_t::is_scrolled_to_end() const
	{
		const ui::layout_in_t&	in	= _ui->get_tree().in_const(_body);
		const ui::layout_out_t& out = _ui->get_tree().out(_body);
		return out.max_scroll.y <= 0.0f || in.scroll_offset.y <= -out.max_scroll.y + EDITOR_LOG_AUTO_SCROLL_SLOP;
	}

	u16 editor_panel_log_t::get_selected_source(void* user_data)
	{
		return static_cast<u16>(static_cast<editor_panel_log_t*>(user_data)->_source_filter);
	}

	void editor_panel_log_t::on_source_pressed(u16 value, void* user_data)
	{
		editor_panel_log_t& panel = *static_cast<editor_panel_log_t*>(user_data);
		panel._source_filter	  = static_cast<log_source_filter_e>(value);
		panel._filter_dirty		  = true;
	}

	void editor_panel_log_t::on_filter_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		log_filter_button_t& button = *static_cast<log_filter_button_t*>(user_data);
		editor_panel_log_t&	 panel	= *button.panel;
		panel._log_filter_flags ^= button.flag;
		panel.refresh_filter_button(button, button.count == UINT32_MAX ? 0 : button.count);
		panel._filter_dirty = true;
	}

	void editor_panel_log_t::on_clear_pressed(bool toggled, void* user_data)
	{
		editor_log_store_t::get().clear();
	}

	void editor_panel_log_t::on_search_changed(void* user_data)
	{
		static_cast<editor_panel_log_t*>(user_data)->_filter_dirty = true;
	}

	void editor_panel_log_t::on_log_row_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		const log_row_t& row = *static_cast<const log_row_t*>(user_data);
		row.panel->copy_row_text(row);
	}

	void editor_panel_log_t::on_log_body_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_panel_log_t&		 panel = *static_cast<editor_panel_log_t*>(user_data);
		const ui::layout_tree_t& tree  = panel._ui->get_tree();

		for (const log_row_t& row : panel._rows)
		{
			if (!row.visible)
				continue;

			const ui::layout_out_t& out = tree.out(row.root);

			if (pos.y >= out.pos.y && pos.y < out.pos.y + out.size.y)
			{
				panel.copy_row_text(row);
				return;
			}
		}
	}

	void editor_panel_log_t::on_log_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_panel_log_t& panel = *static_cast<editor_panel_log_t*>(user_data);

		if (panel._copied_feedback_timer > 0.0f)
		{
			panel._copied_feedback_timer -= dt_seconds;

			if (panel._copied_feedback_timer <= 0.0f)
			{
				panel._copied_feedback_timer = 0.0f;
				panel.refresh_footer_status();
			}
		}

		panel.refresh_rows();
	}

	void editor_panel_log_t::draw_log_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const log_row_t&		  row	= *static_cast<const log_row_t*>(user_data);
		const editor_panel_log_t& panel = *row.panel;
		ui::ui_context_t&		  ui	= *panel._ui;
		const editor_theme_t&	  theme = editor_theme_t::get();
		const ui::layout_tree_t&  tree	= ui.get_tree();
		const ui::layout_out_t&	  out	= tree.out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const ui::layout_out_t&		body_out   = tree.out(panel._body);
		const f32					x0		   = out.pos.x;
		const f32					x1		   = math::max(out.pos.x + out.size.x, body_out.pos.x + body_out.size.x);
		const u32					draw_order = tree.draw_order(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};
		const ui::input_router_t&	input		= ui.get_input();
		const ui::widget_id_t		hovered_id	= input.get_hovered();
		const ui::widget_id_t		pressed_id	= input.is_pressed(ui::mouse_button_e::left);
		const vec2f_t&				mouse		= input.get_mouse_position();
		const bool					in_row_band = mouse.x >= body_out.pos.x && mouse.x < body_out.pos.x + body_out.size.x && mouse.y >= out.pos.y && mouse.y < out.pos.y + out.size.y;
		const bool					in_body_row = (hovered_id == panel._body || hovered_id == panel._body_click_area) && in_row_band;
		const bool					hovered		= hovered_id == id || in_body_row;
		const bool					pressed		= pressed_id == id || (pressed_id == panel._body_click_area && in_row_band);
		const f32					scale		= ui::get_valid_scale(ui.get_ui_scale());

		vec4f_t fill	 = vec4f_t::zero;
		bool	has_fill = false;

		if (pressed)
		{
			fill	 = theme.color_light;
			has_fill = true;
		}
		else if (hovered)
		{
			fill	 = theme.color_row_alt;
			has_fill = true;
		}
		else if (row.level == log_level_e::error)
		{
			fill	 = {theme.color_accent_err.x, theme.color_accent_err.y, theme.color_accent_err.z, 0.10f};
			has_fill = true;
		}
		else if (row.level == log_level_e::warning)
		{
			fill	 = {theme.color_accent_warn.x, theme.color_accent_warn.y, theme.color_accent_warn.z, 0.065f};
			has_fill = true;
		}
		else if ((row.row_index & 1u) != 0u)
		{
			fill	 = theme.color_tree_row_alt;
			has_fill = true;
		}

		if (has_fill)
		{
			const ui::vg_rect_paint_t row_rect{
				.fill_color_a = fill,
				.fill_color_b = fill,
			};

			canvas.add_rect({x0, out.pos.y}, {x1, out.pos.y + out.size.y}, row_rect, state, draw_order);
		}

		if (row.level == log_level_e::error || row.level == log_level_e::warning)
		{
			const vec4f_t& strip_color = row.level == log_level_e::error ? theme.color_accent_err : theme.color_accent_warn;

			const ui::vg_rect_paint_t strip_rect{
				.fill_color_a = strip_color,
				.fill_color_b = strip_color,
			};

			canvas.add_rect({x0, out.pos.y}, {x0 + theme.tree_accent_width * scale, out.pos.y + out.size.y}, strip_rect, state, draw_order);
		}

		const ui::vg_rect_paint_t border_rect{
			.fill_color_a = theme.color_tree_row_border,
			.fill_color_b = theme.color_tree_row_border,
		};

		canvas.add_rect({x0, out.pos.y + out.size.y - 1.0f}, {x1, out.pos.y + out.size.y}, border_rect, state, draw_order);
	}
}
