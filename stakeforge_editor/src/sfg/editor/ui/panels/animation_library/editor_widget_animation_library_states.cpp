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

#include "editor/ui/panels/animation_library/editor_widget_animation_library_states.hpp"
#include "editor/ui/panels/animation_library/editor_panel_animation_library.hpp"

#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_command_animation_library.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widget_reference.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"

#include <sfg/core/io/file_system.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/ui/vg/vg_canvas.hpp>

namespace sfg
{
#define ANIMATION_BLEND_PREVIEW_HEIGHT	  10.0f
#define ANIMATION_BLEND_1D_PREVIEW_HEIGHT 2.6f

	namespace
	{
		const char* blend_type_to_badge(animation_library_blend_type_e type)
		{
			switch (type)
			{
			case animation_library_blend_type_e::blend_1d:
				return "1D";
			case animation_library_blend_type_e::blend_2d:
				return "2D";
			default:
				return "No Blend";
			}
		}
	}

	struct editor_widget_animation_library_states_t::clip_controls_t
	{
		editor_widget_reference_t animation			   = {};
		editor_input_field_t	  start_time		   = {};
		editor_input_field_t	  playback_speed	   = {};
		editor_input_field_t	  blend_x			   = {};
		editor_input_field_t	  blend_y			   = {};
		editor_widget_fold_t	  fold				   = {};
		state_controls_t*		  state				   = nullptr;
		resource_handle_t		  animation_value	   = NULL_RESOURCE_HANDLE;
		resource_handle_t		  title_animation_guid = NULL_RESOURCE_HANDLE;
		vec2f_t					  drag_offset		   = vec2f_t::zero;
		u32						  index				   = 0;
		ui::widget_id_t			  diamond			   = NULL_WIDGET;
		ui::widget_id_t			  coordinates_frame	   = NULL_WIDGET;
		ui::widget_id_t			  coordinates		   = NULL_WIDGET;
		ui::widget_id_t			  blend_x_row		   = NULL_WIDGET;
		ui::widget_id_t			  blend_y_row		   = NULL_WIDGET;
		bool					  dragging			   = false;
		bool					  title_initialized	   = false;
	};

	struct editor_widget_animation_library_states_t::state_controls_t
	{
		clip_controls_t							  clips[MAX_ANIMATION_LIBRARY_STATE_CLIPS] = {};
		editor_input_field_t					  name									   = {};
		editor_input_field_t					  preview_x								   = {};
		editor_input_field_t					  preview_y								   = {};
		editor_input_field_t					  speed									   = {};
		editor_dropdown_t						  blend_type							   = {};
		editor_checkbox_t						  loop									   = {};
		editor_widget_fold_t					  fold									   = {};
		editor_widget_button_t					  add_clip								   = {};
		editor_widget_button_t					  clear_clips							   = {};
		editor_widget_button_t					  preview_state							   = {};
		vec2f_t									  preview_blend							   = vec2f_t::zero;
		editor_widget_animation_library_states_t* owner									   = nullptr;
		u32										  index									   = 0;
		u32										  _clip_count							   = 0;
		ui::widget_id_t							  properties_box						   = NULL_WIDGET;
		ui::widget_id_t							  preview_rows							   = NULL_WIDGET;
		ui::widget_id_t							  preview								   = NULL_WIDGET;
		ui::widget_id_t							  blend_frame							   = NULL_WIDGET;
		ui::widget_id_t							  clip_list								   = NULL_WIDGET;
		ui::widget_id_t							  clips_count_label						   = NULL_WIDGET;
		ui::widget_id_t							  preview_x_row							   = NULL_WIDGET;
		ui::widget_id_t							  preview_y_row							   = NULL_WIDGET;
		ui::widget_id_t							  preview_marker						   = NULL_WIDGET;
		ui::widget_id_t							  axis_left_label						   = NULL_WIDGET;
		ui::widget_id_t							  axis_right_label						   = NULL_WIDGET;
		ui::widget_id_t							  axis_top_label						   = NULL_WIDGET;
		ui::widget_id_t							  axis_bottom_label						   = NULL_WIDGET;
		ui::widget_id_t							  axis_center_label						   = NULL_WIDGET;
	};

	editor_widget_animation_library_states_t::editor_widget_animation_library_states_t()  = default;
	editor_widget_animation_library_states_t::~editor_widget_animation_library_states_t() = default;

	void editor_widget_animation_library_states_t::init(ui::ui_context& ui, ui::widget_id_t parent, editor_panel_animation_library_t& panel)
	{
		_ui	   = &ui;
		_panel = &panel;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		tree.attach(parent, _root);
		ui.set_widget_debug_name(_root, "animation_library_states");

		ui::layout_in_t& root_in = tree.in(_root);

		root_in.flow		  = ui::flow_e::column;
		root_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		root_in.size_value.x  = 1.0f;
		root_in.child_spacing = theme.item_spacing;

		const ui::widget_id_t actions = ui.allocate_widget();

		tree.attach(_root, actions);
		ui.set_widget_debug_name(actions, "animation_library_state_actions");

		ui::layout_in_t& actions_in = tree.in(actions);

		actions_in.flow			 = ui::flow_e::row;
		actions_in.size_mode_x	 = ui::axis_mode_e::parent_relative;
		actions_in.size_mode_y	 = ui::axis_mode_e::fixed;
		actions_in.size_value	 = {1.0f, theme.action_button_height};
		actions_in.child_spacing = theme.item_spacing;

		_add_state.init(ui, actions, {.text = "Add State", .height = theme.action_button_height, .style = editor_widget_button_style_e::accent_subtle});
		_clear_states.init(ui, actions, {.text = "Clear All", .height = theme.action_button_height, .style = editor_widget_button_style_e::normal});
		tree.in(_add_state.get_root()).size_mode_x	  = ui::axis_mode_e::fill;
		tree.in(_clear_states.get_root()).size_mode_x = ui::axis_mode_e::fill;
		ui.get_input().set_listener(_add_state.get_root(), {.on_click = on_states_pressed, .user_data = this});
		ui.get_input().set_listener(_clear_states.get_root(), {.on_click = on_states_pressed, .user_data = this});

		_list = ui.allocate_widget();
		tree.attach(_root, _list);

		ui::layout_in_t& list_in = tree.in(_list);

		list_in.flow		  = ui::flow_e::column;
		list_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		list_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		list_in.size_value.x  = 1.0f;
		list_in.child_spacing = theme.item_spacing;
	}

	void editor_widget_animation_library_states_t::uninit()
	{
		clear_controls();
		_add_state.uninit();
		_clear_states.uninit();
		_ui->deallocate_widget(_root);
		reset();
		_root  = NULL_WIDGET;
		_list  = NULL_WIDGET;
		_ui	   = nullptr;
		_panel = nullptr;
	}

	void editor_widget_animation_library_states_t::reset()
	{
		for (auto& states : _state_ui)
			states.resize(0);
	}

	void editor_widget_animation_library_states_t::clear_controls()
	{
		for (state_controls_t* controls : _controls)
		{
			for (u32 i = 0; i < controls->_clip_count; ++i)
			{
				clip_controls_t& clip = controls->clips[i];

				clip.animation.uninit();
				clip.start_time.uninit();
				clip.playback_speed.uninit();
				clip.blend_x.uninit();
				clip.blend_y.uninit();
				clip.fold.uninit();
			}

			controls->name.uninit();
			controls->speed.uninit();
			controls->preview_x.uninit();
			controls->preview_y.uninit();
			controls->preview_state.uninit();
			controls->blend_type.uninit();
			controls->loop.uninit();
			controls->add_clip.uninit();
			controls->clear_clips.uninit();
			controls->fold.uninit();

			delete controls;
		}

		_controls.resize(0);
		_layer = UINT32_MAX;
	}

