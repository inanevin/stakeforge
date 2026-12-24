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

#include "editor/ui/widgets/sequencer/editor_widget_sequencer.hpp"
#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_sequence.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/animation/animation_processor.hpp>
#include <sfg/core/runtime/resources/animation.hpp>
#include <sfg/core/runtime/resources/audio.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define SEQUENCER_TIMELINE_PADDING			14.0f
#define SEQUENCER_MIN_PIXELS_PER_SEC		24.0f
#define SEQUENCER_MAX_PIXELS_PER_SEC		600.0f
#define SEQUENCER_KEY_TIME_EPS				0.005f
#define SEQUENCER_SPLIT_MIN_RATIO			0.16f
#define SEQUENCER_SPLIT_MAX_RATIO			0.52f
#define SEQUENCER_INSPECTOR_SPLIT_MIN_RATIO 0.14f
#define SEQUENCER_INSPECTOR_SPLIT_MAX_RATIO 0.40f
#define SEQUENCER_SPLIT_THICKNESS_MULT		2.0f

	namespace
	{
		bool resolve_field_offset_in_type(sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, size_t& out_offset)
		{
			out_offset = 0;

			if (component_type_id == NULL_SID || field_path_depth == 0 || field_path_depth > SEQUENCE_MAX_FIELD_PATH_DEPTH)
				return false;

			const reflection_registry_t& registry	  = reflection_registry_t::get();
			const reflected_type_t*		 current_type = registry.find_type(component_type_id);

			if (current_type == nullptr)
				return false;

			size_t total_offset = 0;

			for (u8 depth = 0; depth < field_path_depth; ++depth)
			{
				const reflected_field_t* matched = nullptr;

				for (u32 i = current_type->fields.start; i < current_type->fields.end; ++i)
				{
					const reflected_field_t* candidate = registry.get_field(i);

					if (candidate != nullptr && candidate->field_identifier == field_path[depth])
					{
						matched = candidate;
						break;
					}
				}

				if (matched == nullptr)
					return false;

				total_offset += matched->offset;

				if (depth + 1 < field_path_depth)
				{
					if (matched->value_type != reflected_value_type_e::object)
						return false;

					current_type = registry.find_type(matched->sub_type_id);

					if (current_type == nullptr)
						return false;
				}
			}

			out_offset = total_offset;
			return true;
		}

		void write_value_bytes(u8* dst, sequence_value_type_e value_type, const vec4f_t& float_value, u64 raw_value)
		{
			switch (value_type)
			{
			case sequence_value_type_e::f32: {
				const f32 val = float_value.x;
				SFG_MEMCPY(dst, &val, sizeof(f32));
				break;
			}
			case sequence_value_type_e::vec2f: {
				const vec2f_t val(float_value.x, float_value.y);
				SFG_MEMCPY(dst, &val, sizeof(vec2f_t));
				break;
			}
			case sequence_value_type_e::vec3f: {
				const vec3f_t val(float_value.x, float_value.y, float_value.z);
				SFG_MEMCPY(dst, &val, sizeof(vec3f_t));
				break;
			}
			case sequence_value_type_e::vec4f: {
				SFG_MEMCPY(dst, &float_value, sizeof(vec4f_t));
				break;
			}
			case sequence_value_type_e::color: {
				const color_t val(float_value.x, float_value.y, float_value.z, float_value.w);
				SFG_MEMCPY(dst, &val, sizeof(color_t));
				break;
			}
			case sequence_value_type_e::quat: {
				const quat_t val = quat_t(float_value.x, float_value.y, float_value.z, float_value.w).normalized();
				SFG_MEMCPY(dst, &val, sizeof(quat_t));
				break;
			}
			case sequence_value_type_e::boolean: {
				const bool val = raw_value != 0;
				SFG_MEMCPY(dst, &val, sizeof(bool));
				break;
			}
			case sequence_value_type_e::i8: {
				const i8 val = static_cast<i8>(static_cast<i64>(raw_value));
				SFG_MEMCPY(dst, &val, sizeof(i8));
				break;
			}
			case sequence_value_type_e::u8: {
				const u8 val = static_cast<u8>(raw_value);
				SFG_MEMCPY(dst, &val, sizeof(u8));
				break;
			}
			case sequence_value_type_e::i16: {
				const i16 val = static_cast<i16>(static_cast<i64>(raw_value));
				SFG_MEMCPY(dst, &val, sizeof(i16));
				break;
			}
			case sequence_value_type_e::u16: {
				const u16 val = static_cast<u16>(raw_value);
				SFG_MEMCPY(dst, &val, sizeof(u16));
				break;
			}
			case sequence_value_type_e::i32: {
				const i32 val = static_cast<i32>(static_cast<i64>(raw_value));
				SFG_MEMCPY(dst, &val, sizeof(i32));
				break;
			}
			case sequence_value_type_e::u32: {
				const u32 val = static_cast<u32>(raw_value);
				SFG_MEMCPY(dst, &val, sizeof(u32));
				break;
			}
			case sequence_value_type_e::i64: {
				const i64 val = static_cast<i64>(raw_value);
				SFG_MEMCPY(dst, &val, sizeof(i64));
				break;
			}
			case sequence_value_type_e::u64:
			case sequence_value_type_e::resource_handle: {
				SFG_MEMCPY(dst, &raw_value, sizeof(u64));
				break;
			}
			default:
				break;
			}
		}

		void read_value_bytes(const u8* src, sequence_value_type_e value_type, vec4f_t& out_float, u64& out_raw)
		{
			out_float = vec4f_t::zero;
			out_raw	  = 0;

			switch (value_type)
			{
			case sequence_value_type_e::f32: {
				f32 val = 0.0f;
				SFG_MEMCPY(&val, src, sizeof(f32));
				out_float.x = val;
				break;
			}
			case sequence_value_type_e::vec2f: {
				vec2f_t val = vec2f_t::zero;
				SFG_MEMCPY(&val, src, sizeof(vec2f_t));
				out_float = vec4f_t(val.x, val.y, 0.0f, 0.0f);
				break;
			}
			case sequence_value_type_e::vec3f: {
				vec3f_t val = vec3f_t::zero;
				SFG_MEMCPY(&val, src, sizeof(vec3f_t));
				out_float = vec4f_t(val.x, val.y, val.z, 0.0f);
				break;
			}
			case sequence_value_type_e::vec4f: {
				SFG_MEMCPY(&out_float, src, sizeof(vec4f_t));
				break;
			}
			case sequence_value_type_e::color: {
				color_t val = color_t::black;
				SFG_MEMCPY(&val, src, sizeof(color_t));
				out_float = val.to_vector();
				break;
			}
			case sequence_value_type_e::quat: {
				quat_t val = quat_t::identity;
				SFG_MEMCPY(&val, src, sizeof(quat_t));
				out_float = vec4f_t(val.x, val.y, val.z, val.w);
				break;
			}
			case sequence_value_type_e::boolean: {
				bool val = false;
				SFG_MEMCPY(&val, src, sizeof(bool));
				out_raw = val ? 1 : 0;
				break;
			}
			case sequence_value_type_e::i8: {
				i8 val = 0;
				SFG_MEMCPY(&val, src, sizeof(i8));
				out_raw = static_cast<u64>(static_cast<i64>(val));
				break;
			}
			case sequence_value_type_e::u8: {
				u8 val = 0;
				SFG_MEMCPY(&val, src, sizeof(u8));
				out_raw = static_cast<u64>(val);
				break;
			}
			case sequence_value_type_e::i16: {
				i16 val = 0;
				SFG_MEMCPY(&val, src, sizeof(i16));
				out_raw = static_cast<u64>(static_cast<i64>(val));
				break;
			}
			case sequence_value_type_e::u16: {
				u16 val = 0;
				SFG_MEMCPY(&val, src, sizeof(u16));
				out_raw = static_cast<u64>(val);
				break;
			}
			case sequence_value_type_e::i32: {
				i32 val = 0;
				SFG_MEMCPY(&val, src, sizeof(i32));
				out_raw = static_cast<u64>(static_cast<i64>(val));
				break;
			}
			case sequence_value_type_e::u32: {
				u32 val = 0;
				SFG_MEMCPY(&val, src, sizeof(u32));
				out_raw = static_cast<u64>(val);
				break;
			}
			case sequence_value_type_e::i64: {
				i64 val = 0;
				SFG_MEMCPY(&val, src, sizeof(i64));
				out_raw = static_cast<u64>(val);
				break;
			}
			case sequence_value_type_e::u64:
			case sequence_value_type_e::resource_handle: {
				SFG_MEMCPY(&out_raw, src, sizeof(u64));
				break;
			}
			default:
				break;
			}
		}

		bool paths_equal(const sid_t* a, u8 a_depth, const sid_t* b, u8 b_depth)
		{
			if (a_depth != b_depth)
				return false;

			for (u8 i = 0; i < a_depth; ++i)
			{
				if (a[i] != b[i])
					return false;
			}

			return true;
		}
	}

	void editor_widget_sequencer_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "sequencer_root");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::fill;
		root_in.size_value		 = {1.0f, 1.0f};
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;
		root_in.child_clip_mode	 = ui::clip_mode_e::cpu_rect;
		paint.set_rect(_root, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});

		// top toolbar bar
		_toolbar = ui.allocate_widget();
		ui.set_widget_debug_name(_toolbar, "sequencer_toolbar");
		tree.attach(_root, _toolbar);

		ui::layout_in_t& tb_in = tree.in(_toolbar);
		tb_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		tb_in.size_mode_y	   = ui::axis_mode_e::fixed;
		tb_in.size_value	   = {1.0f, theme.action_button_height + theme.margin_vertical * 2.0f};
		tb_in.flow			   = ui::flow_e::none;
		tb_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_rect(_toolbar, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light});

		// left group: sequence selector + new + add selected entity
		const ui::widget_id_t left_group = ui.allocate_widget();
		ui.set_widget_debug_name(left_group, "sequencer_toolbar_left");
		tree.attach(_toolbar, left_group);

		ui::layout_in_t& left_g_in = tree.in(left_group);
		left_g_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		left_g_in.pos_value.x	   = 0.0f;
		left_g_in.anchor_x		   = ui::anchor_e::start;
		left_g_in.size_mode_x	   = ui::axis_mode_e::sum_children;
		left_g_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		left_g_in.size_value	   = {0.0f, 1.0f};
		left_g_in.flow			   = ui::flow_e::row;
		left_g_in.child_spacing	   = theme.item_spacing;

		_player_dropdown.init(ui,
							  left_group,
							  {
								  .title		   = "No Sequence",
								  .selected		   = on_player_selected,
								  .pressed		   = on_player_pressed,
								  .build_title	   = on_player_build_title,
								  .on_open		   = on_player_dropdown_open,
								  .user_data	   = this,
								  .title_user_data = this,
								  .width		   = editor_dropdown_width_e::fixed,
								  .pos_y		   = editor_dropdown_pos_y_e::center,
								  .fixed_width	   = 170.0f,
								  .clip_title	   = true,
							  });

		_new_sequence_button.init(ui,
								  left_group,
								  {
									  .text	  = "+ New",
									  .width  = {.mode = editor_widget_width_e::fixed, .value = 56.0f},
									  .height = theme.action_button_height,
									  .style  = editor_widget_button_style_e::accent_subtle,
								  });
		tree.in(_new_sequence_button.get_root()).pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
		tree.in(_new_sequence_button.get_root()).pos_value.y = 0.5f;
		tree.in(_new_sequence_button.get_root()).anchor_y	 = ui::anchor_e::center;
		ui.get_input().set_listener(_new_sequence_button.get_root(), {.on_click = on_new_sequence_clicked, .user_data = this});

		_add_entity_button.init(ui,
								left_group,
								{
									.text	= "+ Selected",
									.width	= {.mode = editor_widget_width_e::fixed, .value = 78.0f},
									.height = theme.action_button_height,
									.style	= editor_widget_button_style_e::normal,
								});
		tree.in(_add_entity_button.get_root()).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_add_entity_button.get_root()).pos_value.y = 0.5f;
		tree.in(_add_entity_button.get_root()).anchor_y	   = ui::anchor_e::center;
		ui.get_input().set_listener(_add_entity_button.get_root(), {.on_click = on_add_selected_entity_clicked, .user_data = this});

		// center group: transport + loop + snap + REC (pinned to exact horizontal center)
		const ui::widget_id_t center_group = ui.allocate_widget();
		ui.set_widget_debug_name(center_group, "sequencer_toolbar_center");
		tree.attach(_toolbar, center_group);

		ui::layout_in_t& center_g_in = tree.in(center_group);
		center_g_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		center_g_in.pos_value.x		 = 0.5f;
		center_g_in.anchor_x		 = ui::anchor_e::center;
		center_g_in.size_mode_x		 = ui::axis_mode_e::sum_children;
		center_g_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		center_g_in.size_value		 = {0.0f, 1.0f};
		center_g_in.flow			 = ui::flow_e::row;
		center_g_in.child_spacing	 = theme.item_spacing * 0.5f;

		_jump_start_button.init(ui,
								center_group,
								{
									.icon		= ICON_RESET,
									.tooltip	= "Jump To Start",
									.on_clicked = on_jump_start_clicked,
									.user_data	= this,
									.size		= theme.action_button_height,
									.icon_size	= theme.icon_default_px_size,
									.style		= editor_icon_button_style_e::toolbar,
								});

		_prev_key_button.init(ui,
							  center_group,
							  {
								  .icon		  = ICON_DD_LEFT,
								  .tooltip	  = "Previous Keyframe",
								  .on_clicked = on_prev_key_clicked,
								  .user_data  = this,
								  .size		  = theme.action_button_height,
								  .icon_size  = theme.icon_default_px_size,
								  .style	  = editor_icon_button_style_e::toolbar,
							  });

		_play_button.init(ui,
						  center_group,
						  {
							  .icon			  = ICON_PLAY,
							  .toggled_icon	  = ICON_PAUSE,
							  .tooltip		  = "Play / Pause (Space)",
							  .on_clicked	  = on_play_toggled,
							  .user_data	  = this,
							  .size			  = theme.action_button_height,
							  .icon_size	  = theme.icon_default_px_size,
							  .style		  = editor_icon_button_style_e::toolbar_accent,
							  .toggle_enabled = true,
						  });

		_next_key_button.init(ui,
							  center_group,
							  {
								  .icon		  = ICON_DD_RIGHT,
								  .tooltip	  = "Next Keyframe",
								  .on_clicked = on_next_key_clicked,
								  .user_data  = this,
								  .size		  = theme.action_button_height,
								  .icon_size  = theme.icon_default_px_size,
								  .style	  = editor_icon_button_style_e::toolbar,
							  });

		_loop_button.init(ui,
						  center_group,
						  {
							  .icon			  = ICON_ROTATE,
							  .toggled_icon	  = ICON_ROTATE,
							  .tooltip		  = "Loop Playback",
							  .on_clicked	  = on_loop_toggled,
							  .user_data	  = this,
							  .size			  = theme.action_button_height,
							  .icon_size	  = theme.icon_default_px_size,
							  .style		  = editor_icon_button_style_e::rail_toggle,
							  .toggle_enabled = true,
							  .toggled		  = _loop,
						  });

		_snap_button.init(ui,
						  center_group,
						  {
							  .icon			  = ICON_MAGNET,
							  .toggled_icon	  = ICON_MAGNET,
							  .tooltip		  = "Snap To FPS",
							  .on_clicked	  = on_snap_toggled,
							  .user_data	  = this,
							  .size			  = theme.action_button_height,
							  .icon_size	  = theme.icon_default_px_size,
							  .style		  = editor_icon_button_style_e::rail_toggle,
							  .toggle_enabled = true,
							  .toggled		  = _snap,
						  });

		_auto_key_button.init(ui,
							  center_group,
							  {
								  .frame_color			 = theme.color_panel,
								  .outline_color		 = theme.color_outline_light,
								  .toggled_frame_color	 = theme.color_accent_err,
								  .toggled_outline_color = theme.color_accent_err_light,
								  .hover_color			 = theme.color_panel_light,
								  .toggled_hover_color	 = theme.color_accent_err_light,
								  .press_color			 = theme.color_accent_err,
								  .icon_color			 = theme.color_accent_err_light,
								  .toggled_icon_color	 = theme.color_text0,
								  .icon					 = ICON_FILLED_CIRCLE,
								  .toggled_icon			 = ICON_FILLED_CIRCLE,
								  .tooltip				 = "Auto-Key (REC)",
								  .on_clicked			 = on_auto_key_toggled,
								  .user_data			 = this,
								  .size					 = theme.action_button_height,
								  .icon_size			 = theme.text_small_px_size,
								  .rounding				 = theme.item_rounding,
								  .style				 = editor_icon_button_style_e::custom,
								  .toggle_enabled		 = true,
								  .toggled				 = _auto_key,
							  });

		// right group: fixed-width timecode / frame / fps labels separated by vertical dividers, pilot cam, zoom
		const ui::widget_id_t right_group = ui.allocate_widget();
		ui.set_widget_debug_name(right_group, "sequencer_toolbar_right");
		tree.attach(_toolbar, right_group);

		ui::layout_in_t& right_g_in = tree.in(right_group);
		right_g_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
		right_g_in.pos_value.x		= 1.0f;
		right_g_in.anchor_x			= ui::anchor_e::end;
		right_g_in.size_mode_x		= ui::axis_mode_e::sum_children;
		right_g_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		right_g_in.size_value		= {0.0f, 1.0f};
		right_g_in.flow				= ui::flow_e::row;
		right_g_in.child_spacing	= theme.item_spacing;

		const auto make_fixed_label_slot = [&](const char* slot_name, f32 width, ui::widget_id_t& out_label, const char* label_name) {
			const ui::widget_id_t slot = ui.allocate_widget();
			ui.set_widget_debug_name(slot, slot_name);
			tree.attach(right_group, slot);

			ui::layout_in_t& slot_in = tree.in(slot);
			slot_in.size_mode_x		 = ui::axis_mode_e::fixed;
			slot_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
			slot_in.size_value		 = {width, 1.0f};

			out_label = ui.allocate_widget();
			ui.set_widget_debug_name(out_label, label_name);
			tree.attach(slot, out_label);

			ui::layout_in_t& lbl_in = tree.in(out_label);
			lbl_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			lbl_in.pos_value		= {0.5f, 0.5f};
			lbl_in.anchor_x			= ui::anchor_e::center;
			lbl_in.anchor_y			= ui::anchor_e::center;
		};

		make_fixed_label_slot("sequencer_timecode_slot", 96.0f, _timecode_label, "sequencer_timecode_label");
		tree.in(_timecode_label).flags |= ui::wf_input;
		paint.set_hover_color(_timecode_label, theme.color_accent1_light);
		ui.get_input().set_listener(_timecode_label, {.on_click = on_duration_label_clicked, .user_data = this});

		editor_dividers_t::add_rail_divider(ui, right_group, "sequencer_tc_div_0");

		make_fixed_label_slot("sequencer_frame_slot", 42.0f, _frame_label, "sequencer_frame_label");

		editor_dividers_t::add_rail_divider(ui, right_group, "sequencer_tc_div_1");

		make_fixed_label_slot("sequencer_fps_slot", 46.0f, _fps_label, "sequencer_fps_label");
		tree.in(_fps_label).flags |= ui::wf_input;
		paint.set_hover_color(_fps_label, theme.color_accent1_light);
		ui.get_input().set_listener(_fps_label, {.on_click = on_fps_label_clicked, .user_data = this});

		editor_dividers_t::add_rail_divider(ui, right_group, "sequencer_tc_div_2");

		_pilot_cam_button.init(ui,
							   right_group,
							   {
								   .icon		   = ICON_CAMERA,
								   .toggled_icon   = ICON_CAMERA,
								   .tooltip		   = "Preview Cam (Lock Viewport to Sequence Camera)",
								   .on_clicked	   = on_pilot_cam_toggled,
								   .user_data	   = this,
								   .size		   = theme.action_button_height,
								   .icon_size	   = theme.icon_default_px_size,
								   .style		   = editor_icon_button_style_e::rail_toggle,
								   .toggle_enabled = true,
								   .toggled		   = _pilot_camera,
							   });

		_zoom_out_button.init(ui,
							  right_group,
							  {
								  .icon		  = ICON_MINUS,
								  .tooltip	  = "Zoom Out",
								  .on_clicked = on_zoom_out_clicked,
								  .user_data  = this,
								  .size		  = theme.action_button_height,
								  .icon_size  = theme.icon_default_px_size,
								  .style	  = editor_icon_button_style_e::toolbar,
							  });

		_zoom_in_button.init(ui,
							 right_group,
							 {
								 .icon		 = ICON_PLUS,
								 .tooltip	 = "Zoom In",
								 .on_clicked = on_zoom_in_clicked,
								 .user_data	 = this,
								 .size		 = theme.action_button_height,
								 .icon_size	 = theme.icon_default_px_size,
								 .style		 = editor_icon_button_style_e::toolbar,
							 });

		editor_dividers_t::add_rail_divider(ui, right_group, "sequencer_tc_div_3");

		_inspector_toggle_button.init(ui,
									  right_group,
									  {
										  .icon			  = ICON_SETTINGS,
										  .toggled_icon	  = ICON_SETTINGS,
										  .tooltip		  = "Toggle Sequencer Inspector",
										  .on_clicked	  = on_inspector_toggled,
										  .user_data	  = this,
										  .size			  = theme.action_button_height,
										  .icon_size	  = theme.icon_default_px_size,
										  .style		  = editor_icon_button_style_e::rail_toggle,
										  .toggle_enabled = true,
										  .toggled		  = _inspector_visible,
									  });

		editor_dividers_t::add_divider_hor(ui, _root, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		// body split: left track hierarchy + right dopesheet
		_body = ui.allocate_widget();
		ui.set_widget_debug_name(_body, "sequencer_body");
		tree.attach(_root, _body);

		ui::layout_in_t& body_in = tree.in(_body);
		body_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		body_in.size_mode_y		 = ui::axis_mode_e::fill;
		body_in.size_value		 = {1.0f, 1.0f};
		body_in.flow			 = ui::flow_e::row;
		body_in.child_spacing	 = 0.0f;

		_left_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane, "sequencer_left_pane");
		tree.attach(_body, _left_pane);

		ui::layout_in_t& lp_in = tree.in(_left_pane);
		lp_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		lp_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		lp_in.size_value	   = {_split_ratio, 1.0f};
		lp_in.flow			   = ui::flow_e::column;
		lp_in.child_spacing	   = 0.0f;
		lp_in.child_clip_mode  = ui::clip_mode_e::cpu_rect;

		_left_header = ui.allocate_widget();
		ui.set_widget_debug_name(_left_header, "sequencer_left_header");
		tree.attach(_left_pane, _left_header);

		ui::layout_in_t& lh_in = tree.in(_left_header);
		lh_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		lh_in.size_mode_y	   = ui::axis_mode_e::fixed;
		lh_in.size_value	   = {1.0f, theme.action_button_height};
		lh_in.flow			   = ui::flow_e::row;
		lh_in.child_spacing	   = theme.item_spacing * 0.5f;
		lh_in.child_margins	   = {2.0f, theme.margin_horizontal * 0.5f, 2.0f, theme.margin_horizontal * 0.5f};
		paint.set_rect(_left_header, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light});

		u8* search_ptr = reinterpret_cast<u8*>(&_search_filter);
		_search_input.init(ui,
						   _left_header,
						   {
							   .field =
								   {
									   .fields = {.data = &search_ptr, .size = 1},
									   .type   = editor_input_field_field_type_e::string,
								   },
							   .callbacks =
								   {
									   .edited	  = on_search_edited,
									   .user_data = this,
								   },
							   .placeholder = "Filter slots / tracks...",
						   });
		tree.in(_search_input.get_root()).size_mode_x = ui::axis_mode_e::fill;
		tree.in(_search_input.get_root()).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(_search_input.get_root()).size_value  = {1.0f, 1.0f};
		tree.in(_search_input.get_root()).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_search_input.get_root()).pos_value.y = 0.5f;
		tree.in(_search_input.get_root()).anchor_y	  = ui::anchor_e::center;

		_search_clear_btn = editor_icon_widgets_t::add_naked_icon_button(ui, _left_header, ICON_CROSS, theme.checkbox_size, theme.color_text2, theme.color_text0, theme.color_accent0_light, theme.color_text2);
		ui.set_widget_debug_name(_search_clear_btn, "sequencer_search_clear_btn");
		tree.in(_search_clear_btn).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_search_clear_btn).pos_value.y = 0.5f;
		tree.in(_search_clear_btn).anchor_y	   = ui::anchor_e::center;
		tree.set_visible(_search_clear_btn, false);
		ui.get_input().set_listener(_search_clear_btn, {.on_click = on_search_clear_clicked, .user_data = this});

		editor_dividers_t::add_divider_hor(ui, _left_pane, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		_left_body = ui.allocate_widget();
		ui.set_widget_debug_name(_left_body, "sequencer_left_body");
		tree.attach(_left_pane, _left_body);

		ui::layout_in_t& lb_in = tree.in(_left_body);
		lb_in.flags |= ui::wf_input | ui::wf_focusable | ui::wf_scroll_y;
		lb_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		lb_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		lb_in.size_mode_y	  = ui::axis_mode_e::fill;
		lb_in.size_value	  = {1.0f, 1.0f};
		lb_in.flow			  = ui::flow_e::column;
		lb_in.child_spacing	  = 0.0f;
		paint.set_rect(_left_body, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});
		ui.get_input().set_listener(_left_body, {.on_key = on_timeline_key, .on_wheel = on_left_pane_wheel, .user_data = this});

		_split_border.init(ui, _body, {.on_drag = on_split_drag, .user_data = this, .direction = editor_split_border_direction_e::horizontal});
		tree.in(_split_border.get_root()).size_mode_x = ui::axis_mode_e::fixed;
		tree.in(_split_border.get_root()).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(_split_border.get_root()).size_value  = {theme.border_thickness * SEQUENCER_SPLIT_THICKNESS_MULT, 1.0f};

		_right_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_right_pane, "sequencer_right_pane");
		tree.attach(_body, _right_pane);

		ui::layout_in_t& rp_in = tree.in(_right_pane);
		rp_in.size_mode_x	   = ui::axis_mode_e::fill;
		rp_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		rp_in.size_value	   = {1.0f, 1.0f};
		rp_in.flow			   = ui::flow_e::column;
		rp_in.child_spacing	   = 0.0f;
		rp_in.child_clip_mode  = ui::clip_mode_e::cpu_rect;

		_ruler = ui.allocate_widget();
		ui.set_widget_debug_name(_ruler, "sequencer_ruler");
		tree.attach(_right_pane, _ruler);

		ui::layout_in_t& ruler_in = tree.in(_ruler);
		ruler_in.flags |= ui::wf_input | ui::wf_focusable;
		ruler_in.size_mode_x = ui::axis_mode_e::parent_relative;
		ruler_in.size_mode_y = ui::axis_mode_e::fixed;
		ruler_in.size_value	 = {1.0f, theme.action_button_height};
		paint.set_custom(_ruler, draw_ruler, this);
		ui.get_input().set_listener(_ruler,
									{
										.on_press	   = on_ruler_press,
										.on_release	   = on_ruler_release,
										.on_hover_exit = on_ruler_hover_exit,
										.on_hover_move = on_ruler_hover_move,
										.on_drag	   = on_ruler_drag,
										.on_key		   = on_timeline_key,
										.on_wheel	   = on_timeline_wheel,
										.user_data	   = this,
									});

		editor_dividers_t::add_divider_hor(ui, _right_pane, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		_right_body = ui.allocate_widget();
		ui.set_widget_debug_name(_right_body, "sequencer_right_body");
		tree.attach(_right_pane, _right_body);

		ui::layout_in_t& rb_in = tree.in(_right_body);
		rb_in.flags |= ui::wf_input | ui::wf_focusable | ui::wf_scroll_x | ui::wf_scroll_y;
		rb_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		rb_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		rb_in.size_mode_y	  = ui::axis_mode_e::fill;
		rb_in.size_value	  = {1.0f, 1.0f};
		paint.set_rect(_right_body, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});

		_right_content = ui.allocate_widget();
		ui.set_widget_debug_name(_right_content, "sequencer_right_content");
		tree.attach(_right_body, _right_content);
		tree.draw_order(_right_content) = tree.draw_order(_right_body) + 1;

		ui::layout_in_t& rc_in = tree.in(_right_content);
		rc_in.size_mode_x	   = ui::axis_mode_e::fixed;
		rc_in.size_mode_y	   = ui::axis_mode_e::sum_children;
		rc_in.size_value	   = {800.0f, 0.0f};
		rc_in.flow			   = ui::flow_e::column;
		rc_in.child_spacing	   = 0.0f;

		_right_scrollbar.init(ui, {.target = _right_body, .axes = editor_scrollbar_axis_xy});

		ui.get_input().set_listener(_right_body,
									{
										.on_press	= on_right_body_press,
										.on_release = on_right_body_release,
										.on_drag	= on_right_body_drag,
										.on_key		= on_timeline_key,
										.on_wheel	= on_timeline_wheel,
										.user_data	= this,
									});

		// playhead vertical overlay sits cleanly above track lanes
		_playhead_overlay = ui.allocate_widget();
		ui.set_widget_debug_name(_playhead_overlay, "sequencer_playhead_overlay");
		tree.attach(_right_body, _playhead_overlay);
		tree.draw_order(_playhead_overlay) = tree.draw_order(_right_body) + 4;

		ui::layout_in_t& ph_in = tree.in(_playhead_overlay);
		ph_in.flags |= ui::wf_overlay;
		ph_in.pos_mode_x  = ui::pos_mode_e::relative_in_parent;
		ph_in.pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		ph_in.size_mode_x = ui::axis_mode_e::parent_relative;
		ph_in.size_mode_y = ui::axis_mode_e::parent_relative;
		ph_in.size_value  = {1.0f, 1.0f};
		paint.set_custom(_playhead_overlay, draw_playhead_overlay, this);

		_empty_label = ui.allocate_widget();
		ui.set_widget_debug_name(_empty_label, "sequencer_empty_label");
		tree.attach(_right_body, _empty_label);

		ui::layout_in_t& empty_in = tree.in(_empty_label);
		empty_in.flags |= ui::wf_overlay;
		empty_in.pos_mode_x = ui::pos_mode_e::relative_in_parent;
		empty_in.pos_mode_y = ui::pos_mode_e::relative_in_parent;
		empty_in.pos_value	= {0.5f, 0.5f};
		empty_in.anchor_x	= ui::anchor_e::center;
		empty_in.anchor_y	= ui::anchor_e::center;
		ui.set_widget_text(_empty_label, "Click '+ New' to create a Sequence or select an entity with Sequence Player.");
		paint.set_text(_empty_label,
					   ui.widget_text(_empty_label),
					   ui.widget_text_len(_empty_label),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text2,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		// right inspector split border and pane
		_inspector_split_border.init(ui, _body, {.on_drag = on_inspector_split_drag, .user_data = this, .direction = editor_split_border_direction_e::horizontal});
		tree.in(_inspector_split_border.get_root()).size_mode_x = ui::axis_mode_e::fixed;
		tree.in(_inspector_split_border.get_root()).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(_inspector_split_border.get_root()).size_value	= {theme.border_thickness * SEQUENCER_SPLIT_THICKNESS_MULT, 1.0f};

		_inspector_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_pane, "sequencer_inspector_pane");
		tree.attach(_body, _inspector_pane);

		ui::layout_in_t& ip_in = tree.in(_inspector_pane);
		ip_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		ip_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		ip_in.size_value	   = {_inspector_split_ratio, 1.0f};
		ip_in.flow			   = ui::flow_e::column;
		ip_in.child_spacing	   = 0.0f;
		ip_in.child_clip_mode  = ui::clip_mode_e::cpu_rect;

		_inspector_header = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_header, "sequencer_inspector_header");
		tree.attach(_inspector_pane, _inspector_header);

		ui::layout_in_t& ih_in = tree.in(_inspector_header);
		ih_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		ih_in.size_mode_y	   = ui::axis_mode_e::fixed;
		ih_in.size_value	   = {1.0f, theme.action_button_height};
		ih_in.flow			   = ui::flow_e::row;
		ih_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_rect(_inspector_header, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light});

		const ui::widget_id_t inspector_header_label = ui.allocate_widget();
		tree.attach(_inspector_header, inspector_header_label);
		tree.in(inspector_header_label).pos_mode_y	= ui::pos_mode_e::relative_in_parent;
		tree.in(inspector_header_label).pos_value.y = 0.5f;
		tree.in(inspector_header_label).anchor_y	= ui::anchor_e::center;
		ui.set_widget_text(inspector_header_label, "Inspector");
		paint.set_text(inspector_header_label,
					   ui.widget_text(inspector_header_label),
					   ui.widget_text_len(inspector_header_label),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text1,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		editor_dividers_t::add_divider_hor(ui, _inspector_pane, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		_inspector_body = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_body, "sequencer_inspector_body");
		tree.attach(_inspector_pane, _inspector_body);

		ui::layout_in_t& ib_in = tree.in(_inspector_body);
		ib_in.flags |= ui::wf_scroll_y;
		ib_in.child_clip_mode = ui::clip_mode_e::scissor_rect;
		ib_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		ib_in.size_mode_y	  = ui::axis_mode_e::fill;
		ib_in.size_value	  = {1.0f, 1.0f};
		ib_in.flow			  = ui::flow_e::column;
		ib_in.child_spacing	  = 0.0f;
		ib_in.child_margins	  = {0.0f, 0.0f, 0.0f, 0.0f};
		paint.set_rect(_inspector_body, {.fill_color_a = theme.color_panel, .fill_color_b = theme.color_panel});

		_inspector_empty_label = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_empty_label, "sequencer_inspector_empty_label");
		tree.attach(_inspector_body, _inspector_empty_label);

		ui::layout_in_t& ie_in = tree.in(_inspector_empty_label);
		ie_in.flags |= ui::wf_overlay;
		ie_in.pos_mode_x = ui::pos_mode_e::relative_in_parent;
		ie_in.pos_mode_y = ui::pos_mode_e::relative_in_parent;
		ie_in.pos_value	 = {0.5f, 0.5f};
		ie_in.anchor_x	 = ui::anchor_e::center;
		ie_in.anchor_y	 = ui::anchor_e::center;
		ui.set_widget_text(_inspector_empty_label, "nothing to show :/");
		paint.set_text(_inspector_empty_label,
					   ui.widget_text(_inspector_empty_label),
					   ui.widget_text_len(_inspector_empty_label),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text2,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		const auto fit_inspector_control = [&](ui::widget_id_t ctrl_id) {
			ui::layout_in_t& ctrl_in = tree.in(ctrl_id);
			ctrl_in.size_mode_x		 = ui::axis_mode_e::fill;
			ctrl_in.size_mode_y		 = ui::axis_mode_e::fixed;
			ctrl_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
			ctrl_in.anchor_y		 = ui::anchor_e::center;
			ctrl_in.pos_value.y		 = 0.5f;
			ctrl_in.size_value		 = {1.0f, theme.item_height};
		};

		// camera cut inspector section
		_inspector_cut_section = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_cut_section, "sequencer_inspector_cut_section");
		tree.attach(_inspector_body, _inspector_cut_section);

		ui::layout_in_t& cut_sec_in = tree.in(_inspector_cut_section);
		cut_sec_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		cut_sec_in.size_mode_y		= ui::axis_mode_e::sum_children;
		cut_sec_in.size_value		= {1.0f, 0.0f};
		cut_sec_in.flow				= ui::flow_e::column;
		cut_sec_in.child_spacing	= 0.0f;

		const ui::widget_id_t cut_title_row = ui.allocate_widget();
		tree.attach(_inspector_cut_section, cut_title_row);

		ui::layout_in_t& cut_tr_in = tree.in(cut_title_row);
		cut_tr_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		cut_tr_in.size_mode_y	   = ui::axis_mode_e::fixed;
		cut_tr_in.size_value	   = {1.0f, theme.item_height};
		cut_tr_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		_inspector_cut_title = ui.allocate_widget();
		tree.attach(cut_title_row, _inspector_cut_title);
		tree.in(_inspector_cut_title).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_cut_title).pos_value.y = 0.5f;
		tree.in(_inspector_cut_title).anchor_y	  = ui::anchor_e::center;
		ui.set_widget_text(_inspector_cut_title, "Camera Cut");
		paint.set_text(_inspector_cut_title,
					   ui.widget_text(_inspector_cut_title),
					   ui.widget_text_len(_inspector_cut_title),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_accent1_light,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		editor_dividers_t::add_divider_hor(ui, _inspector_cut_section, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		const editor_property_row_t cut_time_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_cut_section, "Time");
		u8*							cut_time_ptr = reinterpret_cast<u8*>(&_inspector_cut_time_value);
		editor_input_field_config_t cut_time_cfg = {};
		cut_time_cfg.increment					 = 0.05f;
		cut_time_cfg.min_value					 = 0.0f;
		cut_time_cfg.max_value					 = 3600.0f;
		cut_time_cfg.is_clamped					 = true;
		cut_time_cfg.callbacks.edit_begin		 = on_inspector_edit_begin;
		cut_time_cfg.callbacks.edited			 = on_inspector_cut_time_edited;
		cut_time_cfg.callbacks.edit_submitted	 = on_inspector_cut_time_submitted;
		cut_time_cfg.callbacks.user_data		 = this;
		cut_time_cfg.field						 = {
			.fields		= {.data = &cut_time_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_cut_time_input.init(ui, cut_time_row.right, cut_time_cfg);
		fit_inspector_control(_inspector_cut_time_input.get_root());

		const editor_property_row_t cut_blend_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_cut_section, "Blend Duration");
		u8*							cut_blend_ptr = reinterpret_cast<u8*>(&_inspector_cut_blend_dur_value);
		editor_input_field_config_t cut_blend_cfg = {};
		cut_blend_cfg.increment					  = 0.05f;
		cut_blend_cfg.min_value					  = 0.0f;
		cut_blend_cfg.max_value					  = 30.0f;
		cut_blend_cfg.is_clamped				  = true;
		cut_blend_cfg.callbacks.edit_begin		  = on_inspector_edit_begin;
		cut_blend_cfg.callbacks.edited			  = on_inspector_cut_blend_dur_edited;
		cut_blend_cfg.callbacks.edit_submitted	  = on_inspector_cut_blend_dur_submitted;
		cut_blend_cfg.callbacks.user_data		  = this;
		cut_blend_cfg.field						  = {
			.fields		= {.data = &cut_blend_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_cut_blend_dur_input.init(ui, cut_blend_row.right, cut_blend_cfg);
		fit_inspector_control(_inspector_cut_blend_dur_input.get_root());

		static constexpr editor_dropdown_item_t INSPECTOR_EASE_ITEMS[] = {
			{.text = "Linear", .value = static_cast<u64>(sequence_ease_e::linear)},
			{.text = "Step", .value = static_cast<u64>(sequence_ease_e::step)},
			{.text = "Ease In Quad", .value = static_cast<u64>(sequence_ease_e::ease_in_quad)},
			{.text = "Ease Out Quad", .value = static_cast<u64>(sequence_ease_e::ease_out_quad)},
			{.text = "Ease In Out Quad", .value = static_cast<u64>(sequence_ease_e::ease_in_out_quad)},
			{.text = "Ease In Cubic", .value = static_cast<u64>(sequence_ease_e::ease_in_cubic)},
			{.text = "Ease Out Cubic", .value = static_cast<u64>(sequence_ease_e::ease_out_cubic)},
			{.text = "Ease In Out Cubic", .value = static_cast<u64>(sequence_ease_e::ease_in_out_cubic)},
			{.text = "Ease In Sine", .value = static_cast<u64>(sequence_ease_e::ease_in_sine)},
			{.text = "Ease Out Sine", .value = static_cast<u64>(sequence_ease_e::ease_out_sine)},
			{.text = "Ease In Out Sine", .value = static_cast<u64>(sequence_ease_e::ease_in_out_sine)},
			{.text = "Ease In Expo", .value = static_cast<u64>(sequence_ease_e::ease_in_expo)},
			{.text = "Ease Out Expo", .value = static_cast<u64>(sequence_ease_e::ease_out_expo)},
			{.text = "Ease In Out Expo", .value = static_cast<u64>(sequence_ease_e::ease_in_out_expo)},
			{.text = "Ease In Back", .value = static_cast<u64>(sequence_ease_e::ease_in_back)},
			{.text = "Ease Out Back", .value = static_cast<u64>(sequence_ease_e::ease_out_back)},
			{.text = "Ease In Out Back", .value = static_cast<u64>(sequence_ease_e::ease_in_out_back)},
			{.text = "Ease Out Bounce", .value = static_cast<u64>(sequence_ease_e::ease_out_bounce)},
		};

		const editor_property_row_t cut_ease_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_cut_section, "Easing");
		_inspector_cut_ease_dropdown.init(ui,
										  cut_ease_row.right,
										  {
											  .items		   = INSPECTOR_EASE_ITEMS,
											  .title		   = "Linear",
											  .selected		   = on_inspector_cut_ease_selected,
											  .pressed		   = on_inspector_cut_ease_pressed,
											  .user_data	   = this,
											  .title_user_data = this,
											  .item_count	   = static_cast<u16>(std::size(INSPECTOR_EASE_ITEMS)),
											  .width		   = editor_dropdown_width_e::parent_relative,
											  .pos_y		   = editor_dropdown_pos_y_e::center,
											  .clip_title	   = true,
										  });

		// event inspector section
		_inspector_event_section = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_event_section, "sequencer_inspector_event_section");
		tree.attach(_inspector_body, _inspector_event_section);

		ui::layout_in_t& ev_sec_in = tree.in(_inspector_event_section);
		ev_sec_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		ev_sec_in.size_mode_y	   = ui::axis_mode_e::sum_children;
		ev_sec_in.size_value	   = {1.0f, 0.0f};
		ev_sec_in.flow			   = ui::flow_e::column;
		ev_sec_in.child_spacing	   = 0.0f;

		const ui::widget_id_t ev_title_row = ui.allocate_widget();
		tree.attach(_inspector_event_section, ev_title_row);

		ui::layout_in_t& ev_tr_in = tree.in(ev_title_row);
		ev_tr_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		ev_tr_in.size_mode_y	  = ui::axis_mode_e::fixed;
		ev_tr_in.size_value		  = {1.0f, theme.item_height};
		ev_tr_in.child_margins	  = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		_inspector_event_title = ui.allocate_widget();
		tree.attach(ev_title_row, _inspector_event_title);
		tree.in(_inspector_event_title).pos_mode_y	= ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_event_title).pos_value.y = 0.5f;
		tree.in(_inspector_event_title).anchor_y	= ui::anchor_e::center;
		ui.set_widget_text(_inspector_event_title, "Event");
		paint.set_text(_inspector_event_title,
					   ui.widget_text(_inspector_event_title),
					   ui.widget_text_len(_inspector_event_title),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_accent2,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		editor_dividers_t::add_divider_hor(ui, _inspector_event_section, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		const editor_property_row_t ev_name_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_event_section, "Name");
		u8*							ev_name_ptr = reinterpret_cast<u8*>(_inspector_event_name_buf);
		editor_input_field_config_t ev_name_cfg = {};
		ev_name_cfg.placeholder					= "Event Name";
		ev_name_cfg.callbacks.edit_begin		= on_inspector_edit_begin;
		ev_name_cfg.callbacks.edit_submitted	= on_inspector_event_name_submitted;
		ev_name_cfg.callbacks.user_data			= this;
		ev_name_cfg.field						= {
			.fields		= {.data = &ev_name_ptr, .size = 1},
			.field_size = sizeof(_inspector_event_name_buf),
			.type		= editor_input_field_field_type_e::char_array,
		};
		_inspector_event_name_input.init(ui, ev_name_row.right, ev_name_cfg);
		fit_inspector_control(_inspector_event_name_input.get_root());

		const editor_property_row_t ev_time_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_event_section, "Time");
		u8*							ev_time_ptr = reinterpret_cast<u8*>(&_inspector_event_time_value);
		editor_input_field_config_t ev_time_cfg = {};
		ev_time_cfg.increment					= 0.05f;
		ev_time_cfg.min_value					= 0.0f;
		ev_time_cfg.max_value					= 3600.0f;
		ev_time_cfg.is_clamped					= true;
		ev_time_cfg.callbacks.edit_begin		= on_inspector_edit_begin;
		ev_time_cfg.callbacks.edited			= on_inspector_event_time_edited;
		ev_time_cfg.callbacks.edit_submitted	= on_inspector_event_time_submitted;
		ev_time_cfg.callbacks.user_data			= this;
		ev_time_cfg.field						= {
			.fields		= {.data = &ev_time_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_event_time_input.init(ui, ev_time_row.right, ev_time_cfg);
		fit_inspector_control(_inspector_event_time_input.get_root());

		static constexpr editor_dropdown_item_t INSPECTOR_EVENT_PARAM_ITEMS[] = {
			{.text = "None", .value = static_cast<u64>(sequence_event_param_type_e::none)},
			{.text = "Bool", .value = static_cast<u64>(sequence_event_param_type_e::boolean)},
			{.text = "Float", .value = static_cast<u64>(sequence_event_param_type_e::f32)},
			{.text = "UInt", .value = static_cast<u64>(sequence_event_param_type_e::u32)},
			{.text = "String", .value = static_cast<u64>(sequence_event_param_type_e::string)},
		};

		const editor_property_row_t ev_param_type_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_event_section, "Param Type");
		_inspector_event_param_type_dropdown.init(ui,
												  ev_param_type_row.right,
												  {
													  .items		   = INSPECTOR_EVENT_PARAM_ITEMS,
													  .title		   = "None",
													  .selected		   = on_inspector_event_param_type_selected,
													  .pressed		   = on_inspector_event_param_type_pressed,
													  .user_data	   = this,
													  .title_user_data = this,
													  .item_count	   = static_cast<u16>(std::size(INSPECTOR_EVENT_PARAM_ITEMS)),
													  .width		   = editor_dropdown_width_e::parent_relative,
													  .pos_y		   = editor_dropdown_pos_y_e::center,
													  .clip_title	   = true,
												  });

		const editor_property_row_t ev_param_bool_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_event_section, "Value");
		_inspector_event_param_bool_row				  = ev_param_bool_row.row;
		u8* ev_bool_ptr								  = &_inspector_event_param_bool_value;
		_inspector_event_param_bool_checkbox.init(ui,
												  ev_param_bool_row.right,
												  {
													  .field = {.fields = {.data = &ev_bool_ptr, .size = 1}, .field_size = sizeof(u8)},
													  .callbacks =
														  {
															  .edit_begin	  = on_inspector_edit_begin,
															  .edit_submitted = on_inspector_event_param_bool_submitted,
															  .user_data	  = this,
														  },
												  });
		tree.in(_inspector_event_param_bool_checkbox.get_root()).pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_event_param_bool_checkbox.get_root()).anchor_y	 = ui::anchor_e::center;
		tree.in(_inspector_event_param_bool_checkbox.get_root()).pos_value.y = 0.5f;

		const editor_property_row_t ev_param_f32_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_event_section, "Value");
		_inspector_event_param_f32_row				 = ev_param_f32_row.row;
		u8*							ev_f32_ptr		 = reinterpret_cast<u8*>(&_inspector_event_param_f32_value);
		editor_input_field_config_t ev_f32_cfg		 = {};
		ev_f32_cfg.increment						 = 0.1f;
		ev_f32_cfg.callbacks.edit_begin				 = on_inspector_edit_begin;
		ev_f32_cfg.callbacks.edited					 = on_inspector_event_param_f32_edited;
		ev_f32_cfg.callbacks.edit_submitted			 = on_inspector_event_param_f32_submitted;
		ev_f32_cfg.callbacks.user_data				 = this;
		ev_f32_cfg.field							 = {
			.fields		= {.data = &ev_f32_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_event_param_f32_input.init(ui, ev_param_f32_row.right, ev_f32_cfg);
		fit_inspector_control(_inspector_event_param_f32_input.get_root());

		const editor_property_row_t ev_param_u32_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_event_section, "Value");
		_inspector_event_param_u32_row				 = ev_param_u32_row.row;
		u8*							ev_u32_ptr		 = reinterpret_cast<u8*>(&_inspector_event_param_u32_value);
		editor_input_field_config_t ev_u32_cfg		 = {};
		ev_u32_cfg.increment						 = 1.0f;
		ev_u32_cfg.min_value						 = 0.0f;
		ev_u32_cfg.max_value						 = 1000000000.0f;
		ev_u32_cfg.is_integer						 = true;
		ev_u32_cfg.is_clamped						 = true;
		ev_u32_cfg.callbacks.edit_begin				 = on_inspector_edit_begin;
		ev_u32_cfg.callbacks.edited					 = on_inspector_event_param_u32_edited;
		ev_u32_cfg.callbacks.edit_submitted			 = on_inspector_event_param_u32_submitted;
		ev_u32_cfg.callbacks.user_data				 = this;
		ev_u32_cfg.field							 = {
			.fields		= {.data = &ev_u32_ptr, .size = 1},
			.field_size = sizeof(u32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_event_param_u32_input.init(ui, ev_param_u32_row.right, ev_u32_cfg);
		fit_inspector_control(_inspector_event_param_u32_input.get_root());

		const editor_property_row_t ev_param_str_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_event_section, "Value");
		_inspector_event_param_str_row				 = ev_param_str_row.row;
		u8*							ev_str_ptr		 = reinterpret_cast<u8*>(_inspector_event_param_str_buf);
		editor_input_field_config_t ev_str_cfg		 = {};
		ev_str_cfg.placeholder						 = "String Value";
		ev_str_cfg.callbacks.edit_begin				 = on_inspector_edit_begin;
		ev_str_cfg.callbacks.edit_submitted			 = on_inspector_event_param_str_submitted;
		ev_str_cfg.callbacks.user_data				 = this;
		ev_str_cfg.field							 = {
			.fields		= {.data = &ev_str_ptr, .size = 1},
			.field_size = sizeof(_inspector_event_param_str_buf),
			.type		= editor_input_field_field_type_e::char_array,
		};
		_inspector_event_param_str_input.init(ui, ev_param_str_row.right, ev_str_cfg);
		fit_inspector_control(_inspector_event_param_str_input.get_root());

		// animation clip inspector section
		_inspector_anim_section = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_anim_section, "sequencer_inspector_anim_section");
		tree.attach(_inspector_body, _inspector_anim_section);

		ui::layout_in_t& anim_sec_in = tree.in(_inspector_anim_section);
		anim_sec_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		anim_sec_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		anim_sec_in.size_value		 = {1.0f, 0.0f};
		anim_sec_in.flow			 = ui::flow_e::column;
		anim_sec_in.child_spacing	 = 0.0f;

		const ui::widget_id_t anim_title_row = ui.allocate_widget();
		tree.attach(_inspector_anim_section, anim_title_row);

		ui::layout_in_t& anim_tr_in = tree.in(anim_title_row);
		anim_tr_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		anim_tr_in.size_mode_y		= ui::axis_mode_e::fixed;
		anim_tr_in.size_value		= {1.0f, theme.item_height};
		anim_tr_in.child_margins	= {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		_inspector_anim_title = ui.allocate_widget();
		tree.attach(anim_title_row, _inspector_anim_title);
		tree.in(_inspector_anim_title).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_anim_title).pos_value.y = 0.5f;
		tree.in(_inspector_anim_title).anchor_y	   = ui::anchor_e::center;
		ui.set_widget_text(_inspector_anim_title, "Animation Clip");
		paint.set_text(_inspector_anim_title,
					   ui.widget_text(_inspector_anim_title),
					   ui.widget_text_len(_inspector_anim_title),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_accent0_light,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		editor_dividers_t::add_divider_hor(ui, _inspector_anim_section, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		const editor_property_row_t anim_ref_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_anim_section, "Animation");
		u64*						anim_ref_ptr = &_inspector_anim_resource_value;
		_inspector_anim_ref.init(ui,
								 anim_ref_row.right,
								 {
									 .callbacks =
										 {
											 .edit_begin	 = on_inspector_edit_begin,
											 .edit_submitted = on_inspector_anim_ref_submitted,
											 .user_data		 = this,
										 },
									 .fields	 = {.data = &anim_ref_ptr, .size = 1},
									 .asset_type = editor_asset_descriptor_from_reflection_sub_type_id(SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION),
									 .type		 = editor_widget_reference_type_e::asset,
								 });
		fit_inspector_control(_inspector_anim_ref.get_root());

		const auto add_anim_float_row = [&](const char* label, f32* backing, f32 min_v, f32 max_v, f32 inc, editor_widget_callback_fn edited_fn, editor_widget_callback_fn submitted_fn, editor_input_field_t& field) {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_anim_section, label);
			u8*							ptr = reinterpret_cast<u8*>(backing);
			editor_input_field_config_t cfg = {};
			cfg.increment					= inc;
			cfg.min_value					= min_v;
			cfg.max_value					= max_v;
			cfg.is_clamped					= true;
			cfg.callbacks.edit_begin		= on_inspector_edit_begin;
			cfg.callbacks.edited			= edited_fn;
			cfg.callbacks.edit_submitted	= submitted_fn;
			cfg.callbacks.user_data			= this;
			cfg.field						= {
				.fields		= {.data = &ptr, .size = 1},
				.field_size = sizeof(f32),
				.type		= editor_input_field_field_type_e::pod_number,
			};
			field.init(ui, row.right, cfg);
			fit_inspector_control(field.get_root());
		};

		add_anim_float_row("Time", &_inspector_anim_time_value, 0.0f, 3600.0f, 0.05f, on_inspector_anim_time_edited, on_inspector_anim_time_submitted, _inspector_anim_time_input);

		const editor_property_row_t anim_dur_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_anim_section, "Duration");
		u8*							anim_dur_ptr = reinterpret_cast<u8*>(&_inspector_anim_dur_value);
		editor_input_field_config_t anim_dur_cfg = {};
		anim_dur_cfg.increment					 = 0.05f;
		anim_dur_cfg.min_value					 = 0.05f;
		anim_dur_cfg.max_value					 = 3600.0f;
		anim_dur_cfg.is_clamped					 = true;
		anim_dur_cfg.callbacks.edit_begin		 = on_inspector_edit_begin;
		anim_dur_cfg.callbacks.edited			 = on_inspector_anim_dur_edited;
		anim_dur_cfg.callbacks.edit_submitted	 = on_inspector_anim_dur_submitted;
		anim_dur_cfg.callbacks.user_data		 = this;
		anim_dur_cfg.field						 = {
			.fields		= {.data = &anim_dur_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_anim_dur_input.init(ui, anim_dur_row.right, anim_dur_cfg);
		fit_inspector_control(_inspector_anim_dur_input.get_root());

		_inspector_anim_dur_reset_btn = editor_icon_widgets_t::add_toolbar_icon_button(ui, anim_dur_row.right, ICON_RESET, theme.item_height, theme.text_small_px_size);
		ui.set_widget_debug_name(_inspector_anim_dur_reset_btn, "sequencer_anim_dur_reset_btn");
		tree.in(_inspector_anim_dur_reset_btn).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_anim_dur_reset_btn).pos_value.y = 0.5f;
		tree.in(_inspector_anim_dur_reset_btn).anchor_y	   = ui::anchor_e::center;
		ui.get_input().set_listener(_inspector_anim_dur_reset_btn, {.on_click = on_inspector_anim_dur_reset_clicked, .user_data = this});

		add_anim_float_row("Speed", &_inspector_anim_speed_value, 0.05f, 10.0f, 0.05f, on_inspector_anim_speed_edited, on_inspector_anim_speed_submitted, _inspector_anim_speed_input);
		add_anim_float_row("Blend In", &_inspector_anim_blend_in_value, 0.0f, 10.0f, 0.05f, on_inspector_anim_blend_in_edited, on_inspector_anim_blend_in_submitted, _inspector_anim_blend_in_input);
		add_anim_float_row("Blend Out", &_inspector_anim_blend_out_value, 0.0f, 10.0f, 0.05f, on_inspector_anim_blend_out_edited, on_inspector_anim_blend_out_submitted, _inspector_anim_blend_out_input);
		add_anim_float_row("Start Trim", &_inspector_anim_trim_value, 0.0f, 60.0f, 0.05f, on_inspector_anim_trim_edited, on_inspector_anim_trim_submitted, _inspector_anim_trim_input);

		const editor_property_row_t anim_loop_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_anim_section, "Loop");
		u8*							anim_loop_ptr = &_inspector_anim_loop_value;
		_inspector_anim_loop_checkbox.init(ui,
										   anim_loop_row.right,
										   {
											   .field = {.fields = {.data = &anim_loop_ptr, .size = 1}, .field_size = sizeof(u8)},
											   .callbacks =
												   {
													   .edit_begin	   = on_inspector_edit_begin,
													   .edit_submitted = on_inspector_anim_loop_submitted,
													   .user_data	   = this,
												   },
										   });
		tree.in(_inspector_anim_loop_checkbox.get_root()).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_anim_loop_checkbox.get_root()).anchor_y	  = ui::anchor_e::center;
		tree.in(_inspector_anim_loop_checkbox.get_root()).pos_value.y = 0.5f;

		const editor_property_row_t anim_inplace_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_anim_section, "In-Place Root");
		u8*							anim_inplace_ptr = &_inspector_anim_inplace_value;
		_inspector_anim_inplace_checkbox.init(ui,
											  anim_inplace_row.right,
											  {
												  .field = {.fields = {.data = &anim_inplace_ptr, .size = 1}, .field_size = sizeof(u8)},
												  .callbacks =
													  {
														  .edit_begin	  = on_inspector_edit_begin,
														  .edit_submitted = on_inspector_anim_inplace_submitted,
														  .user_data	  = this,
													  },
											  });
		tree.in(_inspector_anim_inplace_checkbox.get_root()).pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_anim_inplace_checkbox.get_root()).anchor_y	 = ui::anchor_e::center;
		tree.in(_inspector_anim_inplace_checkbox.get_root()).pos_value.y = 0.5f;

		// general keyframe inspector section
		_inspector_key_section = ui.allocate_widget();
		ui.set_widget_debug_name(_inspector_key_section, "sequencer_inspector_key_section");
		tree.attach(_inspector_body, _inspector_key_section);

		ui::layout_in_t& key_sec_in = tree.in(_inspector_key_section);
		key_sec_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		key_sec_in.size_mode_y		= ui::axis_mode_e::sum_children;
		key_sec_in.size_value		= {1.0f, 0.0f};
		key_sec_in.flow				= ui::flow_e::column;
		key_sec_in.child_spacing	= 0.0f;

		const ui::widget_id_t key_title_row = ui.allocate_widget();
		tree.attach(_inspector_key_section, key_title_row);

		ui::layout_in_t& key_tr_in = tree.in(key_title_row);
		key_tr_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		key_tr_in.size_mode_y	   = ui::axis_mode_e::fixed;
		key_tr_in.size_value	   = {1.0f, theme.item_height};
		key_tr_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		_inspector_key_title = ui.allocate_widget();
		tree.attach(key_title_row, _inspector_key_title);
		tree.in(_inspector_key_title).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_key_title).pos_value.y = 0.5f;
		tree.in(_inspector_key_title).anchor_y	  = ui::anchor_e::center;
		ui.set_widget_text(_inspector_key_title, "Keyframe");
		paint.set_text(_inspector_key_title,
					   ui.widget_text(_inspector_key_title),
					   ui.widget_text_len(_inspector_key_title),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_accent1_light,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		editor_dividers_t::add_divider_hor(ui, _inspector_key_section, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);

		const auto add_key_float_row = [&](const char* label, f32* backing, f32 min_v, f32 max_v, f32 inc, bool clamped, editor_widget_callback_fn edited_fn, editor_widget_callback_fn submitted_fn, editor_input_field_t& field) -> ui::widget_id_t {
			const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, label);
			u8*							ptr = reinterpret_cast<u8*>(backing);
			editor_input_field_config_t cfg = {};
			cfg.increment					= inc;
			cfg.min_value					= min_v;
			cfg.max_value					= max_v;
			cfg.is_clamped					= clamped;
			cfg.callbacks.edit_begin		= on_inspector_edit_begin;
			cfg.callbacks.edited			= edited_fn;
			cfg.callbacks.edit_submitted	= submitted_fn;
			cfg.callbacks.user_data			= this;
			cfg.field						= {
				.fields		= {.data = &ptr, .size = 1},
				.field_size = sizeof(f32),
				.type		= editor_input_field_field_type_e::pod_number,
			};
			field.init(ui, row.right, cfg);
			fit_inspector_control(field.get_root());
			return row.row;
		};

		_inspector_key_time_row = add_key_float_row("Time", &_inspector_key_time_value, 0.0f, 3600.0f, 0.05f, true, on_inspector_key_time_edited, on_inspector_key_time_submitted, _inspector_key_time_input);

		const editor_property_row_t key_ease_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Easing");
		_inspector_key_ease_row					 = key_ease_row.row;
		_inspector_key_ease_dropdown.init(ui,
										  key_ease_row.right,
										  {
											  .items		   = INSPECTOR_EASE_ITEMS,
											  .title		   = "Linear",
											  .selected		   = on_inspector_key_ease_selected,
											  .pressed		   = on_inspector_key_ease_pressed,
											  .user_data	   = this,
											  .title_user_data = this,
											  .item_count	   = static_cast<u16>(std::size(INSPECTOR_EASE_ITEMS)),
											  .width		   = editor_dropdown_width_e::parent_relative,
											  .pos_y		   = editor_dropdown_pos_y_e::center,
											  .clip_title	   = true,
										  });

		const editor_property_row_t key_spline_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Smooth Spline");
		_inspector_key_spline_row				   = key_spline_row.row;
		u8* key_spline_ptr						   = &_inspector_key_spline_value;
		_inspector_key_spline_checkbox.init(ui,
											key_spline_row.right,
											{
												.field = {.fields = {.data = &key_spline_ptr, .size = 1}, .field_size = sizeof(u8)},
												.callbacks =
													{
														.edit_begin		= on_inspector_edit_begin,
														.edit_submitted = on_inspector_key_spline_submitted,
														.user_data		= this,
													},
											});
		tree.in(_inspector_key_spline_checkbox.get_root()).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_key_spline_checkbox.get_root()).anchor_y	   = ui::anchor_e::center;
		tree.in(_inspector_key_spline_checkbox.get_root()).pos_value.y = 0.5f;

		const editor_property_row_t key_audio_dur_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Duration");
		_inspector_key_audio_dur_row				  = key_audio_dur_row.row;
		u8*							key_audio_dur_ptr = reinterpret_cast<u8*>(&_inspector_key_audio_dur_value);
		editor_input_field_config_t key_audio_dur_cfg = {};
		key_audio_dur_cfg.increment					  = 0.05f;
		key_audio_dur_cfg.min_value					  = 0.05f;
		key_audio_dur_cfg.max_value					  = 3600.0f;
		key_audio_dur_cfg.is_clamped				  = true;
		key_audio_dur_cfg.callbacks.edit_begin		  = on_inspector_edit_begin;
		key_audio_dur_cfg.callbacks.edited			  = on_inspector_key_audio_dur_edited;
		key_audio_dur_cfg.callbacks.edit_submitted	  = on_inspector_key_audio_dur_submitted;
		key_audio_dur_cfg.callbacks.user_data		  = this;
		key_audio_dur_cfg.field						  = {
			.fields		= {.data = &key_audio_dur_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_key_audio_dur_input.init(ui, key_audio_dur_row.right, key_audio_dur_cfg);
		fit_inspector_control(_inspector_key_audio_dur_input.get_root());

		_inspector_key_audio_dur_reset_btn = editor_icon_widgets_t::add_toolbar_icon_button(ui, key_audio_dur_row.right, ICON_RESET, theme.item_height, theme.text_small_px_size);
		ui.set_widget_debug_name(_inspector_key_audio_dur_reset_btn, "sequencer_audio_dur_reset_btn");
		tree.in(_inspector_key_audio_dur_reset_btn).pos_mode_y	= ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_key_audio_dur_reset_btn).pos_value.y = 0.5f;
		tree.in(_inspector_key_audio_dur_reset_btn).anchor_y	= ui::anchor_e::center;
		ui.get_input().set_listener(_inspector_key_audio_dur_reset_btn, {.on_click = on_inspector_key_audio_dur_reset_clicked, .user_data = this});

		static constexpr editor_dropdown_item_t INSPECTOR_PARTICLE_ACTION_ITEMS[] = {
			{.text = "Play", .value = static_cast<u64>(sequence_trigger_action_e::play)},
			{.text = "Stop", .value = static_cast<u64>(sequence_trigger_action_e::stop)},
			{.text = "Burst", .value = static_cast<u64>(sequence_trigger_action_e::burst)},
		};

		const editor_property_row_t key_part_act_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Action");
		_inspector_key_particle_action_row			 = key_part_act_row.row;
		_inspector_key_particle_action_dropdown.init(ui,
													 key_part_act_row.right,
													 {
														 .items			  = INSPECTOR_PARTICLE_ACTION_ITEMS,
														 .title			  = "Play",
														 .selected		  = on_inspector_key_particle_action_selected,
														 .pressed		  = on_inspector_key_particle_action_pressed,
														 .user_data		  = this,
														 .title_user_data = this,
														 .item_count	  = static_cast<u16>(std::size(INSPECTOR_PARTICLE_ACTION_ITEMS)),
														 .width			  = editor_dropdown_width_e::parent_relative,
														 .pos_y			  = editor_dropdown_pos_y_e::center,
														 .clip_title	  = true,
													 });

		static constexpr editor_dropdown_item_t INSPECTOR_LOOK_AT_DEFAULT_ITEMS[] = {
			{.text = "Release (None)", .value = SEQUENCE_CAMERA_CUT_NONE_SLOT},
		};

		const editor_property_row_t key_look_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Target");
		_inspector_key_look_at_target_row		 = key_look_row.row;
		_inspector_key_look_at_target_dropdown.init(ui,
													key_look_row.right,
													{
														.items			 = INSPECTOR_LOOK_AT_DEFAULT_ITEMS,
														.title			 = "Release (None)",
														.selected		 = on_inspector_key_look_at_target_selected,
														.pressed		 = on_inspector_key_look_at_target_pressed,
														.user_data		 = this,
														.title_user_data = this,
														.item_count		 = static_cast<u16>(std::size(INSPECTOR_LOOK_AT_DEFAULT_ITEMS)),
														.width			 = editor_dropdown_width_e::parent_relative,
														.pos_y			 = editor_dropdown_pos_y_e::center,
														.clip_title		 = true,
													});

		const editor_property_row_t key_ref_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Resource");
		_inspector_key_ref_row					= key_ref_row.row;
		_inspector_key_ref_label				= key_ref_row.label;
		u64* key_ref_ptr						= &_inspector_key_resource_value;
		_inspector_key_ref.init(ui,
								key_ref_row.right,
								{
									.callbacks =
										{
											.edit_begin		= on_inspector_edit_begin,
											.edit_submitted = on_inspector_key_ref_submitted,
											.user_data		= this,
										},
									.fields					 = {.data = &key_ref_ptr, .size = 1},
									.type					 = editor_widget_reference_type_e::asset,
									.allow_any_resource_type = true,
								});
		fit_inspector_control(_inspector_key_ref.get_root());

		_inspector_key_audio_vol_row	  = add_key_float_row("Volume", &_inspector_key_audio_vol_value, 0.0f, 4.0f, 0.05f, true, on_inspector_key_audio_vol_edited, on_inspector_key_audio_vol_submitted, _inspector_key_audio_vol_input);
		_inspector_key_audio_pitch_row	  = add_key_float_row("Pitch", &_inspector_key_audio_pitch_value, 0.1f, 4.0f, 0.05f, true, on_inspector_key_audio_pitch_edited, on_inspector_key_audio_pitch_submitted, _inspector_key_audio_pitch_input);
		_inspector_key_look_at_weight_row = add_key_float_row("Aim Weight", &_inspector_key_look_at_weight_value, 0.0f, 1.0f, 0.05f, true, on_inspector_key_look_at_weight_edited, on_inspector_key_look_at_weight_submitted, _inspector_key_look_at_weight_input);

		const editor_property_row_t key_bool_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Value");
		_inspector_key_bool_row					 = key_bool_row.row;
		_inspector_key_bool_label				 = key_bool_row.label;
		u8* key_bool_ptr						 = &_inspector_key_bool_value;
		_inspector_key_bool_checkbox.init(ui,
										  key_bool_row.right,
										  {
											  .field = {.fields = {.data = &key_bool_ptr, .size = 1}, .field_size = sizeof(u8)},
											  .callbacks =
												  {
													  .edit_begin	  = on_inspector_edit_begin,
													  .edit_submitted = on_inspector_key_bool_submitted,
													  .user_data	  = this,
												  },
										  });
		tree.in(_inspector_key_bool_checkbox.get_root()).pos_mode_y	 = ui::pos_mode_e::relative_in_parent;
		tree.in(_inspector_key_bool_checkbox.get_root()).anchor_y	 = ui::anchor_e::center;
		tree.in(_inspector_key_bool_checkbox.get_root()).pos_value.y = 0.5f;

		_inspector_key_f32_row = add_key_float_row("Value", &_inspector_key_f32_value, 0.0f, 0.0f, 0.1f, false, on_inspector_key_f32_edited, on_inspector_key_f32_submitted, _inspector_key_f32_input);

		const editor_property_row_t key_i32_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Value");
		_inspector_key_i32_row					= key_i32_row.row;
		u8*							key_i32_ptr = reinterpret_cast<u8*>(&_inspector_key_i32_value);
		editor_input_field_config_t key_i32_cfg = {};
		key_i32_cfg.increment					= 1.0f;
		key_i32_cfg.is_integer					= true;
		key_i32_cfg.callbacks.edit_begin		= on_inspector_edit_begin;
		key_i32_cfg.callbacks.edited			= on_inspector_key_i32_edited;
		key_i32_cfg.callbacks.edit_submitted	= on_inspector_key_i32_submitted;
		key_i32_cfg.callbacks.user_data			= this;
		key_i32_cfg.field						= {
			.fields		= {.data = &key_i32_ptr, .size = 1},
			.field_size = sizeof(i32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_key_i32_input.init(ui, key_i32_row.right, key_i32_cfg);
		fit_inspector_control(_inspector_key_i32_input.get_root());

		const editor_property_row_t key_u32_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Value");
		_inspector_key_u32_row					= key_u32_row.row;
		_inspector_key_u32_label				= key_u32_row.label;
		u8*							key_u32_ptr = reinterpret_cast<u8*>(&_inspector_key_u32_value);
		editor_input_field_config_t key_u32_cfg = {};
		key_u32_cfg.increment					= 1.0f;
		key_u32_cfg.min_value					= 0.0f;
		key_u32_cfg.max_value					= 1000000000.0f;
		key_u32_cfg.is_integer					= true;
		key_u32_cfg.is_clamped					= true;
		key_u32_cfg.callbacks.edit_begin		= on_inspector_edit_begin;
		key_u32_cfg.callbacks.edited			= on_inspector_key_u32_edited;
		key_u32_cfg.callbacks.edit_submitted	= on_inspector_key_u32_submitted;
		key_u32_cfg.callbacks.user_data			= this;
		key_u32_cfg.field						= {
			.fields		= {.data = &key_u32_ptr, .size = 1},
			.field_size = sizeof(u32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_key_u32_input.init(ui, key_u32_row.right, key_u32_cfg);
		fit_inspector_control(_inspector_key_u32_input.get_root());

		const editor_property_row_t key_vec2_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Value");
		_inspector_key_vec2_row					 = key_vec2_row.row;
		vec2f_t* key_vec2_ptr					 = &_inspector_key_vec2_value;
		_inspector_key_vec2_field.init(ui,
									   key_vec2_row.right,
									   {
										   .field = {.fields = {.data = &key_vec2_ptr, .size = 1}},
										   .callbacks =
											   {
												   .edit_begin	   = on_inspector_edit_begin,
												   .edited		   = on_inspector_key_vec2_edited,
												   .edit_submitted = on_inspector_key_vec2_submitted,
												   .user_data	   = this,
											   },
									   });
		fit_inspector_control(_inspector_key_vec2_field.get_root());

		const editor_property_row_t key_vec3_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Value");
		_inspector_key_vec3_row					 = key_vec3_row.row;
		_inspector_key_vec3_label				 = key_vec3_row.label;
		vec3f_t* key_vec3_ptr					 = &_inspector_key_vec3_value;
		_inspector_key_vec3_field.init(ui,
									   key_vec3_row.right,
									   {
										   .field = {.fields = {.data = &key_vec3_ptr, .size = 1}},
										   .callbacks =
											   {
												   .edit_begin	   = on_inspector_edit_begin,
												   .edited		   = on_inspector_key_vec3_edited,
												   .edit_submitted = on_inspector_key_vec3_submitted,
												   .user_data	   = this,
											   },
									   });
		fit_inspector_control(_inspector_key_vec3_field.get_root());

		const editor_property_row_t key_vec4_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Value");
		_inspector_key_vec4_row					 = key_vec4_row.row;
		vec4f_t* key_vec4_ptr					 = &_inspector_key_vec4_value;
		_inspector_key_vec4_field.init(ui,
									   key_vec4_row.right,
									   {
										   .field = {.fields = {.data = &key_vec4_ptr, .size = 1}},
										   .callbacks =
											   {
												   .edit_begin	   = on_inspector_edit_begin,
												   .edited		   = on_inspector_key_vec4_edited,
												   .edit_submitted = on_inspector_key_vec4_submitted,
												   .user_data	   = this,
											   },
									   });
		fit_inspector_control(_inspector_key_vec4_field.get_root());

		const editor_property_row_t key_quat_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Rotation");
		_inspector_key_quat_row					 = key_quat_row.row;
		quat_t* key_quat_ptr					 = &_inspector_key_quat_value;
		_inspector_key_quat_field.init(ui,
									   key_quat_row.right,
									   {
										   .field = {.fields = {.data = &key_quat_ptr, .size = 1}},
										   .callbacks =
											   {
												   .edit_begin	   = on_inspector_edit_begin,
												   .edited		   = on_inspector_key_quat_edited,
												   .edit_submitted = on_inspector_key_quat_submitted,
												   .user_data	   = this,
											   },
									   });
		fit_inspector_control(_inspector_key_quat_field.get_root());

		const editor_property_row_t key_color_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Color");
		_inspector_key_color_row				  = key_color_row.row;
		color_t* key_color_ptr					  = &_inspector_key_color_value;
		_inspector_key_color_field.init(ui,
										key_color_row.right,
										{
											.field = {.fields = {.data = &key_color_ptr, .size = 1}},
											.callbacks =
												{
													.edit_begin		= on_inspector_edit_begin,
													.edited			= on_inspector_key_color_edited,
													.edit_submitted = on_inspector_key_color_submitted,
													.user_data		= this,
												},
										});
		fit_inspector_control(_inspector_key_color_field.get_root());

		_inspector_key_live_row = ui.allocate_widget();
		tree.attach(_inspector_key_section, _inspector_key_live_row);

		ui::layout_in_t& live_row_in = tree.in(_inspector_key_live_row);
		live_row_in.flow			 = ui::flow_e::column;
		live_row_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		live_row_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		live_row_in.size_value		 = {1.0f, 0.0f};
		live_row_in.child_margins	 = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		_inspector_key_live_button.init(ui,
										_inspector_key_live_row,
										{
											.text  = "Set From Live Entity",
											.style = editor_widget_button_style_e::accent_subtle,
										});
		ui.get_input().set_listener(_inspector_key_live_button.get_root(), {.on_click = on_inspector_key_set_live_clicked, .user_data = this});

		const editor_property_row_t batch_scale_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Time Scale");
		_inspector_batch_scale_row					= batch_scale_row.row;
		u8*							batch_scale_ptr = reinterpret_cast<u8*>(&_inspector_batch_scale_value);
		editor_input_field_config_t batch_scale_cfg = {};
		batch_scale_cfg.increment					= 0.05f;
		batch_scale_cfg.min_value					= 0.05f;
		batch_scale_cfg.max_value					= 20.0f;
		batch_scale_cfg.is_clamped					= true;
		batch_scale_cfg.callbacks.edit_begin		= on_inspector_batch_begin;
		batch_scale_cfg.callbacks.edited			= on_inspector_batch_scale_edited;
		batch_scale_cfg.callbacks.edit_submitted	= on_inspector_batch_scale_submitted;
		batch_scale_cfg.callbacks.user_data			= this;
		batch_scale_cfg.field						= {
			.fields		= {.data = &batch_scale_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_batch_scale_input.init(ui, batch_scale_row.right, batch_scale_cfg);
		fit_inspector_control(_inspector_batch_scale_input.get_root());

		const editor_property_row_t batch_shift_row = editor_misc_widgets_t::make_property_row_with_label(ui, _inspector_key_section, "Time Shift");
		_inspector_batch_shift_row					= batch_shift_row.row;
		u8*							batch_shift_ptr = reinterpret_cast<u8*>(&_inspector_batch_shift_value);
		editor_input_field_config_t batch_shift_cfg = {};
		batch_shift_cfg.increment					= 0.05f;
		batch_shift_cfg.min_value					= -3600.0f;
		batch_shift_cfg.max_value					= 3600.0f;
		batch_shift_cfg.is_clamped					= true;
		batch_shift_cfg.callbacks.edit_begin		= on_inspector_batch_begin;
		batch_shift_cfg.callbacks.edited			= on_inspector_batch_shift_edited;
		batch_shift_cfg.callbacks.edit_submitted	= on_inspector_batch_shift_submitted;
		batch_shift_cfg.callbacks.user_data			= this;
		batch_shift_cfg.field						= {
			.fields		= {.data = &batch_shift_ptr, .size = 1},
			.field_size = sizeof(f32),
			.type		= editor_input_field_field_type_e::pod_number,
		};
		_inspector_batch_shift_input.init(ui, batch_shift_row.right, batch_shift_cfg);
		fit_inspector_control(_inspector_batch_shift_input.get_root());

		_inspector_batch_reverse_row = ui.allocate_widget();
		tree.attach(_inspector_key_section, _inspector_batch_reverse_row);

		ui::layout_in_t& rev_row_in = tree.in(_inspector_batch_reverse_row);
		rev_row_in.flow				= ui::flow_e::column;
		rev_row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		rev_row_in.size_mode_y		= ui::axis_mode_e::sum_children;
		rev_row_in.size_value		= {1.0f, 0.0f};
		rev_row_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		_inspector_batch_reverse_button.init(ui,
											 _inspector_batch_reverse_row,
											 {
												 .text	= "Reverse Timing",
												 .style = editor_widget_button_style_e::accent_subtle,
											 });
		ui.get_input().set_listener(_inspector_batch_reverse_button.get_root(), {.on_click = on_inspector_batch_reverse_clicked, .user_data = this});

		_command_listener	   = editor_command_system_t::get().add_listener(on_command_event, this);
		_asset_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);
		editor_payload_controller_t::get().register_listener(on_payload_drop, nullptr, nullptr, this);
		ui.set_pre_layout_tick(_root, on_tick, this);

		update_timecode_label();
		set_inspector_visible(_inspector_visible);
		apply_split();
		refresh_inspector();
	}

	void editor_widget_sequencer_t::uninit()
	{
		restore_base_state();
		close_context_menu();

		editor_payload_controller_t::get().unregister_listener(this);

		if (_ui != nullptr)
		{
			if (editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui))
			{
				if (_inspector_anim_dur_reset_btn != NULL_WIDGET)
					tc->clear_tooltip(_inspector_anim_dur_reset_btn);

				if (_inspector_key_audio_dur_reset_btn != NULL_WIDGET)
					tc->clear_tooltip(_inspector_key_audio_dur_reset_btn);
			}

			_ui->clear_pre_layout_tick(_root);
		}

		editor_command_system_t::get().remove_listener(_command_listener);
		_command_listener = {};

		editor_asset_manager_t::get().get_operations().remove_action_listener(_asset_action_listener);
		_asset_action_listener = {};

		release_preview_resources();
		clear_rows();
		_search_input.uninit();
		_inspector_batch_reverse_button.uninit();
		_inspector_batch_shift_input.uninit();
		_inspector_batch_scale_input.uninit();
		_inspector_key_live_button.uninit();
		_inspector_key_color_field.uninit();
		_inspector_key_quat_field.uninit();
		_inspector_key_vec4_field.uninit();
		_inspector_key_vec3_field.uninit();
		_inspector_key_vec2_field.uninit();
		_inspector_key_u32_input.uninit();
		_inspector_key_i32_input.uninit();
		_inspector_key_f32_input.uninit();
		_inspector_key_bool_checkbox.uninit();
		_inspector_key_ref.uninit();
		_inspector_key_particle_action_dropdown.uninit();
		_inspector_key_look_at_weight_input.uninit();
		_inspector_key_look_at_target_dropdown.uninit();
		_inspector_key_audio_pitch_input.uninit();
		_inspector_key_audio_vol_input.uninit();
		_inspector_key_audio_dur_input.uninit();
		_inspector_key_spline_checkbox.uninit();
		_inspector_key_ease_dropdown.uninit();
		_inspector_key_time_input.uninit();
		_inspector_anim_inplace_checkbox.uninit();
		_inspector_anim_loop_checkbox.uninit();
		_inspector_anim_trim_input.uninit();
		_inspector_anim_blend_out_input.uninit();
		_inspector_anim_blend_in_input.uninit();
		_inspector_anim_speed_input.uninit();
		_inspector_anim_dur_input.uninit();
		_inspector_anim_time_input.uninit();
		_inspector_anim_ref.uninit();
		_inspector_event_param_str_input.uninit();
		_inspector_event_param_u32_input.uninit();
		_inspector_event_param_f32_input.uninit();
		_inspector_event_param_bool_checkbox.uninit();
		_inspector_event_param_type_dropdown.uninit();
		_inspector_event_time_input.uninit();
		_inspector_event_name_input.uninit();
		_inspector_cut_ease_dropdown.uninit();
		_inspector_cut_blend_dur_input.uninit();
		_inspector_cut_time_input.uninit();
		_inspector_split_border.uninit();
		_inspector_toggle_button.uninit();
		_right_scrollbar.uninit();
		_split_border.uninit();
		_zoom_in_button.uninit();
		_zoom_out_button.uninit();
		_pilot_cam_button.uninit();
		_auto_key_button.uninit();
		_snap_button.uninit();
		_loop_button.uninit();
		_next_key_button.uninit();
		_play_button.uninit();
		_prev_key_button.uninit();
		_jump_start_button.uninit();
		_add_entity_button.uninit();
		_new_sequence_button.uninit();
		_player_dropdown.uninit();

		if (_ui != nullptr && _root != NULL_WIDGET)
			_ui->deallocate_widget(_root);

		_ui					  = nullptr;
		_root				  = NULL_WIDGET;
		_edit_world			  = {};
		_active_player_entity = NULL_ENTITY_ID;
		_active_sequence_guid = NULL_SID;
		clear_selection();
		_track_solo.resize(0);
		_search_filter.clear();
		_hover_scale_handle		 = scale_handle_e::none;
		_drag_scale_handle		 = scale_handle_e::none;
		_active					 = false;
		_scrubbing				 = false;
		_dragging_duration		 = false;
		_hovering_duration_notch = false;
		_dragging_keys			 = false;
		_dragging_clip_edge		 = false;
		_drag_edge_snapped_cycle = false;
		_drag_snapped_to_element = false;
		_hovering_clip_edge		 = false;
		_panning				 = false;
		_marquee_selecting		 = false;
	}

	void editor_widget_sequencer_t::set_edit_world(editor_world_handle_t world)
	{
		if (_edit_world == world)
			return;

		restore_base_state();
		set_playing(false);
		release_preview_resources();

		_edit_world			  = world;
		_active_player_entity = NULL_ENTITY_ID;
		_active_sequence_guid = NULL_SID;
		_sequence			  = {};
		clear_selection();
		_slot_expanded.resize(0);
		_track_solo.resize(0);

		refresh_players();
	}

	void editor_widget_sequencer_t::set_active(bool active)
	{
		if (_active == active)
			return;

		_active = active;
		++_visual_revision;

		if (!_active)
		{
			_scrubbing				 = false;
			_dragging_duration		 = false;
			_hovering_duration_notch = false;
			_dragging_keys			 = false;
			_dragging_clip_edge		 = false;
			_drag_edge_snapped_cycle = false;
			_drag_snapped_to_element = false;
			_hovering_clip_edge		 = false;
			_hover_scale_handle		 = scale_handle_e::none;
			_drag_scale_handle		 = scale_handle_e::none;
			_panning				 = false;
			_marquee_selecting		 = false;
			set_playing(false);
			restore_base_state();
			close_context_menu();
			return;
		}

		refresh_players();

		if (_active_sequence_guid != NULL_SID)
		{
			capture_base_state_for_sequence();
			apply_preview_state();
		}
	}

	world_t* editor_widget_sequencer_t::get_world() const
	{
		if (_edit_world.is_null())
			return nullptr;

		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		return editor_world != nullptr ? &editor_world->get_world() : nullptr;
	}

	void editor_widget_sequencer_t::refresh_players()
	{
		_player_options.resize(0);
		_player_dropdown_items.resize(0);

		world_t* world = get_world();

		if (world != nullptr)
		{
			const ecs_component_table_t& alive_table  = world->get_component_table<component_alive_t>();
			const ecs_component_table_t& player_table = world->get_component_table<component_sequence_player_t>();

			const ecs_component_table_ref_t refs[] = {
				alive_table.ref(),
				player_table.ref(),
			};

			const editor_asset_manager_t& assets = editor_asset_manager_t::get();

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				const component_sequence_player_t& player = row.get<component_sequence_player_t>(1);

				if (player.sequence == NULL_RESOURCE_HANDLE)
					continue;

				const char*			  entity_name = world->get_entity_name(row.id);
				const editor_asset_t* asset		  = assets.find_asset(player.sequence);
				string_t			  asset_name  = asset != nullptr && !asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset->runtime.relative_path) : "Sequence";

				if (const size_t dot = asset_name.rfind('.'); dot != string_t::npos)
					asset_name.resize(dot);

				string_t label = asset_name;

				if (entity_name != nullptr && entity_name[0] != '\0')
				{
					label += " (";
					label += entity_name;
					label += ")";
				}

				_player_options.push_back({
					.label		   = std::move(label),
					.entity		   = row.id,
					.sequence_guid = player.sequence,
				});
			}
		}

		for (size_t i = 0; i < _player_options.size() && _player_dropdown_items.size() < editor_popup_controller_t::MAX_ITEMS; ++i)
		{
			_player_dropdown_items.push_back({
				.text  = _player_options[i].label.c_str(),
				.value = static_cast<u64>(i),
			});
		}

		if (_player_dropdown_items.empty())
		{
			_player_dropdown_items.push_back({
				.text  = "No Sequence",
				.value = UINT16_MAX,
			});
		}

		_player_dropdown.set_items(_player_dropdown_items.data(), static_cast<u16>(_player_dropdown_items.size()));

		u32 matched_index = UINT32_MAX;

		for (u32 i = 0; i < static_cast<u32>(_player_options.size()); ++i)
		{
			if (_player_options[i].entity == _active_player_entity && _player_options[i].sequence_guid == _active_sequence_guid)
			{
				matched_index = i;
				break;
			}
		}

		if (matched_index == UINT32_MAX && !_player_options.empty())
			matched_index = 0;

		if (matched_index != UINT32_MAX)
		{
			select_player(matched_index);
		}
		else
		{
			restore_base_state();
			_active_player_entity  = NULL_ENTITY_ID;
			_active_sequence_guid  = NULL_SID;
			_selected_player_index = 0;
			_sequence			   = {};
			clear_selection();
			_track_solo.resize(0);
			_player_dropdown.refresh_title();
			++_visual_revision;
			rebuild_rows();
			update_timecode_label();
		}
	}

	void editor_widget_sequencer_t::select_player(u32 player_option_index)
	{
		if (player_option_index >= _player_options.size())
			return;

		const player_option_t& opt	   = _player_options[player_option_index];
		const bool			   changed = opt.entity != _active_player_entity || opt.sequence_guid != _active_sequence_guid;

		if (changed)
		{
			set_playing(false);
			restore_base_state();
			release_preview_resources();
		}

		_selected_player_index = player_option_index;
		_active_player_entity  = opt.entity;
		_active_sequence_guid  = opt.sequence_guid;

		if (changed)
		{
			_cursor_time = 0.0f;
			clear_selection();
			_track_solo.resize(0);
		}

		load_sequence_from_asset(_active_sequence_guid);
		_player_dropdown.refresh_title();
		++_visual_revision;

		if (_active)
		{
			capture_base_state_for_sequence();
			apply_preview_state();
		}

		rebuild_rows();
		update_timecode_label();
		refresh_inspector();
	}

	bool editor_widget_sequencer_t::load_sequence_from_asset(sid_t sequence_guid)
	{
		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(sequence_guid);

		if (asset == nullptr || asset->descriptor != "sequence"_hs || asset->embedded_source.empty())
			return false;

		const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);

		if (parsed.is_discarded() || !parsed.is_object())
			return false;

		sequence_def_t loaded = {};

		if (!reflection_registry_t::get().type_from_json(type_id_t<sequence_def_t>::value, &loaded, nullptr, parsed))
			return false;

		_sequence	 = std::move(loaded);
		_cursor_time = math::clamp(_cursor_time, 0.0f, math::max(_sequence.duration, 0.1f));

		for (size_t i = _selected_keys.size(); i > 0; --i)
		{
			const selected_key_t& sel = _selected_keys[i - 1];

			if (sel.track_index >= _sequence.tracks.size() || sel.key_index >= _sequence.tracks[sel.track_index].keys.size())
				_selected_keys.erase(_selected_keys.begin() + static_cast<ptrdiff_t>(i - 1));
		}

		for (size_t i = _selected_cuts.size(); i > 0; --i)
		{
			if (_selected_cuts[i - 1] >= _sequence.camera_cuts.size())
				_selected_cuts.erase(_selected_cuts.begin() + static_cast<ptrdiff_t>(i - 1));
		}

		for (size_t i = _selected_events.size(); i > 0; --i)
		{
			if (_selected_events[i - 1] >= _sequence.events.size())
				_selected_events.erase(_selected_events.begin() + static_cast<ptrdiff_t>(i - 1));
		}

		if (_slot_expanded.size() != _sequence.slots.size())
			_slot_expanded.resize(_sequence.slots.size(), 1);

		if (_track_solo.size() != _sequence.tracks.size())
			_track_solo.resize(_sequence.tracks.size(), 0);

		preload_sequence_preview_resources();
		update_timeline_content_width();
		refresh_inspector();
		return true;
	}

	bool editor_widget_sequencer_t::commit_sequence_edit(const sequence_def_t& previous, const char* debug_name)
	{
		if (_active_sequence_guid == NULL_SID)
			return false;

		_ignore_next_command_reload = true;
		const bool ok				= editor_command_sequence_edit_t::edit(_active_sequence_guid, previous, _sequence, debug_name);
		_ignore_next_command_reload = false;
		++_visual_revision;
		return ok;
	}

	void editor_widget_sequencer_t::create_new_sequence_and_player()
	{
		world_t* world = get_world();

		if (world == nullptr)
			return;

		sequence_def_t default_def = {};
		nlohmann::json json		   = nlohmann::json::object();

		if (!reflection_registry_t::get().type_to_json(type_id_t<sequence_def_t>::value, &default_def, nullptr, json))
			return;

		json["schema"] = "sfg.schema.sequence";

		editor_asset_create_desc_t desc = {};
		desc.embedded_source			= json.dump();
		desc.descriptor					= "sequence"_hs;

		const string_t& assets_path	   = editor_project_t::get()._runtime.assets_path;
		sid_t			new_asset_guid = NULL_SID;
		char			name_buf[32]   = {};

		for (u32 suffix = 0; suffix < 64; ++suffix)
		{
			if (suffix == 0)
				std::snprintf(name_buf, sizeof(name_buf), "Sequence");
			else
				std::snprintf(name_buf, sizeof(name_buf), "Sequence_%u", suffix);

			string_t candidate = assets_path;
			candidate += name_buf;
			candidate += ".sfg_asset";

			if (file_system_t::exists(candidate.c_str()))
				continue;

			desc.name = name_buf;
			editor_asset_manager_t::get().get_operations().create_asset(desc, &new_asset_guid);
			break;
		}

		if (new_asset_guid == NULL_SID)
		{
			SFG_ERR("failed to create sequence asset from sequencer");
			return;
		}

		const entity_id_t			 entity = world->create_entity("Sequence_Player");
		component_sequence_player_t& player = world->get_component_table<component_sequence_player_t>().add_or_get_as<component_sequence_player_t>(entity);
		player.sequence						= new_asset_guid;
		world->scan_for_resources(entity, true);
		editor_world_controller_t::get().mark_world_dirty(_edit_world);

		_active_player_entity = entity;
		_active_sequence_guid = new_asset_guid;
		refresh_players();

		if (editor_panel_t* entities_panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
			static_cast<editor_panel_entities_t*>(entities_panel)->refresh_entities();
	}

	void editor_widget_sequencer_t::on_player_component_changed()
	{
		refresh_players();

		if (_active)
		{
			++_visual_revision;
			rebuild_rows();
			apply_preview_state();
		}
	}

	void editor_widget_sequencer_t::capture_base_state_for_track(const sequence_track_def_t& track, entity_id_t entity)
	{
		world_t* world = get_world();

		if (world == nullptr || entity == NULL_ENTITY_ID || !world->is_alive(entity))
			return;

		if (track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger)
			return;

		// avoid duplicating an existing snapshot entry for the exact same entity/property
		for (const base_snapshot_entry_t& existing : _base_snapshot)
		{
			if (existing.entity != entity || existing.kind != track.kind)
				continue;

			if (track.kind != sequence_track_kind_e::reflected_property)
				return;

			if (existing.component_type_id == track.component_type_id && paths_equal(existing.field_path, existing.field_path_depth, track.field_path, track.field_path_depth))
				return;
		}

		base_snapshot_entry_t entry{
			.component_type_id = track.component_type_id,
			.entity			   = entity,
			.field_path_depth  = track.field_path_depth,
			.kind			   = track.kind,
			.value_type		   = track.value_type,
		};

		SFG_MEMCPY(entry.field_path, track.field_path, sizeof(entry.field_path));

		switch (track.kind)
		{
		case sequence_track_kind_e::transform_pos: {
			const vec3f_t pos = world->get_entity_pos_local(entity);
			entry.float_value = vec4f_t(pos.x, pos.y, pos.z, 0.0f);
			break;
		}
		case sequence_track_kind_e::transform_rot:
		case sequence_track_kind_e::look_at: {
			const quat_t rot  = world->get_entity_rot_local(entity);
			entry.kind		  = sequence_track_kind_e::transform_rot;
			entry.value_type  = sequence_value_type_e::quat;
			entry.float_value = vec4f_t(rot.x, rot.y, rot.z, rot.w);
			break;
		}
		case sequence_track_kind_e::transform_scale: {
			const vec3f_t scale = world->get_entity_scale_local(entity);
			entry.float_value	= vec4f_t(scale.x, scale.y, scale.z, 0.0f);
			break;
		}
		case sequence_track_kind_e::entity_enabled: {
			entry.raw_value = world->is_entity_enabled(entity) ? 1 : 0;
			break;
		}
		case sequence_track_kind_e::animation_clip: {
			break;
		}
		case sequence_track_kind_e::reflected_property: {
			ecs_component_table_t* table = world->find_component_table(track.component_type_id);

			if (table == nullptr || !table->has(entity))
				return;

			size_t offset = 0;

			if (!resolve_field_offset_in_type(track.component_type_id, track.field_path, track.field_path_depth, offset))
				return;

			const u8* comp_ptr = static_cast<const u8*>(table->get(entity));
			read_value_bytes(comp_ptr + offset, track.value_type, entry.float_value, entry.raw_value);
			break;
		}
		default:
			return;
		}

		_base_snapshot.push_back(entry);
	}

	void editor_widget_sequencer_t::capture_base_state_for_sequence()
	{
		if (_base_state_captured)
			return;

		_base_snapshot.resize(0);

		for (const sequence_track_def_t& track : _sequence.tracks)
		{
			const entity_id_t entity = resolve_slot_entity(track.slot_index);
			capture_base_state_for_track(track, entity);
		}

		_base_state_captured = true;
	}

	void editor_widget_sequencer_t::restore_base_state()
	{
		world_t* world = get_world();

		if (world != nullptr)
		{
			world->get_sequence_controller().set_editor_camera_override(NULL_ENTITY_ID);
			world->get_sequence_controller().set_editor_camera_blend({});
		}

		if (!_base_state_captured)
			return;

		if (world != nullptr)
		{
			bool any_transform_dirty = false;

			for (const base_snapshot_entry_t& entry : _base_snapshot)
			{
				if (entry.entity == NULL_ENTITY_ID || !world->is_alive(entry.entity))
					continue;

				switch (entry.kind)
				{
				case sequence_track_kind_e::transform_pos:
					world->set_entity_pos_local(entry.entity, vec3f_t(entry.float_value.x, entry.float_value.y, entry.float_value.z));
					any_transform_dirty = true;
					break;
				case sequence_track_kind_e::transform_rot:
					world->set_entity_rot_local(entry.entity, quat_t(entry.float_value.x, entry.float_value.y, entry.float_value.z, entry.float_value.w));
					any_transform_dirty = true;
					break;
				case sequence_track_kind_e::transform_scale:
					world->set_entity_scale_local(entry.entity, vec3f_t(entry.float_value.x, entry.float_value.y, entry.float_value.z));
					any_transform_dirty = true;
					break;
				case sequence_track_kind_e::entity_enabled:
					world->set_entity_enabled(entry.entity, entry.raw_value != 0, true);
					break;
				case sequence_track_kind_e::animation_clip:
					world->get_animation_processor().clear_sequence_pose(entry.entity);
					break;
				case sequence_track_kind_e::reflected_property: {
					ecs_component_table_t* table = world->find_component_table(entry.component_type_id);

					if (table == nullptr || !table->has(entry.entity))
						break;

					size_t offset = 0;

					if (!resolve_field_offset_in_type(entry.component_type_id, entry.field_path, entry.field_path_depth, offset))
						break;

					u8* comp_ptr = static_cast<u8*>(table->get(entry.entity));
					write_value_bytes(comp_ptr + offset, entry.value_type, entry.float_value, entry.raw_value);
					break;
				}
				default:
					break;
				}
			}

			if (any_transform_dirty)
				world->update_world_transforms();
		}

		_base_snapshot.resize(0);
		_base_state_captured = false;
	}

	void editor_widget_sequencer_t::apply_preview_state()
	{
		if (!_active || _active_player_entity == NULL_ENTITY_ID || _active_sequence_guid == NULL_SID)
			return;

		world_t* world = get_world();

		if (world == nullptr || !world->is_alive(_active_player_entity))
			return;

		if (!_base_state_captured)
			capture_base_state_for_sequence();

		entity_id_t				active_camera = NULL_ENTITY_ID;
		sequence_camera_blend_t active_blend  = {};
		const span_t<const u8>	solo_span{.data = _track_solo.data(), .size = _track_solo.size()};
		world->get_sequence_controller().evaluate_def_at_time(_active_player_entity, _sequence, _cursor_time, &active_camera, &active_blend, solo_span);
		world->get_animation_processor().sync_slot_attachments();
		update_pilot_camera_override(active_camera, active_blend);
	}

	void editor_widget_sequencer_t::update_pilot_camera_override(entity_id_t active_camera, const sequence_camera_blend_t& active_blend)
	{
		world_t* world = get_world();

		if (world == nullptr)
			return;

		if (!_active || !_pilot_camera)
		{
			world->get_sequence_controller().set_editor_camera_override(NULL_ENTITY_ID);
			world->get_sequence_controller().set_editor_camera_blend({});
			return;
		}

		world->get_sequence_controller().set_editor_camera_blend(active_blend);

		entity_id_t target_cam = active_camera;

		if (target_cam == NULL_ENTITY_ID && !_sequence.camera_cuts.empty())
		{
			// when a camera cut track is authored and currently released, preview the highest-priority gameplay camera
			const ecs_component_table_t& alive_table	 = world->get_component_table<component_alive_t>();
			const ecs_component_table_t& cam_table		 = world->get_component_table<component_camera_t>();
			const ecs_component_table_t& transform_table = world->get_component_table<component_system_transform_t>();
			const ecs_component_table_t& disabled_table	 = world->get_component_table<component_disabled_t>();

			const ecs_component_table_ref_t refs[] = {
				alive_table.ref(),
				cam_table.ref(),
				transform_table.ref(),
				!disabled_table.ref(),
			};

			i8 min_priority = 0;

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				const component_camera_t& cam = row.get<component_camera_t>(1);

				if (cam.priority == -1)
					continue;

				if (target_cam == NULL_ENTITY_ID || cam.priority < min_priority)
				{
					min_priority = cam.priority;
					target_cam	 = row.id;
				}
			}
		}

		// fall back to first camera slot in the sequence if no camera cut track is authored
		if (target_cam == NULL_ENTITY_ID)
		{
			const ecs_component_table_t& cam_table = world->get_component_table<component_camera_t>();

			for (u16 i = 0; i < static_cast<u16>(_sequence.slots.size()); ++i)
			{
				const entity_id_t slot_ent = resolve_slot_entity(i);

				if (slot_ent != NULL_ENTITY_ID && world->is_alive(slot_ent) && cam_table.has(slot_ent))
				{
					target_cam = slot_ent;
					break;
				}
			}
		}

		world->get_sequence_controller().set_editor_camera_override(target_cam);
	}

	bool editor_widget_sequencer_t::select_player_by_entity(entity_id_t entity)
	{
		if (entity == NULL_ENTITY_ID)
			return false;

		refresh_players();

		for (u32 i = 0; i < static_cast<u32>(_player_options.size()); ++i)
		{
			if (_player_options[i].entity == entity)
			{
				select_player(i);
				return true;
			}
		}

		return false;
	}

	bool editor_widget_sequencer_t::select_player_by_sequence(sid_t sequence_guid)
	{
		if (sequence_guid == NULL_SID)
			return false;

		refresh_players();

		for (u32 i = 0; i < static_cast<u32>(_player_options.size()); ++i)
		{
			if (_player_options[i].sequence_guid == sequence_guid)
			{
				select_player(i);
				return true;
			}
		}

		return false;
	}

	void editor_widget_sequencer_t::set_loop(bool loop)
	{
		_loop = loop;

		if (_ui != nullptr)
			_loop_button.set_toggled(_loop);
	}

	void editor_widget_sequencer_t::set_snap(bool snap)
	{
		_snap = snap;

		if (_ui != nullptr)
			_snap_button.set_toggled(_snap);
	}

	void editor_widget_sequencer_t::set_auto_key(bool auto_key)
	{
		_auto_key = auto_key;

		if (_ui != nullptr)
			_auto_key_button.set_toggled(_auto_key);
	}

	void editor_widget_sequencer_t::set_preview_camera(bool enabled)
	{
		_pilot_camera = enabled;

		if (_ui != nullptr)
			_pilot_cam_button.set_toggled(_pilot_camera);

		apply_preview_state();
	}

	void editor_widget_sequencer_t::set_cursor_time(f32 time)
	{
		const f32 max_dur = math::max(_sequence.duration, 0.0f);
		_cursor_time	  = math::clamp(time, 0.0f, max_dur);
		++_visual_revision;

		if (!_is_playing)
			stop_all_preview_audio();

		update_timecode_label();
		apply_preview_state();
	}

	void editor_widget_sequencer_t::set_playing(bool playing)
	{
		const bool was_playing = _is_playing;
		_is_playing			   = playing;

		if (_ui != nullptr)
			_play_button.set_toggled(_is_playing);

		if (was_playing && !_is_playing)
		{
			stop_all_preview_audio();
			return;
		}

		if (!was_playing && _is_playing && _active && _active_sequence_guid != NULL_SID)
		{
			stop_all_preview_audio();
			preload_sequence_preview_resources();

			// start any audio clips currently spanning the cursor position, seeking into them
			for (u32 track_idx = 0; track_idx < static_cast<u32>(_sequence.tracks.size()); ++track_idx)
			{
				const sequence_track_def_t& track = _sequence.tracks[track_idx];

				if (is_track_suppressed(track_idx) || track.kind != sequence_track_kind_e::audio_trigger)
					continue;

				u32 active_key = UINT32_MAX;

				for (u32 k = 0; k < static_cast<u32>(track.keys.size()); ++k)
				{
					const f32 dur = resolve_audio_clip_duration(track, track.keys[k]);

					if (_cursor_time >= track.keys[k].time && _cursor_time < track.keys[k].time + dur)
						active_key = k;
				}

				if (active_key != UINT32_MAX)
					start_preview_audio_for_track(track_idx, active_key, track.keys[active_key], _cursor_time - track.keys[active_key].time);
			}
		}
	}

	bool editor_widget_sequencer_t::ensure_preview_resource_loaded(sid_t guid, resource_type_e type)
	{
		if (guid == NULL_SID || type == resource_type_e::invalid)
			return false;

		resource_manager_t&		rm	  = resource_manager_t::get();
		const resource_entry_t* entry = rm.find_entry(guid);

		if (entry != nullptr && entry->state == resource_state_e::ready)
			return true;

		if (rm.load_resource(guid, type) == resource_state_e::failed)
			return false;

		if (std::find(_preview_loaded_resources.begin(), _preview_loaded_resources.end(), guid) == _preview_loaded_resources.end())
			_preview_loaded_resources.push_back(guid);

		return true;
	}

	void editor_widget_sequencer_t::preload_sequence_preview_resources()
	{
		world_t* world = get_world();

		for (const sequence_track_def_t& track : _sequence.tracks)
		{
			if (track.kind == sequence_track_kind_e::animation_clip)
			{
				for (const sequence_key_t& key : track.keys)
				{
					if (key.raw_value != NULL_RESOURCE_HANDLE)
						ensure_preview_resource_loaded(static_cast<sid_t>(key.raw_value), resource_type_e::animation);
				}
			}
			else if (track.kind == sequence_track_kind_e::audio_trigger)
			{
				if (world != nullptr)
				{
					const entity_id_t ent = resolve_slot_entity(track.slot_index);

					if (ent != NULL_ENTITY_ID && world->is_alive(ent))
					{
						if (const component_audio_source_t* src = world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(ent))
						{
							if (src->audio != NULL_RESOURCE_HANDLE)
								ensure_preview_resource_loaded(src->audio, resource_type_e::audio);
						}
					}
				}

				for (const sequence_key_t& key : track.keys)
				{
					if (key.raw_value != NULL_RESOURCE_HANDLE)
						ensure_preview_resource_loaded(static_cast<sid_t>(key.raw_value), resource_type_e::audio);
				}
			}
		}
	}

	void editor_widget_sequencer_t::release_preview_resources()
	{
		stop_all_preview_audio();

		resource_manager_t& rm = resource_manager_t::get();

		for (sid_t guid : _preview_loaded_resources)
			rm.unload_resource(guid, false);

		_preview_loaded_resources.resize(0);
	}

	bool editor_widget_sequencer_t::get_audio_clip_natural_duration(const sequence_track_def_t& track, const sequence_key_t& key, f32& out_natural_dur) const
	{
		out_natural_dur	 = 0.0f;
		sid_t audio_guid = static_cast<sid_t>(key.raw_value);
		f32	  pitch		 = key.float_value.z > 0.01f ? key.float_value.z : 1.0f;

		if (world_t* world = get_world())
		{
			const entity_id_t ent = resolve_slot_entity(track.slot_index);

			if (ent != NULL_ENTITY_ID && world->is_alive(ent))
			{
				if (const component_audio_source_t* src = world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(ent))
				{
					if (audio_guid == NULL_SID)
						audio_guid = src->audio;

					if (key.float_value.z <= 0.01f && src->pitch > 0.01f)
						pitch = src->pitch;
				}
			}
		}

		if (audio_guid == NULL_SID)
			return false;

		const audio_runtime_t* runtime = resource_manager_t::get().find_runtime<audio_runtime_t>(audio_guid);

		if (runtime == nullptr || runtime->header.sample_rate == 0)
			return false;

		const f32 real_dur = static_cast<f32>(runtime->header.frame_count) / static_cast<f32>(runtime->header.sample_rate);
		out_natural_dur	   = math::max(real_dur / math::max(pitch, 0.05f), 0.05f);
		return true;
	}

	f32 editor_widget_sequencer_t::resolve_audio_clip_duration(const sequence_track_def_t& track, const sequence_key_t& key) const
	{
		if (key.float_value.x > 0.01f)
			return key.float_value.x;

		f32 natural_dur = 0.0f;

		if (get_audio_clip_natural_duration(track, key, natural_dur))
			return natural_dur;

		return 0.75f;
	}

	bool editor_widget_sequencer_t::get_anim_clip_cycle_durations(const sequence_key_t& key, f32& out_first_cycle, f32& out_loop_period) const
	{
		out_first_cycle = 0.0f;
		out_loop_period = 0.0f;

		if (key.raw_value == NULL_RESOURCE_HANDLE)
			return false;

		const animation_runtime_t* anim = resource_manager_t::get().find_runtime<animation_runtime_t>(static_cast<resource_handle_t>(key.raw_value));

		if (anim == nullptr || anim->duration <= 0.01f)
			return false;

		const f32 speed		 = key.float_value.y > 0.01f ? key.float_value.y : 1.0f;
		const f32 trim_start = static_cast<f32>(key.param_ms) * 0.001f;
		const f32 rem		 = anim->duration > trim_start ? (anim->duration - trim_start) : anim->duration;

		out_first_cycle = math::max(rem / speed, 0.05f);
		out_loop_period = math::max(anim->duration / speed, 0.05f);
		return true;
	}

	f32 editor_widget_sequencer_t::resolve_anim_clip_duration(const sequence_key_t& key) const
	{
		if (key.float_value.x > 0.01f)
			return key.float_value.x;

		f32 first_cycle = 0.0f;
		f32 loop_period = 0.0f;

		if (get_anim_clip_cycle_durations(key, first_cycle, loop_period))
			return first_cycle;

		return 1.0f;
	}

	void editor_widget_sequencer_t::start_preview_audio_for_track(u32 track_index, u32 key_index, const sequence_key_t& key, f32 seek_offset_sec)
	{
		if (!audio_engine_t::get().is_init() || track_index >= _sequence.tracks.size())
			return;

		stop_preview_audio_for_track(track_index);

		const sequence_track_def_t& track	   = _sequence.tracks[track_index];
		sid_t						audio_guid = static_cast<sid_t>(key.raw_value);
		f32							volume	   = key.float_value.y > 0.0f ? key.float_value.y : 1.0f;
		f32							pitch	   = key.float_value.z > 0.01f ? key.float_value.z : 1.0f;

		if (world_t* world = get_world())
		{
			const entity_id_t ent = resolve_slot_entity(track.slot_index);

			if (ent != NULL_ENTITY_ID && world->is_alive(ent))
			{
				if (const component_audio_source_t* src = world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(ent))
				{
					if (audio_guid == NULL_SID)
						audio_guid = src->audio;

					if (key.float_value.y <= 0.0f)
						volume = src->volume;

					if (key.float_value.z <= 0.01f && src->pitch > 0.01f)
						pitch = src->pitch;
				}
			}
		}

		if (audio_guid == NULL_SID || !ensure_preview_resource_loaded(audio_guid, resource_type_e::audio))
			return;

		const audio_runtime_t* runtime = resource_manager_t::get().find_runtime<audio_runtime_t>(audio_guid);

		if (runtime == nullptr)
			return;

		const f32  clip_dur	  = resolve_audio_clip_duration(track, key);
		f32		   nat_dur	  = 0.0f;
		const bool has_nat	  = get_audio_clip_natural_duration(track, key, nat_dur);
		const bool is_looping = has_nat && clip_dur > nat_dur + 0.01f;

		const audio_voice_create_desc_t desc{
			.settings =
				{
					.volume		 = volume,
					.pitch		 = pitch,
					.attenuation = audio_attenuation_e::none,
					.spatialized = false,
					.looping	 = is_looping,
				},
			.resource	  = audio_guid,
			.bus		  = audio_bus_e::sfx,
			.preview	  = true,
			.auto_destroy = false,
		};

		audio_engine_t&			   audio_eng = audio_engine_t::get();
		const audio_voice_handle_t voice	 = audio_eng.create_voice(*runtime, desc);

		if (!audio_eng.is_voice_valid(voice))
			return;

		if (seek_offset_sec > 0.01f)
		{
			const f32 real_dur = runtime->header.sample_rate != 0 ? static_cast<f32>(runtime->header.frame_count) / static_cast<f32>(runtime->header.sample_rate) : 0.0f;
			f32		  seek_s   = seek_offset_sec * pitch;

			if (is_looping && real_dur > 0.01f)
				seek_s = math::fmodf(seek_s, real_dur);

			if (real_dur <= 0.01f || seek_s < real_dur)
				audio_eng.seek_voice(voice, seek_s);
		}

		audio_eng.start_voice(voice);
		_preview_voices.push_back({.voice = voice, .resource = audio_guid, .track_index = track_index, .key_index = key_index});
	}

	void editor_widget_sequencer_t::stop_preview_audio_for_track(u32 track_index)
	{
		audio_engine_t& audio_eng = audio_engine_t::get();

		for (size_t i = _preview_voices.size(); i > 0; --i)
		{
			if (_preview_voices[i - 1].track_index != track_index)
				continue;

			if (audio_eng.is_voice_valid(_preview_voices[i - 1].voice))
				audio_eng.destroy_voice(_preview_voices[i - 1].voice);

			_preview_voices.erase(_preview_voices.begin() + static_cast<ptrdiff_t>(i - 1));
		}
	}

	void editor_widget_sequencer_t::stop_all_preview_audio()
	{
		audio_engine_t& audio_eng = audio_engine_t::get();

		for (const preview_audio_voice_t& pv : _preview_voices)
		{
			if (audio_eng.is_voice_valid(pv.voice))
				audio_eng.destroy_voice(pv.voice);
		}

		_preview_voices.resize(0);
	}

	void editor_widget_sequencer_t::tick_preview_audio(f32 prev_time, f32 curr_time, bool wrapped)
	{
		audio_engine_t& audio_eng = audio_engine_t::get();

		if (wrapped)
			stop_all_preview_audio();

		for (preview_audio_voice_t& pv : _preview_voices)
		{
			if (!pv.voice.is_null() && (!audio_eng.is_voice_valid(pv.voice) || audio_eng.is_voice_at_end(pv.voice)))
			{
				if (audio_eng.is_voice_valid(pv.voice))
					audio_eng.destroy_voice(pv.voice);

				pv.voice = {};
			}
		}

		for (u32 track_idx = 0; track_idx < static_cast<u32>(_sequence.tracks.size()); ++track_idx)
		{
			const sequence_track_def_t& track = _sequence.tracks[track_idx];

			if (track.kind != sequence_track_kind_e::audio_trigger)
				continue;

			u32 active_key = UINT32_MAX;

			if (!is_track_suppressed(track_idx))
			{
				for (u32 k = 0; k < static_cast<u32>(track.keys.size()); ++k)
				{
					const f32 dur = resolve_audio_clip_duration(track, track.keys[k]);

					if (curr_time >= track.keys[k].time && curr_time < track.keys[k].time + dur)
						active_key = k;
				}
			}

			u32 existing_key = UINT32_MAX;

			for (const preview_audio_voice_t& pv : _preview_voices)
			{
				if (pv.track_index == track_idx)
				{
					existing_key = pv.key_index;
					break;
				}
			}

			if (active_key == UINT32_MAX)
			{
				if (existing_key != UINT32_MAX)
					stop_preview_audio_for_track(track_idx);

				continue;
			}

			if (active_key != existing_key)
				start_preview_audio_for_track(track_idx, active_key, track.keys[active_key], math::max(curr_time - track.keys[active_key].time, 0.0f));
		}
	}

	void editor_widget_sequencer_t::jump_to_adjacent_key(bool next)
	{
		f32	 best_time = next ? _sequence.duration : 0.0f;
		bool found	   = false;

		for (const sequence_track_def_t& track : _sequence.tracks)
		{
			for (const sequence_key_t& key : track.keys)
			{
				if (next && key.time > _cursor_time + SEQUENCER_KEY_TIME_EPS)
				{
					if (!found || key.time < best_time)
					{
						best_time = key.time;
						found	  = true;
					}
				}
				else if (!next && key.time < _cursor_time - SEQUENCER_KEY_TIME_EPS)
				{
					if (!found || key.time > best_time)
					{
						best_time = key.time;
						found	  = true;
					}
				}
			}
		}

		set_cursor_time(best_time);
	}

	void editor_widget_sequencer_t::update_timecode_label()
	{
		if (_ui == nullptr || _timecode_label == NULL_WIDGET)
			return;

		const editor_theme_t& theme = editor_theme_t::get();
		const f32			  fps	= math::max(_sequence.fps, 1.0f);
		const u32			  frame = static_cast<u32>(math::round(_cursor_time * fps));

		const ui::vg_text_style_t style{
			.font		 = theme.font_default_mono,
			.color		 = theme.color_text0,
			.point_size	 = theme.text_small_px_size,
			.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
		};

		char time_text[32] = {};
		std::snprintf(time_text, sizeof(time_text), "%.2fs / %.2fs", _cursor_time, _sequence.duration);
		_ui->set_widget_text(_timecode_label, time_text);
		_ui->get_paint().set_text(_timecode_label, _ui->widget_text(_timecode_label), _ui->widget_text_len(_timecode_label), style);

		if (_frame_label != NULL_WIDGET)
		{
			char frame_text[16] = {};
			std::snprintf(frame_text, sizeof(frame_text), "%uf", frame);
			_ui->set_widget_text(_frame_label, frame_text);
			_ui->get_paint().set_text(_frame_label, _ui->widget_text(_frame_label), _ui->widget_text_len(_frame_label), style);
		}

		if (_fps_label != NULL_WIDGET)
		{
			char fps_text[16] = {};
			std::snprintf(fps_text, sizeof(fps_text), "%.0f fps", fps);
			_ui->set_widget_text(_fps_label, fps_text);
			_ui->get_paint().set_text(_fps_label, _ui->widget_text(_fps_label), _ui->widget_text_len(_fps_label), style);
		}
	}

	void editor_widget_sequencer_t::apply_split()
	{
		if (_ui == nullptr || _left_pane == NULL_WIDGET)
			return;

		const f32 insp_ratio = _inspector_visible ? math::clamp(_inspector_split_ratio, SEQUENCER_INSPECTOR_SPLIT_MIN_RATIO, SEQUENCER_INSPECTOR_SPLIT_MAX_RATIO) : 0.0f;
		const f32 max_left	 = math::min(SEQUENCER_SPLIT_MAX_RATIO, 0.78f - insp_ratio);

		_split_ratio								= math::clamp(_split_ratio, SEQUENCER_SPLIT_MIN_RATIO, math::max(max_left, SEQUENCER_SPLIT_MIN_RATIO));
		_ui->get_tree().in(_left_pane).size_value.x = _split_ratio;

		if (_inspector_pane != NULL_WIDGET)
		{
			_inspector_split_ratio							 = math::clamp(_inspector_split_ratio, SEQUENCER_INSPECTOR_SPLIT_MIN_RATIO, SEQUENCER_INSPECTOR_SPLIT_MAX_RATIO);
			_ui->get_tree().in(_inspector_pane).size_value.x = _inspector_split_ratio;
		}
	}

	void editor_widget_sequencer_t::serialize(nlohmann::json& j) const
	{
		j						   = nlohmann::json::object();
		j["split_ratio"]		   = _split_ratio;
		j["inspector_split_ratio"] = _inspector_split_ratio;
		j["inspector_visible"]	   = _inspector_visible;
	}

	void editor_widget_sequencer_t::deserialize(const nlohmann::json& j)
	{
		_split_ratio		   = math::clamp(j.value<f32>("split_ratio", _split_ratio), SEQUENCER_SPLIT_MIN_RATIO, SEQUENCER_SPLIT_MAX_RATIO);
		_inspector_split_ratio = math::clamp(j.value<f32>("inspector_split_ratio", _inspector_split_ratio), SEQUENCER_INSPECTOR_SPLIT_MIN_RATIO, SEQUENCER_INSPECTOR_SPLIT_MAX_RATIO);
		_inspector_visible	   = j.value<bool>("inspector_visible", _inspector_visible);
	}

	void editor_widget_sequencer_t::set_inspector_visible(bool visible)
	{
		_inspector_visible = visible;

		if (_ui == nullptr)
			return;

		_inspector_toggle_button.set_toggled(_inspector_visible);

		ui::layout_tree_t& tree = _ui->get_tree();

		if (_inspector_split_border.get_root() != NULL_WIDGET)
			tree.set_visible(_inspector_split_border.get_root(), _inspector_visible);

		if (_inspector_pane != NULL_WIDGET)
			tree.set_visible(_inspector_pane, _inspector_visible);

		apply_split();
	}

	void editor_widget_sequencer_t::refresh_inspector()
	{
		if (_ui == nullptr || _inspector_body == NULL_WIDGET)
			return;

		ui::layout_tree_t&	  tree		= _ui->get_tree();
		ui::paint_layer_t&	  paint		= _ui->get_paint();
		const editor_theme_t& theme		= editor_theme_t::get();
		const bool			  has_seq	= _active_sequence_guid != NULL_SID;
		const u32			  total_sel = get_total_selection_count();
		const bool			  show_cut	= has_seq && total_sel == 1 && _selected_cuts.size() == 1 && _selected_cuts[0] < _sequence.camera_cuts.size();
		const bool			  show_ev	= has_seq && total_sel == 1 && _selected_events.size() == 1 && _selected_events[0] < _sequence.events.size();
		bool				  show_anim = false;
		bool				  show_key	= false;
		u32					  anim_trk	= UINT32_MAX;
		u32					  anim_key	= UINT32_MAX;
		u32					  sel_trk	= UINT32_MAX;
		u32					  sel_key	= UINT32_MAX;
		bool				  multi_sel = false;

		if (has_seq && !show_cut && !show_ev && total_sel >= 1)
		{
			if (total_sel == 1 && _selected_keys.size() == 1)
			{
				const selected_key_t sel = _selected_keys[0];

				if (sel.track_index < _sequence.tracks.size() && sel.key_index < _sequence.tracks[sel.track_index].keys.size())
				{
					if (_sequence.tracks[sel.track_index].kind == sequence_track_kind_e::animation_clip)
					{
						show_anim = true;
						anim_trk  = sel.track_index;
						anim_key  = sel.key_index;
					}
					else
					{
						show_key = true;
						sel_trk	 = sel.track_index;
						sel_key	 = sel.key_index;
					}
				}
			}
			else if (total_sel >= 2)
			{
				show_key  = true;
				multi_sel = true;
			}
		}

		const bool is_empty = !show_cut && !show_ev && !show_anim && !show_key;

		tree.set_visible(_inspector_cut_section, show_cut, false);
		tree.set_visible(_inspector_event_section, show_ev, false);
		tree.set_visible(_inspector_anim_section, show_anim, false);
		tree.set_visible(_inspector_key_section, show_key, false);
		tree.set_visible(_inspector_empty_label, is_empty, false);

		if (show_cut)
		{
			const sequence_camera_cut_t& cut	  = _sequence.camera_cuts[_selected_cuts[0]];
			const char*					 cam_name = "Gameplay Cam";

			if (cut.slot_index < _sequence.slots.size())
				cam_name = _sequence.slots[cut.slot_index].name[0] != '\0' ? _sequence.slots[cut.slot_index].name : "Camera";

			char title_buf[96] = {};
			std::snprintf(title_buf, sizeof(title_buf), "Camera Cut: %s", cam_name);
			_ui->set_widget_text(_inspector_cut_title, title_buf);
			paint.set_text(_inspector_cut_title,
						   _ui->widget_text(_inspector_cut_title),
						   _ui->widget_text_len(_inspector_cut_title),
						   {
							   .font		= theme.font_default,
							   .color		= theme.color_accent1_light,
							   .point_size	= theme.text_default_px_size,
							   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
						   });

			_inspector_cut_time_value = cut.time;

			if (!_inspector_cut_time_input.is_editing())
				_inspector_cut_time_input.refresh_field_data();

			_inspector_cut_blend_dur_value = cut.blend_duration;

			if (!_inspector_cut_blend_dur_input.is_editing())
				_inspector_cut_blend_dur_input.refresh_field_data();

			_inspector_cut_ease_dropdown.refresh_title();
			editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, _inspector_cut_section);
			return;
		}

		if (show_ev)
		{
			const sequence_event_t& ev = _sequence.events[_selected_events[0]];
			SFG_MEMSET(_inspector_event_name_buf, 0, sizeof(_inspector_event_name_buf));
			const size_t len = math::min(std::strlen(ev.name), sizeof(_inspector_event_name_buf) - 1);
			SFG_MEMCPY(_inspector_event_name_buf, ev.name, len);

			if (!_inspector_event_name_input.is_editing())
				_inspector_event_name_input.refresh_field_data();

			_inspector_event_time_value = ev.time;

			if (!_inspector_event_time_input.is_editing())
				_inspector_event_time_input.refresh_field_data();

			_inspector_event_param_type_dropdown.refresh_title();

			tree.set_visible(_inspector_event_param_bool_row, ev.param_type == sequence_event_param_type_e::boolean, false);
			tree.set_visible(_inspector_event_param_f32_row, ev.param_type == sequence_event_param_type_e::f32, false);
			tree.set_visible(_inspector_event_param_u32_row, ev.param_type == sequence_event_param_type_e::u32, false);
			tree.set_visible(_inspector_event_param_str_row, ev.param_type == sequence_event_param_type_e::string, false);

			_inspector_event_param_bool_value = ev.param_bool ? 1u : 0u;
			_inspector_event_param_bool_checkbox.refresh_field_data();

			_inspector_event_param_f32_value = ev.param_f32;

			if (!_inspector_event_param_f32_input.is_editing())
				_inspector_event_param_f32_input.refresh_field_data();

			_inspector_event_param_u32_value = ev.param_u32;

			if (!_inspector_event_param_u32_input.is_editing())
				_inspector_event_param_u32_input.refresh_field_data();

			SFG_MEMSET(_inspector_event_param_str_buf, 0, sizeof(_inspector_event_param_str_buf));
			const size_t str_len = math::min(std::strlen(ev.param_string), sizeof(_inspector_event_param_str_buf) - 1);
			SFG_MEMCPY(_inspector_event_param_str_buf, ev.param_string, str_len);

			if (!_inspector_event_param_str_input.is_editing())
				_inspector_event_param_str_input.refresh_field_data();

			editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, _inspector_event_section);
			return;
		}

		if (show_anim)
		{
			const sequence_key_t& key	   = _sequence.tracks[anim_trk].keys[anim_key];
			_inspector_anim_resource_value = key.raw_value;

			u64* anim_ref_ptr = &_inspector_anim_resource_value;
			_inspector_anim_ref.set_reference({
				.callbacks =
					{
						.edit_begin		= on_inspector_edit_begin,
						.edit_submitted = on_inspector_anim_ref_submitted,
						.user_data		= this,
					},
				.fields		= {.data = &anim_ref_ptr, .size = 1},
				.asset_type = editor_asset_descriptor_from_reflection_sub_type_id(SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION),
				.type		= editor_widget_reference_type_e::asset,
			});

			_inspector_anim_time_value		= key.time;
			_inspector_anim_dur_value		= resolve_anim_clip_duration(key);
			_inspector_anim_speed_value		= key.float_value.y > 0.01f ? key.float_value.y : 1.0f;
			_inspector_anim_blend_in_value	= key.float_value.z;
			_inspector_anim_blend_out_value = key.float_value.w;
			_inspector_anim_trim_value		= static_cast<f32>(key.param_ms) * 0.001f;
			_inspector_anim_loop_value		= (key.flags & SEQUENCE_ANIM_CLIP_FLAG_LOOP) != 0 ? 1u : 0u;
			_inspector_anim_inplace_value	= (key.flags & SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE) != 0 ? 1u : 0u;

			if (!_inspector_anim_time_input.is_editing())
				_inspector_anim_time_input.refresh_field_data();

			if (!_inspector_anim_dur_input.is_editing())
				_inspector_anim_dur_input.refresh_field_data();

			if (!_inspector_anim_speed_input.is_editing())
				_inspector_anim_speed_input.refresh_field_data();

			if (!_inspector_anim_blend_in_input.is_editing())
				_inspector_anim_blend_in_input.refresh_field_data();

			if (!_inspector_anim_blend_out_input.is_editing())
				_inspector_anim_blend_out_input.refresh_field_data();

			if (!_inspector_anim_trim_input.is_editing())
				_inspector_anim_trim_input.refresh_field_data();

			_inspector_anim_loop_checkbox.refresh_field_data();
			_inspector_anim_inplace_checkbox.refresh_field_data();

			f32		   first_cycle = 0.0f;
			f32		   loop_period = 0.0f;
			const bool has_natural = get_anim_clip_cycle_durations(key, first_cycle, loop_period);
			tree.set_visible(_inspector_anim_dur_reset_btn, has_natural);

			if (editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui))
			{
				if (has_natural)
				{
					std::snprintf(_inspector_anim_dur_reset_tooltip, sizeof(_inspector_anim_dur_reset_tooltip), "Reset to clip length (%.2fs)", first_cycle);
					tc->set_tooltip(_inspector_anim_dur_reset_btn, {.text = _inspector_anim_dur_reset_tooltip});
				}
				else
					tc->clear_tooltip(_inspector_anim_dur_reset_btn);
			}

			editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, _inspector_anim_section);
			return;
		}

		if (show_key)
		{
			const auto set_row_label = [&](ui::widget_id_t label_id, const char* text) {
				_ui->set_widget_text(label_id, text);
				paint.set_text(label_id,
							   _ui->widget_text(label_id),
							   _ui->widget_text_len(label_id),
							   {
								   .font		= theme.font_default,
								   .color		= theme.color_text1,
								   .point_size	= theme.text_default_px_size,
								   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
							   });
			};

			const auto set_key_title = [&](const char* text, const vec4f_t& col) {
				_ui->set_widget_text(_inspector_key_title, text);
				paint.set_text(_inspector_key_title,
							   _ui->widget_text(_inspector_key_title),
							   _ui->widget_text_len(_inspector_key_title),
							   {
								   .font		= theme.font_default,
								   .color		= col,
								   .point_size	= theme.text_default_px_size,
								   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
							   });
			};

			// hide all dynamic rows before enabling only those relevant to current selection
			tree.set_visible(_inspector_key_time_row, false, false);
			tree.set_visible(_inspector_key_ease_row, false, false);
			tree.set_visible(_inspector_key_spline_row, false, false);
			tree.set_visible(_inspector_key_audio_dur_row, false, false);
			tree.set_visible(_inspector_key_audio_vol_row, false, false);
			tree.set_visible(_inspector_key_audio_pitch_row, false, false);
			tree.set_visible(_inspector_key_look_at_target_row, false, false);
			tree.set_visible(_inspector_key_look_at_weight_row, false, false);
			tree.set_visible(_inspector_key_particle_action_row, false, false);
			tree.set_visible(_inspector_key_ref_row, false, false);
			tree.set_visible(_inspector_key_bool_row, false, false);
			tree.set_visible(_inspector_key_f32_row, false, false);
			tree.set_visible(_inspector_key_i32_row, false, false);
			tree.set_visible(_inspector_key_u32_row, false, false);
			tree.set_visible(_inspector_key_vec2_row, false, false);
			tree.set_visible(_inspector_key_vec3_row, false, false);
			tree.set_visible(_inspector_key_vec4_row, false, false);
			tree.set_visible(_inspector_key_quat_row, false, false);
			tree.set_visible(_inspector_key_color_row, false, false);
			tree.set_visible(_inspector_key_live_row, false, false);
			tree.set_visible(_inspector_batch_scale_row, false, false);
			tree.set_visible(_inspector_batch_shift_row, false, false);
			tree.set_visible(_inspector_batch_reverse_row, false, false);

			if (multi_sel)
			{
				char title_buf[64] = {};

				if (_selected_cuts.empty() && _selected_events.empty())
					std::snprintf(title_buf, sizeof(title_buf), "%u Keyframes Selected", total_sel);
				else
					std::snprintf(title_buf, sizeof(title_buf), "%u Items Selected", total_sel);

				set_key_title(title_buf, theme.color_accent1_light);

				if (!_selected_keys.empty())
				{
					tree.set_visible(_inspector_key_ease_row, true, false);
					_inspector_key_ease_dropdown.refresh_title();
				}

				tree.set_visible(_inspector_batch_scale_row, true, false);
				tree.set_visible(_inspector_batch_shift_row, true, false);
				tree.set_visible(_inspector_batch_reverse_row, true, false);

				if (!_inspector_batch_scale_input.is_editing())
				{
					_inspector_batch_scale_value = 1.0f;
					_inspector_batch_scale_input.refresh_field_data();
				}

				if (!_inspector_batch_shift_input.is_editing())
				{
					_inspector_batch_shift_value = 0.0f;
					_inspector_batch_shift_input.refresh_field_data();
				}

				editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, _inspector_key_section);
				return;
			}

			const sequence_track_def_t& track = _sequence.tracks[sel_trk];
			const sequence_key_t&		key	  = track.keys[sel_key];

			tree.set_visible(_inspector_key_time_row, true, false);
			_inspector_key_time_value = key.time;

			if (!_inspector_key_time_input.is_editing())
				_inspector_key_time_input.refresh_field_data();

			if (track.kind == sequence_track_kind_e::audio_trigger)
			{
				set_key_title("Audio Clip", theme.color_accent1_light);

				tree.set_visible(_inspector_key_ref_row, true, false);
				set_row_label(_inspector_key_ref_label, "Audio");
				_inspector_key_resource_value = key.raw_value;

				u64* ref_ptr = &_inspector_key_resource_value;
				_inspector_key_ref.set_reference({
					.callbacks =
						{
							.edit_begin		= on_inspector_edit_begin,
							.edit_submitted = on_inspector_key_ref_submitted,
							.user_data		= this,
						},
					.fields		= {.data = &ref_ptr, .size = 1},
					.asset_type = editor_asset_descriptor_from_reflection_sub_type_id(SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO),
					.type		= editor_widget_reference_type_e::asset,
				});

				tree.set_visible(_inspector_key_audio_dur_row, true, false);
				tree.set_visible(_inspector_key_audio_vol_row, true, false);
				tree.set_visible(_inspector_key_audio_pitch_row, true, false);

				_inspector_key_audio_dur_value	 = resolve_audio_clip_duration(track, key);
				_inspector_key_audio_vol_value	 = key.float_value.y > 0.0f ? key.float_value.y : 1.0f;
				_inspector_key_audio_pitch_value = key.float_value.z > 0.01f ? key.float_value.z : 1.0f;

				if (!_inspector_key_audio_dur_input.is_editing())
					_inspector_key_audio_dur_input.refresh_field_data();

				if (!_inspector_key_audio_vol_input.is_editing())
					_inspector_key_audio_vol_input.refresh_field_data();

				if (!_inspector_key_audio_pitch_input.is_editing())
					_inspector_key_audio_pitch_input.refresh_field_data();

				f32		   nat_dur	   = 0.0f;
				const bool has_natural = get_audio_clip_natural_duration(track, key, nat_dur);
				tree.set_visible(_inspector_key_audio_dur_reset_btn, has_natural);

				if (editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui))
				{
					if (has_natural)
					{
						std::snprintf(_inspector_audio_dur_reset_tooltip, sizeof(_inspector_audio_dur_reset_tooltip), "Reset to clip length (%.2fs)", nat_dur);
						tc->set_tooltip(_inspector_key_audio_dur_reset_btn, {.text = _inspector_audio_dur_reset_tooltip});
					}
					else
						tc->clear_tooltip(_inspector_key_audio_dur_reset_btn);
				}
			}
			else if (track.kind == sequence_track_kind_e::look_at)
			{
				set_key_title("Look-At", theme.color_accent_green);
				tree.set_visible(_inspector_key_ease_row, true, false);
				_inspector_key_ease_dropdown.refresh_title();

				_inspector_look_at_target_labels.resize(0);
				_inspector_look_at_target_items.resize(0);
				_inspector_look_at_target_labels.reserve(_sequence.slots.size() + 1);
				_inspector_look_at_target_items.reserve(_sequence.slots.size() + 1);

				_inspector_look_at_target_labels.push_back("Release (None)");
				_inspector_look_at_target_items.push_back({.text = _inspector_look_at_target_labels.back().c_str(), .value = SEQUENCE_CAMERA_CUT_NONE_SLOT});

				for (u16 s = 0; s < static_cast<u16>(_sequence.slots.size()); ++s)
				{
					if (s == track.slot_index)
						continue;

					_inspector_look_at_target_labels.push_back(_sequence.slots[s].name[0] != '\0' ? _sequence.slots[s].name : "Slot");
					_inspector_look_at_target_items.push_back({.text = _inspector_look_at_target_labels.back().c_str(), .value = s});
				}

				tree.set_visible(_inspector_key_look_at_target_row, true, false);
				_inspector_key_look_at_target_dropdown.set_items(_inspector_look_at_target_items.data(), static_cast<u16>(_inspector_look_at_target_items.size()));

				const u16 target_slot = static_cast<u16>(key.raw_value);

				if (target_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT)
				{
					tree.set_visible(_inspector_key_vec3_row, true, false);
					set_row_label(_inspector_key_vec3_label, "Target Offset");
					_inspector_key_vec3_value = {key.float_value.x, key.float_value.y, key.float_value.z};

					if (!_inspector_key_vec3_field.is_editing())
						_inspector_key_vec3_field.refresh_field_data();

					tree.set_visible(_inspector_key_look_at_weight_row, true, false);
					_inspector_key_look_at_weight_value = key.float_value.w;

					if (!_inspector_key_look_at_weight_input.is_editing())
						_inspector_key_look_at_weight_input.refresh_field_data();
				}
			}
			else if (track.kind == sequence_track_kind_e::particle_trigger)
			{
				set_key_title("Particle Trigger", theme.color_accent0_light);
				tree.set_visible(_inspector_key_particle_action_row, true, false);
				_inspector_key_particle_action_dropdown.refresh_title();

				const sequence_trigger_action_e action = static_cast<sequence_trigger_action_e>(key.flags);

				if (action == sequence_trigger_action_e::burst)
				{
					tree.set_visible(_inspector_key_u32_row, true, false);
					set_row_label(_inspector_key_u32_label, "Burst Count");
					_inspector_key_u32_value = static_cast<u32>(key.raw_value);

					if (!_inspector_key_u32_input.is_editing())
						_inspector_key_u32_input.refresh_field_data();
				}
				else if (action == sequence_trigger_action_e::stop)
				{
					tree.set_visible(_inspector_key_bool_row, true, false);
					set_row_label(_inspector_key_bool_label, "Clear Existing");
					_inspector_key_bool_value = key.raw_value != 0 ? 1u : 0u;
					_inspector_key_bool_checkbox.refresh_field_data();
				}
			}
			else if (track.kind == sequence_track_kind_e::entity_enabled)
			{
				set_key_title("Entity Enabled", theme.color_accent_green);
				tree.set_visible(_inspector_key_bool_row, true, false);
				set_row_label(_inspector_key_bool_label, "Enabled");
				_inspector_key_bool_value = key.raw_value != 0 ? 1u : 0u;
				_inspector_key_bool_checkbox.refresh_field_data();
			}
			else
			{
				const char* title = "Keyframe";

				if (track.kind == sequence_track_kind_e::transform_pos)
					title = "Position Key";
				else if (track.kind == sequence_track_kind_e::transform_rot)
					title = "Rotation Key";
				else if (track.kind == sequence_track_kind_e::transform_scale)
					title = "Scale Key";
				else
					title = "Property Key";

				set_key_title(title, theme.color_accent1_light);

				tree.set_visible(_inspector_key_ease_row, true, false);
				_inspector_key_ease_dropdown.refresh_title();

				if (track.kind == sequence_track_kind_e::transform_pos)
				{
					tree.set_visible(_inspector_key_spline_row, true, false);
					_inspector_key_spline_value = track.use_spline ? 1u : 0u;
					_inspector_key_spline_checkbox.refresh_field_data();
				}

				if (track.kind == sequence_track_kind_e::transform_pos || track.kind == sequence_track_kind_e::transform_scale || track.value_type == sequence_value_type_e::vec3f)
				{
					tree.set_visible(_inspector_key_vec3_row, true, false);
					set_row_label(_inspector_key_vec3_label, track.kind == sequence_track_kind_e::transform_pos ? "Position" : (track.kind == sequence_track_kind_e::transform_scale ? "Scale" : "Value"));
					_inspector_key_vec3_value = {key.float_value.x, key.float_value.y, key.float_value.z};

					if (!_inspector_key_vec3_field.is_editing())
						_inspector_key_vec3_field.refresh_field_data();
				}
				else if (track.kind == sequence_track_kind_e::transform_rot || track.value_type == sequence_value_type_e::quat)
				{
					tree.set_visible(_inspector_key_quat_row, true, false);
					_inspector_key_quat_value = quat_t(key.float_value.x, key.float_value.y, key.float_value.z, key.float_value.w);

					if (!_inspector_key_quat_field.is_editing())
						_inspector_key_quat_field.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::f32)
				{
					tree.set_visible(_inspector_key_f32_row, true, false);
					_inspector_key_f32_value = key.float_value.x;

					if (!_inspector_key_f32_input.is_editing())
						_inspector_key_f32_input.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::vec2f)
				{
					tree.set_visible(_inspector_key_vec2_row, true, false);
					_inspector_key_vec2_value = {key.float_value.x, key.float_value.y};

					if (!_inspector_key_vec2_field.is_editing())
						_inspector_key_vec2_field.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::vec4f)
				{
					tree.set_visible(_inspector_key_vec4_row, true, false);
					_inspector_key_vec4_value = key.float_value;

					if (!_inspector_key_vec4_field.is_editing())
						_inspector_key_vec4_field.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::color)
				{
					tree.set_visible(_inspector_key_color_row, true, false);
					_inspector_key_color_value = {key.float_value.x, key.float_value.y, key.float_value.z, key.float_value.w};
					_inspector_key_color_field.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::boolean)
				{
					tree.set_visible(_inspector_key_bool_row, true, false);
					set_row_label(_inspector_key_bool_label, "Value");
					_inspector_key_bool_value = key.raw_value != 0 ? 1u : 0u;
					_inspector_key_bool_checkbox.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::i8 || track.value_type == sequence_value_type_e::i16 || track.value_type == sequence_value_type_e::i32 || track.value_type == sequence_value_type_e::i64)
				{
					tree.set_visible(_inspector_key_i32_row, true, false);
					_inspector_key_i32_value = static_cast<i32>(static_cast<i64>(key.raw_value));

					if (!_inspector_key_i32_input.is_editing())
						_inspector_key_i32_input.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::u8 || track.value_type == sequence_value_type_e::u16 || track.value_type == sequence_value_type_e::u32 || track.value_type == sequence_value_type_e::u64)
				{
					tree.set_visible(_inspector_key_u32_row, true, false);
					set_row_label(_inspector_key_u32_label, "Value");
					_inspector_key_u32_value = static_cast<u32>(key.raw_value);

					if (!_inspector_key_u32_input.is_editing())
						_inspector_key_u32_input.refresh_field_data();
				}
				else if (track.value_type == sequence_value_type_e::resource_handle)
				{
					tree.set_visible(_inspector_key_ref_row, true, false);
					set_row_label(_inspector_key_ref_label, "Resource");
					_inspector_key_resource_value = key.raw_value;

					const sid_t desc	= editor_asset_descriptor_from_reflection_sub_type_id(track.resource_sub_type_id);
					u64*		ref_ptr = &_inspector_key_resource_value;
					_inspector_key_ref.set_reference({
						.callbacks =
							{
								.edit_begin		= on_inspector_edit_begin,
								.edit_submitted = on_inspector_key_ref_submitted,
								.user_data		= this,
							},
						.fields					 = {.data = &ref_ptr, .size = 1},
						.asset_type				 = desc,
						.type					 = editor_widget_reference_type_e::asset,
						.allow_any_resource_type = desc == NULL_SID,
					});
				}

				tree.set_visible(_inspector_key_live_row, true, false);
			}

			editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, _inspector_key_section);
		}
	}

	void editor_widget_sequencer_t::update_timeline_content_width()
	{
		if (_ui == nullptr || _right_content == NULL_WIDGET)
			return;

		const f32 desired								= SEQUENCER_TIMELINE_PADDING * 2.0f + math::max(_sequence.duration, 1.0f) * _pixels_per_second + 160.0f;
		_ui->get_tree().in(_right_content).size_value.x = math::max(desired, 400.0f);
	}

	f32 editor_widget_sequencer_t::snap_time(f32 time) const
	{
		const f32 clamped = math::clamp(time, 0.0f, math::max(_sequence.duration, 0.0f));

		if (!_snap)
			return clamped;

		const f32 fps = math::max(_sequence.fps, 1.0f);
		return math::round(clamped * fps) / fps;
	}

	f32 editor_widget_sequencer_t::time_to_local_x(f32 time) const
	{
		return SEQUENCER_TIMELINE_PADDING + time * _pixels_per_second;
	}

	f32 editor_widget_sequencer_t::local_x_to_time(f32 local_x) const
	{
		return math::max((local_x - SEQUENCER_TIMELINE_PADDING) / _pixels_per_second, 0.0f);
	}

	bool editor_widget_sequencer_t::has_track_for_property(entity_id_t entity, sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, bool& out_has_key_at_cursor) const
	{
		out_has_key_at_cursor = false;

		if (!_active || _active_sequence_guid == NULL_SID || entity == NULL_ENTITY_ID)
			return false;

		for (const sequence_track_def_t& track : _sequence.tracks)
		{
			if (resolve_slot_entity(track.slot_index) != entity)
				continue;

			if (track.kind != sequence_track_kind_e::reflected_property)
				continue;

			if (track.component_type_id != component_type_id || !paths_equal(track.field_path, track.field_path_depth, field_path, field_path_depth))
				continue;

			for (const sequence_key_t& key : track.keys)
			{
				if (math::abs(key.time - _cursor_time) <= SEQUENCER_KEY_TIME_EPS)
				{
					out_has_key_at_cursor = true;
					break;
				}
			}

			return true;
		}

		return false;
	}

	bool editor_widget_sequencer_t::has_transform_track(entity_id_t entity, sequence_track_kind_e kind, bool& out_has_key_at_cursor) const
	{
		out_has_key_at_cursor = false;

		if (!_active || _active_sequence_guid == NULL_SID || entity == NULL_ENTITY_ID)
			return false;

		for (const sequence_track_def_t& track : _sequence.tracks)
		{
			if (track.kind != kind || resolve_slot_entity(track.slot_index) != entity)
				continue;

			for (const sequence_key_t& key : track.keys)
			{
				if (math::abs(key.time - _cursor_time) <= SEQUENCER_KEY_TIME_EPS)
				{
					out_has_key_at_cursor = true;
					break;
				}
			}

			return true;
		}

		return false;
	}

	void editor_widget_sequencer_t::capture_base_transform_value(entity_id_t entity, sequence_track_kind_e kind, const vec4f_t& value)
	{
		if (!_active || entity == NULL_ENTITY_ID)
			return;

		for (const base_snapshot_entry_t& existing : _base_snapshot)
		{
			if (existing.entity == entity && existing.kind == kind)
				return;
		}

		base_snapshot_entry_t entry{
			.float_value = value,
			.entity		 = entity,
			.kind		 = kind,
			.value_type	 = kind == sequence_track_kind_e::transform_rot ? sequence_value_type_e::quat : sequence_value_type_e::vec3f,
		};

		_base_snapshot.push_back(entry);
		_base_state_captured = true;
	}

	void editor_widget_sequencer_t::capture_base_enabled_value(entity_id_t entity, bool enabled)
	{
		if (!_active || entity == NULL_ENTITY_ID)
			return;

		for (const base_snapshot_entry_t& existing : _base_snapshot)
		{
			if (existing.entity == entity && existing.kind == sequence_track_kind_e::entity_enabled)
				return;
		}

		base_snapshot_entry_t entry{
			.raw_value	= enabled ? 1ull : 0ull,
			.entity		= entity,
			.kind		= sequence_track_kind_e::entity_enabled,
			.value_type = sequence_value_type_e::boolean,
		};

		_base_snapshot.push_back(entry);
		_base_state_captured = true;
	}

	void editor_widget_sequencer_t::capture_base_reflected_property(entity_id_t entity, sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, sequence_value_type_e value_type, sid_t resource_sub_type_id)
	{
		if (!_active || entity == NULL_ENTITY_ID || field_path == nullptr || field_path_depth == 0 || field_path_depth > SEQUENCE_MAX_FIELD_PATH_DEPTH)
			return;

		sequence_track_def_t track = {};
		track.kind				   = sequence_track_kind_e::reflected_property;
		track.value_type		   = value_type;
		track.component_type_id	   = component_type_id;
		track.resource_sub_type_id = resource_sub_type_id;
		track.field_path_depth	   = field_path_depth;
		SFG_MEMCPY(track.field_path, field_path, sizeof(sid_t) * field_path_depth);

		capture_base_state_for_track(track, entity);
	}

	bool editor_widget_sequencer_t::key_reflected_property(entity_id_t entity, sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, sequence_value_type_e value_type, sid_t resource_sub_type_id)
	{
		if (!_active || _active_sequence_guid == NULL_SID || entity == NULL_ENTITY_ID)
			return false;

		const sequence_def_t previous = _sequence;
		bool				 modified = false;
		const u16			 slot_idx = ensure_slot_for_entity(entity, modified);

		if (slot_idx == UINT16_MAX)
			return false;

		u32 track_idx = find_track(slot_idx, sequence_track_kind_e::reflected_property, component_type_id, field_path, field_path_depth);

		if (track_idx == UINT32_MAX)
		{
			sequence_track_def_t track = {};
			track.slot_index		   = slot_idx;
			track.kind				   = sequence_track_kind_e::reflected_property;
			track.value_type		   = value_type;
			track.component_type_id	   = component_type_id;
			track.resource_sub_type_id = resource_sub_type_id;
			track.field_path_depth	   = field_path_depth;
			SFG_MEMCPY(track.field_path, field_path, sizeof(sid_t) * field_path_depth);

			capture_base_state_for_track(track, entity);
			track_idx = static_cast<u32>(_sequence.tracks.size());
			_sequence.tracks.push_back(std::move(track));
		}

		sequence_key_t key = {};
		key.time		   = snap_time(_cursor_time);
		key.ease		   = (value_type == sequence_value_type_e::boolean || value_type == sequence_value_type_e::resource_handle) ? sequence_ease_e::step : sequence_ease_e::linear;

		if (!read_live_key_for_track(_sequence.tracks[track_idx], entity, key))
			return false;

		upsert_key_on_track(track_idx, key);
		commit_sequence_edit(previous, "Key Property");
		rebuild_rows();
		return true;
	}

	bool editor_widget_sequencer_t::key_entity_transform(entity_id_t entity, bool key_pos, bool key_rot, bool key_scale)
	{
		if (!_active || _active_sequence_guid == NULL_SID || entity == NULL_ENTITY_ID || (!key_pos && !key_rot && !key_scale))
			return false;

		const sequence_def_t previous = _sequence;
		bool				 modified = false;
		const u16			 slot_idx = ensure_slot_for_entity(entity, modified);

		if (slot_idx == UINT16_MAX)
			return false;

		const sequence_track_kind_e kinds[3]  = {sequence_track_kind_e::transform_pos, sequence_track_kind_e::transform_rot, sequence_track_kind_e::transform_scale};
		const sequence_value_type_e types[3]  = {sequence_value_type_e::vec3f, sequence_value_type_e::quat, sequence_value_type_e::vec3f};
		const bool					wanted[3] = {key_pos, key_rot, key_scale};

		for (u32 i = 0; i < 3; ++i)
		{
			if (!wanted[i])
				continue;

			u32 track_idx = find_track(slot_idx, kinds[i]);

			if (track_idx == UINT32_MAX)
			{
				sequence_track_def_t track = {};
				track.slot_index		   = slot_idx;
				track.kind				   = kinds[i];
				track.value_type		   = types[i];
				capture_base_state_for_track(track, entity);
				track_idx = static_cast<u32>(_sequence.tracks.size());
				_sequence.tracks.push_back(std::move(track));
			}

			sequence_key_t key = {};
			key.time		   = snap_time(_cursor_time);
			key.ease		   = sequence_ease_e::linear;

			if (read_live_key_for_track(_sequence.tracks[track_idx], entity, key))
				upsert_key_on_track(track_idx, key);
		}

		commit_sequence_edit(previous, "Key Transform");
		rebuild_rows();
		return true;
	}

	bool editor_widget_sequencer_t::key_entity_enabled(entity_id_t entity)
	{
		if (!_active || _active_sequence_guid == NULL_SID || entity == NULL_ENTITY_ID)
			return false;

		const sequence_def_t previous = _sequence;
		bool				 modified = false;
		const u16			 slot_idx = ensure_slot_for_entity(entity, modified);

		if (slot_idx == UINT16_MAX)
			return false;

		u32 track_idx = find_track(slot_idx, sequence_track_kind_e::entity_enabled);

		if (track_idx == UINT32_MAX)
		{
			sequence_track_def_t track = {};
			track.slot_index		   = slot_idx;
			track.kind				   = sequence_track_kind_e::entity_enabled;
			track.value_type		   = sequence_value_type_e::boolean;
			capture_base_state_for_track(track, entity);
			track_idx = static_cast<u32>(_sequence.tracks.size());
			_sequence.tracks.push_back(std::move(track));
		}

		sequence_key_t key = {};
		key.time		   = snap_time(_cursor_time);
		key.ease		   = sequence_ease_e::step;

		if (!read_live_key_for_track(_sequence.tracks[track_idx], entity, key))
			return false;

		upsert_key_on_track(track_idx, key);
		commit_sequence_edit(previous, "Key Enabled");
		rebuild_rows();
		return true;
	}

	void editor_widget_sequencer_t::draw_viewport_debug(world_t& world, span_t<const entity_id_t> selected_entities) const
	{
		if (!_active || _active_sequence_guid == NULL_SID || _sequence.tracks.empty())
			return;

		world_debug_draw_t&	  debug_draw = world.get_debug_draw();
		const editor_theme_t& theme		 = editor_theme_t::get();
		const color_t		  sel_line	 = {theme.color_accent1.x, theme.color_accent1.y, theme.color_accent1.z, 0.95f};
		const color_t		  dim_line	 = {theme.color_accent1.x, theme.color_accent1.y, theme.color_accent1.z, 0.35f};
		const color_t		  key_col	 = {theme.color_accent2.x, theme.color_accent2.y, theme.color_accent2.z, 1.0f};
		const color_t		  cur_col	 = {theme.color_accent_green.x, theme.color_accent_green.y, theme.color_accent_green.z, 1.0f};

		for (const sequence_track_def_t& track : _sequence.tracks)
		{
			if (track.kind != sequence_track_kind_e::transform_pos || track.keys.size() < 2)
				continue;

			const entity_id_t entity = resolve_slot_entity(track.slot_index);

			if (entity == NULL_ENTITY_ID || !world.is_alive(entity))
				continue;

			bool is_selected = false;

			for (size_t s = 0; s < selected_entities.size; ++s)
			{
				if (selected_entities.data[s] == entity)
				{
					is_selected = true;
					break;
				}
			}

			const mat4x3_t parent_mat = world.calculate_entity_parent_abs_matrix(entity);
			const color_t  line_col	  = is_selected ? sel_line : dim_line;
			const f32	   thickness  = is_selected ? 2.5f : 1.5f;
			const f32	   marker_rad = is_selected ? 0.08f : 0.05f;
			const u32	   key_count  = static_cast<u32>(track.keys.size());

			for (size_t k = 0; k + 1 < track.keys.size(); ++k)
			{
				const sequence_key_t& k0 = track.keys[k];
				const sequence_key_t& k1 = track.keys[k + 1];
				const vec3f_t		  p0 = {k0.float_value.x, k0.float_value.y, k0.float_value.z};
				const vec3f_t		  p1 = {k1.float_value.x, k1.float_value.y, k1.float_value.z};

				const bool spline_seg = track.use_spline && k0.ease != sequence_ease_e::step && key_count > 2;
				const u32  steps	  = spline_seg ? 16u : (k0.ease == sequence_ease_e::step ? 1u : (k0.ease == sequence_ease_e::linear ? 1u : 12u));
				vec3f_t	   prev		  = parent_mat * p0;

				for (u32 step = 1; step <= steps; ++step)
				{
					const f32 t	  = static_cast<f32>(step) / static_cast<f32>(steps);
					vec3f_t	  loc = vec3f_t::zero;

					if (spline_seg)
					{
						bool		  stepped  = false;
						const f32	  sample_t = k0.time + (k1.time - k0.time) * t;
						const vec4f_t s		   = sequence_sample_vec4_spline(track.keys.data(), key_count, sample_t, stepped);
						loc					   = {s.x, s.y, s.z};
					}
					else
					{
						const f32 e = evaluate_sequence_ease(k0.ease, t);
						loc			= vec3f_t::lerp(p0, p1, e);
					}

					const vec3f_t cur = parent_mat * loc;
					debug_draw.draw_line(prev, cur, line_col, thickness, debug_draw_depth_e::depth_tested);
					prev = cur;
				}
			}

			for (const sequence_key_t& k : track.keys)
			{
				const vec3f_t wp	 = parent_mat * vec3f_t(k.float_value.x, k.float_value.y, k.float_value.z);
				const bool	  at_cur = math::abs(k.time - _cursor_time) <= SEQUENCER_KEY_TIME_EPS;
				const color_t col	 = at_cur ? cur_col : key_col;

				debug_draw.draw_line(wp - vec3f_t(marker_rad, 0.0f, 0.0f), wp + vec3f_t(marker_rad, 0.0f, 0.0f), col, thickness, debug_draw_depth_e::always_visible);
				debug_draw.draw_line(wp - vec3f_t(0.0f, marker_rad, 0.0f), wp + vec3f_t(0.0f, marker_rad, 0.0f), col, thickness, debug_draw_depth_e::always_visible);
				debug_draw.draw_line(wp - vec3f_t(0.0f, 0.0f, marker_rad), wp + vec3f_t(0.0f, 0.0f, marker_rad), col, thickness, debug_draw_depth_e::always_visible);
			}
		}
	}

	void editor_widget_sequencer_t::on_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (!self._active)
			return;

		// sync left track list vertical scroll with right dopesheet body
		ui::layout_tree_t& tree					 = ui.get_tree();
		tree.in(self._left_body).scroll_offset.y = tree.in(self._right_body).scroll_offset.y;

		if (self._active_sequence_guid == NULL_SID)
			return;

		if (!self._is_playing)
		{
			// keep skeletal animation clip poses active when an entity's own animator ticks in edit mode
			for (const sequence_track_def_t& track : self._sequence.tracks)
			{
				if (!track.muted && track.kind == sequence_track_kind_e::animation_clip && !track.keys.empty())
				{
					self.apply_preview_state();
					break;
				}
			}

			return;
		}

		const f32 prev_time = self._cursor_time;
		const f32 duration	= math::max(self._sequence.duration, 0.0f);
		f32		  next		= prev_time + dt_seconds;
		bool	  wrapped	= false;

		if (duration > 0.0f && next >= duration)
		{
			if (self._loop)
			{
				next	= math::fmodf(next, duration);
				wrapped = true;
			}
			else
			{
				next = duration;
				self.set_playing(false);
			}
		}

		if (self._is_playing)
			self.tick_preview_audio(prev_time, next, wrapped);

		self.set_cursor_time(next);
	}

	void editor_widget_sequencer_t::on_split_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self		  = *static_cast<editor_widget_sequencer_t*>(user_data);
		const ui::layout_out_t&	   body_out	  = self._ui->get_tree().out(self._body);
		const f32				   body_width = body_out.size.x;

		if (body_width <= 1.0f)
			return;

		self._split_ratio = math::clamp((pos.x - body_out.pos.x) / body_width, SEQUENCER_SPLIT_MIN_RATIO, SEQUENCER_SPLIT_MAX_RATIO);
		self.apply_split();
	}

	void editor_widget_sequencer_t::on_inspector_split_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self		  = *static_cast<editor_widget_sequencer_t*>(user_data);
		const ui::layout_out_t&	   body_out	  = self._ui->get_tree().out(self._body);
		const f32				   body_width = body_out.size.x;

		if (body_width <= 1.0f)
			return;

		const f32 max_insp			= math::min(SEQUENCER_INSPECTOR_SPLIT_MAX_RATIO, 0.78f - self._split_ratio);
		self._inspector_split_ratio = math::clamp((body_out.pos.x + body_width - pos.x) / body_width, SEQUENCER_INSPECTOR_SPLIT_MIN_RATIO, math::max(max_insp, SEQUENCER_INSPECTOR_SPLIT_MIN_RATIO));
		self.apply_split();
	}

	void editor_widget_sequencer_t::on_inspector_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->set_inspector_visible(toggled);
	}

	void editor_widget_sequencer_t::on_inspector_edit_begin(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._inspector_before_sequence = self._sequence;
	}

	void editor_widget_sequencer_t::on_inspector_cut_time_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_cuts.size() != 1 || self._selected_cuts[0] >= self._sequence.camera_cuts.size())
			return;

		self._sequence.camera_cuts[self._selected_cuts[0]].time = math::clamp(self._inspector_cut_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_cut_time_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_cuts.size() != 1 || self._selected_cuts[0] >= self._sequence.camera_cuts.size())
			return;

		self._sequence.camera_cuts[self._selected_cuts[0]].time = math::clamp(self._inspector_cut_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
		self.sort_and_remap_selection();
		self.commit_sequence_edit(self._inspector_before_sequence, "Move Camera Cut");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_cut_blend_dur_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_cuts.size() != 1 || self._selected_cuts[0] >= self._sequence.camera_cuts.size())
			return;

		self._sequence.camera_cuts[self._selected_cuts[0]].blend_duration = math::clamp(self._inspector_cut_blend_dur_value, 0.0f, 30.0f);
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_cut_blend_dur_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_cuts.size() != 1 || self._selected_cuts[0] >= self._sequence.camera_cuts.size())
			return;

		self._sequence.camera_cuts[self._selected_cuts[0]].blend_duration = math::clamp(self._inspector_cut_blend_dur_value, 0.0f, 30.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Camera Cut Blend Duration");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	u16 editor_widget_sequencer_t::on_inspector_cut_ease_selected(void* user_data)
	{
		const editor_widget_sequencer_t& self = *static_cast<const editor_widget_sequencer_t*>(user_data);

		if (self._selected_cuts.size() != 1 || self._selected_cuts[0] >= self._sequence.camera_cuts.size())
			return 0;

		return static_cast<u16>(self._sequence.camera_cuts[self._selected_cuts[0]].blend_ease);
	}

	void editor_widget_sequencer_t::on_inspector_cut_ease_pressed(u16 value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_cuts.size() != 1 || self._selected_cuts[0] >= self._sequence.camera_cuts.size())
			return;

		const sequence_def_t previous								  = self._sequence;
		self._sequence.camera_cuts[self._selected_cuts[0]].blend_ease = static_cast<sequence_ease_e>(value);
		self.commit_sequence_edit(previous, "Edit Camera Cut Blend Easing");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_event_name_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		sequence_event_t& ev  = self._sequence.events[self._selected_events[0]];
		const size_t	  len = math::min(std::strlen(self._inspector_event_name_buf), sizeof(ev.name) - 1);
		SFG_MEMSET(ev.name, 0, sizeof(ev.name));
		SFG_MEMCPY(ev.name, self._inspector_event_name_buf, len);
		ev.event_id = hashing_t::to_sid(static_cast<const char*>(ev.name));
		self.commit_sequence_edit(self._inspector_before_sequence, "Rename Sequence Event");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_event_time_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		self._sequence.events[self._selected_events[0]].time = math::clamp(self._inspector_event_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
	}

	void editor_widget_sequencer_t::on_inspector_event_time_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		self._sequence.events[self._selected_events[0]].time = math::clamp(self._inspector_event_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
		self.sort_and_remap_selection();
		self.commit_sequence_edit(self._inspector_before_sequence, "Move Sequence Event");
		self.refresh_inspector();
	}

	u16 editor_widget_sequencer_t::on_inspector_event_param_type_selected(void* user_data)
	{
		const editor_widget_sequencer_t& self = *static_cast<const editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return 0;

		return static_cast<u16>(self._sequence.events[self._selected_events[0]].param_type);
	}

	void editor_widget_sequencer_t::on_inspector_event_param_type_pressed(u16 value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		const sequence_def_t previous							   = self._sequence;
		self._sequence.events[self._selected_events[0]].param_type = static_cast<sequence_event_param_type_e>(value);
		self.commit_sequence_edit(previous, "Change Sequence Event Param Type");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_event_param_bool_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		self._sequence.events[self._selected_events[0]].param_bool = self._inspector_event_param_bool_value != 0;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Sequence Event Param");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_event_param_f32_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		self._sequence.events[self._selected_events[0]].param_f32 = self._inspector_event_param_f32_value;
	}

	void editor_widget_sequencer_t::on_inspector_event_param_f32_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		self._sequence.events[self._selected_events[0]].param_f32 = self._inspector_event_param_f32_value;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Sequence Event Param");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_event_param_u32_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		self._sequence.events[self._selected_events[0]].param_u32 = self._inspector_event_param_u32_value;
	}

	void editor_widget_sequencer_t::on_inspector_event_param_u32_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		self._sequence.events[self._selected_events[0]].param_u32 = self._inspector_event_param_u32_value;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Sequence Event Param");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_event_param_str_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_events.size() != 1 || self._selected_events[0] >= self._sequence.events.size())
			return;

		sequence_event_t& ev  = self._sequence.events[self._selected_events[0]];
		const size_t	  len = math::min(std::strlen(self._inspector_event_param_str_buf), sizeof(ev.param_string) - 1);
		SFG_MEMSET(ev.param_string, 0, sizeof(ev.param_string));
		SFG_MEMCPY(ev.param_string, self._inspector_event_param_str_buf, len);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Sequence Event Param");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_ref_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || self._sequence.tracks[sel.track_index].kind != sequence_track_kind_e::animation_clip || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key = self._sequence.tracks[sel.track_index].keys[sel.key_index];
		key.raw_value		= self._inspector_anim_resource_value;

		if (key.raw_value != NULL_RESOURCE_HANDLE && self.ensure_preview_resource_loaded(static_cast<sid_t>(key.raw_value), resource_type_e::animation))
		{
			if (const animation_runtime_t* anim = resource_manager_t::get().find_runtime<animation_runtime_t>(static_cast<resource_handle_t>(key.raw_value)))
			{
				const f32 speed	  = key.float_value.y > 0.01f ? key.float_value.y : 1.0f;
				const f32 trim_s  = static_cast<f32>(key.param_ms) * 0.001f;
				const f32 rem	  = anim->duration > trim_s ? (anim->duration - trim_s) : anim->duration;
				key.float_value.x = math::max(rem / speed, 0.05f);
			}
		}

		self.commit_sequence_edit(self._inspector_before_sequence, "Pick Sequence Animation");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_time_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].time = math::clamp(self._inspector_anim_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_anim_time_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		vector_t<sequence_key_t>& keys		 = self._sequence.tracks[sel.track_index].keys;
		const f32				  moved_time = math::clamp(self._inspector_anim_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
		const u64				  moved_raw	 = keys[sel.key_index].raw_value;
		keys[sel.key_index].time			 = moved_time;

		std::stable_sort(keys.begin(), keys.end(), [](const sequence_key_t& a, const sequence_key_t& b) { return a.time < b.time; });

		for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
		{
			if (keys[i].raw_value == moved_raw && math::abs(keys[i].time - moved_time) <= 0.0005f)
			{
				self._selected_keys[0].key_index = i;
				break;
			}
		}

		self.commit_sequence_edit(self._inspector_before_sequence, "Move Animation Clip");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_dur_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.x = math::clamp(self._inspector_anim_dur_value, 0.05f, 3600.0f);
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_anim_dur_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.x = math::clamp(self._inspector_anim_dur_value, 0.05f, 3600.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Animation Clip Duration");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_dur_reset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || self._sequence.tracks[sel.track_index].kind != sequence_track_kind_e::animation_clip || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key			= self._sequence.tracks[sel.track_index].keys[sel.key_index];
		f32				first_cycle = 0.0f;
		f32				loop_period = 0.0f;

		if (!self.get_anim_clip_cycle_durations(key, first_cycle, loop_period))
			return;

		const sequence_def_t previous = self._sequence;
		key.float_value.x			  = first_cycle;
		self.commit_sequence_edit(previous, "Reset Animation Clip Duration");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_speed_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.y = math::clamp(self._inspector_anim_speed_value, 0.05f, 10.0f);
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_anim_speed_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.y = math::clamp(self._inspector_anim_speed_value, 0.05f, 10.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Animation Clip Speed");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_blend_in_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.z = math::clamp(self._inspector_anim_blend_in_value, 0.0f, 10.0f);
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_anim_blend_in_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.z = math::clamp(self._inspector_anim_blend_in_value, 0.0f, 10.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Animation Clip Blend In");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_blend_out_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.w = math::clamp(self._inspector_anim_blend_out_value, 0.0f, 10.0f);
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_anim_blend_out_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.w = math::clamp(self._inspector_anim_blend_out_value, 0.0f, 10.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Animation Clip Blend Out");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_trim_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].param_ms = static_cast<u16>(math::clamp(math::round(self._inspector_anim_trim_value * 1000.0f), 0.0f, 65535.0f));
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_anim_trim_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].param_ms = static_cast<u16>(math::clamp(math::round(self._inspector_anim_trim_value * 1000.0f), 0.0f, 65535.0f));
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Animation Clip Start Trim");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_loop_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key = self._sequence.tracks[sel.track_index].keys[sel.key_index];

		if (self._inspector_anim_loop_value != 0)
			key.flags |= SEQUENCE_ANIM_CLIP_FLAG_LOOP;
		else
			key.flags &= ~SEQUENCE_ANIM_CLIP_FLAG_LOOP;

		self.commit_sequence_edit(self._inspector_before_sequence, "Toggle Animation Clip Loop");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_anim_inplace_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key = self._sequence.tracks[sel.track_index].keys[sel.key_index];

		if (self._inspector_anim_inplace_value != 0)
			key.flags |= SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE;
		else
			key.flags &= ~SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE;

		self.commit_sequence_edit(self._inspector_before_sequence, "Toggle Animation Clip In-Place");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_time_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].time = math::clamp(self._inspector_key_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_time_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		vector_t<sequence_key_t>& keys		 = self._sequence.tracks[sel.track_index].keys;
		const f32				  moved_time = math::clamp(self._inspector_key_time_value, 0.0f, math::max(self._sequence.duration, 0.0f));
		const u64				  moved_raw	 = keys[sel.key_index].raw_value;
		const vec4f_t			  moved_fv	 = keys[sel.key_index].float_value;
		keys[sel.key_index].time			 = moved_time;

		std::stable_sort(keys.begin(), keys.end(), [](const sequence_key_t& a, const sequence_key_t& b) { return a.time < b.time; });

		for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
		{
			if (keys[i].raw_value == moved_raw && math::abs(keys[i].time - moved_time) <= 0.0005f && math::abs(keys[i].float_value.x - moved_fv.x) <= 0.0005f)
			{
				self._selected_keys[0].key_index = i;
				break;
			}
		}

		self.commit_sequence_edit(self._inspector_before_sequence, "Move Keyframe");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	u16 editor_widget_sequencer_t::on_inspector_key_ease_selected(void* user_data)
	{
		const editor_widget_sequencer_t& self = *static_cast<const editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.empty())
			return 0;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return 0;

		return static_cast<u16>(self._sequence.tracks[sel.track_index].keys[sel.key_index].ease);
	}

	void editor_widget_sequencer_t::on_inspector_key_ease_pressed(u16 value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.empty())
			return;

		const sequence_def_t  previous = self._sequence;
		const sequence_ease_e ease	   = static_cast<sequence_ease_e>(value);

		for (const selected_key_t& sel : self._selected_keys)
		{
			if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
				self._sequence.tracks[sel.track_index].keys[sel.key_index].ease = ease;
		}

		self.commit_sequence_edit(previous, "Change Keyframe Easing");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_spline_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || self._sequence.tracks[sel.track_index].kind != sequence_track_kind_e::transform_pos)
			return;

		self._sequence.tracks[sel.track_index].use_spline = self._inspector_key_spline_value != 0;
		self.commit_sequence_edit(self._inspector_before_sequence, "Toggle Position Spline");
		self.rebuild_rows();
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_audio_dur_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.x = math::clamp(self._inspector_key_audio_dur_value, 0.05f, 3600.0f);
	}

	void editor_widget_sequencer_t::on_inspector_key_audio_dur_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.x = math::clamp(self._inspector_key_audio_dur_value, 0.05f, 3600.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Audio Clip Duration");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_audio_dur_reset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || self._sequence.tracks[sel.track_index].kind != sequence_track_kind_e::audio_trigger || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_track_def_t& track	  = self._sequence.tracks[sel.track_index];
		sequence_key_t&		  key	  = track.keys[sel.key_index];
		f32					  nat_dur = 0.0f;

		if (!self.get_audio_clip_natural_duration(track, key, nat_dur))
			return;

		const sequence_def_t previous = self._sequence;
		key.float_value.x			  = nat_dur;
		self.commit_sequence_edit(previous, "Reset Audio Clip Duration");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_audio_vol_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.y = math::clamp(self._inspector_key_audio_vol_value, 0.0f, 4.0f);
	}

	void editor_widget_sequencer_t::on_inspector_key_audio_vol_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.y = math::clamp(self._inspector_key_audio_vol_value, 0.0f, 4.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Audio Clip Volume");
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_audio_pitch_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.z = math::clamp(self._inspector_key_audio_pitch_value, 0.1f, 4.0f);
	}

	void editor_widget_sequencer_t::on_inspector_key_audio_pitch_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.z = math::clamp(self._inspector_key_audio_pitch_value, 0.1f, 4.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Audio Clip Pitch");
		self.refresh_inspector();
	}

	u16 editor_widget_sequencer_t::on_inspector_key_look_at_target_selected(void* user_data)
	{
		const editor_widget_sequencer_t& self = *static_cast<const editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return SEQUENCE_CAMERA_CUT_NONE_SLOT;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return SEQUENCE_CAMERA_CUT_NONE_SLOT;

		return static_cast<u16>(self._sequence.tracks[sel.track_index].keys[sel.key_index].raw_value);
	}

	void editor_widget_sequencer_t::on_inspector_key_look_at_target_pressed(u16 value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		const sequence_def_t previous										 = self._sequence;
		self._sequence.tracks[sel.track_index].keys[sel.key_index].raw_value = value;
		self.commit_sequence_edit(previous, "Set Look-At Target");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_look_at_weight_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.w = math::clamp(self._inspector_key_look_at_weight_value, 0.0f, 1.0f);
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_look_at_weight_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.w = math::clamp(self._inspector_key_look_at_weight_value, 0.0f, 1.0f);
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Look-At Weight");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	u16 editor_widget_sequencer_t::on_inspector_key_particle_action_selected(void* user_data)
	{
		const editor_widget_sequencer_t& self = *static_cast<const editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return static_cast<u16>(sequence_trigger_action_e::play);

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return static_cast<u16>(sequence_trigger_action_e::play);

		return static_cast<u16>(self._sequence.tracks[sel.track_index].keys[sel.key_index].flags);
	}

	void editor_widget_sequencer_t::on_inspector_key_particle_action_pressed(u16 value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		const sequence_def_t previous									 = self._sequence;
		self._sequence.tracks[sel.track_index].keys[sel.key_index].flags = static_cast<u8>(value);
		self.commit_sequence_edit(previous, "Change Particle Trigger Action");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_ref_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_track_def_t& track = self._sequence.tracks[sel.track_index];
		sequence_key_t&		  key	= track.keys[sel.key_index];
		key.raw_value				= self._inspector_key_resource_value;

		if (track.kind == sequence_track_kind_e::audio_trigger && key.raw_value != NULL_RESOURCE_HANDLE)
		{
			self.ensure_preview_resource_loaded(static_cast<sid_t>(key.raw_value), resource_type_e::audio);
			f32 nat_dur = 0.0f;

			if (self.get_audio_clip_natural_duration(track, key, nat_dur))
				key.float_value.x = nat_dur;
		}

		self.commit_sequence_edit(self._inspector_before_sequence, "Pick Sequence Resource");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_bool_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].raw_value = self._inspector_key_bool_value != 0 ? 1 : 0;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Bool");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_f32_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.x = self._inspector_key_f32_value;
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_f32_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value.x = self._inspector_key_f32_value;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Value");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_i32_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].raw_value = static_cast<u64>(static_cast<i64>(self._inspector_key_i32_value));
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_i32_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].raw_value = static_cast<u64>(static_cast<i64>(self._inspector_key_i32_value));
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Value");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_u32_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].raw_value = self._inspector_key_u32_value;
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_u32_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].raw_value = self._inspector_key_u32_value;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Value");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_vec2_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key = self._sequence.tracks[sel.track_index].keys[sel.key_index];
		key.float_value.x	= self._inspector_key_vec2_value.x;
		key.float_value.y	= self._inspector_key_vec2_value.y;
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_vec2_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key = self._sequence.tracks[sel.track_index].keys[sel.key_index];
		key.float_value.x	= self._inspector_key_vec2_value.x;
		key.float_value.y	= self._inspector_key_vec2_value.y;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Value");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_vec3_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key = self._sequence.tracks[sel.track_index].keys[sel.key_index];
		key.float_value.x	= self._inspector_key_vec3_value.x;
		key.float_value.y	= self._inspector_key_vec3_value.y;
		key.float_value.z	= self._inspector_key_vec3_value.z;
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_vec3_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		sequence_key_t& key = self._sequence.tracks[sel.track_index].keys[sel.key_index];
		key.float_value.x	= self._inspector_key_vec3_value.x;
		key.float_value.y	= self._inspector_key_vec3_value.y;
		key.float_value.z	= self._inspector_key_vec3_value.z;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Value");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_vec4_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value = self._inspector_key_vec4_value;
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_vec4_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value = self._inspector_key_vec4_value;
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Value");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_quat_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		const quat_t& q														   = self._inspector_key_quat_value;
		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value = {q.x, q.y, q.z, q.w};
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_quat_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		const quat_t& q														   = self._inspector_key_quat_value;
		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value = {q.x, q.y, q.z, q.w};
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Rotation");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_color_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value = self._inspector_key_color_value.to_vector();
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_key_color_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		self._sequence.tracks[sel.track_index].keys[sel.key_index].float_value = self._inspector_key_color_value.to_vector();
		self.commit_sequence_edit(self._inspector_before_sequence, "Edit Keyframe Color");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_key_set_live_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._selected_keys.size() != 1)
			return;

		const selected_key_t sel = self._selected_keys[0];

		if (sel.track_index >= self._sequence.tracks.size() || sel.key_index >= self._sequence.tracks[sel.track_index].keys.size())
			return;

		const sequence_track_def_t& track  = self._sequence.tracks[sel.track_index];
		const entity_id_t			target = self.resolve_slot_entity(track.slot_index);

		if (target == NULL_ENTITY_ID)
			return;

		const sequence_def_t previous = self._sequence;
		sequence_key_t&		 key	  = self._sequence.tracks[sel.track_index].keys[sel.key_index];

		if (self.read_live_key_for_track(track, target, key))
		{
			self.commit_sequence_edit(previous, "Update Keyframe Value");
			self.apply_preview_state();
			self.refresh_inspector();
		}
	}

	void editor_widget_sequencer_t::on_inspector_batch_begin(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._inspector_before_sequence = self._sequence;

		f32 min_t = 0.0f;
		f32 max_t = 0.0f;
		self.get_selection_time_bounds(min_t, max_t);
		self._inspector_batch_anchor_time = min_t;

		self._inspector_batch_key_times.resize(0);
		self._inspector_batch_key_times.reserve(self._selected_keys.size());

		for (const selected_key_t& sel : self._selected_keys)
		{
			const f32 t = (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size()) ? self._sequence.tracks[sel.track_index].keys[sel.key_index].time : 0.0f;
			self._inspector_batch_key_times.push_back(t);
		}

		self._inspector_batch_cut_times.resize(0);
		self._inspector_batch_cut_times.reserve(self._selected_cuts.size());

		for (u32 idx : self._selected_cuts)
			self._inspector_batch_cut_times.push_back(idx < self._sequence.camera_cuts.size() ? self._sequence.camera_cuts[idx].time : 0.0f);

		self._inspector_batch_event_times.resize(0);
		self._inspector_batch_event_times.reserve(self._selected_events.size());

		for (u32 idx : self._selected_events)
			self._inspector_batch_event_times.push_back(idx < self._sequence.events.size() ? self._sequence.events[idx].time : 0.0f);
	}

	void editor_widget_sequencer_t::on_inspector_batch_scale_edited(void* user_data)
	{
		editor_widget_sequencer_t& self	  = *static_cast<editor_widget_sequencer_t*>(user_data);
		const f32				   factor = math::clamp(self._inspector_batch_scale_value, 0.05f, 20.0f);
		const f32				   anchor = self._inspector_batch_anchor_time;

		for (size_t i = 0; i < self._selected_keys.size() && i < self._inspector_batch_key_times.size(); ++i)
		{
			const selected_key_t& sel = self._selected_keys[i];

			if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
				self._sequence.tracks[sel.track_index].keys[sel.key_index].time = self.snap_time(math::max(anchor + (self._inspector_batch_key_times[i] - anchor) * factor, 0.0f));
		}

		for (size_t i = 0; i < self._selected_cuts.size() && i < self._inspector_batch_cut_times.size(); ++i)
		{
			const u32 idx = self._selected_cuts[i];

			if (idx < self._sequence.camera_cuts.size())
				self._sequence.camera_cuts[idx].time = self.snap_time(math::max(anchor + (self._inspector_batch_cut_times[i] - anchor) * factor, 0.0f));
		}

		for (size_t i = 0; i < self._selected_events.size() && i < self._inspector_batch_event_times.size(); ++i)
		{
			const u32 idx = self._selected_events[i];

			if (idx < self._sequence.events.size())
				self._sequence.events[idx].time = self.snap_time(math::max(anchor + (self._inspector_batch_event_times[i] - anchor) * factor, 0.0f));
		}

		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_batch_scale_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		on_inspector_batch_scale_edited(user_data);
		self.sort_and_remap_selection();
		self.commit_sequence_edit(self._inspector_before_sequence, "Time-Scale Selection");
		self._inspector_batch_scale_value = 1.0f;
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_batch_shift_edited(void* user_data)
	{
		editor_widget_sequencer_t& self	 = *static_cast<editor_widget_sequencer_t*>(user_data);
		const f32				   shift = self._inspector_batch_shift_value;

		for (size_t i = 0; i < self._selected_keys.size() && i < self._inspector_batch_key_times.size(); ++i)
		{
			const selected_key_t& sel = self._selected_keys[i];

			if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
				self._sequence.tracks[sel.track_index].keys[sel.key_index].time = self.snap_time(math::max(self._inspector_batch_key_times[i] + shift, 0.0f));
		}

		for (size_t i = 0; i < self._selected_cuts.size() && i < self._inspector_batch_cut_times.size(); ++i)
		{
			const u32 idx = self._selected_cuts[i];

			if (idx < self._sequence.camera_cuts.size())
				self._sequence.camera_cuts[idx].time = self.snap_time(math::max(self._inspector_batch_cut_times[i] + shift, 0.0f));
		}

		for (size_t i = 0; i < self._selected_events.size() && i < self._inspector_batch_event_times.size(); ++i)
		{
			const u32 idx = self._selected_events[i];

			if (idx < self._sequence.events.size())
				self._sequence.events[idx].time = self.snap_time(math::max(self._inspector_batch_event_times[i] + shift, 0.0f));
		}

		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_inspector_batch_shift_submitted(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		on_inspector_batch_shift_edited(user_data);
		self.sort_and_remap_selection();
		self.commit_sequence_edit(self._inspector_before_sequence, "Shift Selection");
		self._inspector_batch_shift_value = 0.0f;
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_inspector_batch_reverse_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self	 = *static_cast<editor_widget_sequencer_t*>(user_data);
		f32						   min_t = 0.0f;
		f32						   max_t = 0.0f;

		if (!self.get_selection_time_bounds(min_t, max_t) || max_t - min_t <= 0.0005f)
			return;

		const sequence_def_t previous = self._sequence;

		for (const selected_key_t& sel : self._selected_keys)
		{
			if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
			{
				f32& t = self._sequence.tracks[sel.track_index].keys[sel.key_index].time;
				t	   = self.snap_time(math::max(min_t + (max_t - t), 0.0f));
			}
		}

		for (u32 idx : self._selected_cuts)
		{
			if (idx < self._sequence.camera_cuts.size())
			{
				f32& t = self._sequence.camera_cuts[idx].time;
				t	   = self.snap_time(math::max(min_t + (max_t - t), 0.0f));
			}
		}

		for (u32 idx : self._selected_events)
		{
			if (idx < self._sequence.events.size())
			{
				f32& t = self._sequence.events[idx].time;
				t	   = self.snap_time(math::max(min_t + (max_t - t), 0.0f));
			}
		}

		self.sort_and_remap_selection();
		self.commit_sequence_edit(previous, "Reverse Selection Timing");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_search_edited(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._ui != nullptr && self._search_clear_btn != NULL_WIDGET)
			self._ui->get_tree().set_visible(self._search_clear_btn, !self._search_filter.empty());

		self.rebuild_rows();
	}

	void editor_widget_sequencer_t::on_search_clear_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._search_filter.clear();
		self._search_input.refresh_field_data();

		if (self._ui != nullptr && self._search_clear_btn != NULL_WIDGET)
			self._ui->get_tree().set_visible(self._search_clear_btn, false);

		self.rebuild_rows();
	}

	void editor_widget_sequencer_t::on_command_event(editor_command_system_t& system, const editor_command_t& command, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (command.type == editor_command_type_e::sequence_edit && !self._ignore_next_command_reload && self._active_sequence_guid != NULL_SID)
		{
			self.load_sequence_from_asset(self._active_sequence_guid);
			++self._visual_revision;
			self.rebuild_rows();
			self.apply_preview_state();
			self.update_timecode_label();
			self.refresh_inspector();
			return;
		}

		if (command.entity_generation && self._active)
			self.refresh_players();
	}

	void editor_widget_sequencer_t::on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._active_sequence_guid == NULL_SID)
			return;

		for (size_t i = 0; i < asset_ids.size; ++i)
		{
			if (asset_ids.data[i] != self._active_sequence_guid)
				continue;

			if (action == editor_asset_action_e::deleted)
			{
				self.refresh_players();
				return;
			}
		}
	}

	u16 editor_widget_sequencer_t::on_player_selected(void* user_data)
	{
		const editor_widget_sequencer_t& self = *static_cast<const editor_widget_sequencer_t*>(user_data);
		return self._player_options.empty() ? UINT16_MAX : static_cast<u16>(self._selected_player_index);
	}

	void editor_widget_sequencer_t::on_player_pressed(u16 value, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->select_player(value);
	}

	const char* editor_widget_sequencer_t::on_player_build_title(u64 value, void* user_data)
	{
		const editor_widget_sequencer_t& self = *static_cast<const editor_widget_sequencer_t*>(user_data);

		if (value < self._player_options.size())
			return self._player_options[value].label.c_str();

		return "No Sequence";
	}

	void editor_widget_sequencer_t::on_player_dropdown_open(editor_dropdown_t& dropdown, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->refresh_players();
	}

	void editor_widget_sequencer_t::on_new_sequence_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_sequencer_t*>(user_data)->create_new_sequence_and_player();
	}

	void editor_widget_sequencer_t::on_add_selected_entity_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._active_sequence_guid == NULL_SID || self._edit_world.is_null())
			return;

		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(self._edit_world);

		if (editor_world == nullptr)
			return;

		const span_t<const entity_id_t> selected = editor_world->get_edit_context().get_selected_entities();

		if (selected.size == 0)
			return;

		const sequence_def_t previous = self._sequence;
		bool				 modified = false;

		for (size_t i = 0; i < selected.size; ++i)
			self.ensure_slot_for_entity(selected.data[i], modified);

		if (modified)
		{
			self.commit_sequence_edit(previous, "Add Entity To Sequence");
			self.rebuild_rows();
		}
	}

	void editor_widget_sequencer_t::on_jump_start_clicked(bool toggled, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self.set_playing(false);
		self.set_cursor_time(0.0f);
	}

	void editor_widget_sequencer_t::on_prev_key_clicked(bool toggled, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->jump_to_adjacent_key(false);
	}

	void editor_widget_sequencer_t::on_play_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->set_playing(toggled);
	}

	void editor_widget_sequencer_t::on_next_key_clicked(bool toggled, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->jump_to_adjacent_key(true);
	}

	void editor_widget_sequencer_t::on_loop_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->_loop = toggled;
	}

	void editor_widget_sequencer_t::on_snap_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->_snap = toggled;
	}

	void editor_widget_sequencer_t::on_auto_key_toggled(bool toggled, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->_auto_key = toggled;
	}

	void editor_widget_sequencer_t::on_pilot_cam_toggled(bool toggled, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._pilot_camera				= toggled;
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_zoom_in_clicked(bool toggled, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._pixels_per_second			= math::clamp(self._pixels_per_second * 1.25f, SEQUENCER_MIN_PIXELS_PER_SEC, SEQUENCER_MAX_PIXELS_PER_SEC);
		self.update_timeline_content_width();
	}

	void editor_widget_sequencer_t::on_zoom_out_clicked(bool toggled, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._pixels_per_second			= math::clamp(self._pixels_per_second * 0.8f, SEQUENCER_MIN_PIXELS_PER_SEC, SEQUENCER_MAX_PIXELS_PER_SEC);
		self.update_timeline_content_width();
	}

	void editor_widget_sequencer_t::on_duration_label_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._active_sequence_guid == NULL_SID || self._ui == nullptr)
			return;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*self._ui);

		if (popup == nullptr)
			return;

		char buf[16] = {};
		std::snprintf(buf, sizeof(buf), "%.2f", self._sequence.duration);

		popup->request_input_popup({
			.submitted	 = on_duration_submitted,
			.user_data	 = &self,
			.text		 = buf,
			.placeholder = "Duration (s)",
			.pos		 = pos,
			.width		 = 140.0f,
		});
	}

	void editor_widget_sequencer_t::on_fps_label_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._active_sequence_guid == NULL_SID || self._ui == nullptr)
			return;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*self._ui);

		if (popup == nullptr)
			return;

		char buf[16] = {};
		std::snprintf(buf, sizeof(buf), "%.0f", self._sequence.fps);

		popup->request_input_popup({
			.submitted	 = on_fps_submitted,
			.user_data	 = &self,
			.text		 = buf,
			.placeholder = "FPS",
			.pos		 = pos,
			.width		 = 120.0f,
		});
	}

	void editor_widget_sequencer_t::on_duration_submitted(const char* value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (value == nullptr || value[0] == '\0' || self._active_sequence_guid == NULL_SID)
			return;

		char*	  end	 = nullptr;
		const f32 parsed = std::strtof(value, &end);

		if (end == value)
			return;

		const sequence_def_t previous = self._sequence;
		self._sequence.duration		  = math::clamp(parsed, 0.1f, 3600.0f);
		self._cursor_time			  = math::clamp(self._cursor_time, 0.0f, self._sequence.duration);
		self.commit_sequence_edit(previous, "Edit Sequence Duration");
		self.update_timeline_content_width();
		self.update_timecode_label();
	}

	void editor_widget_sequencer_t::on_fps_submitted(const char* value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (value == nullptr || value[0] == '\0' || self._active_sequence_guid == NULL_SID)
			return;

		char*	  end	 = nullptr;
		const f32 parsed = std::strtof(value, &end);

		if (end == value)
			return;

		const sequence_def_t previous = self._sequence;
		self._sequence.fps			  = math::clamp(parsed, 1.0f, 240.0f);
		self.commit_sequence_edit(previous, "Edit Sequence FPS");
		self.update_timecode_label();
	}
}
