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
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
#define SEQUENCER_KEY_RADIUS			   4.5f
#define SEQUENCER_KEY_HIT_RADIUS		   8.0f
#define SEQUENCER_TIMELINE_PAD			   14.0f
#define SEQUENCER_DURATION_NOTCH_WIDTH	   11.0f
#define SEQUENCER_DURATION_NOTCH_HIT_LEFT  4.0f
#define SEQUENCER_DURATION_NOTCH_HIT_RIGHT 13.0f
#define SEQUENCER_MIN_DURATION			   0.1f
#define SEQUENCER_MAX_DURATION			   3600.0f
#define SEQUENCER_ADD_TRACK_BASE		   1000
#define SEQUENCER_ADD_TRANSFORM_ALL_ID	   999
#define SEQUENCER_SLOT_BIND_SEL_CMD		   997
#define SEQUENCER_SLOT_CLEAR_BIND_CMD	   998
#define SEQUENCER_EASE_CMD_BASE			   200
#define SEQUENCER_KEY_UPDATE_LIVE_CMD	   300
#define SEQUENCER_KEY_PICK_RES_CMD		   301
#define SEQUENCER_KEY_TOGGLE_ACT_CMD	   302
#define SEQUENCER_KEY_DELETE_CMD		   303
#define SEQUENCER_KEY_ADD_AT_CUR_CMD	   304
#define SEQUENCER_CAM_CUT_BASE_CMD		   400
#define SEQUENCER_CAM_CUT_RELEASE_CMD	   398
#define SEQUENCER_CAM_CUT_DELETE_CMD	   399
#define SEQUENCER_EVENT_ADD_CMD			   500
#define SEQUENCER_EVENT_RENAME_CMD		   501
#define SEQUENCER_EVENT_DELETE_CMD		   502

	namespace
	{
		f32 choose_ruler_step_seconds(f32 pixels_per_second)
		{
			const f32 candidates[] = {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f};

			for (f32 step : candidates)
			{
				if (step * pixels_per_second >= 64.0f)
					return step;
			}

			return 30.0f;
		}
	}

	bool editor_widget_sequencer_t::is_key_selected(u32 track_index, u32 key_index) const
	{
		const selected_key_t target{.track_index = track_index, .key_index = key_index};
		return std::find(_selected_keys.begin(), _selected_keys.end(), target) != _selected_keys.end();
	}

	bool editor_widget_sequencer_t::hit_test_track_key(u32 track_index, const vec2f_t& local_pos, u32& out_key_index) const
	{
		out_key_index = UINT32_MAX;

		if (track_index >= _sequence.tracks.size())
			return false;

		const vector_t<sequence_key_t>& keys	  = _sequence.tracks[track_index].keys;
		f32								best_dist = SEQUENCER_KEY_HIT_RADIUS;

		for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
		{
			const f32 kx   = time_to_local_x(keys[i].time);
			const f32 dist = math::abs(local_pos.x - kx);

			if (dist <= best_dist)
			{
				best_dist	  = dist;
				out_key_index = i;
			}
		}

		return out_key_index != UINT32_MAX;
	}

	u32 editor_widget_sequencer_t::hit_test_camera_cut(const vec2f_t& local_pos) const
	{
		const f32 click_time = local_x_to_time(local_pos.x);

		for (u32 i = 0; i < static_cast<u32>(_sequence.camera_cuts.size()); ++i)
		{
			const f32 start_t = _sequence.camera_cuts[i].time;
			const f32 end_t	  = (i + 1 < _sequence.camera_cuts.size()) ? _sequence.camera_cuts[i + 1].time : _sequence.duration;

			if (click_time >= start_t - 0.04f && click_time <= end_t)
				return i;
		}

		return UINT32_MAX;
	}

	u32 editor_widget_sequencer_t::hit_test_event(const vec2f_t& local_pos) const
	{
		f32 best_dist = SEQUENCER_KEY_HIT_RADIUS + 4.0f;
		u32 best_idx  = UINT32_MAX;

		for (u32 i = 0; i < static_cast<u32>(_sequence.events.size()); ++i)
		{
			const f32 ex   = time_to_local_x(_sequence.events[i].time);
			const f32 dist = math::abs(local_pos.x - ex);

			if (dist <= best_dist)
			{
				best_dist = dist;
				best_idx  = i;
			}
		}

		return best_idx;
	}

	void editor_widget_sequencer_t::delete_selected_keys()
	{
		if (_selected_keys.empty() || _active_sequence_guid == NULL_SID)
			return;

		const sequence_def_t	 previous = _sequence;
		vector_t<selected_key_t> sorted	  = _selected_keys;
		std::sort(sorted.begin(), sorted.end(), [](const selected_key_t& a, const selected_key_t& b) {
			if (a.track_index != b.track_index)
				return a.track_index > b.track_index;
			return a.key_index > b.key_index;
		});

		for (const selected_key_t& sel : sorted)
		{
			if (sel.track_index >= _sequence.tracks.size())
				continue;

			vector_t<sequence_key_t>& keys = _sequence.tracks[sel.track_index].keys;

			if (sel.key_index < keys.size())
				keys.erase(keys.begin() + static_cast<ptrdiff_t>(sel.key_index));
		}

		_selected_keys.resize(0);
		commit_sequence_edit(previous, "Delete Keyframes");
		apply_preview_state();
	}

	void editor_widget_sequencer_t::close_context_menu()
	{
		if (!_context_menu_open || _ui == nullptr)
			return;

		_context_menu_open = false;
		_menu_kind		   = context_menu_kind_e::none;

		if (editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui))
			menu->close_action_menu();
	}

	void editor_widget_sequencer_t::open_keyframe_context_menu(u32 track_index, u32 key_index, const vec2f_t& pos)
	{
		if (track_index >= _sequence.tracks.size())
			return;

		close_context_menu();
		_menu_kind		  = context_menu_kind_e::keyframe;
		_menu_track_index = track_index;
		_menu_key_index	  = key_index;
		_menu_root_rows.resize(0);
		_menu_child_rows.resize(0);

		const sequence_track_def_t& track = _sequence.tracks[track_index];

		if (key_index < track.keys.size())
		{
			static constexpr editor_action_menu_row_desc_t EASE_QUAD_ROWS[] = {
				{.text = "Ease In Quad", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_quad))},
				{.text = "Ease Out Quad", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_out_quad))},
				{.text = "Ease In Out Quad", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_out_quad))},
			};

			static constexpr editor_action_menu_row_desc_t EASE_CUBIC_ROWS[] = {
				{.text = "Ease In Cubic", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_cubic))},
				{.text = "Ease Out Cubic", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_out_cubic))},
				{.text = "Ease In Out Cubic", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_out_cubic))},
			};

			static constexpr editor_action_menu_row_desc_t EASE_SINE_ROWS[] = {
				{.text = "Ease In Sine", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_sine))},
				{.text = "Ease Out Sine", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_out_sine))},
				{.text = "Ease In Out Sine", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_out_sine))},
			};

			static constexpr editor_action_menu_row_desc_t EASE_EXPO_ROWS[] = {
				{.text = "Ease In Expo", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_expo))},
				{.text = "Ease Out Expo", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_out_expo))},
				{.text = "Ease In Out Expo", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_out_expo))},
			};

			static constexpr editor_action_menu_row_desc_t EASE_BACK_ROWS[] = {
				{.text = "Ease In Back", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_back))},
				{.text = "Ease Out Back", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_out_back))},
				{.text = "Ease In Out Back", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_in_out_back))},
			};

			static constexpr editor_action_menu_row_desc_t EASE_MENU_ROWS[] = {
				{.text = "Linear", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::linear))},
				{.text = "Step", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::step))},
				{.text = "Quad", .children = EASE_QUAD_ROWS, .child_count = static_cast<u16>(std::size(EASE_QUAD_ROWS))},
				{.text = "Cubic", .children = EASE_CUBIC_ROWS, .child_count = static_cast<u16>(std::size(EASE_CUBIC_ROWS))},
				{.text = "Sine", .children = EASE_SINE_ROWS, .child_count = static_cast<u16>(std::size(EASE_SINE_ROWS))},
				{.text = "Expo", .children = EASE_EXPO_ROWS, .child_count = static_cast<u16>(std::size(EASE_EXPO_ROWS))},
				{.text = "Back", .children = EASE_BACK_ROWS, .child_count = static_cast<u16>(std::size(EASE_BACK_ROWS))},
				{.text = "Ease Out Bounce", .command = static_cast<u16>(SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_out_bounce))},
			};

			_menu_root_rows.push_back({.text = "Easing Curve", .children = EASE_MENU_ROWS, .child_count = static_cast<u16>(std::size(EASE_MENU_ROWS))});

			if (track.value_type == sequence_value_type_e::resource_handle || track.kind == sequence_track_kind_e::audio_trigger)
				_menu_root_rows.push_back({.text = "Pick Resource...", .command = SEQUENCER_KEY_PICK_RES_CMD});

			if (track.kind == sequence_track_kind_e::entity_enabled || track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger)
				_menu_root_rows.push_back({.text = "Toggle Action (On/Off/Burst)", .command = SEQUENCER_KEY_TOGGLE_ACT_CMD});
			else
				_menu_root_rows.push_back({.text = "Set From Live Entity", .command = SEQUENCER_KEY_UPDATE_LIVE_CMD});

			_menu_root_rows.push_back({.text = "Delete Key(s)", .command = SEQUENCER_KEY_DELETE_CMD});
		}
		else
		{
			_menu_root_rows.push_back({.text = "Add Keyframe Here", .command = SEQUENCER_KEY_ADD_AT_CUR_CMD});
		}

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
			.owner_root		   = _root,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::open_camera_cut_context_menu(u32 cut_index, f32 click_time, const vec2f_t& pos)
	{
		close_context_menu();
		_menu_kind		 = context_menu_kind_e::camera_cut;
		_menu_cut_index	 = cut_index;
		_menu_click_time = click_time;
		_menu_camera_options.resize(0);
		_menu_root_rows.resize(0);

		world_t* world = get_world();

		if (world != nullptr)
		{
			const ecs_component_table_t&	alive_table = world->get_component_table<component_alive_t>();
			const ecs_component_table_t&	cam_table	= world->get_component_table<component_camera_t>();
			const ecs_component_table_t&	no_ser		= world->get_component_table<component_no_serialize_t>();
			const ecs_component_table_ref_t refs[]		= {alive_table.ref(), cam_table.ref(), !no_ser.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				const char* name = world->get_entity_name(row.id);
				string_t	lbl	 = "Cut To: ";
				lbl += (name != nullptr && name[0] != '\0') ? name : "Camera";

				_menu_camera_options.push_back({
					.label	= std::move(lbl),
					.entity = row.id,
				});
			}
		}

		for (size_t i = 0; i < _menu_camera_options.size(); ++i)
		{
			_menu_root_rows.push_back({
				.text	 = _menu_camera_options[i].label.c_str(),
				.command = static_cast<u16>(SEQUENCER_CAM_CUT_BASE_CMD + i),
			});
		}

		_menu_root_rows.push_back({.text = "Cut To: Gameplay Camera (Release)", .command = SEQUENCER_CAM_CUT_RELEASE_CMD});

		if (cut_index < _sequence.camera_cuts.size())
			_menu_root_rows.push_back({.text = "Delete Camera Cut", .command = SEQUENCER_CAM_CUT_DELETE_CMD});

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
			.owner_root		   = _root,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::open_event_context_menu(u32 event_index, f32 click_time, const vec2f_t& pos)
	{
		close_context_menu();
		_menu_kind		  = context_menu_kind_e::event;
		_menu_event_index = event_index;
		_menu_click_time  = click_time;
		_menu_root_rows.resize(0);

		if (event_index < _sequence.events.size())
		{
			_menu_root_rows.push_back({.text = "Rename Event...", .command = SEQUENCER_EVENT_RENAME_CMD});
			_menu_root_rows.push_back({.text = "Delete Event", .command = SEQUENCER_EVENT_DELETE_CMD});
		}
		else
		{
			_menu_root_rows.push_back({.text = "Add Custom Event Here", .command = SEQUENCER_EVENT_ADD_CMD});
		}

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
			.owner_root		   = _root,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::open_resource_picker_for_key(u32 track_index, u32 key_index)
	{
		if (_ui == nullptr || track_index >= _sequence.tracks.size() || key_index >= _sequence.tracks[track_index].keys.size())
			return;

		_picker_track_index		  = track_index;
		_picker_key_index		  = key_index;
		_picker_resource_sub_type = _sequence.tracks[track_index].resource_sub_type_id;

		if (_picker_resource_sub_type == NULL_SID && _sequence.tracks[track_index].kind == sequence_track_kind_e::audio_trigger)
			_picker_resource_sub_type = SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		if (popup == nullptr)
			return;

		const ui::layout_out_t& body_out = _ui->get_tree().out(_right_body);
		popup->request_custom_popup({
			.install   = on_resource_picker_install,
			.uninstall = on_resource_picker_uninstall,
			.user_data = this,
			.pos	   = {body_out.pos.x + 24.0f, body_out.pos.y + 24.0f},
		});
	}

	void editor_widget_sequencer_t::on_resource_picker_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_widget_sequencer_t& self		  = *static_cast<editor_widget_sequencer_t*>(user_data);
		const resource_type_e	   res_type	  = resource_type_from_reflection_sub_type_id(self._picker_resource_sub_type);
		const sid_t				   descriptor = editor_asset_descriptor_from_resource_type(res_type);
		sid_t					   current	  = NULL_SID;

		if (self._picker_track_index < self._sequence.tracks.size() && self._picker_key_index < self._sequence.tracks[self._picker_track_index].keys.size())
			current = static_cast<sid_t>(self._sequence.tracks[self._picker_track_index].keys[self._picker_key_index].raw_value);

		self._resource_picker.init(ui,
								   parent,
								   {
									   .pressed					= on_resource_picker_selected,
									   .user_data				= &self,
									   .selected				= current,
									   .asset_type				= descriptor,
									   .allow_any_resource_type = descriptor == NULL_SID,
								   });
	}

	void editor_widget_sequencer_t::on_resource_picker_uninstall(ui::ui_context_t& ui, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->_resource_picker.uninit();
	}

	void editor_widget_sequencer_t::on_resource_picker_selected(sid_t guid, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._picker_track_index >= self._sequence.tracks.size() || self._picker_key_index >= self._sequence.tracks[self._picker_track_index].keys.size())
			return;

		const sequence_def_t previous														   = self._sequence;
		self._sequence.tracks[self._picker_track_index].keys[self._picker_key_index].raw_value = guid;
		self.commit_sequence_edit(previous, "Pick Sequence Resource");
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_event_name_submitted(const char* value, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (value == nullptr || value[0] == '\0' || self._menu_event_index >= self._sequence.events.size())
			return;

		const sequence_def_t previous = self._sequence;
		sequence_event_t&	 ev		  = self._sequence.events[self._menu_event_index];
		const size_t		 len	  = math::min(std::strlen(value), static_cast<size_t>(SEQUENCE_EVENT_NAME_CAPACITY - 1));
		SFG_MEMSET(ev.name, 0, sizeof(ev.name));
		SFG_MEMCPY(ev.name, value, len);
		ev.event_id = hashing_t::to_sid(static_cast<const char*>(ev.name));
		self.commit_sequence_edit(previous, "Rename Sequence Event");
	}

	void editor_widget_sequencer_t::on_context_menu_closed(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._context_menu_open			= false;
	}

	void editor_widget_sequencer_t::on_context_menu_command(u16 command, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		const context_menu_kind_e  kind = self._menu_kind;
		self._context_menu_open			= false;

		if (kind == context_menu_kind_e::add_track)
		{
			if (command == SEQUENCER_SLOT_BIND_SEL_CMD)
			{
				if (editor_world_t* ew = editor_world_controller_t::get().get_editor_world(self._edit_world))
				{
					const span_t<const entity_id_t> selected = ew->get_edit_context().get_selected_entities();

					if (selected.size > 0)
						self.bind_slot_to_entity(self._menu_slot_index, selected.data[0]);
				}

				return;
			}

			if (command == SEQUENCER_SLOT_CLEAR_BIND_CMD)
			{
				self.bind_slot_to_entity(self._menu_slot_index, NULL_ENTITY_ID);
				return;
			}

			const entity_id_t target = self.resolve_slot_entity(self._menu_slot_index);

			if (command == SEQUENCER_ADD_TRANSFORM_ALL_ID)
			{
				if (target != NULL_ENTITY_ID)
					self.key_entity_transform(target, true, true, true);

				return;
			}

			if (command >= SEQUENCER_ADD_TRACK_BASE)
			{
				const u32 idx = static_cast<u32>(command - SEQUENCER_ADD_TRACK_BASE);

				if (idx >= self._menu_add_track_options.size())
					return;

				const add_track_option_t& opt	   = self._menu_add_track_options[idx];
				const sequence_def_t	  previous = self._sequence;

				u32 track_idx = self.find_track(self._menu_slot_index, opt.kind, opt.component_type_id, opt.field_path, opt.field_path_depth);

				if (track_idx == UINT32_MAX)
				{
					sequence_track_def_t track = {};
					track.slot_index		   = self._menu_slot_index;
					track.kind				   = opt.kind;
					track.value_type		   = opt.value_type;
					track.component_type_id	   = opt.component_type_id;
					track.resource_sub_type_id = opt.resource_sub_type_id;
					track.field_path_depth	   = opt.field_path_depth;

					if (opt.field_path_depth > 0)
						SFG_MEMCPY(track.field_path, opt.field_path, sizeof(sid_t) * opt.field_path_depth);

					self.capture_base_state_for_track(track, target);
					track_idx = static_cast<u32>(self._sequence.tracks.size());
					self._sequence.tracks.push_back(std::move(track));
				}

				if (target != NULL_ENTITY_ID)
				{
					sequence_key_t key = {};
					key.time		   = self.snap_time(self._cursor_time);
					key.ease		   = (opt.value_type == sequence_value_type_e::boolean || opt.value_type == sequence_value_type_e::resource_handle || opt.kind == sequence_track_kind_e::audio_trigger || opt.kind == sequence_track_kind_e::particle_trigger)
											 ? sequence_ease_e::step
											 : sequence_ease_e::linear;

					if (self.read_live_key_for_track(self._sequence.tracks[track_idx], target, key))
						self.upsert_key_on_track(track_idx, key);
				}

				self.commit_sequence_edit(previous, "Add Sequence Track");
				self.rebuild_rows();
				self.apply_preview_state();
			}

			return;
		}

		if (kind == context_menu_kind_e::keyframe)
		{
			if (self._menu_track_index >= self._sequence.tracks.size())
				return;

			if (command >= SEQUENCER_EASE_CMD_BASE && command <= SEQUENCER_EASE_CMD_BASE + static_cast<u16>(sequence_ease_e::ease_out_bounce))
			{
				const sequence_ease_e ease	   = static_cast<sequence_ease_e>(command - SEQUENCER_EASE_CMD_BASE);
				const sequence_def_t  previous = self._sequence;

				if (!self._selected_keys.empty())
				{
					for (const selected_key_t& sel : self._selected_keys)
					{
						if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
							self._sequence.tracks[sel.track_index].keys[sel.key_index].ease = ease;
					}
				}
				else if (self._menu_key_index < self._sequence.tracks[self._menu_track_index].keys.size())
				{
					self._sequence.tracks[self._menu_track_index].keys[self._menu_key_index].ease = ease;
				}

				self.commit_sequence_edit(previous, "Change Keyframe Easing");
				self.apply_preview_state();
				return;
			}

			if (command == SEQUENCER_KEY_PICK_RES_CMD)
			{
				self.open_resource_picker_for_key(self._menu_track_index, self._menu_key_index);
				return;
			}

			if (command == SEQUENCER_KEY_TOGGLE_ACT_CMD && self._menu_key_index < self._sequence.tracks[self._menu_track_index].keys.size())
			{
				const sequence_def_t  previous = self._sequence;
				sequence_track_def_t& track	   = self._sequence.tracks[self._menu_track_index];
				sequence_key_t&		  key	   = track.keys[self._menu_key_index];

				if (track.kind == sequence_track_kind_e::entity_enabled)
					key.raw_value = key.raw_value != 0 ? 0 : 1;
				else if (track.kind == sequence_track_kind_e::audio_trigger)
					key.flags = key.flags == static_cast<u8>(sequence_trigger_action_e::play) ? static_cast<u8>(sequence_trigger_action_e::stop) : static_cast<u8>(sequence_trigger_action_e::play);
				else if (track.kind == sequence_track_kind_e::particle_trigger)
					key.flags = static_cast<u8>((key.flags + 1) % 3);

				self.commit_sequence_edit(previous, "Toggle Keyframe State");
				self.apply_preview_state();
				return;
			}

			if (command == SEQUENCER_KEY_UPDATE_LIVE_CMD && self._menu_key_index < self._sequence.tracks[self._menu_track_index].keys.size())
			{
				const sequence_track_def_t& track  = self._sequence.tracks[self._menu_track_index];
				const entity_id_t			target = self.resolve_slot_entity(track.slot_index);

				if (target != NULL_ENTITY_ID)
				{
					const sequence_def_t previous = self._sequence;
					sequence_key_t&		 key	  = self._sequence.tracks[self._menu_track_index].keys[self._menu_key_index];

					if (self.read_live_key_for_track(track, target, key))
					{
						self.commit_sequence_edit(previous, "Update Keyframe Value");
						self.apply_preview_state();
					}
				}

				return;
			}

			if (command == SEQUENCER_KEY_DELETE_CMD)
			{
				if (self._selected_keys.empty() && self._menu_key_index < self._sequence.tracks[self._menu_track_index].keys.size())
					self._selected_keys.push_back({.track_index = self._menu_track_index, .key_index = self._menu_key_index});

				self.delete_selected_keys();
				return;
			}

			if (command == SEQUENCER_KEY_ADD_AT_CUR_CMD)
			{
				const sequence_track_def_t& track  = self._sequence.tracks[self._menu_track_index];
				const entity_id_t			target = self.resolve_slot_entity(track.slot_index);

				if (target != NULL_ENTITY_ID)
				{
					const sequence_def_t previous = self._sequence;
					sequence_key_t		 key	  = {};
					key.time					  = self.snap_time(self._menu_click_time);
					key.ease					  = sequence_ease_e::linear;

					if (self.read_live_key_for_track(track, target, key))
					{
						self.upsert_key_on_track(self._menu_track_index, key);
						self.commit_sequence_edit(previous, "Add Keyframe");
						self.apply_preview_state();
					}
				}

				return;
			}

			return;
		}

		if (kind == context_menu_kind_e::camera_cut)
		{
			const sequence_def_t previous = self._sequence;

			if (command == SEQUENCER_CAM_CUT_DELETE_CMD && self._menu_cut_index < self._sequence.camera_cuts.size())
			{
				self._sequence.camera_cuts.erase(self._sequence.camera_cuts.begin() + static_cast<ptrdiff_t>(self._menu_cut_index));
				self.commit_sequence_edit(previous, "Delete Camera Cut");
				self.apply_preview_state();
				return;
			}

			if (command == SEQUENCER_CAM_CUT_RELEASE_CMD)
			{
				self._sequence.camera_cuts.push_back({.time = self.snap_time(self._menu_click_time), .slot_index = SEQUENCE_CAMERA_CUT_NONE_SLOT});
				std::stable_sort(self._sequence.camera_cuts.begin(), self._sequence.camera_cuts.end(), [](const sequence_camera_cut_t& a, const sequence_camera_cut_t& b) { return a.time < b.time; });
				self.commit_sequence_edit(previous, "Add Camera Release");
				self.apply_preview_state();
				return;
			}

			if (command >= SEQUENCER_CAM_CUT_BASE_CMD)
			{
				const u32 cam_idx = static_cast<u32>(command - SEQUENCER_CAM_CUT_BASE_CMD);

				if (cam_idx < self._menu_camera_options.size())
				{
					bool	  modified = false;
					const u16 slot_idx = self.ensure_slot_for_entity(self._menu_camera_options[cam_idx].entity, modified);

					if (slot_idx != UINT16_MAX)
					{
						self._sequence.camera_cuts.push_back({.time = self.snap_time(self._menu_click_time), .slot_index = slot_idx});
						std::stable_sort(self._sequence.camera_cuts.begin(), self._sequence.camera_cuts.end(), [](const sequence_camera_cut_t& a, const sequence_camera_cut_t& b) { return a.time < b.time; });
						self.commit_sequence_edit(previous, "Add Camera Cut");
						self.rebuild_rows();
						self.apply_preview_state();
					}
				}
			}

			return;
		}

		if (kind == context_menu_kind_e::event)
		{
			if (command == SEQUENCER_EVENT_ADD_CMD)
			{
				const sequence_def_t previous							= self._sequence;
				sequence_event_t	 ev									= {};
				char				 name[SEQUENCE_EVENT_NAME_CAPACITY] = {};
				std::snprintf(name, sizeof(name), "Event_%zu", self._sequence.events.size() + 1);
				SFG_MEMCPY(ev.name, name, std::strlen(name) + 1);
				ev.event_id = hashing_t::to_sid(static_cast<const char*>(ev.name));
				ev.time		= self.snap_time(self._menu_click_time);

				self._sequence.events.push_back(ev);
				std::stable_sort(self._sequence.events.begin(), self._sequence.events.end(), [](const sequence_event_t& a, const sequence_event_t& b) { return a.time < b.time; });
				self.commit_sequence_edit(previous, "Add Sequence Event");
				return;
			}

			if (command == SEQUENCER_EVENT_DELETE_CMD && self._menu_event_index < self._sequence.events.size())
			{
				const sequence_def_t previous = self._sequence;
				self._sequence.events.erase(self._sequence.events.begin() + static_cast<ptrdiff_t>(self._menu_event_index));
				self.commit_sequence_edit(previous, "Delete Sequence Event");
				return;
			}

			if (command == SEQUENCER_EVENT_RENAME_CMD && self._menu_event_index < self._sequence.events.size())
			{
				editor_popup_controller_t* popup = editor_popup_controller_t::find(*self._ui);

				if (popup != nullptr)
				{
					const ui::layout_out_t& body_out = self._ui->get_tree().out(self._right_body);
					popup->request_input_popup({
						.submitted	 = on_event_name_submitted,
						.user_data	 = &self,
						.text		 = self._sequence.events[self._menu_event_index].name,
						.placeholder = "Event Name",
						.pos		 = {body_out.pos.x + 24.0f, body_out.pos.y + 24.0f},
						.width		 = 200.0f,
					});
				}
			}
		}
	}

	bool editor_widget_sequencer_t::is_over_duration_notch(f32 local_x) const
	{
		if (_active_sequence_guid == NULL_SID)
			return false;

		const f32 end_local_x = time_to_local_x(_sequence.duration);
		return local_x >= (end_local_x - SEQUENCER_DURATION_NOTCH_HIT_LEFT) && local_x <= (end_local_x + SEQUENCER_DURATION_NOTCH_HIT_RIGHT);
	}

	void editor_widget_sequencer_t::on_ruler_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self		= *static_cast<editor_widget_sequencer_t*>(user_data);
		const ui::layout_tree_t&   tree		= self._ui->get_tree();
		const ui::layout_out_t&	   out		= tree.out(id);
		const f32				   scale	= ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				   scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				   local_x	= (pos.x - out.pos.x) / scale - scroll_x;
		const bool				   hovering = self.is_over_duration_notch(local_x);

		self._hovering_duration_notch = hovering;

		if (hovering || self._dragging_duration)
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
		else
			process_t::set_cursor_state(window_cursor_state_e::arrow);
	}

	void editor_widget_sequencer_t::on_ruler_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._hovering_duration_notch	= false;

		if (!self._dragging_duration)
			process_t::set_cursor_state(window_cursor_state_e::arrow);
	}

	void editor_widget_sequencer_t::on_ruler_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_sequencer_t& self		= *static_cast<editor_widget_sequencer_t*>(user_data);
		const ui::layout_tree_t&   tree		= self._ui->get_tree();
		const ui::layout_out_t&	   out		= tree.out(id);
		const f32				   scale	= ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				   scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				   local_x	= (pos.x - out.pos.x) / scale - scroll_x;

		if (self.is_over_duration_notch(local_x))
		{
			self._dragging_duration	   = true;
			self._drag_before_sequence = self._sequence;
			self.set_playing(false);
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
			router.set_focus(self._root, false);
			return;
		}

		self._scrubbing = true;
		self.set_playing(false);
		self.set_cursor_time(self.snap_time(self.local_x_to_time(local_x)));
		router.set_focus(self._root, false);
	}

	void editor_widget_sequencer_t::on_ruler_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (!self._scrubbing && !self._dragging_duration)
			return;

		const ui::layout_tree_t& tree	  = self._ui->get_tree();
		const ui::layout_out_t&	 out	  = tree.out(id);
		const f32				 scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				 scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				 local_x  = (pos.x - out.pos.x) / scale - scroll_x;

		if (self._dragging_duration)
		{
			f32 new_duration = self.local_x_to_time(local_x);

			if (self._snap)
			{
				const f32 fps = math::max(self._sequence.fps, 1.0f);
				new_duration  = math::round(new_duration * fps) / fps;
			}

			self._sequence.duration = math::clamp(new_duration, SEQUENCER_MIN_DURATION, SEQUENCER_MAX_DURATION);
			self._cursor_time		= math::clamp(self._cursor_time, 0.0f, self._sequence.duration);
			self.update_timeline_content_width();
			self.update_timecode_label();
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
			return;
		}

		self.set_cursor_time(self.snap_time(self.local_x_to_time(local_x)));
	}

	void editor_widget_sequencer_t::on_ruler_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._scrubbing					= false;

		if (!self._dragging_duration)
			return;

		self._dragging_duration = false;

		const ui::layout_tree_t& tree	  = self._ui->get_tree();
		const ui::layout_out_t&	 out	  = tree.out(id);
		const f32				 scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				 scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				 local_x  = (pos.x - out.pos.x) / scale - scroll_x;

		self._hovering_duration_notch = self.is_over_duration_notch(local_x);
		process_t::set_cursor_state(self._hovering_duration_notch ? window_cursor_state_e::resize_hr : window_cursor_state_e::arrow);

		self.commit_sequence_edit(self._drag_before_sequence, "Resize Sequence Duration");
		self.update_timeline_content_width();
		self.update_timecode_label();
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_lane_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		row_t&					   row	   = *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self	   = *row.owner;
		const ui::layout_out_t&	   out	   = self._ui->get_tree().out(id);
		const f32				   scale   = ui::get_valid_scale(self._ui->get_ui_scale());
		const vec2f_t			   local_p = {(pos.x - out.pos.x) / scale, (pos.y - out.pos.y) / scale};

		router.set_focus(self._root, false);

		if (row.kind == row_kind_e::camera_cuts)
		{
			if (btn == ui::mouse_button_e::right)
			{
				const u32 cut_idx = self.hit_test_camera_cut(local_p);
				self.open_camera_cut_context_menu(cut_idx, self.snap_time(self.local_x_to_time(local_p.x)), pos);
			}

			return;
		}

		if (row.kind == row_kind_e::events)
		{
			if (btn == ui::mouse_button_e::right)
			{
				const u32 ev_idx = self.hit_test_event(local_p);
				self.open_event_context_menu(ev_idx, self.snap_time(self.local_x_to_time(local_p.x)), pos);
			}

			return;
		}

		if (row.kind != row_kind_e::track || row.track_index >= self._sequence.tracks.size())
			return;

		u32		   hit_key = UINT32_MAX;
		const bool hit	   = self.hit_test_track_key(row.track_index, local_p, hit_key);

		if (btn == ui::mouse_button_e::right)
		{
			if (hit && !self.is_key_selected(row.track_index, hit_key))
			{
				self._selected_keys.resize(0);
				self._selected_keys.push_back({.track_index = row.track_index, .key_index = hit_key});
			}

			self._menu_click_time = self.snap_time(self.local_x_to_time(local_p.x));
			self.open_keyframe_context_menu(row.track_index, hit ? hit_key : UINT32_MAX, pos);
			return;
		}

		if (btn != ui::mouse_button_e::left)
			return;

		const bool shift = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

		if (!hit)
		{
			if (!shift)
				self._selected_keys.resize(0);

			return;
		}

		const selected_key_t sel{.track_index = row.track_index, .key_index = hit_key};
		const auto			 it = std::find(self._selected_keys.begin(), self._selected_keys.end(), sel);

		if (shift)
		{
			if (it != self._selected_keys.end())
				self._selected_keys.erase(it);
			else
				self._selected_keys.push_back(sel);
		}
		else if (it == self._selected_keys.end())
		{
			self._selected_keys.resize(0);
			self._selected_keys.push_back(sel);
		}

		// begin dragging selected keys
		self._dragging_keys		   = !self._selected_keys.empty();
		self._drag_start_x		   = local_p.x;
		self._drag_before_sequence = self._sequence;
		self._drag_initial_times.resize(0);
		self._drag_initial_times.reserve(self._selected_keys.size());

		for (const selected_key_t& k : self._selected_keys)
			self._drag_initial_times.push_back(self._sequence.tracks[k.track_index].keys[k.key_index].time);
	}

	void editor_widget_sequencer_t::on_lane_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row		  = *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self		  = *row.owner;
		const ui::layout_out_t&	   out		  = self._ui->get_tree().out(id);
		const f32				   scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
		const vec2f_t			   local_p	  = {(pos.x - out.pos.x) / scale, (pos.y - out.pos.y) / scale};
		const f32				   click_time = self.snap_time(self.local_x_to_time(local_p.x));

		if (row.kind == row_kind_e::events)
		{
			const u32 ev_idx = self.hit_test_event(local_p);

			if (ev_idx < self._sequence.events.size())
			{
				self._menu_event_index = ev_idx;

				if (editor_popup_controller_t* popup = editor_popup_controller_t::find(*self._ui))
				{
					popup->request_input_popup({
						.submitted	 = on_event_name_submitted,
						.user_data	 = &self,
						.text		 = self._sequence.events[ev_idx].name,
						.placeholder = "Event Name",
						.pos		 = pos,
						.width		 = 200.0f,
					});
				}
			}

			return;
		}

		if (row.kind != row_kind_e::track || row.track_index >= self._sequence.tracks.size())
			return;

		const sequence_track_def_t& track  = self._sequence.tracks[row.track_index];
		const entity_id_t			target = self.resolve_slot_entity(track.slot_index);

		if (target == NULL_ENTITY_ID)
			return;

		const sequence_def_t previous = self._sequence;
		sequence_key_t		 key	  = {};
		key.time					  = click_time;
		key.ease					  = (track.value_type == sequence_value_type_e::boolean || track.value_type == sequence_value_type_e::resource_handle) ? sequence_ease_e::step : sequence_ease_e::linear;

		if (!self.read_live_key_for_track(track, target, key))
			return;

		self.upsert_key_on_track(row.track_index, key);
		self.commit_sequence_edit(previous, "Insert Keyframe");
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_lane_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (!self._dragging_keys || self._selected_keys.size() != self._drag_initial_times.size())
			return;

		const ui::layout_out_t& out		= self._ui->get_tree().out(id);
		const f32				scale	= ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				local_x = (pos.x - out.pos.x) / scale;
		const f32				dt		= (local_x - self._drag_start_x) / self._pixels_per_second;

		for (size_t i = 0; i < self._selected_keys.size(); ++i)
		{
			const selected_key_t& sel = self._selected_keys[i];

			if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
				self._sequence.tracks[sel.track_index].keys[sel.key_index].time = self.snap_time(self._drag_initial_times[i] + dt);
		}

		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_lane_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (!self._dragging_keys)
			return;

		self._dragging_keys = false;

		for (sequence_track_def_t& track : self._sequence.tracks)
			std::stable_sort(track.keys.begin(), track.keys.end(), [](const sequence_key_t& a, const sequence_key_t& b) { return a.time < b.time; });

		self._selected_keys.resize(0);
		self.commit_sequence_edit(self._drag_before_sequence, "Move Keyframes");
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::handle_timeline_wheel(f32 delta)
	{
		const bool ctrl = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		if (ctrl)
		{
			const f32 factor   = delta > 0.0f ? 1.15f : 0.87f;
			_pixels_per_second = math::clamp(_pixels_per_second * factor, 24.0f, 600.0f);
			update_timeline_content_width();
			return;
		}

		_right_scrollbar.scroll_y(delta);
	}

	void editor_widget_sequencer_t::on_timeline_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->handle_timeline_wheel(delta);
	}

	void editor_widget_sequencer_t::on_row_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<row_t*>(user_data)->owner->handle_timeline_wheel(delta);
	}

	void editor_widget_sequencer_t::handle_timeline_key(const ui::key_event_t& ev)
	{
		if (ev.action != ui::key_action_e::press)
			return;

		if (ev.key == static_cast<u16>(input_code_e::key_space))
		{
			set_playing(!_is_playing);
			return;
		}

		if (ev.key == static_cast<u16>(input_code_e::key_delete) || ev.key == static_cast<u16>(input_code_e::key_backspace))
			delete_selected_keys();
	}

	void editor_widget_sequencer_t::on_timeline_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->handle_timeline_key(ev);
	}

	void editor_widget_sequencer_t::on_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		static_cast<row_t*>(user_data)->owner->handle_timeline_key(ev);
	}

	void editor_widget_sequencer_t::draw_ruler(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_sequencer_t& self		= *static_cast<const editor_widget_sequencer_t*>(user_data);
		const ui::layout_tree_t&		 tree		= self._ui->get_tree();
		const ui::layout_out_t&			 out		= tree.out(id);
		const f32						 scroll_x	= tree.in_const(self._right_body).scroll_offset.x;
		const editor_theme_t&			 theme		= editor_theme_t::get();
		const f32						 scale		= ui::get_valid_scale(self._ui->get_ui_scale());
		const u32						 draw_order = tree.draw_order(id);
		ui::ui_render_state_t			 state		= {};
		state.pipeline								= paint.get_pipelines().default_pipeline;

		canvas.push_clip(out.clip, ui::clip_mode_e::scissor_rect);
		canvas.add_rect(out.pos, out.pos + out.size, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light}, state, draw_order);

		const f32			  step_sec		= choose_ruler_step_seconds(self._pixels_per_second);
		const f32			  sub_step		= step_sec * 0.25f;
		const f32			  visible_end_t = self.local_x_to_time(out.size.x / scale - scroll_x);
		const f32			  max_t			= math::max(math::max(self._sequence.duration, visible_end_t), 1.0f) + step_sec;
		const font_runtime_t* mono_font		= resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default_mono);
		const font_runtime_t* ui_font		= resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default);
		const font_runtime_t* font			= mono_font != nullptr && mono_font->face != nullptr ? mono_font : ui_font;

		for (f32 t = 0.0f; t <= max_t; t += sub_step)
		{
			const f32 x = out.pos.x + (SEQUENCER_TIMELINE_PAD + t * self._pixels_per_second + scroll_x) * scale;

			if (x < out.pos.x - 32.0f || x > out.pos.x + out.size.x + 32.0f)
				continue;

			const f32  rem	  = math::fmodf(t + 0.0005f, step_sec);
			const bool major  = rem < 0.002f;
			const f32  tick_h = (major ? 10.0f : 5.0f) * scale;
			canvas.add_line({x, out.pos.y + out.size.y - tick_h}, {x, out.pos.y + out.size.y}, {.color = major ? theme.color_text2 : theme.color_outline_light, .thickness = scale}, state, draw_order);

			if (major && font != nullptr && font->face != nullptr)
			{
				char label[16] = {};
				std::snprintf(label, sizeof(label), "%.1fs", t);

				ui::ui_render_state_t text_state = {};
				text_state.pipeline				 = paint.get_pipelines().text_pipeline;

				const ui::vg_text_paint_t text_paint{
					.font		 = font,
					.color		 = theme.color_text1,
					.size_px	 = theme.text_small_px_size * scale,
					.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
					.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
				};

				canvas.add_text(label, static_cast<u32>(std::strlen(label)), {x + 3.0f * scale, out.pos.y + 3.0f * scale}, text_paint, text_state, draw_order);
			}
		}

		// playhead cap on ruler
		const f32 cursor_x = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._cursor_time * self._pixels_per_second + scroll_x) * scale;
		const f32 cap_w	   = 38.0f * scale;
		const f32 cap_h	   = 16.0f * scale;
		const f32 cap_top  = out.pos.y + 3.0f * scale;

		canvas.add_rect({cursor_x - cap_w * 0.5f, cap_top},
						{cursor_x + cap_w * 0.5f, cap_top + cap_h},
						{
							.fill_color_a	   = theme.color_playhead_fill,
							.fill_color_b	   = theme.color_playhead_fill,
							.outline_color	   = theme.color_accent_green,
							.rounding		   = theme.item_rounding * scale,
							.outline_thickness = scale,
							.rounding_segs	   = 4,
						},
						state,
						draw_order + 1);

		if (font != nullptr && font->face != nullptr)
		{
			char cur_txt[16] = {};
			std::snprintf(cur_txt, sizeof(cur_txt), "%.2fs", self._cursor_time);

			ui::ui_render_state_t text_state = {};
			text_state.pipeline				 = paint.get_pipelines().text_pipeline;

			const ui::vg_text_paint_t cur_paint{
				.font		 = font,
				.color		 = vec4f_t::one,
				.size_px	 = theme.text_small_px_size * scale,
				.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
				.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
			};

			const u32	  len	   = static_cast<u32>(std::strlen(cur_txt));
			const vec2f_t txt_size = ui::vg_canvas_t::measure_text(cur_txt, len, cur_paint);
			canvas.add_text(cur_txt, len, {cursor_x - txt_size.x * 0.5f, cap_top + (cap_h - txt_size.y) * 0.5f}, cur_paint, text_state, draw_order + 2);
		}

		// draggable duration end notch on ruler
		if (self._active_sequence_guid != NULL_SID)
		{
			const f32	  end_x		 = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._sequence.duration * self._pixels_per_second + scroll_x) * scale;
			const bool	  active	 = self._dragging_duration || self._hovering_duration_notch;
			const f32	  notch_w	 = SEQUENCER_DURATION_NOTCH_WIDTH * scale;
			const f32	  notch_top	 = out.pos.y + 3.0f * scale;
			const f32	  notch_bot	 = out.pos.y + out.size.y - 2.0f * scale;
			const vec4f_t notch_fill = active ? theme.color_accent2 : theme.color_panel_light1;
			const vec4f_t notch_edge = active ? theme.color_highlight : theme.color_accent2;

			canvas.add_line({end_x, out.pos.y}, {end_x, out.pos.y + out.size.y}, {.color = notch_edge, .thickness = (active ? 2.0f : 1.5f) * scale}, state, draw_order + 3);

			canvas.add_rect({end_x, notch_top},
							{end_x + notch_w, notch_bot},
							{
								.fill_color_a	   = notch_fill,
								.fill_color_b	   = notch_fill,
								.outline_color	   = notch_edge,
								.rounding		   = theme.item_rounding * scale,
								.outline_thickness = scale,
								.rounding_segs	   = 3,
							},
							state,
							draw_order + 3);

			const f32	  grip_top = notch_top + 4.0f * scale;
			const f32	  grip_bot = notch_bot - 4.0f * scale;
			const vec4f_t grip_col = active ? vec4f_t::one : theme.color_text2;
			canvas.add_line({end_x + 4.0f * scale, grip_top}, {end_x + 4.0f * scale, grip_bot}, {.color = grip_col, .thickness = scale}, state, draw_order + 4);
			canvas.add_line({end_x + 7.0f * scale, grip_top}, {end_x + 7.0f * scale, grip_bot}, {.color = grip_col, .thickness = scale}, state, draw_order + 4);

			if (self._dragging_duration && font != nullptr && font->face != nullptr)
			{
				char dur_txt[16] = {};
				std::snprintf(dur_txt, sizeof(dur_txt), "%.2fs", self._sequence.duration);

				ui::ui_render_state_t text_state = {};
				text_state.pipeline				 = paint.get_pipelines().text_pipeline;

				const ui::vg_text_paint_t dur_paint{
					.font		 = font,
					.color		 = vec4f_t::one,
					.size_px	 = theme.text_small_px_size * scale,
					.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
					.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
				};

				const u32	  len	   = static_cast<u32>(std::strlen(dur_txt));
				const vec2f_t txt_size = ui::vg_canvas_t::measure_text(dur_txt, len, dur_paint);
				const f32	  pad_x	   = 5.0f * scale;
				const f32	  badge_x  = end_x + notch_w + 4.0f * scale;
				const f32	  badge_w  = txt_size.x + pad_x * 2.0f;

				canvas.add_rect({badge_x, notch_top},
								{badge_x + badge_w, notch_bot},
								{
									.fill_color_a	   = theme.color_frame_dark,
									.fill_color_b	   = theme.color_frame_dark,
									.outline_color	   = theme.color_accent2,
									.rounding		   = theme.item_rounding * scale,
									.outline_thickness = scale,
									.rounding_segs	   = 3,
								},
								state,
								draw_order + 4);

				canvas.add_text(dur_txt, len, {badge_x + pad_x, notch_top + (notch_bot - notch_top - txt_size.y) * 0.5f}, dur_paint, text_state, draw_order + 5);
			}
		}

		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}

	void editor_widget_sequencer_t::draw_row_lane(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const row_t&					 row		= *static_cast<const row_t*>(user_data);
		const editor_widget_sequencer_t& self		= *row.owner;
		const ui::layout_tree_t&		 tree		= self._ui->get_tree();
		const ui::layout_out_t&			 out		= tree.out(id);
		const editor_theme_t&			 theme		= editor_theme_t::get();
		const f32						 scale		= ui::get_valid_scale(self._ui->get_ui_scale());
		const u32						 draw_order = tree.draw_order(id);
		ui::ui_render_state_t			 state		= {};
		state.pipeline								= paint.get_pipelines().default_pipeline;

		const vec4f_t bg = row.kind == row_kind_e::slot_header ? theme.color_subgroup_header : (row.is_alt ? theme.color_tree_row_alt : theme.color_frame);
		canvas.add_rect(out.pos, out.pos + out.size, {.fill_color_a = bg, .fill_color_b = bg}, state, draw_order);
		canvas.add_rect({out.pos.x, out.pos.y + out.size.y - scale}, out.pos + out.size, {.fill_color_a = theme.color_tree_row_border, .fill_color_b = theme.color_tree_row_border}, state, draw_order);

		// vertical grid lines
		const f32 step_sec = choose_ruler_step_seconds(self._pixels_per_second);
		const f32 max_t	   = math::max(self._sequence.duration, 1.0f);

		for (f32 t = 0.0f; t <= max_t + step_sec; t += step_sec)
		{
			const f32 x = out.pos.x + (SEQUENCER_TIMELINE_PAD + t * self._pixels_per_second) * scale;
			canvas.add_line({x, out.pos.y}, {x, out.pos.y + out.size.y}, {.color = theme.color_tree_row_border, .thickness = scale}, state, draw_order);
		}

		const f32			  center_y = out.pos.y + out.size.y * 0.5f;
		const font_runtime_t* ui_font  = resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default);

		if (row.kind == row_kind_e::camera_cuts)
		{
			for (size_t i = 0; i < self._sequence.camera_cuts.size(); ++i)
			{
				const sequence_camera_cut_t& cut   = self._sequence.camera_cuts[i];
				const f32					 end_t = (i + 1 < self._sequence.camera_cuts.size()) ? self._sequence.camera_cuts[i + 1].time : self._sequence.duration;
				const f32					 x0	   = out.pos.x + self.time_to_local_x(cut.time) * scale;
				const f32					 x1	   = out.pos.x + self.time_to_local_x(math::max(end_t, cut.time + 0.05f)) * scale;
				const vec4f_t				 fill  = cut.slot_index == SEQUENCE_CAMERA_CUT_NONE_SLOT ? theme.color_panel_light : theme.color_accent1_subtle_bg;
				const vec4f_t				 edge  = cut.slot_index == SEQUENCE_CAMERA_CUT_NONE_SLOT ? theme.color_outline_light : theme.color_accent1_subtle_border;

				canvas.add_rect({x0, out.pos.y + 2.0f * scale},
								{x1, out.pos.y + out.size.y - 2.0f * scale},
								{.fill_color_a = fill, .fill_color_b = fill, .outline_color = edge, .rounding = theme.item_rounding * scale, .outline_thickness = scale, .rounding_segs = 4},
								state,
								draw_order);

				if (ui_font != nullptr && ui_font->face != nullptr)
				{
					const char*			  cam_name	 = (cut.slot_index < self._sequence.slots.size()) ? self._sequence.slots[cut.slot_index].name : "Gameplay Cam";
					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;
					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = theme.color_text0,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};
					canvas.add_text(cam_name, static_cast<u32>(std::strlen(cam_name)), {x0 + 5.0f * scale, out.pos.y + 4.0f * scale}, tp, text_state, draw_order);
				}
			}

			return;
		}

		if (row.kind == row_kind_e::events)
		{
			const f32 sz = SEQUENCER_KEY_RADIUS * scale;

			for (const sequence_event_t& ev : self._sequence.events)
			{
				const f32	  x		  = out.pos.x + self.time_to_local_x(ev.time) * scale;
				const vec2f_t path[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
				canvas.add_convex({path, 4}, {.fill_color_a = theme.color_accent2, .fill_color_b = theme.color_accent2, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);

				if (ui_font != nullptr && ui_font->face != nullptr && ev.name[0] != '\0')
				{
					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;
					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = theme.color_button_warm_text,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};
					canvas.add_text(ev.name, static_cast<u32>(std::strlen(ev.name)), {x + sz + 4.0f * scale, out.pos.y + 4.0f * scale}, tp, text_state, draw_order);
				}
			}

			return;
		}

		if (row.kind == row_kind_e::slot_header)
		{
			// draw dimmed summary diamonds for all child track keyframes
			const f32 sz  = (SEQUENCER_KEY_RADIUS - 1.0f) * scale;
			vec4f_t	  col = theme.color_fold_icon;
			col.w		  = 0.65f;

			for (const sequence_track_def_t& track : self._sequence.tracks)
			{
				if (track.slot_index != row.slot_index)
					continue;

				for (const sequence_key_t& key : track.keys)
				{
					const f32	  x		  = out.pos.x + self.time_to_local_x(key.time) * scale;
					const vec2f_t path[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
					canvas.add_convex({path, 4}, {.fill_color_a = col, .fill_color_b = col, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
				}
			}

			return;
		}

		if (row.track_index >= self._sequence.tracks.size())
			return;

		const sequence_track_def_t&		track = self._sequence.tracks[row.track_index];
		const vector_t<sequence_key_t>& keys  = track.keys;

		if (keys.empty())
			return;

		// draw ON/OFF span bars for entity_enabled and particle_trigger
		if (track.kind == sequence_track_kind_e::entity_enabled || track.kind == sequence_track_kind_e::particle_trigger)
		{
			for (size_t i = 0; i < keys.size(); ++i)
			{
				const bool active = track.kind == sequence_track_kind_e::entity_enabled ? (keys[i].raw_value != 0) : (keys[i].flags != static_cast<u8>(sequence_trigger_action_e::stop));

				if (!active)
					continue;

				const f32 end_t	 = (i + 1 < keys.size()) ? keys[i + 1].time : self._sequence.duration;
				const f32 x0	 = out.pos.x + self.time_to_local_x(keys[i].time) * scale;
				const f32 x1	 = out.pos.x + self.time_to_local_x(math::max(end_t, keys[i].time + 0.05f)) * scale;
				vec4f_t	  bar_bg = track.kind == sequence_track_kind_e::entity_enabled ? theme.color_playhead_fill : theme.color_accent0_dim;
				bar_bg.w		 = 0.45f;

				canvas.add_rect({x0, out.pos.y + 3.0f * scale},
								{x1, out.pos.y + out.size.y - 3.0f * scale},
								{.fill_color_a = bar_bg, .fill_color_b = bar_bg, .outline_color = theme.color_accent_green, .rounding = theme.item_rounding * scale, .outline_thickness = scale, .rounding_segs = 4},
								state,
								draw_order);
			}
		}
		else if (track.kind == sequence_track_kind_e::audio_trigger)
		{
			const editor_asset_manager_t& assets = editor_asset_manager_t::get();

			for (const sequence_key_t& key : keys)
			{
				if (key.flags == static_cast<u8>(sequence_trigger_action_e::stop))
					continue;

				const f32 clip_dur = key.float_value.x > 0.05f ? key.float_value.x : 0.75f;
				const f32 x0	   = out.pos.x + self.time_to_local_x(key.time) * scale;
				const f32 x1	   = out.pos.x + self.time_to_local_x(key.time + clip_dur) * scale;

				canvas.add_rect(
					{x0, out.pos.y + 2.0f * scale},
					{x1, out.pos.y + out.size.y - 2.0f * scale},
					{.fill_color_a = theme.color_accent1_subtle_bg, .fill_color_b = theme.color_accent1_subtle_bg, .outline_color = theme.color_accent1_subtle_border, .rounding = theme.item_rounding * scale, .outline_thickness = scale, .rounding_segs = 4},
					state,
					draw_order);

				if (ui_font != nullptr && ui_font->face != nullptr)
				{
					const editor_asset_t* asset = key.raw_value != NULL_RESOURCE_HANDLE ? assets.find_asset(static_cast<sid_t>(key.raw_value)) : nullptr;
					const char*			  lbl	= "Audio Clip";

					if (asset != nullptr && !asset->runtime.relative_path.empty())
					{
						const char* path = asset->runtime.relative_path.c_str();
						const char* s1	 = std::strrchr(path, '/');
						const char* s2	 = std::strrchr(path, '\\');
						const char* sep	 = s1 > s2 ? s1 : s2;
						lbl				 = sep != nullptr ? (sep + 1) : path;
					}

					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;

					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = theme.color_text0,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};
					canvas.add_text(lbl, static_cast<u32>(std::strlen(lbl)), {x0 + 4.0f * scale, out.pos.y + 4.0f * scale}, tp, text_state, draw_order);
				}
			}
		}
		else if (keys.size() > 1)
		{
			// subtle connecting bar between first and last keyframe
			const f32 x0	   = out.pos.x + self.time_to_local_x(keys.front().time) * scale;
			const f32 x1	   = out.pos.x + self.time_to_local_x(keys.back().time) * scale;
			vec4f_t	  span_col = theme.color_accent1;
			span_col.w		   = 0.22f;
			canvas.add_rect({x0, center_y - scale}, {x1, center_y + scale}, {.fill_color_a = span_col, .fill_color_b = span_col}, state, draw_order);
		}

		// draw individual keyframe markers (shape/color encodes easing preset)
		for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
		{
			const sequence_key_t& key	   = keys[k];
			const bool			  selected = self.is_key_selected(row.track_index, k);
			const f32			  x		   = out.pos.x + self.time_to_local_x(key.time) * scale;
			const f32			  sz	   = (selected ? SEQUENCER_KEY_RADIUS + 1.0f : SEQUENCER_KEY_RADIUS) * scale;

			vec4f_t col = theme.color_accent1;

			if (selected)
				col = theme.color_highlight;
			else if (key.ease == sequence_ease_e::step)
				col = theme.color_accent2;
			else if (key.ease != sequence_ease_e::linear)
				col = theme.color_accent_green;

			if (key.ease == sequence_ease_e::step)
			{
				const f32 half = sz * 0.85f;
				canvas.add_rect({x - half, center_y - half}, {x + half, center_y + half}, {.fill_color_a = col, .fill_color_b = col, .outline_color = selected ? theme.color_text0 : theme.color_frame_dark, .outline_thickness = scale}, state, draw_order);
			}
			else
			{
				if (selected)
				{
					const f32	  ring	  = sz + 1.5f * scale;
					const vec2f_t rpts[4] = {{x, center_y - ring}, {x + ring, center_y}, {x, center_y + ring}, {x - ring, center_y}};
					canvas.add_convex({rpts, 4}, {.fill_color_a = theme.color_text0, .fill_color_b = theme.color_text0, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
				}

				const vec2f_t pts[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
				canvas.add_convex({pts, 4}, {.fill_color_a = col, .fill_color_b = col, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
			}
		}
	}

	void editor_widget_sequencer_t::draw_playhead_overlay(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_sequencer_t& self		= *static_cast<const editor_widget_sequencer_t*>(user_data);
		const ui::layout_tree_t&		 tree		= self._ui->get_tree();
		const ui::layout_out_t&			 out		= tree.out(id);
		const f32						 scroll_x	= tree.in_const(self._right_body).scroll_offset.x;
		const editor_theme_t&			 theme		= editor_theme_t::get();
		const f32						 scale		= ui::get_valid_scale(self._ui->get_ui_scale());
		const u32						 draw_order = tree.draw_order(id);
		ui::ui_render_state_t			 state		= {};
		state.pipeline								= paint.get_pipelines().default_pipeline;

		canvas.push_clip(out.clip, ui::clip_mode_e::scissor_rect);

		// dim area past sequence duration
		const f32	  end_x		 = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._sequence.duration * self._pixels_per_second + scroll_x) * scale;
		const bool	  end_active = self._dragging_duration || self._hovering_duration_notch;
		const f32	  end_thick	 = (end_active ? 2.0f : 1.0f) * scale;
		const vec4f_t end_color	 = end_active ? theme.color_accent2 : theme.color_outline_light;

		if (end_x < out.pos.x + out.size.x)
		{
			const vec4f_t dim = {0.0f, 0.0f, 0.0f, 0.35f};
			canvas.add_rect({end_x, out.pos.y}, out.pos + out.size, {.fill_color_a = dim, .fill_color_b = dim}, state, draw_order);
			canvas.add_line({end_x, out.pos.y}, {end_x, out.pos.y + out.size.y}, {.color = end_color, .thickness = end_thick}, state, draw_order);
		}

		// vertical green playhead line + subtle tint
		const f32 cursor_x = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._cursor_time * self._pixels_per_second + scroll_x) * scale;
		canvas.add_rect({cursor_x - 2.0f * scale, out.pos.y}, {cursor_x + 2.0f * scale, out.pos.y + out.size.y}, {.fill_color_a = theme.color_playhead_tint, .fill_color_b = theme.color_playhead_tint}, state, draw_order);
		canvas.add_line({cursor_x, out.pos.y}, {cursor_x, out.pos.y + out.size.y}, {.color = theme.color_accent_green, .thickness = 1.5f * scale}, state, draw_order);

		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}
}