	void editor_widget_animation_library_states_t::refresh()
	{
		clear_controls();
		_layer = _panel->_selected_layer;

		ui::layout_tree_t& tree = _ui->get_tree();

		if (_layer == UINT32_MAX)
		{
			tree.in(_root).flags |= ui::wf_disabled;
			_panel->_states_fold.set_badge_text("0");
			return;
		}

		tree.in(_root).flags &= ~ui::wf_disabled;

		const size_t count = _panel->_library.layers[_layer].states.size();

		_state_ui[_layer].resize(count);
		_controls.reserve(count);

		for (u32 i = 0; i < count; ++i)
			create_state(i);

		if (count == 0)
			tree.in(_clear_states.get_root()).flags |= ui::wf_disabled;
		else
			tree.in(_clear_states.get_root()).flags &= ~ui::wf_disabled;

		refresh_values();
	}

	ui::widget_id_t editor_widget_animation_library_states_t::init_number(ui::widget_id_t parent, editor_input_field_t& field, const char* label, f32& value, f32 minimum, f32 maximum, const editor_widget_callbacks_t* callbacks)
	{
		const editor_property_row_t row	 = editor_misc_widgets_t::make_property_row_with_label(*_ui, parent, label);
		u8*							data = reinterpret_cast<u8*>(&value);

		field.init(*_ui,
				   row.right,
				   {
					   .field	   = {.fields = {.data = &data, .size = 1}, .field_size = sizeof(value), .type = editor_input_field_field_type_e::pod_number, .is_slider = minimum == -1.0f && maximum == 1.0f},
					   .callbacks  = callbacks != nullptr ? *callbacks : editor_widget_callbacks_t{.edit_begin = on_edit_begin, .edited = on_edited, .edit_submitted = on_edit_submitted, .user_data = this},
					   .increment  = 0.01f,
					   .min_value  = minimum,
					   .max_value  = maximum,
					   .is_clamped = true,
				   });

		ui::layout_tree_t& tree = _ui->get_tree();
		ui::layout_in_t&   in	= tree.in(field.get_root());
		in.size_mode_x			= ui::axis_mode_e::fill;
		in.pos_mode_y			= ui::pos_mode_e::relative_in_parent;
		in.pos_value.y			= 0.5f;
		in.anchor_y				= ui::anchor_e::center;
		tree.in(row.label).flags &= ~ui::wf_input;

		return row.row;
	}

	void editor_widget_animation_library_states_t::create_state(u32 index)
	{
		_controls.push_back(new state_controls_t{});

		state_controls_t&				controls = *_controls.back();
		animation_library_state_def_t&	state	 = _panel->_library.layers[_layer].states[index];
		ui::layout_tree_t&				tree	 = _ui->get_tree();
		ui::paint_layer_t&				paint	 = _ui->get_paint();
		const editor_theme_t&			theme	 = editor_theme_t::get();
		const editor_widget_callbacks_t callbacks{.edit_begin = on_edit_begin, .edited = on_edited, .edit_submitted = on_edit_submitted, .user_data = this};
		const char*						state_name = state.name[0] != '\0' ? state.name : "State";
		const bool						previewing = _panel->_preview_layer == _layer && _panel->_preview_state == index;

		controls.owner = this;
		controls.index = index;

		controls.fold.init(*_ui,
						   _list,
						   {
							   .label			= state_name,
							   .badge			= blend_type_to_badge(state.blend_type),
							   .on_fold_changed = on_state_fold_changed,
							   .user_data		= &controls,
							   .folded			= !_state_ui[_layer][index].expanded,
							   .remove_button	= true,
							   .card_style		= true,
							   .card_selected	= previewing,
							   .badge_pill		= true,
						   });

		_ui->get_input().set_listener(controls.fold.get_remove_button(), {.on_click = on_state_remove_pressed, .user_data = &controls});

		const ui::widget_id_t body	  = controls.fold.get_body();
		ui::layout_in_t&	  body_in = tree.in(body);
		body_in.child_spacing		  = 0.0f;
		body_in.child_margins		  = {0.0f, 0.0f, 0.0f, 0.0f};

		controls.properties_box = _ui->allocate_widget();
		tree.attach(body, controls.properties_box);
		_ui->set_widget_debug_name(controls.properties_box, "animation_library_state_properties");

		ui::layout_in_t& props_in = tree.in(controls.properties_box);
		props_in.flow			  = ui::flow_e::column;
		props_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		props_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		props_in.size_value.x	  = 1.0f;
		props_in.child_spacing	  = 0.0f;

		const editor_property_row_t name_row = editor_misc_widgets_t::make_property_row_with_label(*_ui, controls.properties_box, "Name");
		u8*							name	 = reinterpret_cast<u8*>(state.name);

		controls.name.init(*_ui,
						   name_row.right,
						   {
							   .field	  = {.fields = {.data = &name, .size = 1}, .field_size = sizeof(state.name), .type = editor_input_field_field_type_e::char_array},
							   .callbacks = callbacks,
						   });

		tree.in(controls.name.get_root()).size_mode_x = ui::axis_mode_e::fill;
		init_number(controls.properties_box, controls.speed, "Speed", state.speed, 0.0f, FLT_MAX);

		const editor_property_row_t loop_row = editor_misc_widgets_t::make_property_row_with_label(*_ui, controls.properties_box, "Loop");
		u8*							loop	 = reinterpret_cast<u8*>(&state.loop);

		controls.loop.init(*_ui, loop_row.right, {.field = {.fields = {.data = &loop, .size = 1}, .field_size = sizeof(state.loop)}, .callbacks = callbacks});

		for (const ui::widget_id_t widget : {controls.name.get_root(), controls.loop.get_root()})
		{
			ui::layout_in_t& control_in = tree.in(widget);
			control_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			control_in.pos_value.y		= 0.5f;
			control_in.anchor_y			= ui::anchor_e::center;
		}

		static const editor_dropdown_item_t blend_items[] = {
			{.text = "No Blend", .value = static_cast<u64>(animation_library_blend_type_e::no_blend)},
			{.text = "1D", .value = static_cast<u64>(animation_library_blend_type_e::blend_1d)},
			{.text = "2D", .value = static_cast<u64>(animation_library_blend_type_e::blend_2d)},
		};
		const editor_property_row_t blend_row = editor_misc_widgets_t::make_property_row_with_label(*_ui, controls.properties_box, "Blend Type");
		u8*							blend	  = reinterpret_cast<u8*>(&state.blend_type);

		controls.blend_type.init(*_ui,
								 blend_row.right,
								 {
									 .items		 = blend_items,
									 .field		 = {.fields = {.data = &blend, .size = 1}, .field_size = sizeof(state.blend_type)},
									 .callbacks	 = {.edit_begin = on_edit_begin, .edited = on_blend_edited, .edit_submitted = on_edit_submitted, .user_data = this},
									 .item_count = 3,
									 .width		 = editor_dropdown_width_e::parent_relative,
									 .pos_y		 = editor_dropdown_pos_y_e::center,
								 });

		editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, controls.properties_box);

		const ui::widget_id_t preview_btn_wrap = _ui->allocate_widget();
		tree.attach(body, preview_btn_wrap);
		_ui->set_widget_debug_name(preview_btn_wrap, "animation_library_state_preview_wrap");

