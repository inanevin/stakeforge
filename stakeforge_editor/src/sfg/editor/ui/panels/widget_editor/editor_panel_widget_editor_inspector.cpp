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

#include "editor/ui/panels/widget_editor/editor_panel_widget_editor.hpp"

#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_reference.hpp"
#include "editor/ui/widgets/editor_widgets_color_field.hpp"
#include "editor/ui/widgets/editor_widgets_vec_fields.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/process.hpp>

#include <cstdio>

namespace sfg
{
	namespace
	{
		const editor_dropdown_item_t CLIP_MODE_ITEMS[] = {
			{.text = "None", .value = static_cast<u64>(ui::clip_mode_e::none)},
			{.text = "CPU Rect", .value = static_cast<u64>(ui::clip_mode_e::cpu_rect)},
			{.text = "Scissor Rect", .value = static_cast<u64>(ui::clip_mode_e::scissor_rect)},
		};

		const editor_dropdown_item_t ANCHOR_ITEMS[] = {
			{.text = "Start", .value = static_cast<u64>(ui::anchor_e::start)},
			{.text = "Center", .value = static_cast<u64>(ui::anchor_e::center)},
			{.text = "End", .value = static_cast<u64>(ui::anchor_e::end)},
		};

		const editor_dropdown_item_t POS_MODE_ITEMS[] = {
			{.text = "Flow", .value = static_cast<u64>(ui::pos_mode_e::flow)},
			{.text = "Offset", .value = static_cast<u64>(ui::pos_mode_e::offset_in_parent)},
			{.text = "Relative", .value = static_cast<u64>(ui::pos_mode_e::relative_in_parent)},
			{.text = "Absolute", .value = static_cast<u64>(ui::pos_mode_e::absolute_screen)},
		};

		const editor_dropdown_item_t SIZE_MODE_ITEMS[] = {
			{.text = "Fixed", .value = static_cast<u64>(ui::axis_mode_e::fixed)},
			{.text = "Relative", .value = static_cast<u64>(ui::axis_mode_e::parent_relative)},
			{.text = "Fill", .value = static_cast<u64>(ui::axis_mode_e::fill)},
			{.text = "Sum", .value = static_cast<u64>(ui::axis_mode_e::sum_children)},
			{.text = "Max", .value = static_cast<u64>(ui::axis_mode_e::max_children)},
			{.text = "Copy", .value = static_cast<u64>(ui::axis_mode_e::copy_other)},
		};

		const editor_dropdown_item_t FLOW_ITEMS[] = {
			{.text = "None", .value = static_cast<u64>(ui::flow_e::none)},
			{.text = "Row", .value = static_cast<u64>(ui::flow_e::row)},
			{.text = "Column", .value = static_cast<u64>(ui::flow_e::column)},
		};

		const editor_dropdown_item_t PAINT_KIND_ITEMS[] = {
			{.text = "None", .value = static_cast<u64>(ui::paint_kind_e::none)},
			{.text = "Rect", .value = static_cast<u64>(ui::paint_kind_e::rect)},
			{.text = "Text", .value = static_cast<u64>(ui::paint_kind_e::text)},
		};

		const editor_dropdown_item_t GRADIENT_ITEMS[] = {
			{.text = "None", .value = static_cast<u64>(ui::vg_gradient_e::none)},
			{.text = "Horizontal", .value = static_cast<u64>(ui::vg_gradient_e::horizontal)},
			{.text = "Vertical", .value = static_cast<u64>(ui::vg_gradient_e::vertical)},
		};

		const editor_dropdown_item_t RASTER_MODE_ITEMS[] = {
			{.text = "LCD", .value = static_cast<u64>(ui::glyph_raster_mode_e::lcd)},
			{.text = "Grayscale", .value = static_cast<u64>(ui::glyph_raster_mode_e::grayscale)},
			{.text = "SDF", .value = static_cast<u64>(ui::glyph_raster_mode_e::sdf)},
		};

		void fit_row_control(ui::ui_context& ui, ui::widget_id_t widget)
		{
			ui::layout_in_t& in = ui.get_tree().in(widget);
			in.size_mode_x		= ui::axis_mode_e::fill;
			in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			in.pos_value.y		= 0.5f;
			in.anchor_y			= ui::anchor_e::center;
		}

		void center_row_control(ui::ui_context& ui, ui::widget_id_t widget)
		{
			ui::layout_in_t& in = ui.get_tree().in(widget);
			in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			in.pos_value.y		= 0.5f;
			in.anchor_y			= ui::anchor_e::center;
		}

		void set_widget_flag(u16& flags, u16 bit, bool enabled)
		{
			if (enabled)
				flags = static_cast<u16>(flags | bit);
			else
				flags = static_cast<u16>(flags & ~bit);
		}

		void set_state_flag(u8& flags, u8 bit, bool enabled)
		{
			if (enabled)
				flags = static_cast<u8>(flags | bit);
			else
				flags = static_cast<u8>(flags & ~bit);
		}

		void sync_node_derived_fields(widget_node_def_t& node)
		{
			if (node.rect.gradient == ui::vg_gradient_e::none)
				node.rect.fill_color_b = node.rect.fill_color_a;

			node.rect.rounding_segs = node.rect.rounding > 0.0f ? static_cast<u16>(6) : static_cast<u16>(0);
		}
	}

	void editor_panel_widget_editor_t::init_inspector_pane(ui::ui_context& ui)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		const ui::widget_id_t title_bar = ui.allocate_widget();
		ui.set_widget_debug_name(title_bar, "widget_inspector_title_bar");
		tree.attach(_right_pane, title_bar);

