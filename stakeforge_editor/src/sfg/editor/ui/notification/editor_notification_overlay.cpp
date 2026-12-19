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

#include "editor/ui/notification/editor_notification_overlay.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		constexpr u32 NOTIFICATION_DRAW_ORDER		  = 58000u;
		constexpr f32 NOTIFICATION_WIDTH_PARENT_RATIO = 0.25f;
		constexpr f32 NOTIFICATION_MIN_WIDTH		  = 300.0f;
		constexpr f32 NOTIFICATION_MAX_WIDTH		  = 440.0f;
	}

	void editor_notification_overlay_t::init(ui::ui_context_t& ui)
	{
		_ui							= &ui;
		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		_foreground = ui.allocate_widget();
		ui.set_widget_debug_name(_foreground, "notification_foreground");
		tree.attach(ui.get_root(), _foreground);
		tree.draw_order(_foreground) = NOTIFICATION_DRAW_ORDER;
		ui.set_pre_layout_tick(_foreground, on_pre_layout_tick, this);

		ui::layout_in_t& foreground_in = tree.in(_foreground);
		foreground_in.flags			   = ui::wf_visible;
		foreground_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		foreground_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		foreground_in.size_value	   = {1.0f, 1.0f};
		foreground_in.child_margins	   = {theme.item_height * 2.0f, theme.margin_horizontal * 2.0f, theme.margin_vertical * 3.0f, theme.margin_horizontal * 2.0f};

		_column = ui.allocate_widget();
		ui.set_widget_debug_name(_column, "notification_column");
		tree.attach(_foreground, _column);

		ui::layout_in_t& column_in = tree.in(_column);
		column_in.flags			   = ui::wf_visible;
		column_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		column_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		column_in.pos_value		   = {1.0f, 0.0f};
		column_in.anchor_x		   = ui::anchor_e::end;
		column_in.anchor_y		   = ui::anchor_e::start;
		column_in.size_mode_x	   = ui::axis_mode_e::fixed;
		column_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		column_in.size_value	   = {NOTIFICATION_MIN_WIDTH, 1.0f};
		column_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;

		_stack = ui.allocate_widget();
		ui.set_widget_debug_name(_stack, "notification_stack");
		tree.attach(_column, _stack);

		const f32 card_bleed_margin = theme.outline_thickness + theme.aa_thickness + 1.0f;

		ui::layout_in_t& stack_in = tree.in(_stack);
		stack_in.flags			  = ui::wf_visible;
		stack_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		stack_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		stack_in.pos_value		  = {0.0f, 1.0f};
		stack_in.anchor_x		  = ui::anchor_e::start;
		stack_in.anchor_y		  = ui::anchor_e::end;
		stack_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		stack_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		stack_in.size_value		  = {1.0f, 0.0f};
		stack_in.flow			  = ui::flow_e::column;
		stack_in.child_spacing	  = theme.item_spacing;
		stack_in.child_margins	  = {card_bleed_margin, card_bleed_margin, card_bleed_margin, card_bleed_margin};
	}

	void editor_notification_overlay_t::uninit()
	{
		if (_ui != nullptr && _foreground != NULL_WIDGET)
			_ui->deallocate_widget(_foreground);

		_ui				= nullptr;
		_tick_fn		= nullptr;
		_tick_user_data = nullptr;
		_foreground		= NULL_WIDGET;
		_column			= NULL_WIDGET;
		_stack			= NULL_WIDGET;
	}

	void editor_notification_overlay_t::set_tick_callback(editor_notification_overlay_tick_fn fn, void* user_data)
	{
		_tick_fn		= fn;
		_tick_user_data = user_data;
	}

	void editor_notification_overlay_t::on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t, f32 dt_seconds, void* user_data)
	{
		editor_notification_overlay_t& self	 = *static_cast<editor_notification_overlay_t*>(user_data);
		const editor_theme_t&		   theme = editor_theme_t::get();
		ui::layout_tree_t&			   tree	 = ui.get_tree();

		const f32 root_width_px = tree.out(ui.get_root()).size.x;
		const f32 scale			= ui::get_valid_scale(ui.get_ui_scale());
		f32		  desired_width = NOTIFICATION_MIN_WIDTH;

		if (root_width_px > 0.0f)
		{
			const f32 root_width_unscaled = root_width_px / scale;
			const f32 max_fit_width		  = math::max(0.0f, root_width_unscaled - theme.margin_horizontal * 4.0f);
			desired_width				  = math::min(max_fit_width, math::clamp(root_width_unscaled * NOTIFICATION_WIDTH_PARENT_RATIO, NOTIFICATION_MIN_WIDTH, NOTIFICATION_MAX_WIDTH));
		}

		if (tree.in_const(self._column).size_value.x != desired_width)
			tree.in(self._column).size_value.x = desired_width;

		if (self._tick_fn != nullptr)
			self._tick_fn(dt_seconds, self._tick_user_data);
	}
}