		ui::layout_in_t& preview_btn_in = tree.in(preview_btn_wrap);
		preview_btn_in.flow				= ui::flow_e::column;
		preview_btn_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		preview_btn_in.size_mode_y		= ui::axis_mode_e::sum_children;
		preview_btn_in.size_value.x		= 1.0f;
		preview_btn_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		controls.preview_blend = previewing ? _panel->_preview_blend : state.blend_value;

		controls.preview_state.init(*_ui,
									preview_btn_wrap,
									{
										.text	= previewing ? "Previewing State" : "Preview State",
										.height = theme.action_button_height,
										.style	= previewing ? editor_widget_button_style_e::accent_warm : editor_widget_button_style_e::normal,
									});

		_ui->get_input().set_listener(controls.preview_state.get_root(), {.on_click = on_preview_pressed, .user_data = &controls});

		controls.preview_rows = _ui->allocate_widget();
		tree.attach(body, controls.preview_rows);
		_ui->set_widget_debug_name(controls.preview_rows, "animation_library_state_preview_rows");

		ui::layout_in_t& preview_rows_in = tree.in(controls.preview_rows);
		preview_rows_in.flow			 = ui::flow_e::column;
		preview_rows_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		preview_rows_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		preview_rows_in.size_value.x	 = 1.0f;
		preview_rows_in.child_spacing	 = 0.0f;

		const editor_widget_callbacks_t preview_callbacks{.edited = on_preview_blend_edited, .user_data = &controls};

		controls.preview_x_row = init_number(controls.preview_rows, controls.preview_x, "Preview X", controls.preview_blend.x, -1.0f, 1.0f, &preview_callbacks);
		controls.preview_y_row = init_number(controls.preview_rows, controls.preview_y, "Preview Y", controls.preview_blend.y, -1.0f, 1.0f, &preview_callbacks);
		init_preview(controls);

		const ui::widget_id_t clips_header = _ui->allocate_widget();
		tree.attach(body, clips_header);
		_ui->set_widget_debug_name(clips_header, "animation_library_clips_header");

		ui::layout_in_t& clips_header_in = tree.in(clips_header);
		clips_header_in.flow			 = ui::flow_e::row;
		clips_header_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		clips_header_in.size_mode_y		 = ui::axis_mode_e::fixed;
		clips_header_in.size_value		 = {1.0f, theme.fold_header_height - 2.0f};
		clips_header_in.child_margins	 = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		paint.set_rect(clips_header,
					   {
						   .fill_color_a	  = theme.color_subgroup_header,
						   .fill_color_b	  = theme.color_subgroup_header,
						   .outline_color	  = theme.color_outline_light,
						   .outline_thickness = theme.outline_thickness,
					   });

		const ui::widget_id_t clips_title_frame = _ui->allocate_widget();
		tree.attach(clips_header, clips_title_frame);

		ui::layout_in_t& clips_title_frame_in = tree.in(clips_title_frame);
		clips_title_frame_in.size_mode_x	  = ui::axis_mode_e::fill;
		clips_title_frame_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		clips_title_frame_in.size_value		  = {1.0f, 1.0f};

		const ui::widget_id_t clips_title = _ui->allocate_widget();
		tree.attach(clips_title_frame, clips_title);
		tree.draw_order(clips_title) = tree.draw_order_const(clips_header) + 1;

		ui::layout_in_t& clips_title_in = tree.in(clips_title);
		clips_title_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
		clips_title_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		clips_title_in.pos_value		= {0.0f, 0.5f};
		clips_title_in.anchor_x			= ui::anchor_e::start;
		clips_title_in.anchor_y			= ui::anchor_e::center;

		_ui->set_widget_text(clips_title, "CLIPS");