		ui::layout_in_t& tb_in = tree.in(title_bar);
		tb_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		tb_in.size_mode_y	   = ui::axis_mode_e::fixed;
		tb_in.size_value	   = {1.0f, theme.item_area_height};
		tb_in.flow			   = ui::flow_e::row;
		tb_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		paint.set_rect(title_bar,
					   {
						   .fill_color_a	  = theme.color_frame_light,
						   .fill_color_b	  = theme.color_frame_light,
						   .outline_color	  = theme.color_editor_border,
						   .outline_thickness = theme.outline_thickness,
					   });

		const ui::widget_id_t title_lbl = ui.allocate_widget();
		ui.set_widget_debug_name(title_lbl, "widget_inspector_title_lbl");
		tree.attach(title_bar, title_lbl);
		tree.draw_order(title_lbl) = tree.draw_order_const(title_bar) + 1;

		ui::layout_in_t& tlbl_in = tree.in(title_lbl);
		tlbl_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		tlbl_in.pos_value.y		 = 0.5f;
		tlbl_in.anchor_y		 = ui::anchor_e::center;
		tlbl_in.size_mode_x		 = ui::axis_mode_e::fixed;
		tlbl_in.size_mode_y		 = ui::axis_mode_e::fixed;
		tlbl_in.size_value		 = {100.0f, theme.text_default_px_size + 4.0f};

		ui.set_widget_text(title_lbl, "Inspector");

		paint.set_text(title_lbl,
					   ui.widget_text(title_lbl),
					   ui.widget_text_len(title_lbl),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text0,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		_inspector_header = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_header, "widget_inspector_header");
		tree.attach(_right_pane, _inspector_header);

		ui::layout_in_t& hdr_in = tree.in(_inspector_header);
		hdr_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		hdr_in.size_mode_y		= ui::axis_mode_e::fixed;
		hdr_in.size_value		= {1.0f, theme.item_area_height + 2.0f};
		hdr_in.flow				= ui::flow_e::row;
		hdr_in.child_spacing	= theme.item_spacing;
		hdr_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		paint.set_rect(_inspector_header,
					   {
						   .fill_color_a	  = theme.color_frame,
						   .fill_color_b	  = theme.color_frame,
						   .outline_color	  = theme.color_editor_border,
						   .outline_thickness = theme.outline_thickness,
					   });

