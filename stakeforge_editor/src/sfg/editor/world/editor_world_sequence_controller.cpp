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

#include "editor/world/editor_world_sequence_controller.hpp"
#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_command_component_edit.hpp"
#include "editor/commands/editor_command_entity_util.hpp"
#include "editor/commands/editor_commands_sequence.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/sequence_cook.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define SEQUENCER_KEY_TIME_EPS 0.005f

	namespace
	{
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

	void editor_world_sequence_controller_t::init(editor_world_t& editor, editor_world_handle_t handle)
	{
		_editor		= &editor;
		_edit_world = handle;
	}

	void editor_world_sequence_controller_t::uninit()
	{
		set_active(false);
		clear_player();
		_suspended	= false;
		_edit_world = {};
		_editor		= nullptr;
	}

	world_t* editor_world_sequence_controller_t::get_world() const
	{
		return &_editor->get_world();
	}

	void editor_world_sequence_controller_t::set_active(bool active)
	{
		if (_active == active)
			return;

		if (!active)
			restore_base_state();

		_active = active;
		++_visual_revision;
		update_property_listener();

		if (!_active)
		{
			_editing	 = false;
			_before_edit = {};
			_pending_bindings.resize(0);
			editor_command_system_t::get().remove_listener(_command_listener);
			_command_listener = {};
			editor_asset_manager_t::get().get_operations().remove_action_listener(_asset_action_listener);
			_asset_action_listener = {};
			return;
		}

		_command_listener	   = editor_command_system_t::get().add_listener(on_command_event, this, true);
		_asset_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);
		refresh_players();
	}

	void editor_world_sequence_controller_t::clear_player()
	{
		restore_base_state();
		_active_player_entity = NULL_ENTITY_ID;
		_player_guid		  = NULL_ENTITY_GUID;
		_active_sequence_guid = NULL_SID;
		_pending_bindings.resize(0);
		_track_solo.resize(0);
		_sequence	 = {};
		_before_edit = {};
		_editing	 = false;
		_cursor_time = 0.0f;
		++_model_revision;
		++_visual_revision;
	}

	void editor_world_sequence_controller_t::refresh_players()
	{
		if (!_active || _suspended)
			return;

		if (_player_guid != NULL_ENTITY_GUID && select_player_by_entity(get_world()->find_by_guid(_player_guid)))
			return;

		if (!select_player_by_sequence(NULL_SID))
			clear_player();
	}

	bool editor_world_sequence_controller_t::select_player_by_sequence(sid_t sequence_guid)
	{
		world_t*					 world		  = get_world();
		const ecs_component_table_t& alive_table  = world->get_component_table<component_alive_t>();
		const ecs_component_table_t& player_table = world->get_component_table<component_sequence_player_t>();

		const ecs_component_table_ref_t refs[] = {
			alive_table.ref(),
			player_table.ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const component_sequence_player_t& player = row.get<component_sequence_player_t>(1);

			if (sequence_guid != NULL_SID && player.sequence != sequence_guid)
				continue;

			if (select_player_by_entity(row.id))
				return true;
		}

		return false;
	}

	bool editor_world_sequence_controller_t::select_player_by_entity(entity_id_t entity)
	{
		world_t* world = get_world();

		if (!_active || _suspended || entity == NULL_ENTITY_ID || !world->is_alive(entity))
			return false;

		const component_sequence_player_t* player = world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (player == nullptr || player->sequence == NULL_RESOURCE_HANDLE || !load_sequence_from_asset(player->sequence))
			return false;

		const entity_guid_t guid = world->get_entity_guid(entity);

		if (_player_guid != guid || _active_sequence_guid != player->sequence)
		{
			restore_base_state();
			_cursor_time = 0.0f;
			_track_solo.resize(0);
			_pending_bindings.resize(0);
		}

		_active_player_entity = entity;
		_player_guid		  = guid;
		_active_sequence_guid = player->sequence;
		_track_solo.resize(_sequence.tracks.size(), 0);
		++_model_revision;
		++_visual_revision;
		apply_preview_state();
		return true;
	}

	bool editor_world_sequence_controller_t::load_sequence_from_asset(sid_t sequence_guid)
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

		for (sequence_track_def_t& track : loaded.tracks)
		{
			const auto earlier = [](const sequence_key_t& left, const sequence_key_t& right) { return left.time < right.time; };

			if (!std::is_sorted(track.keys.begin(), track.keys.end(), earlier))
				std::stable_sort(track.keys.begin(), track.keys.end(), earlier);
		}

		const auto earlier_event = [](const sequence_event_t& left, const sequence_event_t& right) { return left.time < right.time; };

		if (!std::is_sorted(loaded.events.begin(), loaded.events.end(), earlier_event))
			std::stable_sort(loaded.events.begin(), loaded.events.end(), earlier_event);

		_editing = false;
		_pending_bindings.resize(0);
		_sequence	 = std::move(loaded);
		_cursor_time = math::clamp(_cursor_time, 0.0f, math::max(_sequence.duration, 0.1f));
		return true;
	}

	void editor_world_sequence_controller_t::create_new_sequence_and_player()
	{
		world_t* world = get_world();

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

		select_player_by_entity(entity);
	}

	bool editor_world_sequence_controller_t::rebuild_preview()
	{
		world_t&			   world = *get_world();
		const span_t<const u8> solo{.data = _track_solo.data(), .size = _track_solo.size()};
		resource_header_t	   header  = {};
		ostream_t			   payload = {};

		if (!sequence_cooker_t::cook_from_def(_sequence, header, payload, solo))
			return false;

		resource_manager_t&		resources = resource_manager_t::get();
		istream_t				stream(payload.get_raw(), payload.get_size());
		const bool				create = _preview_resource == NULL_RESOURCE_HANDLE;
		const resource_handle_t handle = create ? hashing_t::generate_guid64() : _preview_resource;
		world.get_sequence_controller().end_preview();

		const resource_state_e state = create ? resources.load_resource_runtime(handle, resource_type_e::sequence, stream, header.dependency_count) : resources.reload_resource_runtime(handle, stream, header.dependency_count);

		if (state == resource_state_e::failed)
			return false;

		_preview_resource = handle;
		return true;
	}

	void editor_world_sequence_controller_t::apply_preview_state(bool rebuild)
	{
		if (!has_active_sequence() || _suspended || get_world()->is_playing())
			return;

		if ((rebuild || _preview_resource == NULL_RESOURCE_HANDLE) && !rebuild_preview())
		{
			restore_base_state();
			return;
		}

		evaluate(true);
	}

	void editor_world_sequence_controller_t::evaluate(bool seek)
	{
		world_t& world = *get_world();

		if (!world.is_alive(_active_player_entity) || world.get_entity_guid(_active_player_entity) != _player_guid)
		{
			clear_player();
			return;
		}

		_cursor_time = math::clamp(_cursor_time, 0.0f, math::max(0.0f, _sequence.duration));
		world.get_sequence_controller().preview(_active_player_entity, _preview_resource, _cursor_time, _is_playing, seek);
	}

	void editor_world_sequence_controller_t::tick(f32 dt)
	{
		if (_suspended || _preview_resource == NULL_RESOURCE_HANDLE)
			return;

		if (!_is_playing)
		{
			if (get_world()->get_sequence_controller().preview_dirty())
				evaluate(true);

			return;
		}

		const f32 duration = _sequence.duration;
		_cursor_time += dt;
		const bool wrapped = _cursor_time >= duration && _loop && duration > 0.0f;

		if (wrapped)
			_cursor_time = math::fmodf(_cursor_time, duration);
		else if (_cursor_time >= duration)
			_is_playing = false;

		++_visual_revision;
		evaluate(wrapped);
	}

	void editor_world_sequence_controller_t::suspend()
	{
		_suspended = true;
		update_property_listener();

		if (_active)
			get_world()->get_sequence_controller().end_preview();
	}

	void editor_world_sequence_controller_t::resume(bool restored)
	{
		_suspended = false;
		update_property_listener();

		if (!restored)
		{
			clear_player();
			return;
		}

		if (!_active)
			return;

		const entity_id_t player = _player_guid == NULL_ENTITY_GUID ? NULL_ENTITY_ID : get_world()->find_by_guid(_player_guid);

		if (player == NULL_ENTITY_ID)
		{
			refresh_players();
			return;
		}

		if (_active_player_entity != player)
		{
			_active_player_entity = player;
			++_model_revision;
			++_visual_revision;
		}

		if (_preview_resource != NULL_RESOURCE_HANDLE)
			evaluate(true);
	}

	void editor_world_sequence_controller_t::restore_base_state()
	{
		_is_playing = false;
		++_visual_revision;

		if (_active || _preview_resource != NULL_RESOURCE_HANDLE)
			get_world()->get_sequence_controller().end_preview();

		if (_preview_resource == NULL_RESOURCE_HANDLE)
			return;

		resource_manager_t::get().unload_resource(_preview_resource);
		_preview_resource = NULL_RESOURCE_HANDLE;
	}

	void editor_world_sequence_controller_t::set_cursor_time(f32 time)
	{
		const f32 max_dur = math::max(_sequence.duration, 0.0f);
		_cursor_time	  = math::clamp(time, 0.0f, max_dur);
		++_visual_revision;

		apply_preview_state(false);
	}

	void editor_world_sequence_controller_t::set_playing(bool playing)
	{
		if (!has_active_sequence() || _is_playing == playing)
			return;

		_is_playing = playing;
		++_visual_revision;
		apply_preview_state(false);
	}

	void editor_world_sequence_controller_t::set_loop(bool loop)
	{
		_loop = loop;
		++_visual_revision;
	}

	void editor_world_sequence_controller_t::set_snap(bool snap)
	{
		_snap = snap;
		++_visual_revision;
	}

	void editor_world_sequence_controller_t::set_auto_key(bool auto_key)
	{
		_auto_key = auto_key;
		++_visual_revision;
		update_property_listener();
	}

	void editor_world_sequence_controller_t::set_preview_camera(bool enabled)
	{
		_pilot_camera = enabled;
		++_visual_revision;
		apply_preview_state(false);
	}

	bool editor_world_sequence_controller_t::get_pilot_camera(camera_override_t& out_camera) const
	{
		if (!_pilot_camera || _suspended || _preview_resource == NULL_RESOURCE_HANDLE)
			return false;

		const world_t& world = *get_world();
		out_camera			 = world.get_sequence_controller().get_preview_camera();

		if (!_sequence.camera_cuts.empty())
			return true;

		const ecs_component_table_t& cameras = world.get_component_table<component_camera_t>();

		for (entity_id_t target : world.get_sequence_controller().get_preview_slots())
		{
			if (target != NULL_ENTITY_ID && cameras.has(target))
			{
				out_camera = {.to = target, .mode = camera_override_mode_e::cut};
				break;
			}
		}

		return true;
	}

	void editor_world_sequence_controller_t::begin_edit()
	{
		_before_edit = _sequence;
		_editing	 = true;
	}

	bool editor_world_sequence_controller_t::commit_edit(const char* debug_name)
	{
		if (!_editing)
			return false;

		_editing = false;
		return commit_sequence_edit(_before_edit, debug_name);
	}

	bool editor_world_sequence_controller_t::commit_sequence_edit(const sequence_def_t& previous, const char* debug_name)
	{
		const bool ok = submit_sequence_edit(previous, debug_name);
		apply_preview_state();
		return ok;
	}

	bool editor_world_sequence_controller_t::submit_sequence_edit(const sequence_def_t& previous, const char* debug_name)
	{
		if (_active_sequence_guid == NULL_SID)
			return false;

		_submitting = true;
		const span_t<const editor_sequence_binding_t> changes{.data = _pending_bindings.data(), .size = _pending_bindings.size()};
		const bool									  ok = editor_command_sequence_edit_t::edit(_active_sequence_guid, previous, _sequence, debug_name, _edit_world, changes);
		_pending_bindings.resize(0);
		_submitting = false;

		if (!ok)
			_sequence = previous;

		++_visual_revision;
		return ok;
	}

	void editor_world_sequence_controller_t::toggle_solo(u32 index)
	{
		if (index >= _sequence.tracks.size())
			return;

		_track_solo.resize(_sequence.tracks.size(), 0);
		_track_solo[index] = _track_solo[index] == 0 ? 1 : 0;
		apply_preview_state();
	}

	void editor_world_sequence_controller_t::remove_track(u32 index)
	{
		if (index >= _sequence.tracks.size())
			return;

		const sequence_def_t previous = _sequence;
		_sequence.tracks.erase(_sequence.tracks.begin() + static_cast<ptrdiff_t>(index));

		if (submit_sequence_edit(previous, "Remove Track") && index < _track_solo.size())
			_track_solo.erase(_track_solo.begin() + static_cast<ptrdiff_t>(index));

		apply_preview_state();
	}

	void editor_world_sequence_controller_t::remove_slot(u16 removed)
	{
		if (removed >= _sequence.slots.size())
			return;

		const sequence_def_t previous = _sequence;
		_sequence.remove_slot(removed);

		if (submit_sequence_edit(previous, "Remove Sequence Slot"))
		{
			for (size_t i = previous.tracks.size(); i > 0; --i)
			{
				if (previous.tracks[i - 1].slot_index == removed && i <= _track_solo.size())
					_track_solo.erase(_track_solo.begin() + static_cast<ptrdiff_t>(i - 1));
			}
		}

		apply_preview_state();
	}

	void editor_world_sequence_controller_t::update_property_listener()
	{
		_editor->get_edit_context().set_property_listener(_active && !_suspended && _auto_key ? on_property_edit : nullptr, this);
	}

	bool editor_world_sequence_controller_t::on_property_edit(const editor_property_edit_t& edit, void* user_data)
	{
		editor_world_sequence_controller_t& self = *static_cast<editor_world_sequence_controller_t*>(user_data);

		if (self._suspended || !self.has_active_sequence() || edit.entities.size == 0)
			return false;

		if (edit.kind == editor_property_kind_e::transform)
			return edit.entities.size == edit.previous.size && self.record_transforms(edit.entities, edit.previous);

		sequence_track_def_t track = {};

		if (edit.kind == editor_property_kind_e::enabled)
		{
			track.kind		 = sequence_track_kind_e::entity_enabled;
			track.value_type = sequence_value_type_e::boolean;
		}
		else
		{
			const editor_property_field_t& field = edit.field;

			if (field.descriptor == nullptr || field.path.size == 0 || field.path.size > SEQUENCE_MAX_FIELD_PATH_DEPTH)
				return false;

			track.kind				= sequence_track_kind_e::reflected_property;
			track.component_type_id = field.component_type;
			track.value_type		= sequence_field_type(*field.descriptor);

			if (track.value_type == sequence_value_type_e::invalid)
				return false;

			track.resource_sub_type_id = track.value_type == sequence_value_type_e::resource_handle ? field.descriptor->sub_type_id : NULL_SID;
			track.field_path_depth	   = static_cast<u8>(field.path.size);
			SFG_MEMCPY(track.field_path, field.path.data, sizeof(sid_t) * field.path.size);
		}

		return self.record_field(edit.entities, track, edit.begin);
	}

	u16 editor_world_sequence_controller_t::ensure_slot_for_entity(entity_id_t entity, bool& out_modified_sequence)
	{
		world_t* world = get_world();

		if (entity == NULL_ENTITY_ID || !world->is_alive(entity) || _active_player_entity == NULL_ENTITY_ID || !world->is_alive(_active_player_entity))
			return UINT16_MAX;

		// check if an existing slot already resolves to this entity
		for (u16 i = 0; i < static_cast<u16>(_sequence.slots.size()); ++i)
		{
			if (resolve_slot_entity(i) == entity)
				return i;
		}

		if (_sequence.slots.size() >= SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
			return UINT16_MAX;

		const char* raw_name = world->get_entity_name(entity);
		const char* base	 = (raw_name != nullptr && raw_name[0] != '\0') ? raw_name : "Entity";
		string_t	slot_str = base;
		sid_t		slot_id	 = hashing_t::to_sid(slot_str.c_str());
		u32			suffix	 = 1;

		while (true)
		{
			bool collision = false;

			for (const sequence_slot_t& existing : _sequence.slots)
			{
				if (existing.slot_id == slot_id)
				{
					collision = true;
					break;
				}
			}

			if (!collision)
				break;

			char buf[SEQUENCE_SLOT_NAME_CAPACITY] = {};
			std::snprintf(buf, sizeof(buf), "%s_%u", base, suffix++);
			slot_str = buf;
			slot_id	 = hashing_t::to_sid(slot_str.c_str());
		}

		sequence_slot_t slot = {};
		slot.slot_id		 = slot_id;
		slot.bind_to_self	 = entity == _active_player_entity;

		const size_t copy_len = math::min(slot_str.size(), static_cast<size_t>(SEQUENCE_SLOT_NAME_CAPACITY - 1));
		SFG_MEMCPY(slot.name, slot_str.data(), copy_len);
		slot.name[copy_len] = '\0';

		const u16 slot_index = static_cast<u16>(_sequence.slots.size());
		_sequence.slots.push_back(slot);
		out_modified_sequence = true;

		if (!slot.bind_to_self)
			_pending_bindings.push_back({.player = world->get_entity_guid(_active_player_entity), .slot = slot_id, .target = world->get_entity_guid(entity)});

		return slot_index;
	}

	void editor_world_sequence_controller_t::bind_slot_to_entity(u16 slot_index, entity_id_t entity)
	{
		world_t* world = get_world();

		if (slot_index >= _sequence.slots.size() || _active_player_entity == NULL_ENTITY_ID || !world->is_alive(_active_player_entity))
			return;

		const sequence_slot_t& slot = _sequence.slots[slot_index];

		if (slot.bind_to_self)
			return;

		const entity_guid_t target = entity != NULL_ENTITY_ID && world->is_alive(entity) ? world->get_entity_guid(entity) : NULL_ENTITY_GUID;
		_pending_bindings.push_back({.player = world->get_entity_guid(_active_player_entity), .slot = slot.slot_id, .target = target});

		if (commit_sequence_edit(_sequence, "Bind Sequence Slot"))
			++_model_revision;
	}

	entity_id_t editor_world_sequence_controller_t::resolve_slot_entity(u16 slot_index) const
	{
		world_t* world = get_world();

		if (slot_index >= _sequence.slots.size() || _active_player_entity == NULL_ENTITY_ID || !world->is_alive(_active_player_entity))
			return NULL_ENTITY_ID;

		const sequence_slot_t& slot = _sequence.slots[slot_index];

		if (slot.bind_to_self)
			return _active_player_entity;

		const component_sequence_player_t* player = world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(_active_player_entity);

		if (player == nullptr)
			return NULL_ENTITY_ID;

		const sid_t slot_id = slot.slot_id != NULL_SID ? slot.slot_id : (slot.name[0] != '\0' ? hashing_t::to_sid(static_cast<const char*>(slot.name)) : NULL_SID);

		for (const editor_sequence_binding_t& pending : _pending_bindings)
		{
			if (pending.slot == slot_id)
				return world->find_by_guid(pending.target);
		}

		const entity_guid_t target = player->get_binding(slot_id);
		return target == NULL_ENTITY_GUID ? NULL_ENTITY_ID : world->find_by_guid(target);
	}

	u32 editor_world_sequence_controller_t::find_track(u16 slot_index, sequence_track_kind_e kind, sid_t component_type_id, const sid_t* field_path, u8 field_path_depth) const
	{
		for (u32 i = 0; i < static_cast<u32>(_sequence.tracks.size()); ++i)
		{
			const sequence_track_def_t& track = _sequence.tracks[i];

			if (track.slot_index != slot_index || track.kind != kind)
				continue;

			if (kind != sequence_track_kind_e::reflected_property)
				return i;

			if (track.component_type_id != component_type_id || track.field_path_depth != field_path_depth)
				continue;

			bool match = true;

			for (u8 d = 0; d < field_path_depth; ++d)
			{
				if (track.field_path[d] != field_path[d])
				{
					match = false;
					break;
				}
			}

			if (match)
				return i;
		}

		return UINT32_MAX;
	}

	bool editor_world_sequence_controller_t::read_live_key_for_track(const sequence_track_def_t& track, entity_id_t target_entity, sequence_key_t& out_key) const
	{
		world_t* world = get_world();

		if (target_entity == NULL_ENTITY_ID || !world->is_alive(target_entity))
			return false;

		switch (track.kind)
		{
		case sequence_track_kind_e::transform_pos: {
			const vec3f_t pos	= world->get_entity_pos_local(target_entity);
			out_key.float_value = vec4f_t(pos.x, pos.y, pos.z, 0.0f);
			return true;
		}
		case sequence_track_kind_e::transform_rot: {
			const quat_t rot	= world->get_entity_rot_local(target_entity);
			out_key.float_value = vec4f_t(rot.x, rot.y, rot.z, rot.w);
			return true;
		}
		case sequence_track_kind_e::transform_scale: {
			const vec3f_t scale = world->get_entity_scale_local(target_entity);
			out_key.float_value = vec4f_t(scale.x, scale.y, scale.z, 0.0f);
			return true;
		}
		case sequence_track_kind_e::entity_enabled: {
			out_key.raw_value = world->is_entity_enabled(target_entity) ? 1 : 0;
			out_key.ease	  = sequence_ease_e::step;
			return true;
		}
		case sequence_track_kind_e::audio_trigger: {
			const component_audio_source_t* audio = world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(target_entity);

			out_key.set_audio_clip({
				.resource = audio != nullptr ? audio->audio : NULL_RESOURCE_HANDLE,
				.volume	  = audio != nullptr ? audio->volume : 1.0f,
				.pitch	  = audio != nullptr ? audio->pitch : 1.0f,
			});

			return true;
		}
		case sequence_track_kind_e::particle_trigger: {
			out_key.set_particle_trigger(sequence_trigger_action_e::play);
			return true;
		}
		case sequence_track_kind_e::look_at: {
			out_key.raw_value	= track.keys.empty() ? static_cast<u64>(SEQUENCE_CAMERA_CUT_NONE_SLOT) : track.keys.back().raw_value;
			out_key.float_value = track.keys.empty() ? vec4f_t(0.0f, 0.0f, 0.0f, 1.0f) : track.keys.back().float_value;
			out_key.ease		= sequence_ease_e::linear;
			return true;
		}
		case sequence_track_kind_e::animation_clip: {
			const component_animation_player_t* anim_player = world->get_component_table<component_animation_player_t>().find_as_const<component_animation_player_t>(target_entity);

			out_key.set_animation_clip({
				.resource  = anim_player != nullptr ? anim_player->animation : NULL_RESOURCE_HANDLE,
				.blend_in  = 0.15f,
				.blend_out = 0.15f,
				.in_place  = true,
			});

			out_key.ease = sequence_ease_e::linear;
			return true;
		}
		case sequence_track_kind_e::reflected_property: {
			ecs_component_table_t* table = world->find_component_table(track.component_type_id);

			if (table == nullptr || !table->has(target_entity))
				return false;

			size_t offset = 0;

			if (!sequence_resolve_field(track.component_type_id, track.field_path, track.field_path_depth, track.value_type, track.resource_sub_type_id, offset))
				return false;

			const u8* ptr = static_cast<const u8*>(table->get(target_entity)) + offset;

			sequence_read_value(ptr, track.value_type, out_key.float_value, out_key.raw_value);

			if (track.value_type == sequence_value_type_e::resource_handle)
				out_key.ease = sequence_ease_e::step;

			return true;
		}
		default:
			return false;
		}
	}

	u32 editor_world_sequence_controller_t::upsert_key_on_track(u32 track_index, const sequence_key_t& key)
	{
		if (track_index >= _sequence.tracks.size())
			return UINT32_MAX;

		vector_t<sequence_key_t>& keys = _sequence.tracks[track_index].keys;

		for (u32 i = 0; i < keys.size(); ++i)
		{
			if (math::abs(keys[i].time - key.time) <= SEQUENCER_KEY_TIME_EPS)
			{
				const sequence_ease_e ease = keys[i].ease;
				keys[i]					   = key;
				keys[i].ease			   = ease;
				return i;
			}
		}

		const auto position = std::upper_bound(keys.begin(), keys.end(), key.time, [](f32 time, const sequence_key_t& existing) { return time < existing.time; });
		const u32  index	= static_cast<u32>(position - keys.begin());
		keys.insert(position, key);
		return index;
	}

	bool editor_world_sequence_controller_t::add_entities(span_t<const entity_id_t> entities)
	{
		if (!has_active_sequence() || entities.size == 0)
			return false;

		const sequence_def_t previous = _sequence;
		bool				 modified = false;

		for (entity_id_t entity : entities)
			ensure_slot_for_entity(entity, modified);

		return modified && commit_sequence_edit(previous, "Add Entity To Sequence");
	}

	void editor_world_sequence_controller_t::toggle_mute(u32 index)
	{
		if (index >= _sequence.tracks.size())
			return;

		const sequence_def_t previous = _sequence;
		_sequence.tracks[index].muted = !_sequence.tracks[index].muted;
		commit_sequence_edit(previous, "Toggle Track Mute");
	}

	u32 editor_world_sequence_controller_t::add_event(f32 time)
	{
		const sequence_def_t previous = _sequence;
		sequence_event_t	 event	  = {};
		std::snprintf(event.name, sizeof(event.name), "Event_%zu", _sequence.events.size() + 1);
		event.event_id		= hashing_t::to_sid(static_cast<const char*>(event.name));
		event.time			= snap_time(time);
		const auto position = std::upper_bound(_sequence.events.begin(), _sequence.events.end(), event.time, [](f32 t, const sequence_event_t& existing) { return t < existing.time; });
		const u32  index	= static_cast<u32>(position - _sequence.events.begin());
		_sequence.events.insert(position, event);
		return commit_sequence_edit(previous, "Add Sequence Event") ? index : UINT32_MAX;
	}

	void editor_world_sequence_controller_t::add_track(const sequence_track_def_t& track)
	{
		if (track.slot_index >= _sequence.slots.size() || track.field_path_depth > SEQUENCE_MAX_FIELD_PATH_DEPTH)
			return;

		const sequence_def_t previous = _sequence;
		u32					 index	  = find_track(track.slot_index, track.kind, track.component_type_id, track.field_path, track.field_path_depth);

		if (index == UINT32_MAX)
		{
			index = static_cast<u32>(_sequence.tracks.size());
			_sequence.tracks.push_back(track);
		}

		const entity_id_t target = resolve_slot_entity(_sequence.tracks[index].slot_index);

		if (target != NULL_ENTITY_ID)
			sample_key(index, target, _cursor_time);

		commit_sequence_edit(previous, "Add Sequence Track");
	}

	u32 editor_world_sequence_controller_t::sample_key(u32 index, entity_id_t entity, f32 time)
	{
		const sequence_track_def_t& track = _sequence.tracks[index];
		sequence_key_t				key	  = {};
		key.time						  = snap_time(time);
		key.ease = (track.value_type == sequence_value_type_e::boolean || track.value_type == sequence_value_type_e::resource_handle || track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger)
					   ? sequence_ease_e::step
					   : sequence_ease_e::linear;

		if (!read_live_key_for_track(track, entity, key))
			return UINT32_MAX;

		return upsert_key_on_track(index, key);
	}

	u32 editor_world_sequence_controller_t::add_key(u32 index, f32 time)
	{
		if (index >= _sequence.tracks.size())
			return UINT32_MAX;

		const entity_id_t target = resolve_slot_entity(_sequence.tracks[index].slot_index);

		if (target == NULL_ENTITY_ID)
			return UINT32_MAX;

		const sequence_def_t previous = _sequence;
		const u32			 key	  = sample_key(index, target, time);
		return key != UINT32_MAX && commit_sequence_edit(previous, "Add Keyframe") ? key : UINT32_MAX;
	}

	bool editor_world_sequence_controller_t::has_any_solo_track() const
	{
		for (u8 s : _track_solo)
		{
			if (s != 0)
				return true;
		}

		return false;
	}

	bool editor_world_sequence_controller_t::is_track_solo(u32 track_index) const
	{
		return track_index < _track_solo.size() && _track_solo[track_index] != 0;
	}

	bool editor_world_sequence_controller_t::is_track_suppressed(u32 track_index) const
	{
		if (track_index >= _sequence.tracks.size())
			return true;

		if (has_any_solo_track())
			return !is_track_solo(track_index);

		return _sequence.tracks[track_index].muted;
	}

	bool editor_world_sequence_controller_t::get_audio_clip_natural_duration(const sequence_track_def_t& track, const sequence_key_t& key, f32& out_natural_dur) const
	{
		const world_t*					world  = get_world();
		const entity_id_t				entity = resolve_slot_entity(track.slot_index);
		const component_audio_source_t* source = entity != NULL_ENTITY_ID ? world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(entity) : nullptr;
		const sequence_audio_clip_t		clip   = source != nullptr ? key.get_audio_clip(source->audio, source->volume, source->pitch) : key.get_audio_clip(NULL_RESOURCE_HANDLE, 1.0f, 1.0f);
		out_natural_dur						   = clip.get_natural_duration();
		return out_natural_dur > 0.0f;
	}

	f32 editor_world_sequence_controller_t::resolve_audio_clip_duration(const sequence_track_def_t& track, const sequence_key_t& key) const
	{
		f32 natural = 0.0f;

		if (key.float_value.x <= 0.01f)
			get_audio_clip_natural_duration(track, key, natural);

		return key.get_audio_clip(NULL_RESOURCE_HANDLE, 1.0f, 1.0f).get_duration(natural);
	}

	bool editor_world_sequence_controller_t::get_anim_clip_cycle_durations(const sequence_key_t& key, f32& out_first_cycle, f32& out_loop_period) const
	{
		out_first_cycle = 0.0f;
		out_loop_period = 0.0f;

		if (key.raw_value == NULL_RESOURCE_HANDLE)
			return false;

		const animation_runtime_t* anim = resource_manager_t::get().find_runtime<animation_runtime_t>(static_cast<resource_handle_t>(key.raw_value));

		if (anim == nullptr || anim->duration <= 0.01f)
			return false;

		sequence_animation_clip_t clip = key.get_animation_clip();
		clip.duration				   = 0.0f;
		out_first_cycle				   = clip.get_duration(anim->duration);
		out_loop_period				   = math::max(anim->duration / clip.speed, 0.05f);
		return true;
	}

	f32 editor_world_sequence_controller_t::resolve_anim_clip_duration(const sequence_key_t& key) const
	{
		if (key.float_value.x > 0.01f)
			return key.float_value.x;

		f32 first_cycle = 0.0f;
		f32 loop_period = 0.0f;

		if (get_anim_clip_cycle_durations(key, first_cycle, loop_period))
			return first_cycle;

		return 1.0f;
	}

	f32 editor_world_sequence_controller_t::snap_time(f32 time) const
	{
		const f32 clamped = math::clamp(time, 0.0f, math::max(_sequence.duration, 0.0f));

		if (!_snap)
			return clamped;

		const f32 fps = math::max(_sequence.fps, 1.0f);
		return math::round(clamped * fps) / fps;
	}

	bool editor_world_sequence_controller_t::has_track_for_property(entity_id_t entity, sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, bool& out_has_key_at_cursor) const
	{
		out_has_key_at_cursor = false;

		if (!has_active_sequence() || entity == NULL_ENTITY_ID)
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

	bool editor_world_sequence_controller_t::has_transform_track(entity_id_t entity, sequence_track_kind_e kind, bool& out_has_key_at_cursor) const
	{
		out_has_key_at_cursor = false;

		if (!has_active_sequence() || entity == NULL_ENTITY_ID)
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

	bool editor_world_sequence_controller_t::finish_recording(const sequence_def_t& previous, bool ok, const char* name)
	{
		if (!ok)
		{
			_sequence = previous;
			_pending_bindings.resize(0);
			return false;
		}

		if (!commit_sequence_edit(previous, name))
			return false;

		++_model_revision;
		return true;
	}

	bool editor_world_sequence_controller_t::record_transforms(span_t<const entity_id_t> entities, span_t<const component_transform_t> previous)
	{
		world_t* world = get_world();

		if (!has_active_sequence() || world->is_playing())
			return false;

		const sequence_def_t before	 = _sequence;
		bool				 changed = false;

		for (size_t i = 0; i < entities.size; ++i)
		{
			const entity_id_t			 entity	 = entities.data[i];
			const component_transform_t& initial = previous.data[i];
			const bool					 pos	 = !world->get_entity_pos_local(entity).equals(initial.pos, 0.0001f);
			const bool					 rot	 = math::abs(world->get_entity_rot_local(entity).dot(initial.rot)) < 0.99999f;
			const bool					 scale	 = !world->get_entity_scale_local(entity).equals(initial.scale, 0.0001f);

			if (!pos && !rot && !scale)
				continue;

			if (!insert_transform_keys(entity, pos, rot, scale, &initial))
				return finish_recording(before, false, "Key Transform");

			changed = true;
		}

		return changed && finish_recording(before, true, "Key Transform");
	}

	bool editor_world_sequence_controller_t::record_field(span_t<const entity_id_t> entities, const sequence_track_def_t& track, bool begin)
	{
		world_t* world = get_world();

		if (!has_active_sequence() || world->is_playing())
			return false;

		if (begin)
		{
			for (entity_id_t entity : entities)
				world->get_sequence_controller().capture_preview_value(entity, track);

			return true;
		}

		const sequence_def_t before = _sequence;

		for (entity_id_t entity : entities)
		{
			if (!insert_live_key(entity, track))
				return finish_recording(before, false, "Key Property");
		}

		return finish_recording(before, true, "Key Property");
	}

	bool editor_world_sequence_controller_t::insert_live_key(entity_id_t entity, const sequence_track_def_t& track)
	{
		bool	  modified = false;
		const u16 slot	   = ensure_slot_for_entity(entity, modified);

		if (slot == UINT16_MAX)
			return false;

		u32 index = find_track(slot, track.kind, track.component_type_id, track.field_path, track.field_path_depth);

		if (index == UINT32_MAX)
		{
			index = static_cast<u32>(_sequence.tracks.size());
			_sequence.tracks.push_back(track);
			_sequence.tracks.back().slot_index = slot;
		}

		return sample_key(index, entity, _cursor_time) != UINT32_MAX;
	}

	bool editor_world_sequence_controller_t::insert_transform_keys(entity_id_t entity, bool pos, bool rot, bool scale, const component_transform_t* previous)
	{
		const auto insert = [&](sequence_track_kind_e kind, const vec4f_t& value) {
			const sequence_track_def_t track{.kind = kind, .value_type = kind == sequence_track_kind_e::transform_rot ? sequence_value_type_e::quat : sequence_value_type_e::vec3f};

			if (previous != nullptr)
			{
				const sequence_key_t initial{.float_value = value};
				get_world()->get_sequence_controller().capture_preview_value(entity, track, &initial);
			}

			return insert_live_key(entity, track);
		};

		if (pos && !insert(sequence_track_kind_e::transform_pos, previous == nullptr ? vec4f_t::zero : vec4f_t{previous->pos.x, previous->pos.y, previous->pos.z, 0.0f}))
			return false;

		if (rot && !insert(sequence_track_kind_e::transform_rot, previous == nullptr ? vec4f_t::zero : vec4f_t{previous->rot.x, previous->rot.y, previous->rot.z, previous->rot.w}))
			return false;

		return !scale || insert(sequence_track_kind_e::transform_scale, previous == nullptr ? vec4f_t::zero : vec4f_t{previous->scale.x, previous->scale.y, previous->scale.z, 0.0f});
	}

	bool editor_world_sequence_controller_t::key_reflected_property(span_t<const entity_id_t> entities, const editor_property_field_t& field)
	{
		return on_property_edit({.entities = entities, .field = field}, this);
	}

	bool editor_world_sequence_controller_t::key_entity_transform(entity_id_t entity, bool key_pos, bool key_rot, bool key_scale)
	{
		if (!has_active_sequence() || _suspended || get_world()->is_playing() || (!key_pos && !key_rot && !key_scale))
			return false;

		const sequence_def_t previous = _sequence;
		return finish_recording(previous, insert_transform_keys(entity, key_pos, key_rot, key_scale, nullptr), "Key Transform");
	}

	void editor_world_sequence_controller_t::draw_viewport_debug(span_t<const entity_id_t> selected_entities) const
	{
		if (!has_active_sequence() || _suspended || _sequence.tracks.empty())
			return;

		world_t&			  world		 = *get_world();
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

	void editor_world_sequence_controller_t::on_command_event(editor_command_system_t& system, const editor_command_t& command, void* user_data)
	{
		editor_world_sequence_controller_t& self = *static_cast<editor_world_sequence_controller_t*>(user_data);

		if (command.type == editor_command_type_e::component_edit && command.world == self._edit_world)
		{
			const editor_command_component_edit_payload_t& payload = system.get_payload_as<editor_command_component_edit_payload_t>(command);

			if (payload.component_type != type_id_t<component_sequence_player_t>::value)
				return;

			world_t*					world	 = self.get_world();
			frame_vector_t<entity_id_t> entities = {};

			if (!editor_command_entity_util_t::resolve_entities(*world, system.get_aux_data(), payload.entity_guids, entities))
				return;

			for (entity_id_t entity : entities)
				world->get_sequence_controller().invalidate_bindings(entity);

			self.refresh_players();

			return;
		}

		if (command.type == editor_command_type_e::sequence_edit && !self._submitting && self._active_sequence_guid != NULL_SID)
		{
			const editor_command_sequence_edit_payload_t& change = system.get_payload_as<editor_command_sequence_edit_payload_t>(command);

			if (change.sequence_id != self._active_sequence_guid)
				return;

			self.refresh_players();
			return;
		}

		if (command.entity_generation && command.world == self._edit_world)
			self.refresh_players();
	}

	void editor_world_sequence_controller_t::on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data)
	{
		editor_world_sequence_controller_t& self = *static_cast<editor_world_sequence_controller_t*>(user_data);

		if (self._active_sequence_guid == NULL_SID || self._submitting)
			return;

		for (size_t i = 0; i < asset_ids.size; ++i)
		{
			if (asset_ids.data[i] != self._active_sequence_guid)
				continue;

			if (action == editor_asset_action_e::deleted)
				self.refresh_players();
			else if (action == editor_asset_action_e::moved)
				++self._model_revision;

			return;
		}
	}
}
