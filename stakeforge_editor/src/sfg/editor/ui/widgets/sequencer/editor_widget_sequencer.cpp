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
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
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
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define SEQUENCER_TOOLBAR_HEIGHT	   34.0f
#define SEQUENCER_RULER_HEIGHT		   26.0f
#define SEQUENCER_ROW_HEIGHT		   22.0f
#define SEQUENCER_TIMELINE_PADDING	   14.0f
#define SEQUENCER_MIN_PIXELS_PER_SEC   24.0f
#define SEQUENCER_MAX_PIXELS_PER_SEC   600.0f
#define SEQUENCER_KEY_TIME_EPS		   0.005f
#define SEQUENCER_SPLIT_MIN_RATIO	   0.16f
#define SEQUENCER_SPLIT_MAX_RATIO	   0.52f
#define SEQUENCER_SPLIT_THICKNESS_MULT 2.0f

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
		tb_in.size_value	   = {1.0f, SEQUENCER_TOOLBAR_HEIGHT};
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
		center_g_in.child_spacing	 = 4.0f;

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
								   .tooltip		   = "Pilot Sequence Camera",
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
		lh_in.size_value	   = {1.0f, SEQUENCER_RULER_HEIGHT};
		lh_in.flow			   = ui::flow_e::row;
		lh_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_rect(_left_header, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light});

		const ui::widget_id_t left_header_label = ui.allocate_widget();
		tree.attach(_left_header, left_header_label);
		tree.in(left_header_label).pos_mode_y  = ui::pos_mode_e::relative_in_parent;
		tree.in(left_header_label).pos_value.y = 0.5f;
		tree.in(left_header_label).anchor_y	   = ui::anchor_e::center;
		ui.set_widget_text(left_header_label, "Tracks (Drag entities here)");
		paint.set_text(left_header_label,
					   ui.widget_text(left_header_label),
					   ui.widget_text_len(left_header_label),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text1,
						   .point_size	= theme.text_small_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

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
		ui.get_input().set_listener(_left_body, {.on_key = on_timeline_key, .on_wheel = on_timeline_wheel, .user_data = this});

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
		ruler_in.size_value	 = {1.0f, SEQUENCER_RULER_HEIGHT};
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
		ui.get_input().set_listener(_right_body, {.on_key = on_timeline_key, .on_wheel = on_timeline_wheel, .user_data = this});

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

		// playhead vertical overlay sits cleanly above track lanes
		_playhead_overlay = ui.allocate_widget();
		ui.set_widget_debug_name(_playhead_overlay, "sequencer_playhead_overlay");
		tree.attach(_right_body, _playhead_overlay);
		tree.draw_order(_playhead_overlay) = tree.draw_order(_right_body) + 2;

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

		_command_listener	   = editor_command_system_t::get().add_listener(on_command_event, this);
		_asset_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);
		editor_payload_controller_t::get().register_listener(on_payload_drop, nullptr, nullptr, this);
		ui.set_pre_layout_tick(_root, on_tick, this);

		update_timecode_label();
		apply_split();
	}

	void editor_widget_sequencer_t::uninit()
	{
		restore_base_state();
		close_context_menu();

		editor_payload_controller_t::get().unregister_listener(this);

		if (_ui != nullptr)
			_ui->clear_pre_layout_tick(_root);

		editor_command_system_t::get().remove_listener(_command_listener);
		_command_listener = {};

		editor_asset_manager_t::get().get_operations().remove_action_listener(_asset_action_listener);
		_asset_action_listener = {};

		clear_rows();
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

		_ui						 = nullptr;
		_root					 = NULL_WIDGET;
		_edit_world				 = {};
		_active_player_entity	 = NULL_ENTITY_ID;
		_active_sequence_guid	 = NULL_SID;
		_active					 = false;
		_scrubbing				 = false;
		_dragging_duration		 = false;
		_hovering_duration_notch = false;
	}

	void editor_widget_sequencer_t::set_edit_world(editor_world_handle_t world)
	{
		if (_edit_world == world)
			return;

		restore_base_state();
		set_playing(false);

		_edit_world			  = world;
		_active_player_entity = NULL_ENTITY_ID;
		_active_sequence_guid = NULL_SID;
		_sequence			  = {};
		_selected_keys.resize(0);
		_slot_expanded.resize(0);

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
			_selected_keys.resize(0);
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
			restore_base_state();

		_selected_player_index = player_option_index;
		_active_player_entity  = opt.entity;
		_active_sequence_guid  = opt.sequence_guid;

		if (changed)
		{
			_cursor_time = 0.0f;
			_selected_keys.resize(0);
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

		if (_slot_expanded.size() != _sequence.slots.size())
			_slot_expanded.resize(_sequence.slots.size(), 1);

		update_timeline_content_width();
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
		case sequence_track_kind_e::transform_rot: {
			const quat_t rot  = world->get_entity_rot_local(entity);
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
			world->get_sequence_controller().set_editor_camera_override(NULL_ENTITY_ID);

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

		entity_id_t active_camera = NULL_ENTITY_ID;
		world->get_sequence_controller().evaluate_def_at_time(_active_player_entity, _sequence, _cursor_time, &active_camera);
		update_pilot_camera_override(active_camera);
	}

	void editor_widget_sequencer_t::update_pilot_camera_override(entity_id_t active_camera)
	{
		world_t* world = get_world();

		if (world == nullptr)
			return;

		if (!_active || !_pilot_camera)
		{
			world->get_sequence_controller().set_editor_camera_override(NULL_ENTITY_ID);
			return;
		}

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

	void editor_widget_sequencer_t::set_cursor_time(f32 time)
	{
		const f32 max_dur = math::max(_sequence.duration, 0.0f);
		_cursor_time	  = math::clamp(time, 0.0f, max_dur);
		++_visual_revision;
		update_timecode_label();
		apply_preview_state();
	}

	void editor_widget_sequencer_t::set_playing(bool playing)
	{
		_is_playing = playing;

		if (_ui != nullptr)
			_play_button.set_toggled(_is_playing);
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

		_split_ratio								= math::clamp(_split_ratio, SEQUENCER_SPLIT_MIN_RATIO, SEQUENCER_SPLIT_MAX_RATIO);
		_ui->get_tree().in(_left_pane).size_value.x = _split_ratio;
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

			for (size_t k = 0; k + 1 < track.keys.size(); ++k)
			{
				const sequence_key_t& k0 = track.keys[k];
				const sequence_key_t& k1 = track.keys[k + 1];
				const vec3f_t		  p0 = {k0.float_value.x, k0.float_value.y, k0.float_value.z};
				const vec3f_t		  p1 = {k1.float_value.x, k1.float_value.y, k1.float_value.z};

				const u32 steps = k0.ease == sequence_ease_e::step ? 1u : (k0.ease == sequence_ease_e::linear ? 1u : 12u);
				vec3f_t	  prev	= parent_mat * p0;

				for (u32 step = 1; step <= steps; ++step)
				{
					const f32	  t	  = static_cast<f32>(step) / static_cast<f32>(steps);
					const f32	  e	  = evaluate_sequence_ease(k0.ease, t);
					const vec3f_t loc = vec3f_t::lerp(p0, p1, e);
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

		if (!self._is_playing || self._active_sequence_guid == NULL_SID)
			return;

		const f32 duration = math::max(self._sequence.duration, 0.0f);
		f32		  next	   = self._cursor_time + dt_seconds;

		if (duration > 0.0f && next >= duration)
		{
			if (self._loop)
				next = math::fmodf(next, duration);
			else
			{
				next = duration;
				self.set_playing(false);
			}
		}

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