		_inspector_header_name = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_header_name, "widget_inspector_header_name");
		tree.attach(_inspector_header, _inspector_header_name);
		tree.draw_order(_inspector_header_name) = tree.draw_order_const(_inspector_header) + 1;

		ui::layout_in_t& hname_in = tree.in(_inspector_header_name);
		hname_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		hname_in.pos_value.y	  = 0.5f;
		hname_in.anchor_y		  = ui::anchor_e::center;
		hname_in.size_mode_x	  = ui::axis_mode_e::fill;
		hname_in.size_mode_y	  = ui::axis_mode_e::fixed;
		hname_in.size_value		  = {1.0f, theme.text_med_title_px_size + 4.0f};

		ui.set_widget_text(_inspector_header_name, "No Selection");

		paint.set_text(_inspector_header_name,
					   ui.widget_text(_inspector_header_name),
					   ui.widget_text_len(_inspector_header_name),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text0,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		_inspector_header_badge = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_header_badge, "widget_inspector_header_badge");
		tree.attach(_inspector_header, _inspector_header_badge);
		tree.draw_order(_inspector_header_badge) = tree.draw_order_const(_inspector_header) + 1;

		ui::layout_in_t& hbadge_in = tree.in(_inspector_header_badge);
		hbadge_in.flags			   = 0;
		hbadge_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		hbadge_in.pos_value.y	   = 0.5f;
		hbadge_in.anchor_y		   = ui::anchor_e::center;
		hbadge_in.size_mode_x	   = ui::axis_mode_e::fixed;
		hbadge_in.size_mode_y	   = ui::axis_mode_e::fixed;
		hbadge_in.size_value	   = {68.0f, 18.0f};

		paint.set_rect(_inspector_header_badge,
					   {
						   .fill_color_a	  = theme.color_frame_light,
						   .fill_color_b	  = theme.color_frame_light,
						   .outline_color	  = theme.color_outline_light,
						   .rounding		  = 8.0f,
						   .outline_thickness = theme.outline_thickness,
						   .rounding_segs	  = 6,
					   });

		_inspector_header_badge_tx = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_header_badge_tx, "widget_inspector_header_badge_tx");
		tree.attach(_inspector_header_badge, _inspector_header_badge_tx);
		tree.draw_order(_inspector_header_badge_tx) = tree.draw_order_const(_inspector_header_badge) + 1;

		ui::layout_in_t& hbtx_in = tree.in(_inspector_header_badge_tx);
		hbtx_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		hbtx_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		hbtx_in.pos_value		 = {0.5f, 0.5f};
		hbtx_in.anchor_x		 = ui::anchor_e::center;
		hbtx_in.anchor_y		 = ui::anchor_e::center;

		const ui::widget_id_t scroll_wrap = ui.allocate_widget();
		ui.set_widget_debug_name(scroll_wrap, "widget_inspector_scroll_wrap");
		tree.attach(_right_pane, scroll_wrap);

		ui::layout_in_t& wrap_in = tree.in(scroll_wrap);
		wrap_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		wrap_in.size_mode_y		 = ui::axis_mode_e::fill;
		wrap_in.size_value		 = {1.0f, 1.0f};
		wrap_in.flow			 = ui::flow_e::row;

		_inspector_scroll = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_scroll, "widget_inspector_scroll");
		tree.attach(scroll_wrap, _inspector_scroll);

		ui::layout_in_t& sc_in = tree.in(_inspector_scroll);
		sc_in.flags			   = ui::wf_visible | ui::wf_input | ui::wf_scroll_y;
		sc_in.size_mode_x	   = ui::axis_mode_e::fill;
		sc_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		sc_in.size_value	   = {1.0f, 1.0f};
		sc_in.flow			   = ui::flow_e::column;
		sc_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;

		_inspector_content = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_content, "widget_inspector_content");
		tree.attach(_inspector_scroll, _inspector_content);
		tree.draw_order(_inspector_content) = tree.draw_order_const(_inspector_scroll) + 1;

		ui::layout_in_t& cnt_in = tree.in(_inspector_content);
		cnt_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		cnt_in.size_mode_y		= ui::axis_mode_e::sum_children;
		cnt_in.size_value		= {1.0f, 1.0f};
		cnt_in.flow				= ui::flow_e::column;
		cnt_in.child_spacing	= 2.0f;
		cnt_in.child_margins	= {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};

		_right_scrollbar.init(ui, {.target = _inspector_scroll});
	}

	void editor_panel_widget_editor_t::clear_inspector()
	{
		for (editor_widget_reference_t* ref : _inspector_references)
		{
			ref->uninit();
			delete ref;
		}
		_inspector_references.resize(0);

		for (editor_vec4_field_t* v4 : _inspector_vec4s)
		{
			v4->uninit();
			delete v4;
		}
		_inspector_vec4s.resize(0);

		for (editor_vec2_field_t* v2 : _inspector_vec2s)
		{
			v2->uninit();
			delete v2;
		}
		_inspector_vec2s.resize(0);

		for (editor_color_field_t* col : _inspector_colors)
		{
			col->uninit();
			delete col;
		}
		_inspector_colors.resize(0);

		for (editor_dropdown_t* dd : _inspector_dropdowns)
		{
			dd->uninit();
			delete dd;
		}
		_inspector_dropdowns.resize(0);

		for (editor_checkbox_t* cb : _inspector_checkboxes)
		{
			cb->uninit();
			delete cb;
		}
		_inspector_checkboxes.resize(0);

		for (editor_input_field_t* inp : _inspector_inputs)
		{
			inp->uninit();
			delete inp;
		}
		_inspector_inputs.resize(0);

		editor_tooltip_controller_t* tooltips = _ui != nullptr ? editor_tooltip_controller_t::find(*_ui) : nullptr;

		for (anchor_cell_context_t* ctx : _inspector_anchor_cells)
		{
			if (tooltips != nullptr && ctx->cell != NULL_WIDGET)
				tooltips->clear_tooltip(ctx->cell);

			delete ctx;
		}
		_inspector_anchor_cells.resize(0);

		for (editor_widget_fold_t* fold : _inspector_folds)
		{
			fold->uninit();
			delete fold;
		}
		_inspector_folds.resize(0);

		if (_ui != nullptr)
		{
			for (const ui::widget_id_t w : _inspector_misc_widgets)
			{
				if (w != NULL_WIDGET)
					_ui->deallocate_widget(w);
			}
		}

		_inspector_misc_widgets.resize(0);
	}

	void editor_panel_widget_editor_t::rebuild_inspector()
	{
		_inspector_dirty = false;

		if (_ui == nullptr || _inspector_content == NULL_WIDGET)
			return;

		clear_inspector();

		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		if (_selected_node_guids.size() > 1)
		{
			char multi_buf[64] = {};
			std::snprintf(multi_buf, sizeof(multi_buf), "%u widgets selected", static_cast<u32>(_selected_node_guids.size()));

			_ui->set_widget_text(_inspector_header_name, multi_buf);
			paint.set_text(_inspector_header_name,
						   _ui->widget_text(_inspector_header_name),
						   _ui->widget_text_len(_inspector_header_name),
						   {
							   .font		= theme.font_default,
							   .color		= theme.color_text1,
							   .point_size	= theme.text_default_px_size,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });
			tree.in(_inspector_header_badge).flags = 0;
			return;
		}

		widget_node_def_t* node = _selected_node_guid != NULL_SID ? _widget_def.find_node(_selected_node_guid) : nullptr;

		if (node == nullptr)
		{
			_ui->set_widget_text(_inspector_header_name, "No Selection");
			paint.set_text(_inspector_header_name,
						   _ui->widget_text(_inspector_header_name),
						   _ui->widget_text_len(_inspector_header_name),
						   {
							   .font		= theme.font_default,
							   .color		= theme.color_text2,
							   .point_size	= theme.text_default_px_size,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });
			tree.in(_inspector_header_badge).flags = 0;
			return;
		}

		const char* display_name = node->name[0] != '\0' ? node->name : "Widget";
		const char* type_tag	 = widget_def_t::node_type_to_display_name(node->type);

		_ui->set_widget_text(_inspector_header_name, display_name);
		paint.set_text(_inspector_header_name,
					   _ui->widget_text(_inspector_header_name),
					   _ui->widget_text_len(_inspector_header_name),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text0,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		tree.in(_inspector_header_badge).flags		  = ui::wf_visible;
		const f32 badge_w							  = math::max(54.0f, editor_misc_widgets_t::measure_text_width(*_ui, type_tag, theme.font_default, theme.text_small_px_size) + 18.0f);
		tree.in(_inspector_header_badge).size_value.x = badge_w;

		_ui->set_widget_text(_inspector_header_badge_tx, type_tag);
		paint.set_text(_inspector_header_badge_tx,
					   _ui->widget_text(_inspector_header_badge_tx),
					   _ui->widget_text_len(_inspector_header_badge_tx),
					   {
						   .font		 = theme.font_default,
						   .color		 = theme.color_text0,
						   .point_size	 = theme.text_small_px_size,
						   .raster_mode	 = editor_text_rasterization_t::get_rasterization_type(),
						   .tight_bounds = true,
					   });

		_flag_visible_proxy	  = (node->layout.flags & ui::wf_visible) != 0 ? 1u : 0u;
		_flag_enabled_proxy	  = (node->layout.flags & ui::wf_disabled) == 0 ? 1u : 0u;
		_flag_input_proxy	  = (node->layout.flags & ui::wf_input) != 0 ? 1u : 0u;
		_flag_focusable_proxy = (node->layout.flags & ui::wf_focusable) != 0 ? 1u : 0u;
		_flag_overlay_proxy	  = (node->layout.flags & ui::wf_overlay) != 0 ? 1u : 0u;
		_state_hover_proxy	  = (node->state_flags & ui::psf_has_hover) != 0 ? 1u : 0u;
		_state_press_proxy	  = (node->state_flags & ui::psf_has_press) != 0 ? 1u : 0u;
		_state_focus_proxy	  = (node->state_flags & ui::psf_has_focus) != 0 ? 1u : 0u;
		_state_disabled_proxy = (node->state_flags & ui::psf_has_disabled) != 0 ? 1u : 0u;

		const editor_widget_callbacks_t live_cb{
			.edit_begin		= on_prop_edit_begin,
			.edited			= on_prop_edited,
			.edit_submitted = on_prop_edit_submitted,
			.user_data		= this,
		};

		const editor_widget_callbacks_t structural_cb{
			.edit_begin		= on_prop_edit_begin,
			.edited			= on_prop_edited,
			.edit_submitted = on_prop_structural_submitted,
			.user_data		= this,
		};

		const editor_widget_callbacks_t flag_cb{
			.edit_begin		= on_prop_edit_begin,
			.edited			= on_flag_checkbox_submitted,
			.edit_submitted = on_prop_structural_submitted,
			.user_data		= this,
		};

		const auto add_fold = [&](const char* label, bool folded = false) -> ui::widget_id_t {
			editor_widget_fold_t* fold = new editor_widget_fold_t();
			fold->init(*_ui,
					   _inspector_content,
					   {
						   .label  = label,
						   .folded = folded,
					   });
			_inspector_folds.push_back(fold);
			return fold->get_body();
		};

		const auto add_string_row = [&](ui::widget_id_t body, const char* label, string_t& target, const editor_widget_callbacks_t& cb) {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, label);
			u8*							ptr = reinterpret_cast<u8*>(&target);
			editor_input_field_t*		inp = new editor_input_field_t();

			inp->init(*_ui,
					  row.right,
					  {
						  .field	 = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(string_t), .type = editor_input_field_field_type_e::string},
						  .callbacks = cb,
					  });
			fit_row_control(*_ui, inp->get_root());
			_inspector_inputs.push_back(inp);
		};

		const auto add_float_row = [&](ui::widget_id_t body, const char* label, f32& target, f32 inc, f32 min_v, f32 max_v, bool clamped, bool is_slider) {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, label);
			u8*							ptr = reinterpret_cast<u8*>(&target);
			editor_input_field_t*		inp = new editor_input_field_t();

			inp->init(*_ui,
					  row.right,
					  {
						  .field =
							  {
								  .fields	  = {.data = &ptr, .size = 1},
								  .field_size = sizeof(f32),
								  .type		  = editor_input_field_field_type_e::pod_number,
								  .is_slider  = is_slider,
							  },
						  .callbacks  = live_cb,
						  .increment  = inc,
						  .min_value  = min_v,
						  .max_value  = max_v,
						  .is_clamped = clamped,
					  });
			fit_row_control(*_ui, inp->get_root());
			_inspector_inputs.push_back(inp);
		};

		const auto add_bool_row = [&](ui::widget_id_t body, const char* label, u8* target_ptr, size_t size, const editor_widget_callbacks_t& cb) {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, label);
			editor_checkbox_t*			cbw = new editor_checkbox_t();
			cbw->init(*_ui,
					  row.right,
					  {
						  .field	 = {.fields = {.data = &target_ptr, .size = 1}, .field_size = size},
						  .callbacks = cb,
					  });
			center_row_control(*_ui, cbw->get_root());
			_inspector_checkboxes.push_back(cbw);
		};

		const auto add_color_row = [&](ui::widget_id_t body, const char* label, vec4f_t& target) {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, label);
			f32*						ptr = &target.x;
			editor_color_field_t*		cf	= new editor_color_field_t();

			cf->init(*_ui,
					 row.right,
					 {
						 .field		= {.float4_fields = {.data = &ptr, .size = 1}},
						 .width		= {.mode = editor_widget_width_e::fill},
						 .callbacks = live_cb,
					 });
			fit_row_control(*_ui, cf->get_root());
			_inspector_colors.push_back(cf);
		};

		const auto add_state_color_row = [&](ui::widget_id_t body, const char* label, u8* toggle_ptr, vec4f_t& target) {
			const editor_property_row_t row	 = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, label);
			tree.in(row.right).child_spacing = 6.0f;

			editor_checkbox_t* cbw = new editor_checkbox_t();
			cbw->init(*_ui,
					  row.right,
					  {
						  .field	 = {.fields = {.data = &toggle_ptr, .size = 1}, .field_size = sizeof(u8)},
						  .callbacks = flag_cb,
					  });
			center_row_control(*_ui, cbw->get_root());
			_inspector_checkboxes.push_back(cbw);

			f32*				  ptr = &target.x;
			editor_color_field_t* cf  = new editor_color_field_t();

			cf->init(*_ui,
					 row.right,
					 {
						 .field		= {.float4_fields = {.data = &ptr, .size = 1}},
						 .width		= {.mode = editor_widget_width_e::fill},
						 .callbacks = live_cb,
					 });
			fit_row_control(*_ui, cf->get_root());
			_inspector_colors.push_back(cf);
		};

		const auto add_dropdown_row = [&](ui::widget_id_t body, const char* label, u8* target_ptr, size_t size, const editor_dropdown_item_t* items, u16 count, const editor_widget_callbacks_t& cb) {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, label);
			editor_dropdown_t*			dd	= new editor_dropdown_t();

			dd->init(*_ui,
					 row.right,
					 {
						 .items		 = items,
						 .field		 = {.fields = {.data = &target_ptr, .size = 1}, .field_size = size},
						 .callbacks	 = cb,
						 .item_count = count,
						 .width		 = editor_dropdown_width_e::parent_relative,
						 .pos_y		 = editor_dropdown_pos_y_e::center,
					 });
			fit_row_control(*_ui, dd->get_root());
			_inspector_dropdowns.push_back(dd);
		};

		const auto add_reference_row = [&](ui::widget_id_t body, const char* label, resource_handle_t& target, sid_t asset_type) {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, label);
			u64*						ptr = reinterpret_cast<u64*>(&target);
			editor_widget_reference_t*	ref = new editor_widget_reference_t();

			ref->init(*_ui,
					  row.right,
					  {
						  .callbacks  = structural_cb,
						  .fields	  = {.data = &ptr, .size = 1},
						  .asset_type = asset_type,
						  .type		  = editor_widget_reference_type_e::asset,
					  });
			fit_row_control(*_ui, ref->get_root());
			_inspector_references.push_back(ref);
		};

		// section 1: identity & flags
		const ui::widget_id_t id_body = add_fold("Identity & Flags", false);

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, id_body, "Name");
			u8*							ptr = reinterpret_cast<u8*>(node->name);
			editor_input_field_t*		inp = new editor_input_field_t();

			inp->init(*_ui,
					  row.right,
					  {
						  .field	 = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(node->name), .type = editor_input_field_field_type_e::char_array},
						  .callbacks = structural_cb,
					  });
			fit_row_control(*_ui, inp->get_root());
			_inspector_inputs.push_back(inp);
		}

		add_bool_row(id_body, "Visible", &_flag_visible_proxy, sizeof(u8), flag_cb);
		add_bool_row(id_body, "Enabled", &_flag_enabled_proxy, sizeof(u8), flag_cb);
		add_bool_row(id_body, "Input", &_flag_input_proxy, sizeof(u8), flag_cb);
		add_bool_row(id_body, "Focusable", &_flag_focusable_proxy, sizeof(u8), flag_cb);
		add_bool_row(id_body, "Overlay", &_flag_overlay_proxy, sizeof(u8), flag_cb);
		add_dropdown_row(id_body, "Clip Mode", reinterpret_cast<u8*>(&node->layout.child_clip_mode), sizeof(ui::clip_mode_e), CLIP_MODE_ITEMS, static_cast<u16>(std::size(CLIP_MODE_ITEMS)), live_cb);

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, id_body, "Draw Order");
			u8*							ptr = reinterpret_cast<u8*>(&node->draw_order_offset);
			editor_input_field_t*		inp = new editor_input_field_t();

			inp->init(*_ui,
					  row.right,
					  {
						  .field	  = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(i32), .type = editor_input_field_field_type_e::pod_number},
						  .callbacks  = live_cb,
						  .increment  = 1.0f,
						  .min_value  = -1.0f,
						  .is_integer = true,
						  .is_clamped = false,
					  });
			fit_row_control(*_ui, inp->get_root());
			_inspector_inputs.push_back(inp);
		}

		// section 2: layout & anchors
		const ui::widget_id_t layout_body = add_fold("Layout & Anchors", false);

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, layout_body, "Anchor Preset");
			tree.in(row.row).size_value.y	= 66.0f;

			const ui::widget_id_t grid = _ui->allocate_widget();
			_ui->set_widget_debug_name(grid, "widget_inspector_anchor_grid");
			tree.attach(row.right, grid);

			ui::layout_in_t& grid_in = tree.in(grid);
			grid_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			grid_in.pos_value.y		 = 0.5f;
			grid_in.anchor_y		 = ui::anchor_e::center;
			grid_in.size_mode_x		 = ui::axis_mode_e::fixed;
			grid_in.size_mode_y		 = ui::axis_mode_e::fixed;
			grid_in.size_value		 = {56.0f, 56.0f};
			grid_in.flow			 = ui::flow_e::column;
			grid_in.child_spacing	 = 2.0f;
			grid_in.child_margins	 = {3.0f, 3.0f, 3.0f, 3.0f};

			paint.set_rect(grid,
						   {
							   .fill_color_a	  = theme.color_frame_dark,
							   .fill_color_b	  = theme.color_frame_dark,
							   .outline_color	  = theme.color_outline_light,
							   .rounding		  = theme.item_rounding,
							   .outline_thickness = theme.outline_thickness,
							   .rounding_segs	  = 4,
						   });

			editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(*_ui);

			for (u8 r = 0; r < 3; ++r)
			{
				const ui::widget_id_t grid_row = _ui->allocate_widget();
				_ui->set_widget_debug_name(grid_row, "widget_inspector_anchor_row");
				tree.attach(grid, grid_row);

				ui::layout_in_t& gr_in = tree.in(grid_row);
				gr_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
				gr_in.size_mode_y	   = ui::axis_mode_e::fill;
				gr_in.size_value	   = {1.0f, 1.0f};
				gr_in.flow			   = ui::flow_e::row;
				gr_in.child_spacing	   = 2.0f;

				for (u8 c = 0; c < 3; ++c)
				{
					const bool			  active = static_cast<u8>(node->layout.anchor_x) == c && static_cast<u8>(node->layout.anchor_y) == r;
					const ui::widget_id_t cell	 = _ui->allocate_widget();
					_ui->set_widget_debug_name(cell, "widget_inspector_anchor_cell");
					tree.attach(grid_row, cell);
					tree.draw_order(cell) = tree.draw_order_const(grid) + 1;

					ui::layout_in_t& cell_in = tree.in(cell);
					cell_in.flags			 = ui::wf_visible | ui::wf_input;
					cell_in.size_mode_x		 = ui::axis_mode_e::fill;
					cell_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
					cell_in.size_value		 = {1.0f, 1.0f};

					paint.set_rect(cell,
								   {
									   .fill_color_a	  = active ? theme.color_accent0 : theme.color_panel,
									   .fill_color_b	  = active ? theme.color_accent0 : theme.color_panel,
									   .outline_color	  = active ? theme.color_accent0_light : theme.color_outline_light,
									   .rounding		  = 2.0f,
									   .outline_thickness = theme.outline_thickness,
									   .rounding_segs	  = 3,
								   });
					paint.set_hover_color(cell, active ? theme.color_accent0_light : theme.color_panel_light1);
					paint.set_press_color(cell, theme.color_accent0_dim);

					if (tooltips != nullptr)
						tooltips->set_tooltip(cell, {.text = "Click: Set Anchor | Shift+Click: Snap Position & Anchor"});

					anchor_cell_context_t* ctx = new anchor_cell_context_t();
					ctx->owner				   = this;
					ctx->cell				   = cell;
					ctx->col				   = c;
					ctx->row				   = r;
					_inspector_anchor_cells.push_back(ctx);

					ui::listener_bundle_t cell_listener = {};
					cell_listener.on_click				= on_anchor_cell_click;
					cell_listener.user_data				= ctx;
					_ui->get_input().set_listener(cell, cell_listener);
				}
			}
		}

		{
			const editor_property_row_t row	 = editor_misc_widgets_t::make_property_row_with_label(*_ui, layout_body, "Anchor");
			tree.in(row.right).child_spacing = 4.0f;

			u8*				   ax_ptr = reinterpret_cast<u8*>(&node->layout.anchor_x);
			editor_dropdown_t* dd_x	  = new editor_dropdown_t();
			dd_x->init(*_ui,
					   row.right,
					   {
						   .items	   = ANCHOR_ITEMS,
						   .field	   = {.fields = {.data = &ax_ptr, .size = 1}, .field_size = sizeof(ui::anchor_e)},
						   .callbacks  = structural_cb,
						   .item_count = static_cast<u16>(std::size(ANCHOR_ITEMS)),
						   .width	   = editor_dropdown_width_e::parent_relative,
						   .pos_y	   = editor_dropdown_pos_y_e::center,
					   });
			fit_row_control(*_ui, dd_x->get_root());
			_inspector_dropdowns.push_back(dd_x);

			u8*				   ay_ptr = reinterpret_cast<u8*>(&node->layout.anchor_y);
			editor_dropdown_t* dd_y	  = new editor_dropdown_t();
			dd_y->init(*_ui,
					   row.right,
					   {
						   .items	   = ANCHOR_ITEMS,
						   .field	   = {.fields = {.data = &ay_ptr, .size = 1}, .field_size = sizeof(ui::anchor_e)},
						   .callbacks  = structural_cb,
						   .item_count = static_cast<u16>(std::size(ANCHOR_ITEMS)),
						   .width	   = editor_dropdown_width_e::parent_relative,
						   .pos_y	   = editor_dropdown_pos_y_e::center,
					   });
			fit_row_control(*_ui, dd_y->get_root());
			_inspector_dropdowns.push_back(dd_y);
		}

		{
			const editor_property_row_t row	 = editor_misc_widgets_t::make_property_row_with_label(*_ui, layout_body, "Pos Mode");
			tree.in(row.right).child_spacing = 4.0f;

			u8*				   px_ptr = reinterpret_cast<u8*>(&node->layout.pos_mode_x);
			editor_dropdown_t* dd_x	  = new editor_dropdown_t();
			dd_x->init(*_ui,
					   row.right,
					   {
						   .items	   = POS_MODE_ITEMS,
						   .field	   = {.fields = {.data = &px_ptr, .size = 1}, .field_size = sizeof(ui::pos_mode_e)},
						   .callbacks  = structural_cb,
						   .item_count = static_cast<u16>(std::size(POS_MODE_ITEMS)),
						   .width	   = editor_dropdown_width_e::parent_relative,
						   .pos_y	   = editor_dropdown_pos_y_e::center,
					   });
			fit_row_control(*_ui, dd_x->get_root());
			_inspector_dropdowns.push_back(dd_x);

			u8*				   py_ptr = reinterpret_cast<u8*>(&node->layout.pos_mode_y);
			editor_dropdown_t* dd_y	  = new editor_dropdown_t();
			dd_y->init(*_ui,
					   row.right,
					   {
						   .items	   = POS_MODE_ITEMS,
						   .field	   = {.fields = {.data = &py_ptr, .size = 1}, .field_size = sizeof(ui::pos_mode_e)},
						   .callbacks  = structural_cb,
						   .item_count = static_cast<u16>(std::size(POS_MODE_ITEMS)),
						   .width	   = editor_dropdown_width_e::parent_relative,
						   .pos_y	   = editor_dropdown_pos_y_e::center,
					   });
			fit_row_control(*_ui, dd_y->get_root());
			_inspector_dropdowns.push_back(dd_y);
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, layout_body, "Pos");
			vec2f_t*					ptr = &node->layout.pos_value;
			editor_vec2_field_t*		v2	= new editor_vec2_field_t();
			v2->init(*_ui,
					 row.right,
					 {
						 .width		= {.mode = editor_widget_width_e::fill},
						 .field		= {.fields = {.data = &ptr, .size = 1}},
						 .callbacks = live_cb,
						 .increment = 0.05f,
					 });
			fit_row_control(*_ui, v2->get_root());
			_inspector_vec2s.push_back(v2);
		}

		{
			const editor_property_row_t row	 = editor_misc_widgets_t::make_property_row_with_label(*_ui, layout_body, "Size Mode");
			tree.in(row.right).child_spacing = 4.0f;

			u8*				   sx_ptr = reinterpret_cast<u8*>(&node->layout.size_mode_x);
			editor_dropdown_t* dd_x	  = new editor_dropdown_t();
			dd_x->init(*_ui,
					   row.right,
					   {
						   .items	   = SIZE_MODE_ITEMS,
						   .field	   = {.fields = {.data = &sx_ptr, .size = 1}, .field_size = sizeof(ui::axis_mode_e)},
						   .callbacks  = live_cb,
						   .item_count = static_cast<u16>(std::size(SIZE_MODE_ITEMS)),
						   .width	   = editor_dropdown_width_e::parent_relative,
						   .pos_y	   = editor_dropdown_pos_y_e::center,
					   });
			fit_row_control(*_ui, dd_x->get_root());
			_inspector_dropdowns.push_back(dd_x);

			u8*				   sy_ptr = reinterpret_cast<u8*>(&node->layout.size_mode_y);
			editor_dropdown_t* dd_y	  = new editor_dropdown_t();
			dd_y->init(*_ui,
					   row.right,
					   {
						   .items	   = SIZE_MODE_ITEMS,
						   .field	   = {.fields = {.data = &sy_ptr, .size = 1}, .field_size = sizeof(ui::axis_mode_e)},
						   .callbacks  = live_cb,
						   .item_count = static_cast<u16>(std::size(SIZE_MODE_ITEMS)),
						   .width	   = editor_dropdown_width_e::parent_relative,
						   .pos_y	   = editor_dropdown_pos_y_e::center,
					   });
			fit_row_control(*_ui, dd_y->get_root());
			_inspector_dropdowns.push_back(dd_y);
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, layout_body, "Size");
			vec2f_t*					ptr = &node->layout.size_value;
			editor_vec2_field_t*		v2	= new editor_vec2_field_t();
			v2->init(*_ui,
					 row.right,
					 {
						 .width		= {.mode = editor_widget_width_e::fill},
						 .field		= {.fields = {.data = &ptr, .size = 1}},
						 .callbacks = live_cb,
						 .increment = 1.0f,
					 });
			fit_row_control(*_ui, v2->get_root());
			_inspector_vec2s.push_back(v2);
		}

		add_dropdown_row(layout_body, "Flow", reinterpret_cast<u8*>(&node->layout.flow), sizeof(ui::flow_e), FLOW_ITEMS, static_cast<u16>(std::size(FLOW_ITEMS)), live_cb);
		add_float_row(layout_body, "Child Spacing", node->layout.child_spacing, 0.5f, 0.0f, 128.0f, true, false);

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(*_ui, layout_body, "Margins");
			vec4f_t*					ptr = &node->layout.child_margins;
			editor_vec4_field_t*		v4	= new editor_vec4_field_t();
			v4->init(*_ui,
					 row.right,
					 {
						 .width		= {.mode = editor_widget_width_e::fill},
						 .field		= {.fields = {.data = &ptr, .size = 1}},
						 .callbacks = live_cb,
						 .increment = 1.0f,
					 });
			fit_row_control(*_ui, v4->get_root());
			_inspector_vec4s.push_back(v4);
		}

		// section 3: appearance
		const char* app_title = "Appearance (None)";

		if (node->paint_kind == ui::paint_kind_e::rect)
			app_title = "Appearance (Rect)";
		else if (node->paint_kind == ui::paint_kind_e::text)
			app_title = "Appearance (Text)";

		const ui::widget_id_t app_body = add_fold(app_title, false);
		add_dropdown_row(app_body, "Paint Kind", reinterpret_cast<u8*>(&node->paint_kind), sizeof(ui::paint_kind_e), PAINT_KIND_ITEMS, static_cast<u16>(std::size(PAINT_KIND_ITEMS)), structural_cb);

		if (node->paint_kind == ui::paint_kind_e::rect)
		{
			add_bool_row(app_body, "Filled", reinterpret_cast<u8*>(&node->rect.filled), sizeof(bool), live_cb);
			add_color_row(app_body, "Fill Color A", node->rect.fill_color_a);
			add_dropdown_row(app_body, "Gradient", reinterpret_cast<u8*>(&node->rect.gradient), sizeof(ui::vg_gradient_e), GRADIENT_ITEMS, static_cast<u16>(std::size(GRADIENT_ITEMS)), live_cb);
			add_color_row(app_body, "Fill Color B", node->rect.fill_color_b);
			add_state_color_row(app_body, "Hover Color", &_state_hover_proxy, node->hover_color);
			add_state_color_row(app_body, "Press Color", &_state_press_proxy, node->press_color);
			add_float_row(app_body, "Rounding", node->rect.rounding, 0.5f, 0.0f, 48.0f, true, true);
			add_color_row(app_body, "Outline Color", node->rect.outline_color);
			add_float_row(app_body, "Outline Width", node->rect.outline_thickness, 0.25f, 0.0f, 16.0f, true, false);
		}
		else if (node->paint_kind == ui::paint_kind_e::text)
		{
			add_string_row(app_body, "Text", node->text, live_cb);
			add_reference_row(app_body, "Font", node->text_style.font, "font"_hs);
			add_float_row(app_body, "Point Size", node->text_style.point_size, 0.5f, 4.0f, 128.0f, true, false);
			add_color_row(app_body, "Text Color", node->text_style.color);
			add_state_color_row(app_body, "Hover Color", &_state_hover_proxy, node->hover_color);
			add_state_color_row(app_body, "Press Color", &_state_press_proxy, node->press_color);
			add_dropdown_row(app_body, "Raster Mode", reinterpret_cast<u8*>(&node->text_style.raster_mode), sizeof(ui::glyph_raster_mode_e), RASTER_MODE_ITEMS, static_cast<u16>(std::size(RASTER_MODE_ITEMS)), live_cb);
			add_bool_row(app_body, "Tight Bounds", reinterpret_cast<u8*>(&node->text_style.tight_bounds), sizeof(bool), live_cb);
		}

		// section 4: shader & texture
		const ui::widget_id_t shader_body = add_fold("Shader & Texture", false);
		add_reference_row(shader_body, "Shader", node->shader, "shader"_hs);
		add_reference_row(shader_body, "Texture", node->texture, "texture"_hs);

		// section 5: interactive states (folded by default)
		const ui::widget_id_t states_body = add_fold("Interactive States", true);
		add_state_color_row(states_body, "Focus Color", &_state_focus_proxy, node->focus_color);
		add_state_color_row(states_body, "Disabled Color", &_state_disabled_proxy, node->disabled_color);

		for (editor_widget_fold_t* fold : _inspector_folds)
			editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, fold->get_body());
	}

	void editor_panel_widget_editor_t::apply_anchor_preset(u8 col, u8 row, bool snap_position)
	{
		widget_node_def_t* node = _widget_def.find_node(_selected_node_guid);

		if (node == nullptr)
			return;

		const widget_def_t previous = _widget_def;

		const f32		   rel_values[3]  = {0.0f, 0.5f, 1.0f};
		const ui::anchor_e anchor_vals[3] = {ui::anchor_e::start, ui::anchor_e::center, ui::anchor_e::end};

		node->layout.anchor_x = anchor_vals[col % 3];
		node->layout.anchor_y = anchor_vals[row % 3];

		if (snap_position)
		{
			node->layout.pos_mode_x	 = ui::pos_mode_e::relative_in_parent;
			node->layout.pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
			node->layout.pos_value.x = rel_values[col % 3];
			node->layout.pos_value.y = rel_values[row % 3];
		}

		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::on_prop_edit_begin(void* user_data)
	{
		static_cast<editor_panel_widget_editor_t*>(user_data)->begin_property_edit();
	}

	void editor_panel_widget_editor_t::on_prop_edited(void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);

		if (widget_node_def_t* node = panel._widget_def.find_node(panel._selected_node_guid); node != nullptr)
			sync_node_derived_fields(*node);

		panel._preview_dirty = true;
	}

	void editor_panel_widget_editor_t::on_prop_edit_submitted(void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);

		if (widget_node_def_t* node = panel._widget_def.find_node(panel._selected_node_guid); node != nullptr)
			sync_node_derived_fields(*node);

		panel.submit_property_edit();
	}

	void editor_panel_widget_editor_t::on_prop_structural_submitted(void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);
		panel.submit_property_edit();
		panel._hierarchy_dirty = true;
		panel._inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::on_anchor_cell_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		const bool					 snap_pos = process::is_key_down(static_cast<u16>(input_code::key_lshift)) || process::is_key_down(static_cast<u16>(input_code::key_rshift));
		const anchor_cell_context_t& ctx	  = *static_cast<const anchor_cell_context_t*>(user_data);
		ctx.owner->apply_anchor_preset(ctx.col, ctx.row, snap_pos);
	}

	void editor_panel_widget_editor_t::on_flag_checkbox_submitted(void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);
		widget_node_def_t*			  node	= panel._widget_def.find_node(panel._selected_node_guid);

		if (node == nullptr)
			return;

		set_widget_flag(node->layout.flags, ui::wf_visible, panel._flag_visible_proxy != 0);
		set_widget_flag(node->layout.flags, ui::wf_disabled, panel._flag_enabled_proxy == 0);
		set_widget_flag(node->layout.flags, ui::wf_input, panel._flag_input_proxy != 0);
		set_widget_flag(node->layout.flags, ui::wf_focusable, panel._flag_focusable_proxy != 0);
		set_widget_flag(node->layout.flags, ui::wf_overlay, panel._flag_overlay_proxy != 0);
		set_state_flag(node->state_flags, ui::psf_has_hover, panel._state_hover_proxy != 0);
		set_state_flag(node->state_flags, ui::psf_has_press, panel._state_press_proxy != 0);
		set_state_flag(node->state_flags, ui::psf_has_focus, panel._state_focus_proxy != 0);
		set_state_flag(node->state_flags, ui::psf_has_disabled, panel._state_disabled_proxy != 0);
		panel._preview_dirty = true;
	}
}
