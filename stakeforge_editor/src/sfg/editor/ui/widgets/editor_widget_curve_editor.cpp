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

#include "editor/ui/widgets/editor_widget_curve_editor.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_curve.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	void editor_widget_curve_editor_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "curve_editor");
		tree.attach(parent, _root);

		ui::layout_in_t& input = tree.in(_root);
		input.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		input.pos_mode_y	   = ui::pos_mode_e::flow;
		input.pos_value		   = vec2f_t::zero;
		input.size_mode_x	   = ui::axis_mode_e::parent_relative;
		input.size_mode_y	   = ui::axis_mode_e::sum_children;
		input.size_value	   = {1.0f, 1.0f};
		input.flow			   = ui::flow_e::column;
		input.child_spacing	   = theme.item_spacing;
		input.child_margins	   = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};

		_fold.init(ui, _root, {.label = "Curve", .badge = "256", .folded = false});
		init_properties(ui);
		tree.set_visible(_fold.get_root(), false, false);
	}

	void editor_widget_curve_editor_t::uninit()
	{
		clear_curve_edit();

		if (_curve_edit_initialized)
		{
			_curve_edit.uninit();
			_curve_edit_initialized = false;
		}

		editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(*_ui);
		tooltips->clear_tooltip(_mode_linear_btn);
		tooltips->clear_tooltip(_mode_step_btn);

		_granularity_input.uninit();
		_type_dropdown.uninit();
		_fold.uninit();
		_ui->deallocate_widget(_root);

		_curves.resize(0);
		_curve_ids.resize(0);
		_edit_previous_curves.resize(0);
		_edit_curve_ids.resize(0);

		_ui					= nullptr;
		_granularity_proxy	= 256;
		_root				= NULL_WIDGET;
		_props_container	= NULL_WIDGET;
		_mode_linear_btn	= NULL_WIDGET;
		_mode_linear_label	= NULL_WIDGET;
		_mode_step_btn		= NULL_WIDGET;
		_mode_step_label	= NULL_WIDGET;
		_edit_active		= false;
		_syncing_properties = false;
	}

	void editor_widget_curve_editor_t::init_properties(ui::ui_context_t& ui)
	{
		ui::layout_tree_t&			 tree	  = ui.get_tree();
		ui::paint_layer_t&			 paint	  = ui.get_paint();
		const editor_theme_t&		 theme	  = editor_theme_t::get();
		editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(ui);

		_props_container = ui.allocate_widget();
		ui.set_widget_debug_name(_props_container, "curve_editor_properties");
		tree.attach(_fold.get_body(), _props_container);

		ui::layout_in_t& props_in = tree.in(_props_container);
		props_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		props_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		props_in.size_value		  = {1.0f, 1.0f};
		props_in.flow			  = ui::flow_e::column;
		props_in.child_spacing	  = 0.0f;

		// type row
		const editor_property_row_t	 type_row	   = editor_misc_widgets_t::make_property_row_with_label(ui, _props_container, "Type");
		const editor_dropdown_item_t type_items[5] = {
			{.text = "X", .value = static_cast<u64>(curve_type_e::x)},
			{.text = "XY", .value = static_cast<u64>(curve_type_e::xy)},
			{.text = "XYZ", .value = static_cast<u64>(curve_type_e::xyz)},
			{.text = "XYZW", .value = static_cast<u64>(curve_type_e::xyzw)},
			{.text = "Color", .value = static_cast<u64>(curve_type_e::color)},
		};

		_type_dropdown.init(ui,
							type_row.right,
							{
								.items		= type_items,
								.selected	= get_selected_type,
								.pressed	= on_type_selected,
								.user_data	= this,
								.item_count = 5,
								.width		= editor_dropdown_width_e::parent_relative,
								.pos_y		= editor_dropdown_pos_y_e::center,
							});

		tree.in(_type_dropdown.get_root()).size_value.x = 1.0f;

		// mode segmented toggle row
		const editor_property_row_t mode_row = editor_misc_widgets_t::make_property_row_with_label(ui, _props_container, "Mode");

		const ui::widget_id_t mode_group = ui.allocate_widget();
		ui.set_widget_debug_name(mode_group, "curve_editor_mode_group");
		tree.attach(mode_row.right, mode_group);

		ui::layout_in_t& mode_group_in = tree.in(mode_group);
		mode_group_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		mode_group_in.pos_value.y	   = 0.5f;
		mode_group_in.anchor_y		   = ui::anchor_e::center;
		mode_group_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		mode_group_in.size_mode_y	   = ui::axis_mode_e::fixed;
		mode_group_in.size_value	   = {1.0f, theme.item_height};
		mode_group_in.flow			   = ui::flow_e::row;
		mode_group_in.child_spacing	   = 2.0f;

		const auto make_mode_btn = [&](const char* debug_name, const char* text, const char* tooltip, ui::on_mouse_fn on_click_fn, ui::widget_id_t& out_btn, ui::widget_id_t& out_lbl) {
			out_btn = ui.allocate_widget();
			ui.set_widget_debug_name(out_btn, debug_name);
			tree.attach(mode_group, out_btn);

			ui::layout_in_t& btn_in = tree.in(out_btn);
			btn_in.flags			= ui::wf_visible | ui::wf_input;
			btn_in.size_mode_x		= ui::axis_mode_e::fill;
			btn_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			btn_in.size_value		= {1.0f, 1.0f};

			ui.get_input().set_listener(out_btn, {.on_click = on_click_fn, .user_data = this});
			tooltips->set_tooltip(out_btn, {.text = tooltip});

			out_lbl = ui.allocate_widget();
			ui.set_widget_debug_name(out_lbl, "curve_editor_mode_label");
			tree.attach(out_btn, out_lbl);
			tree.draw_order(out_lbl) = tree.draw_order(out_btn) + 1;

			ui::layout_in_t& lbl_in = tree.in(out_lbl);
			lbl_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			lbl_in.pos_value		= {0.5f, 0.5f};
			lbl_in.anchor_x			= ui::anchor_e::center;
			lbl_in.anchor_y			= ui::anchor_e::center;
			ui.set_widget_text(out_lbl, text);
			paint.set_state_source(out_lbl, out_btn);
		};

		make_mode_btn("curve_editor_mode_linear", "Linear", "Linear interpolation between adjacent keys", on_mode_linear_clicked, _mode_linear_btn, _mode_linear_label);
		make_mode_btn("curve_editor_mode_step", "Step", "Constant step hold between adjacent keys", on_mode_step_clicked, _mode_step_btn, _mode_step_label);

		// granularity row
		const editor_property_row_t gran_row = editor_misc_widgets_t::make_property_row_with_label(ui, _props_container, "Granularity");
		u8*							gran_ptr = reinterpret_cast<u8*>(&_granularity_proxy);

		_granularity_input.init(ui,
								gran_row.right,
								{
									.field =
										{
											.fields		= {.data = &gran_ptr, .size = 1},
											.field_size = sizeof(u32),
											.type		= editor_input_field_field_type_e::pod_number,
										},
									.callbacks =
										{
											.edit_begin		= on_granularity_edit_begin,
											.edited			= on_granularity_edited,
											.edit_submitted = on_granularity_submitted,
											.user_data		= this,
										},
									.increment	   = 1.0f,
									.min_value	   = 2.0f,
									.max_value	   = 4096.0f,
									.is_integer	   = true,
									.is_clamped	   = true,
									.use_monospace = true,
								});

		ui::layout_in_t& gran_in = tree.in(_granularity_input.get_root());
		gran_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		gran_in.pos_value.y		 = 0.5f;
		gran_in.anchor_y		 = ui::anchor_e::center;
		gran_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		gran_in.size_value.x	 = 1.0f;

		editor_misc_widgets_t::apply_alternating_row_backgrounds(ui, _props_container);
	}

	void editor_widget_curve_editor_t::set_curves(span_t<const sid_t> curves)
	{
		clear_curve_edit();

		frame_vector_t<sid_t>		next_ids	= {};
		frame_vector_t<curve_def_t> next_curves = {};
		next_ids.reserve(curves.size);
		next_curves.reserve(curves.size);

		const editor_asset_manager_t& assets = editor_asset_manager_t::get();

		for (size_t index = 0; index < curves.size; ++index)
		{
			const sid_t			  curve_id = curves.data[index];
			const editor_asset_t* asset	   = assets.find_asset(curve_id);

			if (asset == nullptr || asset->descriptor != "curve"_hs || !asset->runtime.has_source)
				continue;

			curve_def_t definition = {};

			if (!editor_asset_io_t::load_source(asset->guid, definition))
				continue;

			std::sort(definition.keys.begin(), definition.keys.end(), [](const curve_key_t& left, const curve_key_t& right) { return left.time < right.time; });
			next_ids.push_back(curve_id);
			next_curves.push_back(std::move(definition));
		}

		bool same_selection = next_ids.size() == _curve_ids.size() && !next_ids.empty();

		if (same_selection)
		{
			for (size_t i = 0; i < next_ids.size(); ++i)
			{
				if (next_ids[i] != _curve_ids[i])
				{
					same_selection = false;
					break;
				}
			}
		}

		_curve_ids.assign(next_ids.begin(), next_ids.end());
		_curves.resize(0);
		_curves.reserve(next_curves.size());

		for (curve_def_t& def : next_curves)
			_curves.push_back(std::move(def));

		if (_curves.empty())
		{
			if (_curve_edit_initialized)
			{
				_curve_edit.uninit();
				_curve_edit_initialized = false;
			}

			_ui->get_tree().set_visible(_fold.get_root(), false, false);
			return;
		}

		_ui->get_tree().set_visible(_fold.get_root(), true, false);
		refresh_properties();

		if (!_curve_edit_initialized)
		{
			const editor_widget_callbacks_t callbacks{
				.edit_begin		= on_curve_edit_begin,
				.edited			= on_curve_edited,
				.edit_submitted = on_curve_edit_submitted,
				.user_data		= this,
			};

			_curve_edit.init(*_ui, _fold.get_body(), {.data = _curves.data(), .size = _curves.size()}, callbacks);
			_curve_edit_initialized = true;
		}
		else
		{
			_curve_edit.set_curves({.data = _curves.data(), .size = _curves.size()}, !same_selection);
		}
	}

	void editor_widget_curve_editor_t::refresh_properties()
	{
		if (_curves.empty())
			return;

		_syncing_properties = true;
		_granularity_proxy	= _curves[0].granularity;

		bool mixed_type = false;

		for (size_t i = 1; i < _curves.size(); ++i)
		{
			if (_curves[i].type != _curves[0].type)
			{
				mixed_type = true;
				break;
			}
		}

		_type_dropdown.set_mixed(mixed_type);
		_type_dropdown.refresh_title();

		if (!_granularity_input.is_editing())
			_granularity_input.refresh_field_data();

		refresh_mode_buttons();
		refresh_fold_badge();
		_syncing_properties = false;
	}

	void editor_widget_curve_editor_t::refresh_mode_buttons()
	{
		if (_curves.empty())
			return;

		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		bool mixed_mode = false;

		for (size_t i = 1; i < _curves.size(); ++i)
		{
			if (_curves[i].interpolation != _curves[0].interpolation)
			{
				mixed_mode = true;
				break;
			}
		}

		const auto style_mode_btn = [&](ui::widget_id_t btn, ui::widget_id_t lbl, bool active) {
			const ui::vg_rect_paint_t rect{
				.fill_color_a	   = active ? theme.color_button_accent_bg : theme.color_frame,
				.fill_color_b	   = active ? theme.color_button_accent_bg : theme.color_frame,
				.outline_color	   = active ? theme.color_button_accent_outline : theme.color_outline_light,
				.rounding		   = theme.item_rounding,
				.outline_thickness = theme.outline_thickness,
				.rounding_segs	   = 4,
			};

			paint.set_rect(btn, rect);
			paint.set_hover_color(btn, active ? theme.color_button_accent_hover : theme.color_panel);
			paint.set_press_color(btn, active ? theme.color_button_accent_press : theme.color_frame_dark);

			paint.set_text(lbl,
						   _ui->widget_text(lbl),
						   _ui->widget_text_len(lbl),
						   {
							   .font		= theme.font_default,
							   .color		= active ? theme.color_button_accent_text : theme.color_text1,
							   .point_size	= theme.text_default_px_size,
							   .spacing		= 0,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });
		};

		const bool is_linear = !mixed_mode && _curves[0].interpolation == curve_interpolation_e::linear;
		const bool is_step	 = !mixed_mode && _curves[0].interpolation == curve_interpolation_e::step;

		style_mode_btn(_mode_linear_btn, _mode_linear_label, is_linear);
		style_mode_btn(_mode_step_btn, _mode_step_label, is_step);
	}

	void editor_widget_curve_editor_t::refresh_fold_badge()
	{
		if (_curves.empty())
			return;

		char badge[24] = {};
		std::snprintf(badge, sizeof(badge), "%u", _curves[0].granularity);
		_fold.set_badge_text(badge);
	}

	void editor_widget_curve_editor_t::apply_interpolation(curve_interpolation_e interpolation)
	{
		if (_curves.empty())
			return;

		begin_curve_edit();

		for (curve_def_t& curve : _curves)
			curve.interpolation = interpolation;

		refresh_mode_buttons();
		submit_curve_edit();
	}

	void editor_widget_curve_editor_t::begin_curve_edit()
	{
		clear_curve_edit();
		_edit_previous_curves.assign(_curves.begin(), _curves.end());
		_edit_curve_ids.assign(_curve_ids.begin(), _curve_ids.end());
		_edit_active = true;
	}

	void editor_widget_curve_editor_t::submit_curve_edit()
	{
		if (!_edit_active)
			return;

		editor_command_curve_edit_t::edit({.data = _edit_curve_ids.data(), .size = _edit_curve_ids.size()}, {.data = _edit_previous_curves.data(), .size = _edit_previous_curves.size()}, {.data = _curves.data(), .size = _curves.size()});
		clear_curve_edit();

		frame_vector_t<sid_t> curve_ids = {};
		curve_ids.assign(_curve_ids.begin(), _curve_ids.end());
		set_curves({.data = curve_ids.data(), .size = curve_ids.size()});
	}

	void editor_widget_curve_editor_t::clear_curve_edit()
	{
		_edit_previous_curves.resize(0);
		_edit_curve_ids.resize(0);
		_edit_active = false;
	}

	u16 editor_widget_curve_editor_t::get_selected_type(void* user_data)
	{
		const editor_widget_curve_editor_t& editor = *static_cast<const editor_widget_curve_editor_t*>(user_data);
		return editor._curves.empty() ? 0 : static_cast<u16>(editor._curves[0].type);
	}

	void editor_widget_curve_editor_t::on_type_selected(u16 value, void* user_data)
	{
		editor_widget_curve_editor_t& editor = *static_cast<editor_widget_curve_editor_t*>(user_data);

		if (editor._curves.empty())
			return;

		const curve_type_e next_type = static_cast<curve_type_e>(value);
		editor.begin_curve_edit();

		for (curve_def_t& curve : editor._curves)
		{
			curve.type = next_type;

			if (next_type == curve_type_e::color)
			{
				for (curve_key_t& key : curve.keys)
				{
					key.value.x = math::clamp(key.value.x, 0.0f, 1.0f);
					key.value.y = math::clamp(key.value.y, 0.0f, 1.0f);
					key.value.z = math::clamp(key.value.z, 0.0f, 1.0f);
					key.value.w = math::clamp(key.value.w, 0.0f, 1.0f);
				}
			}
		}

		editor.submit_curve_edit();
	}

	void editor_widget_curve_editor_t::on_mode_linear_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_curve_editor_t*>(user_data)->apply_interpolation(curve_interpolation_e::linear);
	}

	void editor_widget_curve_editor_t::on_mode_step_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_curve_editor_t*>(user_data)->apply_interpolation(curve_interpolation_e::step);
	}

	void editor_widget_curve_editor_t::on_granularity_edit_begin(void* user_data)
	{
		editor_widget_curve_editor_t& editor = *static_cast<editor_widget_curve_editor_t*>(user_data);

		if (!editor._syncing_properties)
			editor.begin_curve_edit();
	}

	void editor_widget_curve_editor_t::on_granularity_edited(void* user_data)
	{
		editor_widget_curve_editor_t& editor = *static_cast<editor_widget_curve_editor_t*>(user_data);

		if (editor._syncing_properties || editor._curves.empty())
			return;

		const u32 clamped = math::clamp<u32>(editor._granularity_proxy, 2u, 4096u);

		for (curve_def_t& curve : editor._curves)
			curve.granularity = clamped;

		editor.refresh_fold_badge();
	}

	void editor_widget_curve_editor_t::on_granularity_submitted(void* user_data)
	{
		editor_widget_curve_editor_t& editor = *static_cast<editor_widget_curve_editor_t*>(user_data);

		if (!editor._syncing_properties)
			editor.submit_curve_edit();
	}

	void editor_widget_curve_editor_t::on_curve_edit_begin(void* user_data)
	{
		static_cast<editor_widget_curve_editor_t*>(user_data)->begin_curve_edit();
	}

	void editor_widget_curve_editor_t::on_curve_edited(void* user_data)
	{
	}

	void editor_widget_curve_editor_t::on_curve_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_curve_editor_t*>(user_data)->submit_curve_edit();
	}
}
