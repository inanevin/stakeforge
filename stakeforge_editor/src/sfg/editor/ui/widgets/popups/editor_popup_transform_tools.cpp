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

#include "editor/ui/widgets/popups/editor_popup_transform_tools.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"

#include <sfg/core/io/assert.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		void add_section_header(ui::ui_context& ui, ui::widget_id_t parent, const char* title)
		{
			ui::layout_tree_t&	  tree	= ui.get_tree();
			ui::paint_layer_t&	  paint = ui.get_paint();
			const editor_theme_t& theme = editor_theme_t::get();

			const ui::widget_id_t header = ui.allocate_widget();
			ui.set_widget_debug_name(header, "transform_tools_section");
			tree.attach(parent, header);
			tree.draw_order(header) = tree.draw_order_const(parent) + 1;

			ui::layout_in_t& header_in = tree.in(header);
			header_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
			header_in.size_mode_y	   = ui::axis_mode_e::fixed;
			header_in.size_value	   = {1.0f, theme.item_height};
			header_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
			header_in.flow			   = ui::flow_e::row;

			const ui::vg_rect_paint_t bg = {
				.fill_color_a = theme.color_frame_dark,
				.fill_color_b = theme.color_frame_dark,
			};

			paint.set_rect(header, bg);

			const ui::widget_id_t label = ui.allocate_widget();
			ui.set_widget_debug_name(label, "transform_tools_section_label");
			tree.attach(header, label);
			tree.draw_order(label) = tree.draw_order_const(header) + 1;

			ui::layout_in_t& label_in = tree.in(label);
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value.y	  = 0.5f;
			label_in.anchor_y		  = ui::anchor_e::center;

			ui.set_widget_text(label, title);

			paint.set_text(label,
						   ui.widget_text(label),
						   ui.widget_text_len(label),
						   {
							   .font		= theme.font_title_bold,
							   .color		= theme.color_text0,
							   .point_size	= theme.text_small_px_size,
							   .spacing		= 0,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });
		}

		void center_row_widget_y(ui::layout_tree_t& tree, ui::widget_id_t widget)
		{
			ui::layout_in_t& in = tree.in(widget);
			in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			in.pos_value.y		= 0.5f;
			in.anchor_y			= ui::anchor_e::center;
		}

		void configure_row_fill_button(ui::layout_tree_t& tree, ui::widget_id_t widget)
		{
			ui::layout_in_t& in = tree.in(widget);
			in.size_mode_x		= ui::axis_mode_e::fill;
			in.size_value.x		= 1.0f;
			in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			in.pos_value.y		= 0.5f;
			in.anchor_y			= ui::anchor_e::center;
		}
	}

	void editor_popup_transform_tools_t::init(ui::ui_context& ui, ui::widget_id_t parent, const editor_popup_transform_tools_config_t& config)
	{
		SFG_ASSERT(config.state != nullptr);

		_ui	   = &ui;
		_state = config.state;
		_world = config.world;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "transform_tools_popup");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::fixed;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value.x	 = theme.item_width * 3.8f;
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;

		// -----------------------------------------------------------------------------
		// Align
		// -----------------------------------------------------------------------------

		add_section_header(ui, _root, "ALIGN");

		{
			const editor_property_row_t row			  = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Reference");
			const char*					ref_labels[4] = {"Anchor", "Min", "Center", "Max"};

			for (u8 i = 0; i < 4; ++i)
			{
				_align_ref_bindings[i] = {.popup = this, .value = i};

				_align_ref_buttons[i].init(ui,
										   row.right,
										   {
											   .text			   = ref_labels[i],
											   .width			   = {.mode = editor_widget_width_e::fill, .value = 1.0f},
											   .elevate_draw_order = true,
										   });

				configure_row_fill_button(tree, _align_ref_buttons[i].get_root());

				ui::listener_bundle_t listener = {};
				listener.user_data			   = &_align_ref_bindings[i];
				listener.on_click			   = on_align_ref_clicked;
				ui.get_input().set_listener(_align_ref_buttons[i].get_root(), listener);
			}
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Use Bounds");
			u8*							ptr = &_state->align_use_bounds;

			_align_bounds_checkbox.init(ui,
										row.right,
										{
											.field = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(u8)},
										});

			center_row_widget_y(tree, _align_bounds_checkbox.get_root());
		}

		{
			const editor_property_row_t row			   = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Align Axis");
			const char*					axis_labels[3] = {"X", "Y", "Z"};

			for (u8 i = 0; i < 3; ++i)
			{
				_align_axis_bindings[i] = {.popup = this, .value = i};

				_align_axis_buttons[i].init(ui,
											row.right,
											{
												.text				= axis_labels[i],
												.width				= {.mode = editor_widget_width_e::fill, .value = 1.0f},
												.elevate_draw_order = true,
											});

				configure_row_fill_button(tree, _align_axis_buttons[i].get_root());

				ui::listener_bundle_t listener = {};
				listener.user_data			   = &_align_axis_bindings[i];
				listener.on_click			   = on_align_axis_clicked;
				ui.get_input().set_listener(_align_axis_buttons[i].get_root(), listener);
			}
		}

		editor_dividers_t::add_divider_hor(ui, _root, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		// -----------------------------------------------------------------------------
		// Distribute
		// -----------------------------------------------------------------------------

		add_section_header(ui, _root, "DISTRIBUTE");

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Even Gaps");
			u8*							ptr = &_state->distribute_use_bounds;

			_distribute_bounds_checkbox.init(ui,
											 row.right,
											 {
												 .field = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(u8)},
											 });

			center_row_widget_y(tree, _distribute_bounds_checkbox.get_root());
		}

		{
			const editor_property_row_t row			   = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Distribute");
			const char*					axis_labels[3] = {"X", "Y", "Z"};

			for (u8 i = 0; i < 3; ++i)
			{
				_distribute_axis_bindings[i] = {.popup = this, .value = i};

				_distribute_axis_buttons[i].init(ui,
												 row.right,
												 {
													 .text				 = axis_labels[i],
													 .width				 = {.mode = editor_widget_width_e::fill, .value = 1.0f},
													 .elevate_draw_order = true,
												 });

				configure_row_fill_button(tree, _distribute_axis_buttons[i].get_root());

				ui::listener_bundle_t listener = {};
				listener.user_data			   = &_distribute_axis_bindings[i];
				listener.on_click			   = on_distribute_axis_clicked;
				ui.get_input().set_listener(_distribute_axis_buttons[i].get_root(), listener);
			}
		}

		editor_dividers_t::add_divider_hor(ui, _root, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		// -----------------------------------------------------------------------------
		// Mirror
		// -----------------------------------------------------------------------------

		add_section_header(ui, _root, "MIRROR");

		{
			const editor_property_row_t row				= editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Pivot");
			const char*					pivot_labels[3] = {"Center", "Anchor", "Origin"};

			for (u8 i = 0; i < 3; ++i)
			{
				_mirror_pivot_bindings[i] = {.popup = this, .value = i};

				_mirror_pivot_buttons[i].init(ui,
											  row.right,
											  {
												  .text				  = pivot_labels[i],
												  .width			  = {.mode = editor_widget_width_e::fill, .value = 1.0f},
												  .elevate_draw_order = true,
											  });

				configure_row_fill_button(tree, _mirror_pivot_buttons[i].get_root());

				ui::listener_bundle_t listener = {};
				listener.user_data			   = &_mirror_pivot_bindings[i];
				listener.on_click			   = on_mirror_pivot_clicked;
				ui.get_input().set_listener(_mirror_pivot_buttons[i].get_root(), listener);
			}
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Duplicate");
			u8*							ptr = &_state->mirror_duplicate;

			_mirror_duplicate_checkbox.init(ui,
											row.right,
											{
												.field = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(u8)},
											});

			center_row_widget_y(tree, _mirror_duplicate_checkbox.get_root());
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Mirror Rotation");
			u8*							ptr = &_state->mirror_rotation;

			_mirror_rotation_checkbox.init(ui,
										   row.right,
										   {
											   .field = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(u8)},
										   });

			center_row_widget_y(tree, _mirror_rotation_checkbox.get_root());
		}

		{
			const editor_property_row_t row			   = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Mirror Axis");
			const char*					axis_labels[3] = {"X", "Y", "Z"};

			for (u8 i = 0; i < 3; ++i)
			{
				_mirror_axis_bindings[i] = {.popup = this, .value = i};

				_mirror_axis_buttons[i].init(ui,
											 row.right,
											 {
												 .text				 = axis_labels[i],
												 .width				 = {.mode = editor_widget_width_e::fill, .value = 1.0f},
												 .elevate_draw_order = true,
											 });

				configure_row_fill_button(tree, _mirror_axis_buttons[i].get_root());

				ui::listener_bundle_t listener = {};
				listener.user_data			   = &_mirror_axis_bindings[i];
				listener.on_click			   = on_mirror_axis_clicked;
				ui.get_input().set_listener(_mirror_axis_buttons[i].get_root(), listener);
			}
		}

		editor_dividers_t::add_divider_hor(ui, _root, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		// -----------------------------------------------------------------------------
		// Randomize
		// -----------------------------------------------------------------------------

		add_section_header(ui, _root, "RANDOMIZE");

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Position +/-");
			vec3f_t*					ptr = &_state->rand_pos_range;

			_rand_pos_field.init(ui,
								 row.right,
								 {
									 .width		= {.mode = editor_widget_width_e::fill, .value = 1.0f},
									 .field		= {.fields = {.data = &ptr, .size = 1}},
									 .increment = 0.1f,
								 });

			center_row_widget_y(tree, _rand_pos_field.get_root());
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Rotation +/-");
			vec3f_t*					ptr = &_state->rand_rot_range;

			_rand_rot_field.init(ui,
								 row.right,
								 {
									 .width		= {.mode = editor_widget_width_e::fill, .value = 1.0f},
									 .field		= {.fields = {.data = &ptr, .size = 1}},
									 .increment = 1.0f,
								 });

			center_row_widget_y(tree, _rand_rot_field.get_root());
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Scale Min");
			vec3f_t*					ptr = &_state->rand_scale_min;

			_rand_scale_min_field.init(ui,
									   row.right,
									   {
										   .width	  = {.mode = editor_widget_width_e::fill, .value = 1.0f},
										   .field	  = {.fields = {.data = &ptr, .size = 1}},
										   .increment = 0.05f,
									   });

			center_row_widget_y(tree, _rand_scale_min_field.get_root());
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Scale Max");
			vec3f_t*					ptr = &_state->rand_scale_max;

			_rand_scale_max_field.init(ui,
									   row.right,
									   {
										   .width	  = {.mode = editor_widget_width_e::fill, .value = 1.0f},
										   .field	  = {.fields = {.data = &ptr, .size = 1}},
										   .increment = 0.05f,
									   });

			center_row_widget_y(tree, _rand_scale_max_field.get_root());
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Uniform Scale");
			u8*							ptr = &_state->rand_uniform_scale;

			_rand_uniform_scale_checkbox.init(ui,
											  row.right,
											  {
												  .field = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(u8)},
											  });

			center_row_widget_y(tree, _rand_uniform_scale_checkbox.get_root());
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Local Space");
			u8*							ptr = &_state->rand_local_space;

			_rand_local_space_checkbox.init(ui,
											row.right,
											{
												.field = {.fields = {.data = &ptr, .size = 1}, .field_size = sizeof(u8)},
											});

			center_row_widget_y(tree, _rand_local_space_checkbox.get_root());
		}

		{
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _root, "Seed");
			u8*							ptr = reinterpret_cast<u8*>(&_state->rand_seed);

			_rand_seed_field.init(ui,
								  row.right,
								  {
									  .field =
										  {
											  .fields	  = {.data = &ptr, .size = 1},
											  .field_size = sizeof(u32),
											  .type		  = editor_input_field_field_type_e::pod_number,
										  },
									  .increment  = 1.0f,
									  .min_value  = 0.0f,
									  .max_value  = 1000000.0f,
									  .is_integer = true,
								  });

			center_row_widget_y(tree, _rand_seed_field.get_root());

			ui::layout_in_t& seed_in = tree.in(_rand_seed_field.get_root());
			seed_in.size_mode_x		 = ui::axis_mode_e::fill;
			seed_in.size_value.x	 = 1.0f;
		}

		{
			const ui::widget_id_t apply_row = ui.allocate_widget();
			ui.set_widget_debug_name(apply_row, "transform_tools_apply_row");
			tree.attach(_root, apply_row);

			ui::layout_in_t& apply_in = tree.in(apply_row);
			apply_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
			apply_in.size_mode_y	  = ui::axis_mode_e::fixed;
			apply_in.size_value		  = {1.0f, theme.action_button_height + theme.margin_vertical * 2.0f};
			apply_in.child_margins	  = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};
			apply_in.flow			  = ui::flow_e::row;

			_randomize_apply_button.init(ui,
										 apply_row,
										 {
											 .text				 = "Apply Randomize",
											 .width				 = {.mode = editor_widget_width_e::fill, .value = 1.0f},
											 .style				 = editor_widget_button_style_e::accent_subtle,
											 .elevate_draw_order = true,
										 });

			tree.in(_randomize_apply_button.get_root()).size_mode_x = ui::axis_mode_e::fill;

			ui::listener_bundle_t listener = {};
			listener.user_data			   = this;
			listener.on_click			   = on_randomize_apply_clicked;
			ui.get_input().set_listener(_randomize_apply_button.get_root(), listener);
		}

		refresh_mode_buttons();
	}

	void editor_popup_transform_tools_t::uninit()
	{
		_randomize_apply_button.uninit();
		_rand_seed_field.uninit();
		_rand_local_space_checkbox.uninit();
		_rand_uniform_scale_checkbox.uninit();
		_rand_scale_max_field.uninit();
		_rand_scale_min_field.uninit();
		_rand_rot_field.uninit();
		_rand_pos_field.uninit();

		for (editor_widget_button_t& button : _mirror_axis_buttons)
			button.uninit();

		_mirror_rotation_checkbox.uninit();
		_mirror_duplicate_checkbox.uninit();

		for (editor_widget_button_t& button : _mirror_pivot_buttons)
			button.uninit();

		for (editor_widget_button_t& button : _distribute_axis_buttons)
			button.uninit();

		_distribute_bounds_checkbox.uninit();

		for (editor_widget_button_t& button : _align_axis_buttons)
			button.uninit();

		_align_bounds_checkbox.uninit();

		for (editor_widget_button_t& button : _align_ref_buttons)
			button.uninit();

		_ui->deallocate_widget(_root);

		_state = nullptr;
		_ui	   = nullptr;
		_world = {};
		_root  = NULL_WIDGET;
	}

	void editor_popup_transform_tools_t::refresh_mode_buttons()
	{
		for (u8 i = 0; i < 4; ++i)
		{
			const bool selected = static_cast<u8>(_state->align_reference) == i;
			_align_ref_buttons[i].set_style(selected ? editor_widget_button_style_e::accent_subtle : editor_widget_button_style_e::normal);
		}

		for (u8 i = 0; i < 3; ++i)
		{
			const bool selected = static_cast<u8>(_state->mirror_pivot) == i;
			_mirror_pivot_buttons[i].set_style(selected ? editor_widget_button_style_e::accent_subtle : editor_widget_button_style_e::normal);
		}
	}

	void editor_popup_transform_tools_t::on_align_ref_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		action_binding_t& binding			   = *static_cast<action_binding_t*>(user_data);
		binding.popup->_state->align_reference = static_cast<editor_align_reference_e>(binding.value);
		binding.popup->refresh_mode_buttons();
	}

	void editor_popup_transform_tools_t::on_align_axis_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		action_binding_t&		  binding = *static_cast<action_binding_t*>(user_data);
		const editor_align_desc_t desc	  = {
			.axis		= binding.value,
			.reference	= binding.popup->_state->align_reference,
			.use_bounds = binding.popup->_state->align_use_bounds != 0,
		};

		editor_commands_world_view_t::align_selection(binding.popup->_world, desc);
	}

	void editor_popup_transform_tools_t::on_distribute_axis_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		action_binding_t&			   binding = *static_cast<action_binding_t*>(user_data);
		const editor_distribute_desc_t desc	   = {
			.axis		= binding.value,
			.use_bounds = binding.popup->_state->distribute_use_bounds != 0,
		};

		editor_commands_world_view_t::distribute_selection(binding.popup->_world, desc);
	}

	void editor_popup_transform_tools_t::on_mirror_pivot_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		action_binding_t& binding			= *static_cast<action_binding_t*>(user_data);
		binding.popup->_state->mirror_pivot = static_cast<editor_mirror_pivot_e>(binding.value);
		binding.popup->refresh_mode_buttons();
	}

	void editor_popup_transform_tools_t::on_mirror_axis_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		action_binding_t&		   binding = *static_cast<action_binding_t*>(user_data);
		const editor_mirror_desc_t desc	   = {
			.axis			 = binding.value,
			.pivot			 = binding.popup->_state->mirror_pivot,
			.duplicate		 = binding.popup->_state->mirror_duplicate != 0,
			.mirror_rotation = binding.popup->_state->mirror_rotation != 0,
		};

		editor_commands_world_view_t::mirror_selection(binding.popup->_world, desc);
	}

	void editor_popup_transform_tools_t::on_randomize_apply_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_popup_transform_tools_t& popup = *static_cast<editor_popup_transform_tools_t*>(user_data);
		const editor_randomize_desc_t	desc  = {
			.pos_range		   = popup._state->rand_pos_range,
			.rot_range_degrees = popup._state->rand_rot_range,
			.scale_min		   = popup._state->rand_scale_min,
			.scale_max		   = popup._state->rand_scale_max,
			.seed			   = popup._state->rand_seed,
			.uniform_scale	   = popup._state->rand_uniform_scale != 0,
			.local_space	   = popup._state->rand_local_space != 0,
		};

		if (editor_commands_world_view_t::randomize_selection(popup._world, desc))
		{
			++popup._state->rand_seed;
			popup._rand_seed_field.refresh_field_data();
		}
	}
}