		paint.set_text(clips_title,
					   _ui->widget_text(clips_title),
					   _ui->widget_text_len(clips_title),
					   {
						   .font		= theme.font_title_bold,
						   .color		= theme.color_text_label,
						   .point_size	= theme.text_small_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		controls.clips_count_label = _ui->allocate_widget();
		tree.attach(clips_header, controls.clips_count_label);
		tree.draw_order(controls.clips_count_label) = tree.draw_order_const(clips_header) + 1;

		ui::layout_in_t& clips_count_in = tree.in(controls.clips_count_label);
		clips_count_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		clips_count_in.pos_value.y		= 0.5f;
		clips_count_in.anchor_y			= ui::anchor_e::center;

		const ui::widget_id_t clips_section = _ui->allocate_widget();
		tree.attach(body, clips_section);
		_ui->set_widget_debug_name(clips_section, "animation_library_clips_section");

		ui::layout_in_t& clips_section_in = tree.in(clips_section);
		clips_section_in.flow			  = ui::flow_e::column;
		clips_section_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		clips_section_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		clips_section_in.size_value.x	  = 1.0f;
		clips_section_in.child_spacing	  = theme.item_spacing;
		clips_section_in.child_margins	  = {theme.margin_vertical * 1.5f, theme.margin_horizontal, theme.margin_vertical * 1.5f, theme.margin_horizontal};

		const ui::widget_id_t actions = _ui->allocate_widget();
		tree.attach(clips_section, actions);
		_ui->set_widget_debug_name(actions, "animation_library_clip_actions");

		ui::layout_in_t& actions_in = tree.in(actions);
		actions_in.flow				= ui::flow_e::row;
		actions_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		actions_in.size_mode_y		= ui::axis_mode_e::fixed;
		actions_in.size_value		= {1.0f, theme.action_button_height - 2.0f};
		actions_in.child_spacing	= theme.item_spacing;

		controls.add_clip.init(*_ui, actions, {.text = "Add New", .height = theme.action_button_height - 2.0f, .style = editor_widget_button_style_e::accent_subtle});
		controls.clear_clips.init(*_ui, actions, {.text = "Clear All", .height = theme.action_button_height - 2.0f, .style = editor_widget_button_style_e::normal});
		tree.in(controls.add_clip.get_root()).size_mode_x	 = ui::axis_mode_e::fill;
		tree.in(controls.clear_clips.get_root()).size_mode_x = ui::axis_mode_e::fill;
		_ui->get_input().set_listener(controls.add_clip.get_root(), {.on_click = on_clips_pressed, .user_data = &controls});
		_ui->get_input().set_listener(controls.clear_clips.get_root(), {.on_click = on_clips_pressed, .user_data = &controls});

		controls.clip_list = _ui->allocate_widget();
		tree.attach(clips_section, controls.clip_list);

		ui::layout_in_t& clips_in = tree.in(controls.clip_list);
		clips_in.flow			  = ui::flow_e::column;
		clips_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		clips_in.size_mode_y	  = ui::axis_mode_e::sum_children;
		clips_in.size_value.x	  = 1.0f;
		clips_in.child_spacing	  = theme.item_spacing;

		for (u32 i = 0; i < state.clip_count; ++i)
			create_clip(controls, i);
	}

	void editor_widget_animation_library_states_t::init_preview(state_controls_t& controls)
	{
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		controls.preview = _ui->allocate_widget();
		tree.attach(controls.fold.get_body(), controls.preview);

		ui::layout_in_t& preview_in = tree.in(controls.preview);
		preview_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		preview_in.size_mode_y		= ui::axis_mode_e::fixed;
		preview_in.size_value		= {1.0f, theme.item_height * ANIMATION_BLEND_PREVIEW_HEIGHT};
		preview_in.child_margins	= {theme.margin_vertical * 2.0f, theme.item_height * 0.75f, theme.margin_vertical * 2.0f, theme.item_height * 0.75f};

		controls.blend_frame = _ui->allocate_widget();
		tree.attach(controls.preview, controls.blend_frame);

		ui::layout_in_t& inner_in = tree.in(controls.blend_frame);
		inner_in.size_mode_x	  = ui::axis_mode_e::copy_other;
		inner_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		inner_in.size_value		  = {1.0f, 1.0f};
		inner_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		inner_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		inner_in.pos_value		  = {0.5f, 0.5f};
		inner_in.anchor_x		  = ui::anchor_e::center;
		inner_in.anchor_y		  = ui::anchor_e::center;

		paint.set_custom(controls.blend_frame, draw_blend_canvas, &controls);

		controls.preview_marker = _ui->allocate_widget();
		tree.attach(controls.blend_frame, controls.preview_marker);
		tree.draw_order(controls.preview_marker) = tree.draw_order_const(controls.blend_frame) + 3;

		ui::layout_in_t& marker_in = tree.in(controls.preview_marker);
		marker_in.size_mode_x	   = ui::axis_mode_e::fixed;
		marker_in.size_mode_y	   = ui::axis_mode_e::fixed;
		marker_in.size_value	   = {theme.item_height * 0.6f, theme.item_height * 0.6f};
		marker_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		marker_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		marker_in.anchor_x		   = ui::anchor_e::center;
		marker_in.anchor_y		   = ui::anchor_e::center;

		paint.set_custom(controls.preview_marker, draw_preview_marker, &controls);

		struct axis_label_desc_t
		{
			ui::widget_id_t* target	  = nullptr;
			const char*		 text	  = nullptr;
			vec2f_t			 pos	  = vec2f_t::zero;
			ui::anchor_e	 anchor_x = ui::anchor_e::center;
			ui::anchor_e	 anchor_y = ui::anchor_e::center;
		};

		const axis_label_desc_t axis_descs[5] = {
			{.target = &controls.axis_left_label, .text = "-1", .pos = {0.03f, 0.5f}, .anchor_x = ui::anchor_e::start, .anchor_y = ui::anchor_e::center},
			{.target = &controls.axis_right_label, .text = "+1", .pos = {0.97f, 0.5f}, .anchor_x = ui::anchor_e::end, .anchor_y = ui::anchor_e::center},
			{.target = &controls.axis_top_label, .text = "+1", .pos = {0.5f, 0.04f}, .anchor_x = ui::anchor_e::center, .anchor_y = ui::anchor_e::start},
			{.target = &controls.axis_bottom_label, .text = "-1", .pos = {0.5f, 0.96f}, .anchor_x = ui::anchor_e::center, .anchor_y = ui::anchor_e::end},
			{.target = &controls.axis_center_label, .text = "0", .pos = {0.5f, 0.86f}, .anchor_x = ui::anchor_e::center, .anchor_y = ui::anchor_e::center},
		};

		for (u32 i = 0; i < 5; ++i)
		{
			const ui::widget_id_t label = _ui->allocate_widget();
			*axis_descs[i].target		= label;
			tree.attach(controls.blend_frame, label);
			tree.draw_order(label) = tree.draw_order_const(controls.blend_frame) + 1;

			ui::layout_in_t& in = tree.in(label);
			in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			in.pos_value		= axis_descs[i].pos;
			in.anchor_x			= axis_descs[i].anchor_x;
			in.anchor_y			= axis_descs[i].anchor_y;

			_ui->set_widget_text(label, axis_descs[i].text);

			paint.set_text(label,
						   _ui->widget_text(label),
						   _ui->widget_text_len(label),
						   {
							   .font		= theme.font_default_mono,
							   .color		= theme.color_text2,
							   .point_size	= theme.text_small_px_size,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });
		}
	}

	void editor_widget_animation_library_states_t::create_clip(state_controls_t& controls, u32 index)
	{
		clip_controls_t&			  clip		 = controls.clips[index];
		animation_library_clip_def_t& definition = _panel->_library.layers[_layer].states[controls.index].clips[index];
		ui::layout_tree_t&			  tree		 = _ui->get_tree();
		ui::paint_layer_t&			  paint		 = _ui->get_paint();
		const editor_theme_t&		  theme		 = editor_theme_t::get();
		const bool					  selected	 = _panel->_selected_layer == _layer && _panel->_selected_state == controls.index && _panel->_selected_clip == index;
		char						  label[32]	 = {};

		clip.state = &controls;
		clip.index = index;
		std::snprintf(label, sizeof(label), "Clip %u", index + 1);

		clip.fold.init(*_ui,
					   controls.clip_list,
					   {
						   .label				= label,
						   .badge				= "",
						   .on_pressed			= on_clip_pressed,
						   .on_fold_changed		= on_clip_fold_changed,
						   .user_data			= &clip,
						   .folded				= !_state_ui[_layer][controls.index].clip_expanded[index],
						   .remove_button		= true,
						   .card_style			= true,
						   .card_selected		= selected,
						   .card_nested			= true,
						   .card_accent_diamond = true,
						   .badge_pill			= true,
					   });

		_ui->get_input().set_listener(clip.fold.get_remove_button(), {.on_click = on_clip_remove_pressed, .user_data = &clip});

		const ui::widget_id_t body	  = clip.fold.get_body();
		ui::layout_in_t&	  body_in = tree.in(body);
		body_in.child_spacing		  = 0.0f;
		body_in.child_margins		  = {0.0f, 0.0f, 0.0f, 0.0f};

		const editor_property_row_t animation_row = editor_misc_widgets_t::make_property_row_with_label(*_ui, body, "Animation");
		u64*						animation	  = &clip.animation_value;

		clip.animation_value = definition.animation_clip;

		clip.animation.init(*_ui,
							animation_row.right,
							{
								.callbacks	= {.edited = on_clip_animation_edited, .user_data = &clip},
								.fields		= {.data = &animation, .size = 1},
								.asset_type = "animation"_hs,
							});

		tree.in(animation_row.label).flags &= ~ui::wf_input;

		ui::layout_in_t& anim_in = tree.in(clip.animation.get_root());
		anim_in.size_mode_x		 = ui::axis_mode_e::fill;
		anim_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		anim_in.pos_value.y		 = 0.5f;
		anim_in.anchor_y		 = ui::anchor_e::center;

		init_number(body, clip.start_time, "Start Time", definition.start_time, 0.0f, FLT_MAX);
		init_number(body, clip.playback_speed, "Playback Speed", definition.playback_speed, 0.0f, FLT_MAX);
		clip.blend_x_row = init_number(body, clip.blend_x, "Blend X", definition.blend_position.x, -1.0f, 1.0f);
		clip.blend_y_row = init_number(body, clip.blend_y, "Blend Y", definition.blend_position.y, -1.0f, 1.0f);

		clip.diamond = _ui->allocate_widget();
		tree.attach(controls.blend_frame, clip.diamond);
		tree.draw_order(clip.diamond) = tree.draw_order_const(controls.blend_frame) + 1;

		ui::layout_in_t& diamond_in = tree.in(clip.diamond);
		diamond_in.flags |= ui::wf_input | ui::wf_focusable;
		diamond_in.size_mode_x = ui::axis_mode_e::fixed;
		diamond_in.size_mode_y = ui::axis_mode_e::fixed;
		diamond_in.size_value  = {theme.item_height * 0.55f, theme.item_height * 0.55f};
		diamond_in.pos_mode_x  = ui::pos_mode_e::relative_in_parent;
		diamond_in.pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		diamond_in.anchor_x	   = ui::anchor_e::center;
		diamond_in.anchor_y	   = ui::anchor_e::center;
		paint.set_custom(clip.diamond, draw_diamond, &clip);

		_ui->get_input().set_listener(clip.diamond,
									  {
										  .on_press	   = on_diamond_pressed,
										  .on_drag	   = on_diamond_drag,
										  .on_drag_end = on_diamond_drag_end,
										  .on_focus_lose =
											  [](ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data) {
												  auto& clip = *static_cast<clip_controls_t*>(user_data);

												  clip.dragging = false;
												  clip.state->owner->_panel->finish_edit();
											  },
										  .user_data = &clip,
									  });

		clip.coordinates_frame = _ui->allocate_widget();
		tree.attach(clip.diamond, clip.coordinates_frame);

		ui::layout_in_t& coord_frame_in = tree.in(clip.coordinates_frame);
		coord_frame_in.pos_mode_x		= ui::pos_mode_e::offset_in_parent;
		coord_frame_in.pos_value.x		= diamond_in.size_value.x + theme.item_spacing * 0.75f;
		coord_frame_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		coord_frame_in.pos_value.y		= 0.5f;
		coord_frame_in.anchor_y			= ui::anchor_e::center;
		coord_frame_in.size_mode_x		= ui::axis_mode_e::sum_children;
		coord_frame_in.size_mode_y		= ui::axis_mode_e::fixed;
		coord_frame_in.size_value		= {1.0f, theme.item_height - 4.0f};
		coord_frame_in.flow				= ui::flow_e::row;
		coord_frame_in.child_margins	= {0.0f, 5.0f, 0.0f, 5.0f};

		paint.set_rect(clip.coordinates_frame,
					   {
						   .fill_color_a	  = theme.color_frame_light,
						   .fill_color_b	  = theme.color_frame_light,
						   .outline_color	  = theme.color_accent1_subtle_hover,
						   .rounding		  = theme.item_rounding,
						   .outline_thickness = theme.outline_thickness,
						   .rounding_segs	  = 4,
					   });

		clip.coordinates = _ui->allocate_widget();
		tree.attach(clip.coordinates_frame, clip.coordinates);

		ui::layout_in_t& coordinate_in = tree.in(clip.coordinates);
		coordinate_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		coordinate_in.pos_value.y	   = 0.5f;
		coordinate_in.anchor_y		   = ui::anchor_e::center;

		++controls._clip_count;
	}

	void editor_widget_animation_library_states_t::refresh_values()
	{
		if (_layer == UINT32_MAX)
			return;

		ui::layout_tree_t&					 tree								   = _ui->get_tree();
		ui::paint_layer_t&					 paint								   = _ui->get_paint();
		const editor_theme_t&				 theme								   = editor_theme_t::get();
		const animation_library_layer_def_t& layer								   = _panel->_library.layers[_layer];
		const char*							 layer_name							   = layer.name[0] != '\0' ? layer.name : "Layer";
		char								 states_badge[sizeof(layer.name) + 24] = {};

		std::snprintf(states_badge, sizeof(states_badge), "%s (%zu)", layer_name, layer.states.size());
		_panel->_states_fold.set_badge_text(states_badge);

		for (const auto& controls : _controls)
		{
			const animation_library_state_def_t& state		= layer.states[controls->index];
			const bool							 blended	= state.blend_type != animation_library_blend_type_e::no_blend;
			const bool							 blend_2d	= state.blend_type == animation_library_blend_type_e::blend_2d;
			const bool							 previewing = _panel->_preview_layer == _layer && _panel->_preview_state == controls->index;
			const char*							 state_name = state.name[0] != '\0' ? state.name : "State";

			controls->fold.set_text(state_name);
			controls->fold.set_badge_text(blend_type_to_badge(state.blend_type));
			controls->fold.set_card_selected(previewing);
			controls->preview_state.set_style(previewing ? editor_widget_button_style_e::accent_warm : editor_widget_button_style_e::normal);
			controls->preview_state.set_text(previewing ? "Previewing State" : "Preview State");

			tree.set_visible(controls->preview, blended);
			tree.set_visible(controls->preview_rows, blended);
			tree.set_visible(controls->preview_x_row, blended);
			tree.set_visible(controls->preview_y_row, blend_2d);
			editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, controls->preview_rows);

			ui::layout_in_t& preview_in = tree.in(controls->preview);
			ui::layout_in_t& frame_in	= tree.in(controls->blend_frame);

			if (blend_2d)
			{
				preview_in.size_value.y						  = theme.item_height * ANIMATION_BLEND_PREVIEW_HEIGHT;
				preview_in.child_margins					  = {theme.margin_vertical * 2.0f, theme.item_height * 0.75f, theme.margin_vertical * 2.0f, theme.item_height * 0.75f};
				frame_in.size_mode_x						  = ui::axis_mode_e::copy_other;
				frame_in.size_value							  = {1.0f, 1.0f};
				tree.in(controls->axis_left_label).pos_value  = {0.03f, 0.5f};
				tree.in(controls->axis_right_label).pos_value = {0.97f, 0.5f};
			}
			else
			{
				preview_in.size_value.y						  = theme.item_height * ANIMATION_BLEND_1D_PREVIEW_HEIGHT;
				preview_in.child_margins					  = {theme.margin_vertical, theme.item_height * 0.75f, theme.margin_vertical, theme.item_height * 0.75f};
				frame_in.size_mode_x						  = ui::axis_mode_e::parent_relative;
				frame_in.size_value							  = {1.0f, 1.0f};
				tree.in(controls->axis_left_label).pos_value  = {0.02f, 0.86f};
				tree.in(controls->axis_right_label).pos_value = {0.98f, 0.86f};
			}

			tree.set_visible(controls->axis_top_label, blend_2d);
			tree.set_visible(controls->axis_bottom_label, blend_2d);
			tree.set_visible(controls->axis_center_label, blended && !blend_2d);

			tree.in(controls->preview_marker).pos_value = {(controls->preview_blend.x + 1.0f) * 0.5f, blend_2d ? (1.0f - controls->preview_blend.y) * 0.5f : 0.45f};
			tree.set_visible(controls->preview_marker, previewing && blended);

			char clip_count_text[16] = {};
			std::snprintf(clip_count_text, sizeof(clip_count_text), "%zu", state.clip_count);
			_ui->set_widget_text(controls->clips_count_label, clip_count_text);

			paint.set_text(controls->clips_count_label,
						   _ui->widget_text(controls->clips_count_label),
						   _ui->widget_text_len(controls->clips_count_label),
						   {
							   .font		= theme.font_default_mono,
							   .color		= theme.color_text1,
							   .point_size	= theme.text_small_px_size,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });

			if (state.clip_count == MAX_ANIMATION_LIBRARY_STATE_CLIPS)
				tree.in(controls->add_clip.get_root()).flags |= ui::wf_disabled;
			else
				tree.in(controls->add_clip.get_root()).flags &= ~ui::wf_disabled;

			if (state.clip_count == 0)
				tree.in(controls->clear_clips.get_root()).flags |= ui::wf_disabled;
			else
				tree.in(controls->clear_clips.get_root()).flags &= ~ui::wf_disabled;

			const editor_asset_manager_t& asset_manager = editor_asset_manager_t::get();

			for (u32 i = 0; i < controls->_clip_count; ++i)
			{
				clip_controls_t&					clip	 = controls->clips[i];
				const animation_library_clip_def_t& clip_def = state.clips[i];
				const vec2f_t						position{math::clamp(clip_def.blend_position.x, -1.0f, 1.0f), blend_2d ? math::clamp(clip_def.blend_position.y, -1.0f, 1.0f) : 0.0f};
				char								coordinates[64] = {};
				if (!clip.title_initialized || clip.title_animation_guid != clip_def.animation_clip)
				{
					char				  clip_title[160] = {};
					const editor_asset_t* anim_asset	  = clip_def.animation_clip != NULL_RESOURCE_HANDLE ? asset_manager.find_asset(clip_def.animation_clip) : nullptr;

					if (anim_asset != nullptr)
					{
						const string_t anim_name = file_system_t::get_filename_from_path(anim_asset->runtime.relative_path);
						std::snprintf(clip_title, sizeof(clip_title), "Clip %u - %s", i + 1, anim_name.c_str());
					}
					else
						std::snprintf(clip_title, sizeof(clip_title), "Clip %u", i + 1);

					clip.fold.set_text(clip_title);
					clip.title_animation_guid = clip_def.animation_clip;
					clip.title_initialized	  = true;
				}

				tree.in(clip.diamond).pos_value = {(position.x + 1.0f) * 0.5f, blend_2d ? (1.0f - position.y) * 0.5f : 0.45f};
				tree.set_visible(clip.blend_x_row, blended);
				tree.set_visible(clip.blend_y_row, blend_2d);
				editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, clip.fold.get_body());

				if (blend_2d)
					std::snprintf(coordinates, sizeof(coordinates), "%.2f, %.2f", position.x, position.y);
				else if (blended)
					std::snprintf(coordinates, sizeof(coordinates), "%.2f", position.x);

				clip.fold.set_badge_text(coordinates);

				ui::layout_in_t& coord_frame_in = tree.in(clip.coordinates_frame);
				const f32		 diamond_w		= tree.in_const(clip.diamond).size_value.x;

				if (position.x > 0.35f)
				{
					coord_frame_in.pos_value.x = -theme.item_spacing * 0.75f;
					coord_frame_in.anchor_x	   = ui::anchor_e::end;
				}
				else
				{
					coord_frame_in.pos_value.x = diamond_w + theme.item_spacing * 0.75f;
					coord_frame_in.anchor_x	   = ui::anchor_e::start;
				}

				_ui->set_widget_text(clip.coordinates, coordinates);

				paint.set_text(clip.coordinates,
							   _ui->widget_text(clip.coordinates),
							   _ui->widget_text_len(clip.coordinates),
							   {
								   .font		= theme.font_default_mono,
								   .color		= theme.color_accent1,
								   .point_size	= theme.text_small_px_size,
								   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
							   });
			}
		}

