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

#include "editor/ui/widgets/editor_widget_blockout_rail.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
#define BLOCKOUT_RAIL_OFFSET_X		10.0f
#define BLOCKOUT_RAIL_OFFSET_Y		10.0f
#define BLOCKOUT_RAIL_PADDING		5.0f
#define BLOCKOUT_RAIL_SPACING		4.0f
#define BLOCKOUT_HINT_BOTTOM_OFFSET 12.0f
#define BLOCKOUT_HINT_PADDING_X		14.0f

	namespace
	{
		const char* hint_text_for_mode(editor_blockout_tool_mode_e mode)
		{
			if (mode == editor_blockout_tool_mode_e::draw_poly)
				return "POLY  |  Click points  |  Enter to extrude  |  Backspace to undo  |  R align  |  Alt+wheel rotate  |  Esc cancel";

			if (mode != editor_blockout_tool_mode_e::select_edit)
				return "PLACE  |  Drag footprint  |  R align  |  Alt+wheel rotate  |  Alt+MMB reset  |  Esc select";

			return "BLOCKOUT  |  Cyan: Pull Face (Alt: Symmetric)  |  Magenta: Curve / Fillet  |  B: Exit";
		}
	}

	void editor_widget_blockout_rail_t::init(ui::ui_context_t& ui, ui::widget_id_t viewport_parent)
	{
		_ui				 = &ui;
		_last_generation = UINT32_MAX;
		_last_visible	 = false;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		const f32 btn_size = theme.action_button_height;

		_rail_frame = ui.allocate_widget();
		ui.set_widget_debug_name(_rail_frame, "blockout_tool_rail");
		tree.attach(viewport_parent, _rail_frame);
		tree.draw_order(_rail_frame) = tree.draw_order(viewport_parent) + 2;

		ui::layout_in_t& rail_in = tree.in(_rail_frame);
		rail_in.pos_mode_x		 = ui::pos_mode_e::offset_in_parent;
		rail_in.pos_mode_y		 = ui::pos_mode_e::offset_in_parent;
		rail_in.pos_value		 = {BLOCKOUT_RAIL_OFFSET_X, BLOCKOUT_RAIL_OFFSET_Y};
		rail_in.size_mode_x		 = ui::axis_mode_e::fixed;
		rail_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		rail_in.size_value		 = {btn_size + BLOCKOUT_RAIL_PADDING * 2.0f, 0.0f};
		rail_in.flow			 = ui::flow_e::column;
		rail_in.child_spacing	 = 0.0f;
		rail_in.child_margins	 = {BLOCKOUT_RAIL_PADDING, BLOCKOUT_RAIL_PADDING, BLOCKOUT_RAIL_PADDING, BLOCKOUT_RAIL_PADDING};
		rail_in.flags |= ui::wf_overlay | ui::wf_input;

		const ui::vg_rect_paint_t rail_paint{
			.fill_color_a	   = theme.color_frame_light,
			.fill_color_b	   = theme.color_frame_light,
			.outline_color	   = theme.color_outline_light,
			.rounding		   = theme.item_rounding * 2.0f,
			.outline_thickness = theme.outline_thickness,
			.aa_thickness	   = theme.aa_thickness,
			.filled			   = true,
		};

		paint.set_rect(_rail_frame, rail_paint);

		_buttons_col = ui.allocate_widget();
		ui.set_widget_debug_name(_buttons_col, "blockout_tool_rail_col");
		tree.attach(_rail_frame, _buttons_col);
		tree.draw_order(_buttons_col) = tree.draw_order(_rail_frame) + 1;

		ui::layout_in_t& col_in = tree.in(_buttons_col);
		col_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		col_in.size_mode_y		= ui::axis_mode_e::sum_children;
		col_in.size_value		= {1.0f, 0.0f};
		col_in.flow				= ui::flow_e::column;
		col_in.child_spacing	= BLOCKOUT_RAIL_SPACING;

		auto configure_vertical_button = [&](ui::widget_id_t btn_root) {
			ui::layout_in_t& btn_in = tree.in(btn_root);
			btn_in.pos_mode_x		= ui::pos_mode_e::flow;
			btn_in.pos_mode_y		= ui::pos_mode_e::flow;
			btn_in.pos_value		= {0.0f, 0.0f};
			btn_in.anchor_x			= ui::anchor_e::start;
			btn_in.anchor_y			= ui::anchor_e::start;
			btn_in.size_mode_x		= ui::axis_mode_e::fixed;
			btn_in.size_mode_y		= ui::axis_mode_e::fixed;
			btn_in.size_value		= {btn_size, btn_size};
		};

		const struct
		{
			const char*					icon;
			const char*					tooltip;
			editor_blockout_tool_mode_e mode;
		} mode_specs[MODE_COUNT] = {
			{ICON_MOVE, "Select & Pull Handles (Esc)", editor_blockout_tool_mode_e::select_edit},
			{ICON_CUBE, "Box Brush (Drag Footprint)", editor_blockout_tool_mode_e::place_box},
			{ICON_TRIANGLE, "Curved Ramp / Quarterpipe Brush", editor_blockout_tool_mode_e::place_ramp},
			{ICON_CUBES, "Stairs Brush", editor_blockout_tool_mode_e::place_stairs},
			{ICON_FILLED_CIRCLE, "Cylinder / Tube / Bowl Brush", editor_blockout_tool_mode_e::place_cylinder},
			{ICON_FRAME, "Arch / Tunnel Brush", editor_blockout_tool_mode_e::place_arch},
			{ICON_PEN, "2D Poly-Extrude Brush (Click Points + Enter)", editor_blockout_tool_mode_e::draw_poly},
		};

		editor_icon_button_config_t mode_cfg = {};
		mode_cfg.style						 = editor_icon_button_style_e::rail_mode;
		mode_cfg.toggle_enabled				 = true;
		mode_cfg.on_clicked					 = on_mode_toggled;

		for (u32 i = 0; i < MODE_COUNT; ++i)
		{
			_mode_button_data[i]  = {.rail = this, .mode = mode_specs[i].mode};
			mode_cfg.icon		  = mode_specs[i].icon;
			mode_cfg.toggled_icon = mode_specs[i].icon;
			mode_cfg.tooltip	  = mode_specs[i].tooltip;
			mode_cfg.toggled	  = i == 0;
			mode_cfg.user_data	  = &_mode_button_data[i];
			_mode_buttons[i].init(ui, _buttons_col, mode_cfg);
			configure_vertical_button(_mode_buttons[i].get_root());
		}

		// bottom-center context shortcut hint bar (host lifts the pill cleanly off the bottom edge of the world view)
		_hint_host = ui.allocate_widget();
		ui.set_widget_debug_name(_hint_host, "blockout_hint_host");
		tree.attach(viewport_parent, _hint_host);
		tree.draw_order(_hint_host) = tree.draw_order(viewport_parent) + 2;

		ui::layout_in_t& host_in = tree.in(_hint_host);
		host_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		host_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		host_in.pos_value		 = {0.5f, 1.0f};
		host_in.anchor_x		 = ui::anchor_e::center;
		host_in.anchor_y		 = ui::anchor_e::end;
		host_in.size_mode_x		 = ui::axis_mode_e::max_children;
		host_in.size_mode_y		 = ui::axis_mode_e::max_children;
		host_in.child_margins	 = {0.0f, 0.0f, BLOCKOUT_HINT_BOTTOM_OFFSET, 0.0f};
		host_in.flags |= ui::wf_overlay;

		_hint_frame = ui.allocate_widget();
		ui.set_widget_debug_name(_hint_frame, "blockout_hint_pill");
		tree.attach(_hint_host, _hint_frame);
		tree.draw_order(_hint_frame) = tree.draw_order(_hint_host);

		ui::layout_in_t& hint_in = tree.in(_hint_frame);
		hint_in.pos_mode_x		 = ui::pos_mode_e::flow;
		hint_in.pos_mode_y		 = ui::pos_mode_e::flow;
		hint_in.size_mode_x		 = ui::axis_mode_e::max_children;
		hint_in.size_mode_y		 = ui::axis_mode_e::fixed;
		hint_in.size_value		 = {0.0f, theme.action_button_height};
		hint_in.child_margins	 = {0.0f, BLOCKOUT_HINT_PADDING_X, 0.0f, BLOCKOUT_HINT_PADDING_X};

		const ui::vg_rect_paint_t hint_paint{
			.fill_color_a	   = theme.color_frame,
			.fill_color_b	   = theme.color_frame,
			.outline_color	   = theme.color_accent2,
			.rounding		   = 0.0f,
			.outline_thickness = theme.outline_thickness,
			.aa_thickness	   = theme.aa_thickness,
			.filled			   = true,
		};

		paint.set_rect(_hint_frame, hint_paint);

		_hint_label = ui.allocate_widget();
		ui.set_widget_debug_name(_hint_label, "blockout_hint_label");
		tree.attach(_hint_frame, _hint_label);
		tree.draw_order(_hint_label) = tree.draw_order(_hint_frame) + 1;

		ui::layout_in_t& label_in = tree.in(_hint_label);
		label_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value		  = {0.5f, 0.5f};
		label_in.anchor_x		  = ui::anchor_e::center;
		label_in.anchor_y		  = ui::anchor_e::center;

		ui.set_widget_text(_hint_label, hint_text_for_mode(editor_blockout_tool_mode_e::select_edit));
		paint.set_text(_hint_label,
					   ui.widget_text(_hint_label),
					   ui.widget_text_len(_hint_label),
					   {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		tree.set_visible(_rail_frame, false);
		tree.set_visible(_hint_host, false);
	}

	void editor_widget_blockout_rail_t::uninit()
	{
		if (_ui == nullptr)
			return;

		for (u32 i = 0; i < MODE_COUNT; ++i)
			_mode_buttons[i].uninit();

		if (_rail_frame != NULL_WIDGET)
			_ui->deallocate_widget(_rail_frame);

		if (_hint_host != NULL_WIDGET)
			_ui->deallocate_widget(_hint_host);

		_ui				 = nullptr;
		_edit_world		 = {};
		_rail_frame		 = NULL_WIDGET;
		_buttons_col	 = NULL_WIDGET;
		_hint_host		 = NULL_WIDGET;
		_hint_frame		 = NULL_WIDGET;
		_hint_label		 = NULL_WIDGET;
		_last_generation = UINT32_MAX;
		_last_visible	 = false;
	}

	void editor_widget_blockout_rail_t::set_edit_world(editor_world_handle_t world)
	{
		_edit_world		 = world;
		_last_generation = UINT32_MAX;
		sync();
	}

	void editor_widget_blockout_rail_t::sync()
	{
		if (_ui == nullptr)
			return;

		ui::layout_tree_t& tree = _ui->get_tree();

		if (_edit_world.is_null())
		{
			if (_last_visible)
			{
				tree.set_visible(_rail_frame, false);
				tree.set_visible(_hint_host, false);
				_last_visible = false;
			}

			return;
		}

		editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);

		if (editor_world == nullptr)
			return;

		const editor_blockout_tool_t& tool = editor_world->get_blockout_tool();
		const bool visible = editor_world->is_editor_control_enabled() && editor_world->get_edit_context().get_edit_type() == editor_world_edit_type_e::full_control && !editor_world->get_edit_context().is_game_view_enabled() && tool.is_enabled();
		const u32  gen	   = tool.get_state_generation();

		if (visible == _last_visible && gen == _last_generation)
			return;

		_last_visible	 = visible;
		_last_generation = gen;

		tree.set_visible(_rail_frame, visible);
		tree.set_visible(_hint_host, visible);

		if (!visible)
			return;

		const editor_blockout_tool_mode_e mode = tool.get_mode();

		for (u32 i = 0; i < MODE_COUNT; ++i)
			_mode_buttons[i].set_toggled(_mode_button_data[i].mode == mode);

		const editor_theme_t& theme = editor_theme_t::get();
		const char*			  hint	= hint_text_for_mode(mode);
		_ui->set_widget_text(_hint_label, hint);
		_ui->get_paint().set_text(_hint_label,
								  _ui->widget_text(_hint_label),
								  _ui->widget_text_len(_hint_label),
								  {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_widget_blockout_rail_t::on_mode_toggled(bool toggled, void* user_data)
	{
		const mode_button_data_t& data = *static_cast<const mode_button_data_t*>(user_data);

		if (data.rail->_edit_world.is_null())
			return;

		editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(data.rail->_edit_world);

		if (editor_world == nullptr)
			return;

		editor_world->end_asset_placement();
		editor_world->get_blockout_tool().set_mode(data.mode);
		data.rail->sync();
	}
}
