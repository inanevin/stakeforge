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
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_string.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
#define SEQUENCER_KEY_MATCH_EPS		 0.005f
#define SEQUENCER_ADD_TRACK_CMD_BASE 1000
#define SEQUENCER_ADD_TRANSFORM_ALL	 999
#define SEQUENCER_SLOT_BIND_SELECTED 997
#define SEQUENCER_SLOT_CLEAR_BINDING 998

	namespace
	{
		string_t build_track_display_name(const sequence_track_def_t& track)
		{
			switch (track.kind)
			{
			case sequence_track_kind_e::transform_pos:
				return track.use_spline ? "Transform > Position (Spline)" : "Transform > Position";
			case sequence_track_kind_e::transform_rot:
				return "Transform > Rotation";
			case sequence_track_kind_e::transform_scale:
				return "Transform > Scale";
			case sequence_track_kind_e::entity_enabled:
				return "Entity > Enabled";
			case sequence_track_kind_e::audio_trigger:
				return "Audio > Trigger";
			case sequence_track_kind_e::particle_trigger:
				return "Particle > Trigger";
			case sequence_track_kind_e::look_at:
				return "Transform > Look-At";
			case sequence_track_kind_e::animation_clip:
				return "Animation > Clips";
			case sequence_track_kind_e::reflected_property: {
				const reflection_registry_t& registry = reflection_registry_t::get();
				const reflected_type_t*		 type	  = registry.find_type(track.component_type_id);

				if (type == nullptr)
					return "Property";

				string_t				label		 = type->display_name != nullptr ? type->display_name : type->name;
				const reflected_type_t* current_type = type;

				for (u8 depth = 0; depth < track.field_path_depth && current_type != nullptr; ++depth)
				{
					const reflected_field_t* matched = nullptr;

					for (u32 i = current_type->fields.start; i < current_type->fields.end; ++i)
					{
						const reflected_field_t* f = registry.get_field(i);

						if (f != nullptr && f->field_identifier == track.field_path[depth])
						{
							matched = f;
							break;
						}
					}

					if (matched == nullptr)
						break;

					label += " > ";
					label += matched->display_name != nullptr ? matched->display_name : matched->name;

					if (depth + 1 < track.field_path_depth && matched->value_type == reflected_value_type_e::object)
						current_type = registry.find_type(matched->sub_type_id);
					else
						current_type = nullptr;
				}

				return label;
			}
			default:
				return "Track";
			}
		}

		void collect_component_fields_recursive(const reflected_type_t&				   type,
												sid_t								   component_type_id,
												const char*							   prefix,
												const sid_t*						   parent_path,
												u8									   depth,
												frame_vector_t<sid_t>&				   out_comp_ids,
												frame_vector_t<sid_t>&				   out_res_subtypes,
												frame_vector_t<frame_string_t<char>>&  out_labels,
												frame_vector_t<u8>&					   out_depths,
												frame_vector_t<sequence_value_type_e>& out_types,
												frame_vector_t<sid_t>&				   out_flat_paths)
		{
			if (depth >= SEQUENCE_MAX_FIELD_PATH_DEPTH)
				return;

			const reflection_registry_t& registry = reflection_registry_t::get();

			for (u32 i = type.fields.start; i < type.fields.end; ++i)
			{
				const reflected_field_t* field = registry.get_field(i);

				if (field == nullptr || field->flags.is_set(reflected_field_flag_no_ui))
					continue;

				sid_t path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};

				for (u8 d = 0; d < depth; ++d)
					path[d] = parent_path[d];

				path[depth] = field->field_identifier;

				const char*			 field_label = field->display_name != nullptr ? field->display_name : field->name;
				frame_string_t<char> full_label	 = prefix;

				if (!full_label.empty())
					full_label += " > ";

				full_label += field_label;

				const sequence_value_type_e mapped = sequence_field_type(*field);

				if (mapped != sequence_value_type_e::invalid)
				{
					out_comp_ids.push_back(component_type_id);
					out_res_subtypes.push_back(mapped == sequence_value_type_e::resource_handle ? field->sub_type_id : NULL_SID);
					out_labels.push_back(std::move(full_label));
					out_depths.push_back(static_cast<u8>(depth + 1));
					out_types.push_back(mapped);

					for (u8 d = 0; d < SEQUENCE_MAX_FIELD_PATH_DEPTH; ++d)
						out_flat_paths.push_back(path[d]);

					continue;
				}

				if (field->value_type == reflected_value_type_e::object && depth + 1 < SEQUENCE_MAX_FIELD_PATH_DEPTH)
				{
					const reflected_type_t* nested = registry.find_type(field->sub_type_id);

					if (nested != nullptr)
						collect_component_fields_recursive(*nested, component_type_id, full_label.c_str(), path, static_cast<u8>(depth + 1), out_comp_ids, out_res_subtypes, out_labels, out_depths, out_types, out_flat_paths);
				}
			}
		}
	}

	void editor_widget_sequencer_t::clear_rows()
	{
		if (_ui != nullptr)
		{
			editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui);

			for (const row_t& row : _rows)
			{
				if (tc != nullptr)
				{
					if (row.solo_btn != NULL_WIDGET)
						tc->clear_tooltip(row.solo_btn);

					if (row.mute_btn != NULL_WIDGET)
						tc->clear_tooltip(row.mute_btn);
				}

				if (row.left_root != NULL_WIDGET)
					_ui->deallocate_widget(row.left_root);

				if (row.right_root != NULL_WIDGET)
					_ui->deallocate_widget(row.right_root);
			}
		}

		_rows.resize(0);
	}

	void editor_widget_sequencer_t::rebuild_rows()
	{
		clear_rows();

		if (_ui == nullptr || _controller == nullptr)
			return;

		const bool has_sequence = _controller->get_active_sequence_guid() != NULL_SID;
		_ui->get_tree().set_visible(_empty_label, !has_sequence);

		if (!has_sequence)
			return;

		const sequence_def_t& sequence = _controller->get_sequence();

		if (_slot_expanded.size() < sequence.slots.size())
			_slot_expanded.resize(sequence.slots.size(), 1);

		const bool	 has_filter	 = !_search_filter.empty();
		const char*	 filter_str	 = _search_filter.c_str();
		const size_t filter_size = _search_filter.size();

		// reserve full size upfront so row_t pointers stored in paint/input user_data remain stable
		const size_t max_rows = 2 + sequence.slots.size() + sequence.tracks.size();
		_rows.reserve(max_rows);

		bool alt = false;

		// sequence-level Camera Cuts row
		bool show_camera_cuts = !has_filter || string_util::contains_case_insensitive("Camera Cuts", 11, filter_str, filter_size);

		if (!show_camera_cuts)
		{
			for (const sequence_camera_cut_t& cut : sequence.camera_cuts)
			{
				const char* cam_name = cut.slot_index < sequence.slots.size() ? sequence.slots[cut.slot_index].name : "Gameplay Cam";

				if (string_util::contains_case_insensitive(cam_name, std::strlen(cam_name), filter_str, filter_size))
				{
					show_camera_cuts = true;
					break;
				}
			}
		}

		if (show_camera_cuts)
		{
			_rows.push_back({
				.owner	   = this,
				.row_index = static_cast<u32>(_rows.size()),
				.kind	   = row_kind_e::camera_cuts,
				.is_alt	   = alt,
			});

			alt = !alt;
		}

		// sequence-level Events row
		bool show_events = !has_filter || string_util::contains_case_insensitive("Events", 6, filter_str, filter_size);

		if (!show_events)
		{
			for (const sequence_event_t& ev : sequence.events)
			{
				if (string_util::contains_case_insensitive(ev.name, std::strlen(ev.name), filter_str, filter_size))
				{
					show_events = true;
					break;
				}
			}
		}

		if (show_events)
		{
			_rows.push_back({
				.owner	   = this,
				.row_index = static_cast<u32>(_rows.size()),
				.kind	   = row_kind_e::events,
				.is_alt	   = alt,
			});

			alt = !alt;
		}

		for (u16 slot_idx = 0; slot_idx < static_cast<u16>(sequence.slots.size()); ++slot_idx)
		{
			const char* slot_name	   = sequence.slots[slot_idx].name[0] != '\0' ? sequence.slots[slot_idx].name : "Slot";
			const bool	slot_matches   = !has_filter || string_util::contains_case_insensitive(slot_name, std::strlen(slot_name), filter_str, filter_size);
			bool		any_track_hits = false;

			if (has_filter && !slot_matches)
			{
				for (u32 track_idx = 0; track_idx < static_cast<u32>(sequence.tracks.size()); ++track_idx)
				{
					if (sequence.tracks[track_idx].slot_index != slot_idx)
						continue;

					const string_t trk_name = build_track_display_name(sequence.tracks[track_idx]);

					if (string_util::contains_case_insensitive(trk_name.c_str(), trk_name.size(), filter_str, filter_size))
					{
						any_track_hits = true;
						break;
					}
				}

				if (!any_track_hits)
					continue;
			}

			_rows.push_back({
				.owner		= this,
				.row_index	= static_cast<u32>(_rows.size()),
				.slot_index = slot_idx,
				.kind		= row_kind_e::slot_header,
				.is_alt		= false,
			});

			if (!has_filter && _slot_expanded[slot_idx] == 0)
				continue;

			for (u32 track_idx = 0; track_idx < static_cast<u32>(sequence.tracks.size()); ++track_idx)
			{
				if (sequence.tracks[track_idx].slot_index != slot_idx)
					continue;

				if (has_filter && !slot_matches)
				{
					const string_t trk_name = build_track_display_name(sequence.tracks[track_idx]);

					if (!string_util::contains_case_insensitive(trk_name.c_str(), trk_name.size(), filter_str, filter_size))
						continue;
				}

				_rows.push_back({
					.owner		 = this,
					.row_index	 = static_cast<u32>(_rows.size()),
					.track_index = track_idx,
					.slot_index	 = slot_idx,
					.kind		 = row_kind_e::track,
					.is_alt		 = alt,
				});

				alt = !alt;
			}
		}

		for (row_t& row : _rows)
			create_row_widgets(row);

		update_timeline_content_width();
	}

	void editor_widget_sequencer_t::create_row_widgets(row_t& row)
	{
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		// left row widget
		row.left_root = _ui->allocate_widget();
		tree.attach(_left_body, row.left_root);
		tree.draw_order(row.left_root) = tree.draw_order(_left_body) + 1;

		ui::layout_in_t& l_in = tree.in(row.left_root);
		l_in.flags |= ui::wf_input | ui::wf_focusable;
		l_in.size_mode_x   = ui::axis_mode_e::parent_relative;
		l_in.size_mode_y   = ui::axis_mode_e::fixed;
		l_in.size_value	   = {1.0f, theme.item_height};
		l_in.flow		   = ui::flow_e::row;
		l_in.child_spacing = theme.item_spacing * 0.5f;
		l_in.child_margins = {0.0f, theme.margin_horizontal, 0.0f, row.kind == row_kind_e::track ? theme.margin_horizontal + theme.indent_horizontal * 2.0f : theme.margin_horizontal};

		if (row.kind == row_kind_e::slot_header)
		{
			paint.set_rect(row.left_root,
						   {
							   .fill_color_a	  = theme.color_fold_header_a,
							   .fill_color_b	  = theme.color_fold_header_a,
							   .outline_color	  = theme.color_divider_dark,
							   .outline_thickness = theme.outline_thickness,
						   });
			paint.set_hover_color(row.left_root, theme.color_fold_header_hover);
			paint.set_press_color(row.left_root, theme.color_panel);
		}
		else
		{
			editor_misc_widgets_t::set_tree_row_background(*_ui, row.left_root, row.is_alt ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even);
		}

		_ui->get_input().set_listener(row.left_root,
									  {
										  .on_click	 = on_row_left_click,
										  .on_key	 = on_row_key,
										  .on_wheel	 = on_left_row_wheel,
										  .user_data = &row,
									  });

		// fold chevron on slot headers
		if (row.kind == row_kind_e::slot_header)
		{
			row.fold_icon = _ui->allocate_widget();
			tree.attach(row.left_root, row.fold_icon);
			tree.draw_order(row.fold_icon) = tree.draw_order(row.left_root) + 1;

			ui::layout_in_t& f_in = tree.in(row.fold_icon);
			f_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			f_in.pos_value.y	  = 0.5f;
			f_in.anchor_y		  = ui::anchor_e::center;
			f_in.size_mode_x	  = ui::axis_mode_e::fixed;
			f_in.size_mode_y	  = ui::axis_mode_e::fixed;
			f_in.size_value		  = {theme.item_height, theme.item_height};

			const ui::widget_id_t fold_icon_text = _ui->allocate_widget();
			tree.attach(row.fold_icon, fold_icon_text);
			tree.draw_order(fold_icon_text) = tree.draw_order(row.left_root) + 1;

			ui::layout_in_t& ft_in = tree.in(fold_icon_text);
			ft_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
			ft_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
			ft_in.pos_value		   = {0.5f, 0.5f};
			ft_in.anchor_x		   = ui::anchor_e::center;
			ft_in.anchor_y		   = ui::anchor_e::center;
			ft_in.size_mode_x	   = ui::axis_mode_e::fixed;
			ft_in.size_mode_y	   = ui::axis_mode_e::fixed;

			editor_misc_widgets_t::set_tree_fold_icon(*_ui, fold_icon_text, true, _slot_expanded[row.slot_index] != 0, theme.color_fold_icon);
		}

		// label
		const ui::widget_id_t label = _ui->allocate_widget();
		tree.attach(row.left_root, label);
		tree.draw_order(label) = tree.draw_order(row.left_root) + 1;

		ui::layout_in_t& lbl_in = tree.in(label);
		lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		lbl_in.pos_value.y		= 0.5f;
		lbl_in.anchor_y			= ui::anchor_e::center;
		lbl_in.size_mode_x		= ui::axis_mode_e::fill;
		lbl_in.size_mode_y		= ui::axis_mode_e::fixed;

		string_t row_text	= {};
		vec4f_t	 text_color = theme.color_text0;

		if (row.kind == row_kind_e::camera_cuts)
		{
			row_text   = "Camera Cuts";
			text_color = theme.color_accent1_light;
		}
		else if (row.kind == row_kind_e::events)
		{
			row_text   = "Events";
			text_color = theme.color_accent2;
		}
		else if (row.kind == row_kind_e::slot_header)
		{
			const sequence_slot_t& slot		 = _controller->get_sequence().slots[row.slot_index];
			const entity_id_t	   bound_ent = _controller->resolve_slot_entity(row.slot_index);
			row_text						 = slot.name[0] != '\0' ? slot.name : "Slot";

			if (bound_ent == NULL_ENTITY_ID)
			{
				row_text += " [Unbound]";
				text_color = theme.color_accent_warn;
			}
		}
		else
		{
			const sequence_track_def_t& track = _controller->get_sequence().tracks[row.track_index];
			row_text						  = build_track_display_name(track);
			text_color						  = _controller->is_track_solo(row.track_index) ? theme.color_highlight : theme.color_text_label;

			if (_controller->is_track_suppressed(row.track_index))
				text_color.w *= 0.45f;
		}

		_ui->set_widget_text(label, row_text.c_str());
		paint.set_text(label,
					   _ui->widget_text(label),
					   _ui->widget_text_len(label),
					   {
						   .font		= theme.font_default,
						   .color		= text_color,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		// right-aligned inline action buttons (mute, + track / + cut / + event, and remove x)
		const ui::widget_id_t actions = _ui->allocate_widget();
		tree.attach(row.left_root, actions);
		tree.draw_order(actions) = tree.draw_order(row.left_root) + 1;

		ui::layout_in_t& actions_in = tree.in(actions);
		actions_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
		actions_in.pos_value.x		= 1.0f;
		actions_in.anchor_x			= ui::anchor_e::end;
		actions_in.size_mode_x		= ui::axis_mode_e::sum_children;
		actions_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		actions_in.size_value		= {0.0f, 1.0f};
		actions_in.flow				= ui::flow_e::row;
		actions_in.child_spacing	= theme.item_spacing * 0.5f;

		if (row.kind == row_kind_e::track)
		{
			const bool	  solo		= _controller->is_track_solo(row.track_index);
			const char*	  solo_icon = solo ? ICON_FILLED_CIRCLE : ICON_EMPTY_CIRCLE;
			const vec4f_t solo_col	= solo ? theme.color_highlight : theme.color_text2;
			row.solo_btn			= editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, solo_icon, theme.checkbox_size, solo_col, theme.color_text0, theme.color_highlight, theme.color_text2);
			_ui->get_input().set_listener(row.solo_btn, {.on_click = on_row_solo_click, .user_data = &row});

			const bool	  muted		= _controller->get_sequence().tracks[row.track_index].muted;
			const char*	  mute_icon = muted ? ICON_EYE_CROSS : ICON_EYE;
			const vec4f_t mute_col	= muted ? theme.color_accent_warn : theme.color_text2;
			row.mute_btn			= editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, mute_icon, theme.checkbox_size, mute_col, theme.color_text0, theme.color_accent_warn, theme.color_text2);
			_ui->get_input().set_listener(row.mute_btn, {.on_click = on_row_mute_click, .user_data = &row});

			if (editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui))
			{
				tc->set_tooltip(row.solo_btn, {.text = "Isolate Track (Preview)"});
				tc->set_tooltip(row.mute_btn, {.text = "Mute Track"});
			}
		}
		else
		{
			row.action_btn = editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, ICON_PLUS, theme.checkbox_size, theme.color_text1, theme.color_text0, theme.color_accent0_light, theme.color_text2);
			_ui->get_input().set_listener(row.action_btn, {.on_click = on_row_action_click, .user_data = &row});
		}

		if (row.kind == row_kind_e::slot_header || row.kind == row_kind_e::track)
		{
			row.remove_btn = editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, ICON_CROSS, theme.checkbox_size, theme.color_text2, theme.color_accent_err_light, theme.color_accent_err, theme.color_text2);
			_ui->get_input().set_listener(row.remove_btn, {.on_click = on_row_remove_click, .user_data = &row});
		}

		// right dopesheet lane widget
		row.right_root = _ui->allocate_widget();
		tree.attach(_right_content, row.right_root);
		tree.draw_order(row.right_root) = tree.draw_order(_right_body) + 1;

		ui::layout_in_t& r_in = tree.in(row.right_root);
		r_in.flags |= ui::wf_input | ui::wf_focusable;
		r_in.size_mode_x = ui::axis_mode_e::parent_relative;
		r_in.size_mode_y = ui::axis_mode_e::fixed;
		r_in.size_value	 = {1.0f, theme.item_height};

		paint.set_custom(row.right_root, draw_row_lane, &row);
		_ui->get_input().set_listener(row.right_root,
									  {
										  .on_press		   = on_lane_press,
										  .on_release	   = on_lane_release,
										  .on_double_click = on_lane_double_click,
										  .on_hover_exit   = on_lane_hover_exit,
										  .on_hover_move   = on_lane_hover_move,
										  .on_drag		   = on_lane_drag,
										  .on_key		   = on_row_key,
										  .on_wheel		   = on_row_wheel,
										  .user_data	   = &row,
									  });
	}

	void editor_widget_sequencer_t::open_add_track_menu(u16 slot_index, const vec2f_t& pos)
	{
		if (slot_index >= _controller->get_sequence().slots.size())
			return;

		close_context_menu();

		_menu_kind		 = context_menu_kind_e::add_track;
		_menu_slot_index = slot_index;
		_menu_add_track_options.resize(0);
		_menu_root_rows.resize(0);
		_menu_child_rows.resize(0);

		const auto push_option = [&](const char* label, sequence_track_kind_e kind, sequence_value_type_e value_type, sid_t comp_id, sid_t res_sub, const sid_t* path, u8 depth) -> u16 {
			const u16 cmd = static_cast<u16>(SEQUENCER_ADD_TRACK_CMD_BASE + _menu_add_track_options.size());

			add_track_option_t opt{
				.label				  = label,
				.component_type_id	  = comp_id,
				.resource_sub_type_id = res_sub,
				.field_path_depth	  = depth,
				.kind				  = kind,
				.value_type			  = value_type,
			};

			if (path != nullptr && depth > 0)
				SFG_MEMCPY(opt.field_path, path, sizeof(sid_t) * depth);

			_menu_add_track_options.push_back(std::move(opt));
			return cmd;
		};

		// built-in transform, enabled, animation, and trigger options
		const u16 cmd_pos	   = push_option("Position", sequence_track_kind_e::transform_pos, sequence_value_type_e::vec3f, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_rot	   = push_option("Rotation", sequence_track_kind_e::transform_rot, sequence_value_type_e::quat, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_scale	   = push_option("Scale", sequence_track_kind_e::transform_scale, sequence_value_type_e::vec3f, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_look_at  = push_option("Look-At Target", sequence_track_kind_e::look_at, sequence_value_type_e::u16, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_enabled  = push_option("Enabled", sequence_track_kind_e::entity_enabled, sequence_value_type_e::boolean, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_anim	   = push_option("Animation Clips", sequence_track_kind_e::animation_clip, sequence_value_type_e::resource_handle, NULL_SID, SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION, nullptr, 0);
		const u16 cmd_audio	   = push_option("Audio Trigger", sequence_track_kind_e::audio_trigger, sequence_value_type_e::resource_handle, NULL_SID, SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO, nullptr, 0);
		const u16 cmd_particle = push_option("Particle Trigger", sequence_track_kind_e::particle_trigger, sequence_value_type_e::u32, NULL_SID, NULL_SID, nullptr, 0);

		// collect reflected components & animatable fields on bound entity
		struct comp_submenu_span_t
		{
			const char* title		= nullptr;
			u32			child_start = 0;
			u16			child_count = 0;
		};

		frame_vector_t<comp_submenu_span_t> comp_submenus	   = {};
		frame_vector_t<u32>					child_option_index = {};
		world_t*							world			   = get_world();
		const entity_id_t					entity			   = _controller->resolve_slot_entity(slot_index);

		if (world != nullptr && entity != NULL_ENTITY_ID && world->is_alive(entity))
		{
			const reflection_registry_t& registry = reflection_registry_t::get();
			comp_submenus.reserve(world->get_component_tables().size());

			frame_vector_t<sid_t>				  comp_ids	 = {};
			frame_vector_t<sid_t>				  res_subs	 = {};
			frame_vector_t<frame_string_t<char>>  labels	 = {};
			frame_vector_t<u8>					  depths	 = {};
			frame_vector_t<sequence_value_type_e> val_types	 = {};
			frame_vector_t<sid_t>				  flat_paths = {};

			for (const ecs_component_table_t& table : world->get_component_tables())
			{
				if (!table.has(entity))
					continue;

				const reflected_type_t* type = registry.find_type(table.get_type_id());

				if (type == nullptr || !type->flags.is_set(reflected_type_flag_component) || type->flags.is_set(reflected_type_flag_no_ui))
					continue;

				comp_ids.resize(0);
				res_subs.resize(0);
				labels.resize(0);
				depths.resize(0);
				val_types.resize(0);
				flat_paths.resize(0);

				collect_component_fields_recursive(*type, type->type_id, "", nullptr, 0, comp_ids, res_subs, labels, depths, val_types, flat_paths);

				if (labels.empty())
					continue;

				const u32 start_idx = static_cast<u32>(_menu_child_rows.size());

				for (size_t f = 0; f < labels.size(); ++f)
				{
					const u32 opt_idx = static_cast<u32>(_menu_add_track_options.size());
					const u16 cmd	  = push_option(labels[f].c_str(), sequence_track_kind_e::reflected_property, val_types[f], comp_ids[f], res_subs[f], &flat_paths[f * SEQUENCE_MAX_FIELD_PATH_DEPTH], depths[f]);

					_menu_child_rows.push_back({
						.text	 = nullptr,
						.command = cmd,
					});

					child_option_index.push_back(opt_idx);
				}

				comp_submenus.push_back({
					.title		 = type->display_name != nullptr ? type->display_name : type->name,
					.child_start = start_idx,
					.child_count = static_cast<u16>(labels.size()),
				});
			}
		}

		// resolve .c_str() text pointers only after _menu_add_track_options is done growing so SSO pointers never dangle
		for (size_t i = 0; i < child_option_index.size(); ++i)
			_menu_child_rows[i].text = _menu_add_track_options[child_option_index[i]].label.c_str();

		// add Transform submenu children
		const u32 transform_child_start = static_cast<u32>(_menu_child_rows.size());
		_menu_child_rows.push_back({.text = "All (Pos + Rot + Scale)", .command = SEQUENCER_ADD_TRANSFORM_ALL});
		_menu_child_rows.push_back({.text = "Position", .command = cmd_pos});
		_menu_child_rows.push_back({.text = "Rotation", .command = cmd_rot});
		_menu_child_rows.push_back({.text = "Scale", .command = cmd_scale});
		_menu_child_rows.push_back({.text = "Look-At Target", .command = cmd_look_at});

		// fix up child pointers now that _menu_child_rows will no longer reallocate
		_menu_root_rows.push_back({
			.text		 = "Transform",
			.children	 = _menu_child_rows.data() + transform_child_start,
			.child_count = 5,
		});

		_menu_root_rows.push_back({.text = "Entity > Enabled", .command = cmd_enabled});
		_menu_root_rows.push_back({.text = "Animation > Clips", .command = cmd_anim});
		_menu_root_rows.push_back({.text = "Audio > Trigger", .command = cmd_audio});
		_menu_root_rows.push_back({.text = "Particle > Trigger", .command = cmd_particle});

		if (!comp_submenus.empty())
		{
			_menu_root_rows.push_back({.text = "Components", .kind = editor_action_menu_row_kind_e::title});

			for (const comp_submenu_span_t& sub : comp_submenus)
			{
				_menu_root_rows.push_back({
					.text		 = sub.title,
					.children	 = _menu_child_rows.data() + sub.child_start,
					.child_count = sub.child_count,
				});
			}
		}

		_menu_root_rows.push_back({.text = "Slot Binding", .kind = editor_action_menu_row_kind_e::title});
		_menu_root_rows.push_back({.text = "Bind To Selected Entity", .command = SEQUENCER_SLOT_BIND_SELECTED});
		_menu_root_rows.push_back({.text = "Clear Binding", .command = SEQUENCER_SLOT_CLEAR_BINDING});

		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_context_menu_open = true;

		menu->request_action_menu({
			.style			   = make_default_action_menu_style(editor_theme_t::get()),
			.rows			   = _menu_root_rows.data(),
			.command_fn		   = on_context_menu_command,
			.command_user_data = this,
			.closed_fn		   = on_context_menu_closed,
			.closed_user_data  = this,
			.pos			   = pos,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::on_row_left_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (btn == ui::mouse_button_e::left && row.kind == row_kind_e::slot_header && row.slot_index < self._slot_expanded.size())
		{
			self._slot_expanded[row.slot_index] = self._slot_expanded[row.slot_index] == 0 ? 1 : 0;
			self.rebuild_rows();
			return;
		}

		if (btn == ui::mouse_button_e::right && row.kind == row_kind_e::slot_header)
			self.open_add_track_menu(row.slot_index, pos);
	}

	void editor_widget_sequencer_t::on_row_solo_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (row.kind != row_kind_e::track || row.track_index >= self._controller->get_sequence().tracks.size())
			return;

		self._controller->toggle_solo(row.track_index);
		self.rebuild_rows();
	}

	void editor_widget_sequencer_t::on_row_mute_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (row.kind != row_kind_e::track || row.track_index >= self._controller->get_sequence().tracks.size())
			return;

		self._controller->toggle_mute(row.track_index);
		self.rebuild_rows();
	}

	void editor_widget_sequencer_t::on_row_action_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (row.kind == row_kind_e::slot_header)
		{
			self.open_add_track_menu(row.slot_index, pos);
			return;
		}

		if (row.kind == row_kind_e::camera_cuts)
		{
			self.open_camera_cut_context_menu(UINT32_MAX, self._controller->snap_time(self._controller->get_cursor_time()), pos);
			return;
		}

		if (row.kind == row_kind_e::events)
		{
			const u32 index = self._controller->add_event(self._controller->get_cursor_time());
			self.clear_selection();

			if (index != UINT32_MAX)
				self._selected_events.push_back(index);

			self.refresh_inspector();
			return;
		}
	}

	void editor_widget_sequencer_t::on_row_remove_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (row.kind == row_kind_e::track && row.track_index < self._controller->get_sequence().tracks.size())
		{
			self._controller->remove_track(row.track_index);
			self.clear_selection();
			self.rebuild_rows();
			self.refresh_inspector();
			return;
		}

		if (row.kind == row_kind_e::slot_header && row.slot_index < self._controller->get_sequence().slots.size())
		{
			const u16 removed = row.slot_index;

			self._controller->remove_slot(removed);
			self._slot_expanded.erase(self._slot_expanded.begin() + static_cast<ptrdiff_t>(removed));
			self.clear_selection();
			self.rebuild_rows();
			self.refresh_inspector();
		}
	}

	bool editor_widget_sequencer_t::on_payload_drop(const editor_payload_t& payload, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (!self._active || self._controller == nullptr || self._controller->get_active_sequence_guid() == NULL_SID || payload.type != editor_payload_type_e::entity || payload.user_ptr == nullptr)
			return false;

		const ui::layout_out_t& body_out = self._ui->get_tree().out(self._body);
		const vec2f_t			mouse	 = {static_cast<f32>(payload.pos.x), static_cast<f32>(payload.pos.y)};

		if (mouse.x < body_out.pos.x || mouse.x > body_out.pos.x + body_out.size.x || mouse.y < body_out.pos.y || mouse.y > body_out.pos.y + body_out.size.y)
			return false;

		const editor_entity_payload_t& entity_payload = *static_cast<const editor_entity_payload_t*>(payload.user_ptr);

		if (entity_payload.world != self._edit_world || entity_payload.entity == NULL_ENTITY_ID)
			return false;

		if (self._controller->add_entities({.data = &entity_payload.entity, .size = 1}))
			self.rebuild_rows();

		return true;
	}
}