		refresh_selection();
	}

	void editor_widget_animation_library_states_t::refresh_selection()
	{
		ui::layout_tree_t& tree = _ui->get_tree();

		for (const auto& controls : _controls)
		{
			for (u32 i = 0; i < controls->_clip_count; ++i)
			{
				const clip_controls_t& clip		= controls->clips[i];
				const bool			   selected = _panel->_selected_layer == _layer && _panel->_selected_state == controls->index && _panel->_selected_clip == i;

				controls->clips[i].fold.set_card_selected(selected);
				tree.set_visible(clip.coordinates_frame, selected);
				tree.draw_order(clip.diamond)			= tree.draw_order_const(controls->blend_frame) + (selected ? 2 : 1);
				tree.draw_order(clip.coordinates_frame) = tree.draw_order_const(clip.diamond);
				tree.draw_order(clip.coordinates)		= tree.draw_order_const(clip.coordinates_frame) + 1;
			}
		}
	}

	void editor_widget_animation_library_states_t::on_edit_begin(void* user_data)
	{
		auto& widget = *static_cast<editor_widget_animation_library_states_t*>(user_data);

		editor_command_animation_library_edit_t::begin(*widget._panel);
	}

	void editor_widget_animation_library_states_t::on_edited(void* user_data)
	{
		auto& widget = *static_cast<editor_widget_animation_library_states_t*>(user_data);

		widget.refresh_values();
	}

	void editor_widget_animation_library_states_t::on_edit_submitted(void* user_data)
	{
		auto& widget = *static_cast<editor_widget_animation_library_states_t*>(user_data);

		widget._panel->finish_edit();
		widget.refresh_values();
	}

	void editor_widget_animation_library_states_t::on_blend_edited(void* user_data)
	{
		auto& widget = *static_cast<editor_widget_animation_library_states_t*>(user_data);

		for (const auto& controls : widget._controls)
		{
			animation_library_state_def_t& state = widget._panel->_library.layers[widget._layer].states[controls->index];

			if (state.blend_type != animation_library_blend_type_e::blend_1d)
				continue;

			for (u32 i = 0; i < state.clip_count; ++i)
			{
				state.clips[i].blend_position.y = 0.0f;
				controls->clips[i].blend_y.refresh_field_data();
			}
		}

		widget.refresh_values();
	}

	void editor_widget_animation_library_states_t::on_state_fold_changed(bool folded, void* user_data)
	{
		const auto& controls = *static_cast<state_controls_t*>(user_data);

		controls.owner->_state_ui[controls.owner->_layer][controls.index].expanded = !folded;
	}

	void editor_widget_animation_library_states_t::on_clip_fold_changed(bool folded, void* user_data)
	{
		const auto& clip	 = *static_cast<clip_controls_t*>(user_data);
		const auto& controls = *clip.state;

		controls.owner->_state_ui[controls.owner->_layer][controls.index].clip_expanded[clip.index] = !folded;
	}

	void editor_widget_animation_library_states_t::on_clip_pressed(void* user_data)
	{
		const auto& clip   = *static_cast<clip_controls_t*>(user_data);
		auto&		widget = *clip.state->owner;

		widget._panel->finish_edit();
		editor_command_animation_library_edit_t::select(*widget._panel, widget._layer, clip.state->index, clip.index);
	}

	void editor_widget_animation_library_states_t::on_clip_animation_edited(void* user_data)
	{
		const auto& clip   = *static_cast<clip_controls_t*>(user_data);
		auto&		widget = *clip.state->owner;
		auto&		panel  = *widget._panel;

		panel.finish_edit();

		if (!editor_command_animation_library_edit_t::begin(panel))
			return;

		panel._library.layers[widget._layer].states[clip.state->index].clips[clip.index].animation_clip = clip.animation_value;
		editor_command_animation_library_edit_t::submit(panel, "Set Animation Clip Reference");
	}

	void editor_widget_animation_library_states_t::on_preview_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		const auto& controls = *static_cast<state_controls_t*>(user_data);

		controls.owner->_panel->finish_edit();
		on_preview_blend_edited(user_data);
	}

	void editor_widget_animation_library_states_t::on_preview_blend_edited(void* user_data)
	{
		const auto&							 controls = *static_cast<state_controls_t*>(user_data);
		auto&								 widget	  = *controls.owner;
		auto&								 panel	  = *widget._panel;
		const animation_library_state_def_t& state	  = panel._library.layers[widget._layer].states[controls.index];

		panel._preview_layer = widget._layer;
		panel._preview_state = controls.index;
		panel._preview_blend = {controls.preview_blend.x, state.blend_type == animation_library_blend_type_e::blend_2d ? controls.preview_blend.y : 0.0f};
		widget.refresh_values();
	}

	void editor_widget_animation_library_states_t::on_state_remove_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		const auto& controls = *static_cast<state_controls_t*>(user_data);
		auto&		widget	 = *controls.owner;
		auto&		panel	 = *widget._panel;
		const u32	index	 = controls.index;

		router.set_focus(panel._root, false);
		panel.finish_edit();

		if (!editor_command_animation_library_edit_t::begin(panel))
			return;

		animation_library_layer_def_t& layer = panel._library.layers[widget._layer];

		layer.states.erase(layer.states.begin() + index);
		widget._state_ui[widget._layer].erase(widget._state_ui[widget._layer].begin() + index);

		if (layer.default_active_state == index)
			layer.default_active_state = UINT32_MAX;
		else if (layer.default_active_state != UINT32_MAX && layer.default_active_state > index)
			--layer.default_active_state;

		if (panel._selected_state == index)
		{
			panel._selected_state = UINT32_MAX;
			panel._selected_clip  = UINT32_MAX;
		}
		else if (panel._selected_state != UINT32_MAX && panel._selected_state > index)
			--panel._selected_state;

		if (panel._preview_layer == widget._layer)
		{
			if (panel._preview_state == index)
				panel._preview_state = UINT32_MAX;
			else if (panel._preview_state != UINT32_MAX && panel._preview_state > index)
				--panel._preview_state;
		}

		editor_command_animation_library_edit_t::submit(panel, "Remove Animation State");
		panel._refresh_states = true;
	}

	void editor_widget_animation_library_states_t::on_clip_remove_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		const auto& clip		= *static_cast<clip_controls_t*>(user_data);
		auto&		widget		= *clip.state->owner;
		auto&		panel		= *widget._panel;
		const u32	index		= clip.index;
		const u32	state_index = clip.state->index;

		router.set_focus(panel._root, false);
		panel.finish_edit();

		if (!editor_command_animation_library_edit_t::begin(panel))
			return;

		animation_library_state_def_t& state	= panel._library.layers[widget._layer].states[state_index];
		state_ui_t&					   state_ui = widget._state_ui[widget._layer][state_index];

		for (u32 i = index; i + 1 < state.clip_count; ++i)
		{
			state.clips[i]			  = state.clips[i + 1];
			state_ui.clip_expanded[i] = state_ui.clip_expanded[i + 1];
		}

		--state.clip_count;
		state.clips[state.clip_count]			 = {};
		state_ui.clip_expanded[state.clip_count] = false;

		if (panel._selected_state == state_index)
		{
			if (panel._selected_clip == index)
				panel._selected_clip = UINT32_MAX;
			else if (panel._selected_clip != UINT32_MAX && panel._selected_clip > index)
				--panel._selected_clip;
		}

		editor_command_animation_library_edit_t::submit(panel, "Remove Animation Clip");
		panel._refresh_states = true;
	}

	void editor_widget_animation_library_states_t::on_states_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		auto& widget = *static_cast<editor_widget_animation_library_states_t*>(user_data);
		auto& panel	 = *widget._panel;

		panel.finish_edit();

		if (!editor_command_animation_library_edit_t::begin(panel))
			return;

		animation_library_layer_def_t& layer  = panel._library.layers[widget._layer];
		const bool					   adding = id == widget._add_state.get_root();

		if (adding)
			layer.states.emplace_back();
		else
		{
			layer.states.resize(0);
			widget._state_ui[widget._layer].resize(0);
			layer.default_active_state = UINT32_MAX;

			if (panel._preview_layer == widget._layer)
				panel._preview_state = UINT32_MAX;

			panel._selected_state = UINT32_MAX;
			panel._selected_clip  = UINT32_MAX;
		}

		editor_command_animation_library_edit_t::submit(panel, adding ? "Add Animation State" : "Clear Animation States");
		panel._refresh_states = true;
	}

	void editor_widget_animation_library_states_t::on_clips_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		auto&						   controls = *static_cast<state_controls_t*>(user_data);
		auto&						   widget	= *controls.owner;
		auto&						   panel	= *widget._panel;
		animation_library_state_def_t& state	= panel._library.layers[widget._layer].states[controls.index];
		const bool					   adding	= id == controls.add_clip.get_root();

		if (adding && state.clip_count == MAX_ANIMATION_LIBRARY_STATE_CLIPS)
			return;

		panel.finish_edit();

		if (!editor_command_animation_library_edit_t::begin(panel))
			return;

		if (adding)
		{
			state.clips[state.clip_count]													= {};
			widget._state_ui[widget._layer][controls.index].clip_expanded[state.clip_count] = false;
			++state.clip_count;
		}
		else
		{
			for (u32 i = 0; i < state.clip_count; ++i)
				state.clips[i] = {};

			state.clip_count = 0;
			std::fill_n(widget._state_ui[widget._layer][controls.index].clip_expanded, MAX_ANIMATION_LIBRARY_STATE_CLIPS, false);

			if (panel._selected_state == controls.index)
				panel._selected_clip = UINT32_MAX;
		}

		editor_command_animation_library_edit_t::submit(panel, adding ? "Add Animation Clip" : "Clear Animation Clips");
		panel._refresh_states = true;
	}

	void editor_widget_animation_library_states_t::on_diamond_pressed(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e button, void* user_data)
	{
		if (button != ui::mouse_button_e::left)
			return;

		auto&					clip = *static_cast<clip_controls_t*>(user_data);
		const ui::layout_out_t& out	 = clip.state->owner->_ui->get_tree().out(id);

		clip.drag_offset = pos - (out.pos + out.size * 0.5f);
		on_clip_pressed(user_data);
	}

	void editor_widget_animation_library_states_t::on_diamond_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		if (router.is_pressed(ui::mouse_button_e::left) != id)
			return;

		auto&					clip   = *static_cast<clip_controls_t*>(user_data);
		auto&					widget = *clip.state->owner;
		const ui::layout_out_t& out	   = widget._ui->get_tree().out(clip.state->blend_frame);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		if (!clip.dragging)
		{
			if (!editor_command_animation_library_edit_t::begin(*widget._panel))
				return;

			clip.dragging = true;
		}

		animation_library_state_def_t& state	= widget._panel->_library.layers[widget._layer].states[clip.state->index];
		const vec2f_t				   position = pos - clip.drag_offset - out.pos;

		state.clips[clip.index].blend_position = {
			math::clamp(position.x / out.size.x * 2.0f - 1.0f, -1.0f, 1.0f),
			state.blend_type == animation_library_blend_type_e::blend_2d ? math::clamp(1.0f - position.y / out.size.y * 2.0f, -1.0f, 1.0f) : 0.0f,
		};
		clip.blend_x.refresh_field_data();
		clip.blend_y.refresh_field_data();
		widget.refresh_values();
	}

	void editor_widget_animation_library_states_t::on_diamond_drag_end(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		auto& clip = *static_cast<clip_controls_t*>(user_data);

		if (!clip.dragging)
			return;

		clip.dragging = false;
		editor_command_animation_library_edit_t::submit(*clip.state->owner->_panel, "Move Animation Blend Clip");
	}

	void editor_widget_animation_library_states_t::draw_blend_canvas(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const auto&				 controls = *static_cast<const state_controls_t*>(user_data);
		const auto&				 widget	  = *controls.owner;
		const auto&				 panel	  = *widget._panel;
		const ui::layout_tree_t& tree	  = widget._ui->get_tree();
		const ui::layout_out_t&	 out	  = tree.out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f || widget._layer >= panel._library.layer_count || controls.index >= panel._library.layers[widget._layer].states.size())
			return;

		const editor_theme_t&				 theme		= editor_theme_t::get();
		const animation_library_state_def_t& state		= panel._library.layers[widget._layer].states[controls.index];
		const bool							 blend_2d	= state.blend_type == animation_library_blend_type_e::blend_2d;
		const bool							 previewing = panel._preview_layer == widget._layer && panel._preview_state == controls.index;
		const f32							 scale		= ui::get_valid_scale(widget._ui->get_ui_scale());
		const u32							 draw_order = tree.draw_order_const(id);
		const ui::ui_render_state_t			 render_state{.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t bg_rect{
			.fill_color_a	   = theme.color_frame,
			.fill_color_b	   = theme.color_frame,
			.outline_color	   = theme.color_outline_light,
			.rounding		   = theme.item_rounding * scale,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect(out.pos, out.pos + out.size, bg_rect, render_state, draw_order);

		const ui::vg_line_paint_t minor_line{.color = theme.color_frame_light, .thickness = 1.0f * scale};
		const ui::vg_line_paint_t major_line{.color = theme.color_outline_light, .thickness = 1.0f * scale};

		if (blend_2d)
		{
			const f32 qx0 = out.pos.x + out.size.x * 0.25f;
			const f32 qx1 = out.pos.x + out.size.x * 0.75f;
			const f32 qy0 = out.pos.y + out.size.y * 0.25f;
			const f32 qy1 = out.pos.y + out.size.y * 0.75f;
			const f32 cx  = out.pos.x + out.size.x * 0.5f;
			const f32 cy  = out.pos.y + out.size.y * 0.5f;

			canvas.add_line({qx0, out.pos.y}, {qx0, out.pos.y + out.size.y}, minor_line, render_state, draw_order);
			canvas.add_line({qx1, out.pos.y}, {qx1, out.pos.y + out.size.y}, minor_line, render_state, draw_order);
			canvas.add_line({out.pos.x, qy0}, {out.pos.x + out.size.x, qy0}, minor_line, render_state, draw_order);
			canvas.add_line({out.pos.x, qy1}, {out.pos.x + out.size.x, qy1}, minor_line, render_state, draw_order);
			canvas.add_line({cx, out.pos.y}, {cx, out.pos.y + out.size.y}, major_line, render_state, draw_order);
			canvas.add_line({out.pos.x, cy}, {out.pos.x + out.size.x, cy}, major_line, render_state, draw_order);

			if (previewing)
			{
				const f32				  px = out.pos.x + out.size.x * ((controls.preview_blend.x + 1.0f) * 0.5f);
				const f32				  py = out.pos.y + out.size.y * ((1.0f - controls.preview_blend.y) * 0.5f);
				const ui::vg_line_paint_t guide_line{.color = theme.color_icon_btn_accent_bg, .thickness = 1.0f * scale};

				canvas.add_line({px, out.pos.y}, {px, out.pos.y + out.size.y}, guide_line, render_state, draw_order);
				canvas.add_line({out.pos.x, py}, {out.pos.x + out.size.x, py}, guide_line, render_state, draw_order);
			}
		}
		else
		{
			const f32				  rail_y	 = out.pos.y + out.size.y * 0.45f;
			const f32				  tick_major = 8.0f * scale;
			const f32				  tick_minor = 4.0f * scale;
			const ui::vg_line_paint_t rail_line{.color = theme.color_panel_light1, .thickness = 1.5f * scale};

			canvas.add_line({out.pos.x + out.size.x * 0.25f, rail_y - tick_minor}, {out.pos.x + out.size.x * 0.25f, rail_y + tick_minor}, minor_line, render_state, draw_order);
			canvas.add_line({out.pos.x + out.size.x * 0.75f, rail_y - tick_minor}, {out.pos.x + out.size.x * 0.75f, rail_y + tick_minor}, minor_line, render_state, draw_order);
			canvas.add_line({out.pos.x + out.size.x * 0.5f, rail_y - tick_major}, {out.pos.x + out.size.x * 0.5f, rail_y + tick_major}, major_line, render_state, draw_order);
			canvas.add_line({out.pos.x, rail_y}, {out.pos.x + out.size.x, rail_y}, rail_line, render_state, draw_order);

			if (previewing)
			{
				const f32				  px = out.pos.x + out.size.x * ((controls.preview_blend.x + 1.0f) * 0.5f);
				const ui::vg_line_paint_t guide_line{.color = theme.color_icon_btn_accent_border, .thickness = 1.0f * scale};

				canvas.add_line({px, out.pos.y + 4.0f * scale}, {px, rail_y + tick_major}, guide_line, render_state, draw_order);
			}
		}
	}

	void editor_widget_animation_library_states_t::draw_preview_marker(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const auto&				 controls = *static_cast<const state_controls_t*>(user_data);
		const auto&				 widget	  = *controls.owner;
		const ui::layout_tree_t& tree	  = widget._ui->get_tree();
		const ui::layout_out_t&	 out	  = tree.out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const editor_theme_t&		theme	   = editor_theme_t::get();
		const f32					scale	   = ui::get_valid_scale(widget._ui->get_ui_scale());
		const u32					draw_order = tree.draw_order_const(id);
		const vec2f_t				center	   = out.pos + out.size * 0.5f;
		const f32					outer_r	   = math::min(out.size.x, out.size.y) * 0.45f;
		const f32					inner_r	   = outer_r * 0.42f;
		const ui::ui_render_state_t render_state{.pipeline = paint.get_pipelines().default_pipeline};

		canvas.push_clip(tree.out(controls.preview).clip, ui::clip_mode_e::scissor_rect);
		canvas.add_circle(center, outer_r, {.color = theme.color_icon_btn_accent_bg, .aa_thickness = theme.aa_thickness * scale, .segments = 16, .filled = true}, render_state, draw_order);
		canvas.add_circle(center, outer_r, {.color = theme.color_accent2, .thickness = 1.5f * scale, .aa_thickness = theme.aa_thickness * scale, .segments = 16, .filled = false}, render_state, draw_order);
		canvas.add_circle(center, inner_r, {.color = theme.color_accent2, .aa_thickness = theme.aa_thickness * scale, .segments = 12, .filled = true}, render_state, draw_order);
		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}

	void editor_widget_animation_library_states_t::draw_diamond(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const auto&					clip	 = *static_cast<clip_controls_t*>(user_data);
		const auto&					widget	 = *clip.state->owner;
		const auto&					panel	 = *widget._panel;
		const ui::layout_tree_t&	tree	 = widget._ui->get_tree();
		const ui::layout_out_t&		out		 = tree.out(id);
		const editor_theme_t&		theme	 = editor_theme_t::get();
		const bool					selected = panel._selected_layer == widget._layer && panel._selected_state == clip.state->index && panel._selected_clip == clip.index;
		const vec4f_t&				color	 = selected ? theme.color_accent1 : theme.color_text0;
		const vec4f_t&				border	 = selected ? theme.color_text0 : theme.color_frame;
		const vec2f_t				center	 = out.pos + out.size * 0.5f;
		const f32					scale	 = ui::get_valid_scale(widget._ui->get_ui_scale());
		const f32					pad		 = 1.25f * scale;
		const vec2f_t				outer[]	 = {{center.x, out.pos.y - pad}, {out.pos.x + out.size.x + pad, center.y}, {center.x, out.pos.y + out.size.y + pad}, {out.pos.x - pad, center.y}};
		const vec2f_t				points[] = {{center.x, out.pos.y}, {out.pos.x + out.size.x, center.y}, {center.x, out.pos.y + out.size.y}, {out.pos.x, center.y}};
		const ui::ui_render_state_t render_state{.pipeline = paint.get_pipelines().default_pipeline};
		const u32					draw_order = tree.draw_order_const(id);

		canvas.push_clip(tree.out(clip.state->preview).clip, ui::clip_mode_e::scissor_rect);
		canvas.add_convex({outer, 4}, {.fill_color_a = border, .fill_color_b = border, .aa_thickness = theme.aa_thickness * scale}, render_state, draw_order);
		canvas.add_convex({points, 4}, {.fill_color_a = color, .fill_color_b = color, .aa_thickness = theme.aa_thickness * scale}, render_state, draw_order);
		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}
}
