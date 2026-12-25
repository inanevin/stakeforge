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

#include "core/runtime/world/world_sequence_controller.hpp"

#include "core/common/hashing.hpp"
#include "core/data/frame_vector.hpp"
#include "core/io/assert.hpp"
#include "core/math/color.hpp"
#include "core/math/math.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/memory/bump_allocator.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/world/world_audio_controller.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/runtime/animation/animation_processor.hpp"
#include "core/runtime/resources/animation.hpp"
#include "core/runtime/resources/audio.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/sequence.hpp"
#include "core/runtime/world/ecs.hpp"
#include "core/runtime/world/engine_components.hpp"
#include "core/runtime/world/system_components.hpp"
#include "core/runtime/world/world.hpp"

#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		bool is_float_value_type(sequence_value_type_e value_type)
		{
			return value_type == sequence_value_type_e::f32 || value_type == sequence_value_type_e::vec2f || value_type == sequence_value_type_e::vec3f || value_type == sequence_value_type_e::vec4f || value_type == sequence_value_type_e::color;
		}
	}

	void world_sequence_controller_t::on_resource_reload(resource_manager_t& resource_manager, sid_t resource_id, resource_type_e resource_type, void* user_data)
	{
		world_sequence_controller_t& self = *static_cast<world_sequence_controller_t*>(user_data);

		const auto invalidate = [&](component_system_sequence_player_t& runtime) {
			if (runtime.sequence == resource_id)
				runtime.bindings_dirty = true;

			if (!runtime.bindings || (resource_type != resource_type_e::animation && resource_type != resource_type_e::audio))
				return;

			for (const clip_t& clip : self._aux.get<bindings_t>(runtime.bindings)->clips)
			{
				if (clip.resource == resource_id)
				{
					runtime.bindings_dirty = true;
					break;
				}
			}
		};

		const ecs_component_table_ref_t refs[] = {self._world->get_component_table<component_system_sequence_player_t>().ref()};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			invalidate(row.get_mutable<component_system_sequence_player_t>(0));

		invalidate(self._preview);
	}

	void world_sequence_controller_t::init(world_t& world, u32 page_size)
	{
		_world					  = &world;
		_resource_reload_listener = resource_manager_t::get().add_reload_listener(on_resource_reload, this);
		_aux.init(page_size);
	}

	void world_sequence_controller_t::uninit()
	{
		clear();
		resource_manager_t::get().remove_reload_listener(_resource_reload_listener);
		_resource_reload_listener = {};
		_aux.uninit();
		_world = nullptr;
	}

	bool world_sequence_controller_t::clear()
	{
		bool resources_changed = release_tracks(_preview);
		_preview_entity		   = NULL_ENTITY_ID;
		_preview			   = {};
		_preview_camera		   = {};

		ecs_component_table_t&			systems = _world->get_component_table<component_system_sequence_player_t>();
		const ecs_component_table_ref_t refs[]	= {systems.ref()};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			resources_changed |= release_tracks(row.get_mutable<component_system_sequence_player_t>(0));

		systems.clear();
		SFG_ASSERT(_snapshot_owners.empty());
		return resources_changed;
	}

	void world_sequence_controller_t::begin_play()
	{
		SFG_ASSERT(_world != nullptr);

		ecs_component_table_t& player_table	  = _world->get_component_table<component_sequence_player_t>();
		ecs_component_table_t& alive_table	  = _world->get_component_table<component_alive_t>();
		ecs_component_table_t& disabled_table = _world->get_component_table<component_disabled_t>();

		const ecs_component_table_ref_t refs[] = {
			alive_table.ref(),
			player_table.ref(),
			!disabled_table.ref(),
		};

		frame_vector_t<entity_id_t> start_entities = {};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const component_sequence_player_t& player = row.get<component_sequence_player_t>(1);

			if (player.play_on_start && player.sequence != NULL_RESOURCE_HANDLE)
				start_entities.push_back(row.id);
		}

		for (entity_id_t entity : start_entities)
		{
			if (!is_playing(entity))
				play(entity, true);
		}
	}

	void world_sequence_controller_t::end_play()
	{
		SFG_ASSERT(_world != nullptr);

		const bool resources_changed = clear();

		if (resources_changed)
			world_util_t::sync_resources(*_world);
	}

	void world_sequence_controller_t::destroy_entity(entity_id_t entity)
	{
		SFG_ASSERT(_world != nullptr);

		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t* sys			 = system_table.find_as<component_system_sequence_player_t>(entity);

		if (sys != nullptr)
		{
			release_tracks(*sys);
			system_table.remove(entity);
		}

		if (_preview_entity == entity)
			release_preview();

		if (_preview_camera.from == entity || _preview_camera.to == entity)
			_preview_camera = {};

		_snapshot_owners.erase(entity);

		const auto detach = [&](component_system_sequence_player_t& runtime) {
			if (!runtime.bindings)
				return;

			bindings_t& bindings = *_aux.get<bindings_t>(runtime.bindings);

			for (entity_id_t& slot : bindings.slots)
			{
				if (slot == entity)
					slot = NULL_ENTITY_ID;
			}

			for (resolved_track_t& track : bindings.tracks)
			{
				if (track.entity != entity)
					continue;

				if (track.kind == sequence_track_kind_e::audio_trigger)
					_world->get_audio_controller().stop_clip(track.voice);

				track.valid	 = false;
				track.entity = NULL_ENTITY_ID;
			}

			for (captured_value_t& captured : snapshot_values(runtime))
			{
				if (captured.entity == entity)
					captured.entity = NULL_ENTITY_ID;
			}
		};

		const ecs_component_table_ref_t refs[] = {system_table.ref()};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			detach(row.get_mutable<component_system_sequence_player_t>(0));

		detach(_preview);
	}

	void world_sequence_controller_t::invalidate_bindings(entity_id_t entity)
	{
		ecs_component_table_t& systems = _world->get_component_table<component_system_sequence_player_t>();

		if (entity == NULL_ENTITY_ID)
		{
			const ecs_component_table_ref_t refs[] = {systems.ref()};

			for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
				row.get_mutable<component_system_sequence_player_t>(0).bindings_dirty = true;
		}
		else if (component_system_sequence_player_t* sys = systems.find_as<component_system_sequence_player_t>(entity))
			sys->bindings_dirty = true;

		if (entity == NULL_ENTITY_ID || _preview_entity == entity)
			_preview.bindings_dirty = true;
	}

	bool world_sequence_controller_t::prepare(entity_id_t entity, component_system_sequence_player_t& sys, const component_sequence_player_t& player, const sequence_runtime_t& sequence)
	{
		bool resources_changed = false;

		if (sys.bindings_dirty || sys.sequence != player.sequence || sys.table_revision != _world->get_component_table_revision())
		{
			resources_changed = release_tracks(sys);
			sys.sequence	  = player.sequence;
			resolve_bindings(entity, sys, player, sequence);

			if (sequence.camera_cut_count != 0)
				sys.camera_override = _world->get_camera_controller().create_override();
		}

		if (player.restore_on_stop && !sys.snapshot_captured)
			capture_snapshot(sys, sequence);

		return resources_changed;
	}

	void world_sequence_controller_t::tick(f32 delta_time)
	{
		ZoneScoped;

		struct pending_t
		{
			const sequence_runtime_t*			sequence = nullptr;
			component_system_sequence_player_t* sys		 = nullptr;
			entity_id_t							entity	 = NULL_ENTITY_ID;
			bindings_t*							bindings = nullptr;
			evaluation_t						sample	 = {};
			bool								finished = false;
		};

		ecs_component_table_t& systems = _world->get_component_table<component_system_sequence_player_t>();

		if (systems.is_empty())
			return;

		const ecs_component_table_t& disabled = _world->get_component_table<component_disabled_t>();

		const ecs_component_table_ref_t refs[] = {
			systems.ref(),
			_world->get_component_table<component_sequence_player_t>().ref().optional(),
		};

		frame_vector_t<entity_id_t> removed			  = {};
		frame_vector_t<pending_t>	pending			  = {};
		bool						resources_changed = false;

		// ECS visits set bits in ascending entity order. Defer structural changes while rows are borrowed.
		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			component_system_sequence_player_t& sys	   = row.get_mutable<component_system_sequence_player_t>(0);
			const component_sequence_player_t*	player = static_cast<const component_sequence_player_t*>(row.components[1]);

			if (player == nullptr || disabled.has(row.id) || player->sequence == NULL_RESOURCE_HANDLE)
			{
				resources_changed |= release_tracks(sys);
				removed.push_back(row.id);
				continue;
			}

			if (!sys.playing && !sys.bindings)
				continue;

			const bool paused = !sys.playing && !sys.bindings_dirty && sys.sequence == player->sequence && sys.table_revision == _world->get_component_table_revision();

			if (paused)
			{
				if (sys.camera_override.is_null())
					continue;

				world_camera_controller_t& cameras = _world->get_camera_controller();
				camera_override_t		   camera  = cameras.get_override(sys.camera_override);

				if (camera.priority != player->camera_priority || camera.prev_alpha != camera.alpha)
				{
					camera.priority	  = player->camera_priority;
					camera.prev_alpha = camera.alpha;
					cameras.set_override(sys.camera_override, camera);
				}

				continue;
			}

			const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

			if (sequence == nullptr)
			{
				resources_changed |= release_tracks(sys);
				removed.push_back(row.id);
				continue;
			}

			resources_changed |= prepare(row.id, sys, *player, *sequence);
			const f32  duration = sequence->duration;
			const f32  speed	= sys.playing ? math::max(player->speed, 0.0f) : 0.0f;
			const f32  next		= sys.current_time + delta_time * speed;
			const bool wrapped	= sys.playing && player->loop && duration > 0.0f && next >= duration;
			const bool finished = sys.playing && !player->loop && next >= duration;
			const f32  time		= wrapped ? math::fmodf(next, duration) : math::min(next, duration);

			const evaluation_t sample{
				.time			 = time,
				.previous		 = sys.previous_time,
				.speed			 = speed,
				.camera_priority = player->camera_priority,
				.wrapped		 = wrapped,
				.triggers		 = sys.playing,
				.sound			 = sys.playing,
			};

			pending.push_back({.sequence = sequence, .sys = &sys, .entity = row.id, .bindings = _aux.get<bindings_t>(sys.bindings), .sample = sample, .finished = finished});
			sys.previous_time = time;
			sys.current_time  = time;
		}

		if (pending.empty() && removed.empty())
			return;

		bool dirty = false;

		for (const pending_t& step : pending)
			dirty |= evaluate(*step.sys, *step.bindings, *step.sequence, step.sample, resources_changed);

		if (dirty)
			_world->update_world_transforms();

		dirty = false;

		for (const pending_t& step : pending)
			dirty |= evaluate_constraints(*step.bindings, *step.sequence, step.sample.time);

		if (dirty)
			_world->update_world_transforms();

		for (const pending_t& step : pending)
		{
			if (step.bindings->clips.size != 0)
				evaluate_media(*step.bindings, *step.sequence, step.sample);
		}

		for (entity_id_t entity : removed)
			systems.remove(entity);

		// callbacks can destroy players or start new ones
		for (const pending_t& step : pending)
		{
			if ((!step.finished && step.sequence->event_count == 0) || !is_playing(step.entity))
				continue;

			const sequence_runtime_t& sequence = *step.sequence;

			if (step.sample.wrapped)
				dispatch_events(step.entity, sequence.events, sequence.event_count, step.sample.previous, sequence.duration);

			if (is_playing(step.entity))
				dispatch_events(step.entity, sequence.events, sequence.event_count, step.sample.wrapped ? -1.0f : step.sample.previous, step.sample.time);

			if (step.finished && is_playing(step.entity) && get_time(step.entity) == step.sample.time)
			{
				resources_changed |= release_tracks(systems.get_as<component_system_sequence_player_t>(step.entity));
				systems.remove(step.entity);
				_world->on_sequence_finished(step.entity);
			}
		}

		if (resources_changed)
			world_util_t::sync_resources(*_world);
	}

	bool world_sequence_controller_t::play(entity_id_t entity, bool restart)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (!_world->is_entity_enabled(entity) || player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return false;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return false;

		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys			 = system_table.add_or_get_as<component_system_sequence_player_t>(entity);

		const bool resources_changed = prepare(entity, sys, *player, *sequence);

		if (resources_changed)
			world_util_t::sync_resources(*_world);

		if (restart)
		{
			stop_runtime_audio(sys);
			sys.current_time  = 0.0f;
			sys.previous_time = -1.0f;
			sys.started		  = false;
		}

		sys.playing = true;

		if (!sys.started)
		{
			sys.started = true;
			_world->on_sequence_started(entity);
		}

		return true;
	}

	void world_sequence_controller_t::pause(entity_id_t entity)
	{
		SFG_ASSERT(_world != nullptr);

		component_system_sequence_player_t* sys = _world->get_component_table<component_system_sequence_player_t>().find_as<component_system_sequence_player_t>(entity);

		if (sys != nullptr)
		{
			sys->playing = false;

			stop_runtime_audio(*sys);
		}
	}

	void world_sequence_controller_t::stop(entity_id_t entity)
	{
		SFG_ASSERT(_world != nullptr);

		ecs_component_table_t&				systems = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t* sys		= systems.find_as<component_system_sequence_player_t>(entity);

		if (sys == nullptr)
			return;

		const bool resources_changed = release_tracks(*sys, true);
		systems.remove(entity);

		if (resources_changed)
			world_util_t::sync_resources(*_world);
	}

	void world_sequence_controller_t::skip_to_end(entity_id_t entity, bool fire_remaining_events)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (!_world->is_entity_enabled(entity) || player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return;

		ecs_component_table_t&				system_table	  = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys				  = system_table.add_or_get_as<component_system_sequence_player_t>(entity);
		bool								resources_changed = prepare(entity, sys, *player, *sequence);
		const f32							prev_time		  = sys.previous_time;
		const f32							end_time		  = sequence->duration;
		resources_changed |= evaluate_immediate(sys, *sequence, {.time = end_time, .camera_priority = player->camera_priority, .seek = true});
		resources_changed |= release_tracks(sys, true);
		sys = {.current_time = end_time, .previous_time = end_time};

		if (fire_remaining_events && sequence->event_count > 0 && prev_time < end_time)
			dispatch_events(entity, sequence->events, sequence->event_count, prev_time, end_time);

		if (resources_changed)
			world_util_t::sync_resources(*_world);

		if (_world->is_alive(entity))
			_world->on_sequence_finished(entity);
	}

	void world_sequence_controller_t::seek(entity_id_t entity, f32 time, bool evaluate)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (!_world->is_entity_enabled(entity) || player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return;

		const f32							clamped_time = math::clamp(time, 0.0f, math::max(sequence->duration, 0.0f));
		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys			 = system_table.add_or_get_as<component_system_sequence_player_t>(entity);
		sys.current_time								 = clamped_time;
		sys.previous_time								 = clamped_time;

		stop_runtime_audio(sys);

		if (evaluate)
			evaluate_at_time(entity, clamped_time);
	}

	void world_sequence_controller_t::set_speed(entity_id_t entity, f32 speed)
	{
		SFG_ASSERT(_world != nullptr);

		component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as<component_sequence_player_t>(entity);

		if (player != nullptr)
			player->speed = math::max(speed, 0.0f);
	}

	void world_sequence_controller_t::rebind_slot(entity_id_t entity, sid_t slot_id, entity_id_t target_entity)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as<component_sequence_player_t>(entity);

		if (player == nullptr)
			return;

		const entity_guid_t target_guid = (target_entity != NULL_ENTITY_ID && _world->is_alive(target_entity)) ? _world->get_entity_guid(target_entity) : NULL_ENTITY_GUID;

		if (!player->bind(slot_id, target_guid))
		{
			SFG_ERR("sequence binding capacity exceeded on entity {0}", entity);
			return;
		}

		component_system_sequence_player_t* sys = _world->get_component_table<component_system_sequence_player_t>().find_as<component_system_sequence_player_t>(entity);

		if (sys != nullptr)
			sys->bindings_dirty = true;
	}

	void world_sequence_controller_t::evaluate_at_time(entity_id_t entity, f32 time)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (!_world->is_entity_enabled(entity) || player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return;

		ecs_component_table_t&				system_table	  = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys				  = system_table.add_or_get_as<component_system_sequence_player_t>(entity);
		bool								resources_changed = prepare(entity, sys, *player, *sequence);
		const f32							clamped			  = math::clamp(time, 0.0f, sequence->duration);
		resources_changed |= evaluate_immediate(sys, *sequence, {.time = clamped, .speed = player->speed, .camera_priority = player->camera_priority, .sound = sys.playing, .seek = true});

		if (resources_changed)
			world_util_t::sync_resources(*_world);
	}

	bool world_sequence_controller_t::preview_dirty() const
	{
		if (_preview.bindings_dirty || _preview.table_revision != _world->get_component_table_revision())
			return true;

		if (!_preview.bindings)
			return false;

		const entity_id_t pending = _aux.get<bindings_t>(_preview.bindings)->pending_skeleton;
		return pending != NULL_ENTITY_ID && _world->get_component_table<component_system_skeleton_t>().has(pending);
	}

	void world_sequence_controller_t::preview(entity_id_t entity, resource_handle_t handle, f32 time, bool playing, bool seek)
	{
		const component_sequence_player_t* player	= _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);
		const sequence_runtime_t*		   sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(handle);

		if (player == nullptr || sequence == nullptr || _world->is_playing())
		{
			end_preview();
			return;
		}

		bool resources_changed = false;

		if (preview_dirty() || _preview.sequence != handle || _preview_entity != entity)
		{
			resources_changed = release_preview();
			_preview_entity	  = entity;
			_preview.sequence = handle;
			resolve_bindings(entity, _preview, *player, *sequence);
			capture_snapshot(_preview, *sequence);
		}

		resources_changed |= evaluate_immediate(_preview, *sequence, {.time = time, .sound = playing, .preview = true, .seek = seek});

		if (resources_changed)
			world_util_t::sync_resources(*_world);
	}

	span_t<const entity_id_t> world_sequence_controller_t::get_preview_slots() const
	{
		if (!_preview.bindings)
			return {};

		const span_t<entity_id_t>& slots = _aux.get<bindings_t>(_preview.bindings)->slots;
		return {.data = slots.data, .size = slots.size};
	}

	void world_sequence_controller_t::end_preview()
	{
		const bool resources_changed = release_preview();

		if (resources_changed)
			world_util_t::sync_resources(*_world);
	}

	bool world_sequence_controller_t::release_preview()
	{
		const bool resources_changed = release_tracks(_preview, true);
		_preview_entity				 = NULL_ENTITY_ID;
		_preview					 = {};
		_preview_camera				 = {};
		return resources_changed;
	}

	bool world_sequence_controller_t::evaluate(component_system_sequence_player_t& runtime, const bindings_t& bindings, const sequence_runtime_t& sequence, const evaluation_t& sample, bool& resources_changed)
	{
		bool dirty = false;

		for (u32 i = 0; i < bindings.constraint_begin; ++i)
		{
			const resolved_track_t& resolved = bindings.tracks[i];

			if (!resolved.valid)
				continue;

			const sequence_track_runtime_t& track = sequence.tracks[resolved.track_index];
			const sequence_key_t*			keys  = sequence.keys + track.key_offset;

			if (resolved.kind == sequence_track_kind_e::particle_trigger)
			{
				if (!sample.triggers)
					continue;

				if (sample.wrapped)
					apply_track_triggers(resolved, keys, track.key_count, sample.previous, sequence.duration);

				apply_track_triggers(resolved, keys, track.key_count, sample.wrapped ? -1.0f : sample.previous, sample.time);
				continue;
			}

			dirty |= apply_track_state(resolved, keys, track.key_count, sample.time, resources_changed);
		}

		if (sequence.camera_cut_count == 0)
			return dirty;

		world_camera_controller_t&		   cameras	  = _world->get_camera_controller();
		const camera_override_t&		   previous	  = sample.preview ? _preview_camera : cameras.get_override(runtime.camera_override);
		const sequence_camera_cut_sample_t cut		  = sequence.sample_camera_cut_blend(sample.time);
		const entity_id_t				   from		  = cut.from_slot < bindings.slots.size ? bindings.slots[cut.from_slot] : NULL_ENTITY_ID;
		const entity_id_t				   to		  = cut.to_slot < bindings.slots.size ? bindings.slots[cut.to_slot] : NULL_ENTITY_ID;
		const bool						   continuous = !sample.seek && !sample.wrapped && previous.mode == camera_override_mode_e::blend && previous.from == from && previous.to == to;
		camera_override_mode_e			   mode		  = camera_override_mode_e::none;

		if (cut.is_blending && (from != NULL_ENTITY_ID || to != NULL_ENTITY_ID))
			mode = camera_override_mode_e::blend;
		else if (to != NULL_ENTITY_ID)
			mode = camera_override_mode_e::cut;

		const camera_override_t camera{
			.from		= from,
			.to			= to,
			.alpha		= cut.blend_alpha,
			.prev_alpha = continuous ? previous.alpha : cut.blend_alpha,
			.priority	= sample.camera_priority,
			.mode		= mode,
		};

		if (sample.preview)
			_preview_camera = camera;
		else
			cameras.set_override(runtime.camera_override, camera);

		return dirty;
	}

	bool world_sequence_controller_t::evaluate_constraints(const bindings_t& bindings, const sequence_runtime_t& sequence, f32 time)
	{
		if (bindings.constraint_begin == bindings.media_begin)
			return false;

		bool							dirty = false;
		const span_t<const entity_id_t> slots{.data = bindings.slots.data, .size = bindings.slots.size};

		for (u32 i = bindings.constraint_begin; i < bindings.media_begin; ++i)
		{
			const resolved_track_t& resolved = bindings.tracks[i];

			if (!resolved.valid)
				continue;

			const sequence_track_runtime_t& track = sequence.tracks[resolved.track_index];
			const quat_t					base  = resolved.rotation_index == UINT32_MAX ? _world->get_entity_rot_local(resolved.entity) : bindings.rotations[resolved.rotation_index];
			dirty |= apply_look_at_track(resolved.entity, sequence.keys + track.key_offset, track.key_count, time, slots, base);
		}

		return dirty;
	}

	void world_sequence_controller_t::evaluate_media(bindings_t& bindings, const sequence_runtime_t& sequence, const evaluation_t& sample)
	{
		bindings.pending_skeleton = NULL_ENTITY_ID;

		for (size_t i = bindings.media_begin; i < bindings.tracks.size; ++i)
		{
			resolved_track_t& resolved = bindings.tracks[i];

			if (!resolved.valid)
				continue;

			const sequence_track_runtime_t& track = sequence.tracks[resolved.track_index];
			apply_clips(bindings, resolved, sequence.keys + track.key_offset, track.key_count, sample);
		}
	}

	bool world_sequence_controller_t::evaluate_immediate(component_system_sequence_player_t& runtime, const sequence_runtime_t& sequence, const evaluation_t& sample)
	{
		bindings_t& bindings = *_aux.get<bindings_t>(runtime.bindings);

		bool resources_changed = false;

		if (evaluate(runtime, bindings, sequence, sample, resources_changed))
			_world->update_world_transforms();

		if (evaluate_constraints(bindings, sequence, sample.time))
			_world->update_world_transforms();

		evaluate_media(bindings, sequence, sample);
		_world->get_animation_processor().evaluate_poses();
		_world->get_animation_processor().finalize_poses();
		return resources_changed;
	}

	bool world_sequence_controller_t::is_playing(entity_id_t entity) const
	{
		SFG_ASSERT(_world != nullptr);

		const component_system_sequence_player_t* sys = _world->get_component_table<component_system_sequence_player_t>().find_as_const<component_system_sequence_player_t>(entity);
		return sys != nullptr && sys->playing;
	}

	f32 world_sequence_controller_t::get_time(entity_id_t entity) const
	{
		SFG_ASSERT(_world != nullptr);

		const component_system_sequence_player_t* sys = _world->get_component_table<component_system_sequence_player_t>().find_as_const<component_system_sequence_player_t>(entity);
		return sys != nullptr ? sys->current_time : 0.0f;
	}

	bool world_sequence_controller_t::release_tracks(component_system_sequence_player_t& runtime, bool immediate)
	{
		bool released_pose = false;

		if (runtime.bindings)
		{
			stop_runtime_audio(runtime);

			const bindings_t& bindings = *_aux.get<bindings_t>(runtime.bindings);

			for (const resolved_track_t& track : bindings.tracks)
			{
				if (track.valid && track.kind == sequence_track_kind_e::animation_clip)
				{
					_world->get_animation_processor().clear_pose_override(track.entity, bindings.owner);
					released_pose = true;
				}
			}

			_aux.free(runtime.bindings);
			runtime.bindings = {};
		}

		bool resources_changed = false;

		if (runtime.snapshot_captured)
			resources_changed = restore_snapshot(runtime);

		if (runtime.snapshot)
		{
			_aux.free(runtime.snapshot);
			runtime.snapshot = {};
		}

		if (!runtime.camera_override.is_null())
		{
			_world->get_camera_controller().destroy_override(runtime.camera_override);
			runtime.camera_override = {};
		}

		runtime.bindings_dirty = true;

		if (immediate && released_pose)
		{
			_world->get_animation_processor().evaluate_poses();
			_world->get_animation_processor().finalize_poses();
		}

		return resources_changed;
	}

	void world_sequence_controller_t::resolve_bindings(entity_id_t entity, component_system_sequence_player_t& runtime, const component_sequence_player_t& player, const sequence_runtime_t& sequence)
	{
		u32 clip_count	   = 0;
		u32 rotation_count = 0;
		u32 track_count	   = 0;
		u32 media_count	   = 0;

		for (u32 i = 0; i < sequence.track_count; ++i)
		{
			const sequence_track_runtime_t& track = sequence.tracks[i];

			if (track.muted || track.key_count == 0 || track.slot_index >= sequence.slot_count)
				continue;

			++track_count;

			if (track.kind == sequence_track_kind_e::animation_clip || track.kind == sequence_track_kind_e::audio_trigger)
			{
				++media_count;
				clip_count += track.key_count;
			}
			else if (track.kind == sequence_track_kind_e::look_at)
				++rotation_count;
		}

		// one stable chunk, with arrays in descending alignment order
		static_assert(alignof(bindings_t) >= alignof(resolved_track_t) && alignof(resolved_track_t) >= alignof(clip_t));
		static_assert(alignof(clip_t) >= alignof(quat_t) && alignof(quat_t) >= alignof(entity_id_t));
		const size_t bytes		= sizeof(bindings_t) + sizeof(resolved_track_t) * track_count + sizeof(clip_t) * clip_count + sizeof(quat_t) * rotation_count + sizeof(entity_id_t) * sequence.slot_count;
		runtime.bindings		= _aux.allocate_bytes(bytes, alignof(bindings_t));
		runtime.table_revision	= _world->get_component_table_revision();
		runtime.bindings_dirty	= false;
		bump_allocator_t memory = {};
		memory.init(_aux.get<u8>(runtime.bindings), bytes);

		bindings_t& bindings	= *std::construct_at(memory.allocate<bindings_t>(1));
		bindings.owner			= entity;
		bindings.tracks.data	= memory.allocate<resolved_track_t>(track_count);
		bindings.clips.data		= memory.allocate<clip_t>(clip_count);
		bindings.rotations.data = memory.allocate<quat_t>(rotation_count);
		bindings.slots			= {.data = memory.allocate<entity_id_t>(sequence.slot_count), .size = sequence.slot_count};

		for (u32 slot_index = 0; slot_index < sequence.slot_count; ++slot_index)
			bindings.slots[slot_index] = resolve_slot_entity(entity, player, sequence.slots[slot_index]);

		const u32 media_start	   = track_count - media_count;
		const u32 constraint_start = media_start - rotation_count;
		u32		  state			   = 0;
		u32		  constraint	   = constraint_start;
		u32		  media			   = media_start;

		for (u32 track_index = 0; track_index < sequence.track_count; ++track_index)
		{
			const sequence_track_runtime_t& track = sequence.tracks[track_index];

			if (track.muted || track.key_count == 0 || track.slot_index >= bindings.slots.size)
				continue;

			const entity_id_t target_entity = bindings.slots[track.slot_index];

			if (target_entity == NULL_ENTITY_ID || !_world->is_alive(target_entity))
				continue;

			resolved_track_t resolved{
				.entity		 = target_entity,
				.track_index = track_index,
				.kind		 = track.kind,
				.value_type	 = track.value_type,
				.use_spline	 = track.use_spline,
				.valid		 = true,
			};

			if (track.kind == sequence_track_kind_e::reflected_property)
			{
				resolved.table = _world->find_component_table(track.component_type_id);

				if (resolved.table == nullptr || !resolved.table->has(target_entity))
					continue;

				if (!sequence_resolve_field(track.component_type_id, track.field_path, track.field_path_depth, track.value_type, track.resource_sub_type_id, resolved.byte_offset))
					continue;

				resolved.is_transform = track.component_type_id == type_id_t<component_transform_t>::value;
			}
			else if (track.kind == sequence_track_kind_e::look_at)
			{
				resolved.rotation_index						  = static_cast<u32>(bindings.rotations.size);
				bindings.rotations[bindings.rotations.size++] = _world->get_entity_rot_local(target_entity);
			}
			else if (track.kind == sequence_track_kind_e::animation_clip || track.kind == sequence_track_kind_e::audio_trigger)
			{
				resolved.clip_offset				   = static_cast<u32>(bindings.clips.size);
				const component_audio_source_t* source = _world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(target_entity);
				f32								latest = 0.0f;

				for (const sequence_key_t& key : sequence.get_track_keys(track))
				{
					clip_t clip = {};

					if (track.kind == sequence_track_kind_e::animation_clip)
					{
						const sequence_animation_clip_t animation = key.get_animation_clip();
						const animation_runtime_t*		anim	  = resource_manager_t::get().find_runtime<animation_runtime_t>(animation.resource);
						clip.resource							  = animation.resource;
						clip.length								  = anim != nullptr ? anim->duration : 0.0f;
						clip.end								  = anim != nullptr ? key.time + animation.get_duration(clip.length) : key.time;
					}
					else if (source != nullptr)
					{
						const sequence_audio_clip_t audio = key.get_audio_clip(source->audio, source->volume, source->pitch);
						clip.resource					  = audio.resource;
						clip.volume						  = audio.volume;
						clip.pitch						  = audio.pitch;
						const f32 natural				  = audio.get_natural_duration();
						const f32 duration				  = audio.get_duration(natural);
						clip.loop						  = natural > 0.0f && duration > natural + 0.01f;
						clip.end						  = key.time + duration;
					}

					latest								  = math::max(latest, clip.end);
					clip.latest_end						  = latest;
					bindings.clips[bindings.clips.size++] = clip;
				}
			}

			if (track.kind == sequence_track_kind_e::look_at)
				bindings.tracks[constraint++] = resolved;
			else if (track.kind == sequence_track_kind_e::animation_clip || track.kind == sequence_track_kind_e::audio_trigger)
				bindings.tracks[media++] = resolved;
			else
				bindings.tracks[state++] = resolved;
		}

		// compact gaps left by missing targets once, keeping each evaluation phase contiguous
		bindings.constraint_begin = state;

		for (u32 i = constraint_start; i < constraint; ++i)
			bindings.tracks[state++] = bindings.tracks[i];

		bindings.media_begin = state;

		for (u32 i = media_start; i < media; ++i)
			bindings.tracks[state++] = bindings.tracks[i];

		bindings.tracks.size = state;

		for (u32 i = bindings.constraint_begin; i < bindings.media_begin; ++i)
		{
			resolved_track_t& track = bindings.tracks[i];

			for (const resolved_track_t& other : bindings.tracks)
			{
				if (other.entity == track.entity && other.kind == sequence_track_kind_e::transform_rot)
					track.rotation_index = UINT32_MAX;
			}
		}
	}

	span_t<world_sequence_controller_t::captured_value_t> world_sequence_controller_t::snapshot_values(const component_system_sequence_player_t& runtime)
	{
		return {.data = runtime.snapshot ? _aux.get<captured_value_t>(runtime.snapshot) : nullptr, .size = runtime.snapshot_count};
	}

	void world_sequence_controller_t::append_snapshot(component_system_sequence_player_t& runtime, const captured_value_t& value)
	{
		const size_t capacity = runtime.snapshot.size / sizeof(captured_value_t);

		if (runtime.snapshot_count == capacity)
		{
			const size_t		   count = capacity != 0 ? capacity * 2 : 4;
			const chunk_handle32_t next	 = _aux.allocate_bytes(sizeof(captured_value_t) * count, alignof(captured_value_t));

			if (runtime.snapshot)
			{
				SFG_MEMCPY(_aux.get<captured_value_t>(next), _aux.get<captured_value_t>(runtime.snapshot), runtime.snapshot.size);
				_aux.free(runtime.snapshot);
			}

			runtime.snapshot = next;
		}

		_aux.get<captured_value_t>(runtime.snapshot)[runtime.snapshot_count++] = value;
	}

	void world_sequence_controller_t::capture_enabled(component_system_sequence_player_t& runtime, entity_id_t entity)
	{
		append_snapshot(runtime, {.raw_value = _world->is_entity_enabled(entity) ? 1ull : 0ull, .entity = entity, .kind = sequence_track_kind_e::entity_enabled});
		const ecs_component_table_t& hierarchy = _world->get_component_table<component_hierarchy_t>();

		for (entity_id_t child = hierarchy.get_as_const<component_hierarchy_t>(entity).first_child; child != NULL_ENTITY_ID; child = hierarchy.get_as_const<component_hierarchy_t>(child).next_sibling)
			capture_enabled(runtime, child);
	}

	void world_sequence_controller_t::capture_preview_value(entity_id_t entity, const sequence_track_def_t& track, const sequence_key_t* initial)
	{
		const sequence_track_kind_e kind = track.kind == sequence_track_kind_e::look_at ? sequence_track_kind_e::transform_rot : track.kind;

		for (const captured_value_t& saved : snapshot_values(_preview))
		{
			if (saved.entity != entity || saved.kind != kind)
				continue;

			if (kind != sequence_track_kind_e::reflected_property)
				return;

			if (saved.component == track.component_type_id && saved.depth == track.field_path_depth && std::equal(saved.field_path, saved.field_path + saved.depth, track.field_path))
				return;
		}

		if (kind == sequence_track_kind_e::entity_enabled)
		{
			const size_t index = _preview.snapshot_count;
			capture_enabled(_preview, entity);

			if (initial != nullptr)
				snapshot_values(_preview)[index].raw_value = initial->raw_value;

			_preview.snapshot_captured = true;
			return;
		}

		captured_value_t saved{.component = track.component_type_id, .subtype = track.resource_sub_type_id, .entity = entity, .kind = kind, .value_type = track.value_type, .depth = track.field_path_depth};

		if (initial != nullptr)
			saved.float_value = initial->float_value;
		else if (kind == sequence_track_kind_e::reflected_property)
		{
			ecs_component_table_t* table  = _world->find_component_table(saved.component);
			size_t				   offset = 0;

			if (table == nullptr || !table->has(entity))
				return;

			if (!sequence_resolve_field(saved.component, track.field_path, saved.depth, saved.value_type, saved.subtype, offset))
				return;

			SFG_MEMCPY(saved.field_path, track.field_path, sizeof(saved.field_path));
			sequence_read_value(static_cast<const u8*>(table->get(entity)) + offset, saved.value_type, saved.float_value, saved.raw_value);
		}
		else
			return;

		append_snapshot(_preview, saved);
		_preview.snapshot_captured = true;
	}

	void world_sequence_controller_t::capture_snapshot(component_system_sequence_player_t& runtime, const sequence_runtime_t& sequence)
	{
		const bindings_t& bindings = *_aux.get<bindings_t>(runtime.bindings);
		runtime.snapshot_count	   = 0;

		if (bindings.media_begin != 0)
			runtime.snapshot = _aux.allocate_bytes(sizeof(captured_value_t) * bindings.media_begin, alignof(captured_value_t));

		for (u32 i = 0; i < bindings.media_begin; ++i)
		{
			const resolved_track_t& resolved = bindings.tracks[i];

			if (!resolved.valid || !_world->is_alive(resolved.entity) || resolved.kind == sequence_track_kind_e::particle_trigger)
				continue;

			const sequence_track_runtime_t& track = sequence.tracks[resolved.track_index];

			captured_value_t captured{
				.component	= track.component_type_id,
				.subtype	= track.resource_sub_type_id,
				.entity		= resolved.entity,
				.kind		= resolved.kind,
				.value_type = resolved.value_type,
				.depth		= track.field_path_depth,
			};

			switch (resolved.kind)
			{
			case sequence_track_kind_e::transform_pos: {
				const vec3f_t pos	 = _world->get_entity_pos_local(resolved.entity);
				captured.float_value = vec4f_t(pos.x, pos.y, pos.z, 0.0f);
				break;
			}
			case sequence_track_kind_e::transform_rot:
			case sequence_track_kind_e::look_at: {
				const quat_t rot	 = _world->get_entity_rot_local(resolved.entity);
				captured.kind		 = sequence_track_kind_e::transform_rot;
				captured.value_type	 = sequence_value_type_e::quat;
				captured.float_value = vec4f_t(rot.x, rot.y, rot.z, rot.w);
				break;
			}
			case sequence_track_kind_e::transform_scale: {
				const vec3f_t scale	 = _world->get_entity_scale_local(resolved.entity);
				captured.float_value = vec4f_t(scale.x, scale.y, scale.z, 0.0f);
				break;
			}
			case sequence_track_kind_e::entity_enabled: {
				capture_enabled(runtime, resolved.entity);
				continue;
			}
			case sequence_track_kind_e::reflected_property: {
				SFG_MEMCPY(captured.field_path, track.field_path, sizeof(captured.field_path));

				if (resolved.table == nullptr || !resolved.table->has(resolved.entity))
					continue;

				const u8* component_ptr = static_cast<const u8*>(resolved.table->get(resolved.entity));
				sequence_read_value(component_ptr + resolved.byte_offset, resolved.value_type, captured.float_value, captured.raw_value);
				break;
			}
			default:
				continue;
			}

			append_snapshot(runtime, captured);
		}

		runtime.snapshot_captured = true;

		if (&runtime == &_preview)
			return;

		// link only after snapshot growth is complete. Paged chunks stay fixed until release.
		for (captured_value_t& value : snapshot_values(runtime))
		{
			captured_value_t*& head = _snapshot_owners[value.entity];

			for (const captured_value_t* other = head; other != nullptr; other = other->next)
			{
				if (!value.matches(*other))
					continue;

				value.float_value = other->float_value;
				value.raw_value	  = other->raw_value;
				break;
			}

			value.next = head;
			head	   = &value;
		}
	}

	bool world_sequence_controller_t::captured_value_t::matches(const captured_value_t& other) const
	{
		if (kind != other.kind)
			return false;

		if (kind != sequence_track_kind_e::reflected_property)
			return true;

		return component == other.component && value_type == other.value_type && subtype == other.subtype && depth == other.depth && std::equal(field_path, field_path + depth, other.field_path);
	}

	bool world_sequence_controller_t::unlink_snapshot(captured_value_t& value)
	{
		auto it = _snapshot_owners.find(value.entity);
		SFG_ASSERT(it != _snapshot_owners.end());
		captured_value_t** link	  = &it->second;
		bool			   shared = false;

		while (*link != nullptr)
		{
			if (*link == &value)
			{
				*link = value.next;
				continue;
			}

			shared |= value.matches(**link);
			link = &(*link)->next;
		}

		if (it->second == nullptr)
			_snapshot_owners.erase(it);

		return !shared;
	}

	bool world_sequence_controller_t::restore_snapshot(component_system_sequence_player_t& runtime)
	{
		bool any_transform_dirty = false;
		bool resources_changed	 = false;

		for (captured_value_t& captured : snapshot_values(runtime))
		{
			if (captured.entity == NULL_ENTITY_ID)
				continue;

			if (&runtime != &_preview && !unlink_snapshot(captured))
				continue;

			if (!_world->is_alive(captured.entity))
				continue;

			switch (captured.kind)
			{
			case sequence_track_kind_e::transform_pos:
				_world->set_entity_pos_local(captured.entity, vec3f_t(captured.float_value.x, captured.float_value.y, captured.float_value.z));
				any_transform_dirty = true;
				break;
			case sequence_track_kind_e::transform_rot:
				_world->set_entity_rot_local(captured.entity, quat_t(captured.float_value.x, captured.float_value.y, captured.float_value.z, captured.float_value.w));
				any_transform_dirty = true;
				break;
			case sequence_track_kind_e::transform_scale:
				_world->set_entity_scale_local(captured.entity, vec3f_t(captured.float_value.x, captured.float_value.y, captured.float_value.z));
				any_transform_dirty = true;
				break;
			case sequence_track_kind_e::entity_enabled:
				if (_world->is_entity_enabled(captured.entity) != (captured.raw_value != 0))
					_world->set_entity_enabled(captured.entity, captured.raw_value != 0, false);

				break;
			case sequence_track_kind_e::reflected_property: {
				ecs_component_table_t* table  = _world->find_component_table(captured.component);
				size_t				   offset = 0;

				if (table == nullptr || !table->has(captured.entity))
					break;

				if (!sequence_resolve_field(captured.component, captured.field_path, captured.depth, captured.value_type, captured.subtype, offset))
					break;

				u8* field = static_cast<u8*>(table->get(captured.entity)) + offset;

				if (captured.value_type == sequence_value_type_e::resource_handle)
					resources_changed |= *reinterpret_cast<const resource_handle_t*>(field) != captured.raw_value;

				sequence_write_value(field, captured.value_type, captured.float_value, captured.raw_value);

				if (captured.component == type_id_t<component_transform_t>::value)
				{
					component_system_transform_t& sys_transform = _world->get_component_table<component_system_transform_t>().get_as<component_system_transform_t>(captured.entity);
					sys_transform.flags |= system_transform_flag_dirty;
					any_transform_dirty = true;
				}

				break;
			}
			default:
				break;
			}
		}

		runtime.snapshot_count	  = 0;
		runtime.snapshot_captured = false;

		if (any_transform_dirty)
			_world->update_world_transforms();

		return resources_changed;
	}

	bool world_sequence_controller_t::apply_track_state(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 time, bool& resources_changed)
	{
		if (key_count == 0 || resolved.entity == NULL_ENTITY_ID || !_world->is_alive(resolved.entity))
			return false;

		bool stepped = false;

		switch (resolved.kind)
		{
		case sequence_track_kind_e::transform_pos: {
			const vec4f_t pos = resolved.use_spline ? sequence_sample_vec4_spline(keys, key_count, time, stepped) : sequence_sample_vec4(keys, key_count, time, stepped);
			_world->set_entity_pos_local(resolved.entity, vec3f_t(pos.x, pos.y, pos.z));

			if (stepped)
				_world->mark_entity_teleported(resolved.entity);

			return true;
		}
		case sequence_track_kind_e::transform_rot: {
			const quat_t rot = sequence_sample_quat(keys, key_count, time, stepped);
			_world->set_entity_rot_local(resolved.entity, rot);

			if (stepped)
				_world->mark_entity_teleported(resolved.entity);

			return true;
		}
		case sequence_track_kind_e::transform_scale: {
			const vec4f_t scale = sequence_sample_vec4(keys, key_count, time, stepped);
			_world->set_entity_scale_local(resolved.entity, vec3f_t(scale.x, scale.y, scale.z));

			if (stepped)
				_world->mark_entity_teleported(resolved.entity);

			return true;
		}
		case sequence_track_kind_e::entity_enabled: {
			const bool enabled = sequence_sample_raw(keys, key_count, sequence_value_type_e::boolean, time, stepped) != 0;

			if (_world->is_entity_enabled(resolved.entity) != enabled)
				_world->set_entity_enabled(resolved.entity, enabled, true);

			return false;
		}
		case sequence_track_kind_e::reflected_property: {
			if (resolved.table == nullptr || !resolved.table->has(resolved.entity))
				return false;

			u8*		component_ptr = static_cast<u8*>(resolved.table->get(resolved.entity));
			vec4f_t float_val	  = vec4f_t::zero;
			u64		raw_val		  = 0;

			if (resolved.value_type == sequence_value_type_e::quat)
			{
				const quat_t q = sequence_sample_quat(keys, key_count, time, stepped);
				float_val	   = vec4f_t(q.x, q.y, q.z, q.w);
			}
			else if (is_float_value_type(resolved.value_type))
			{
				float_val = sequence_sample_vec4(keys, key_count, time, stepped);
			}
			else
			{
				raw_val = sequence_sample_raw(keys, key_count, resolved.value_type, time, stepped);
			}

			u8* field = component_ptr + resolved.byte_offset;

			if (resolved.value_type == sequence_value_type_e::resource_handle)
			{
				if (*reinterpret_cast<const resource_handle_t*>(field) == raw_val)
					return false;

				resources_changed = true;
			}

			sequence_write_value(field, resolved.value_type, float_val, raw_val);

			if (resolved.is_transform)
			{
				component_system_transform_t& sys_transform = _world->get_component_table<component_system_transform_t>().get_as<component_system_transform_t>(resolved.entity);
				sys_transform.flags |= system_transform_flag_dirty;

				if (stepped)
					_world->mark_entity_teleported(resolved.entity);

				return true;
			}

			return false;
		}
		default:
			return false;
		}
	}

	bool world_sequence_controller_t::apply_look_at_track(entity_id_t entity, const sequence_key_t* keys, u32 key_count, f32 time, span_t<const entity_id_t> slot_entities, const quat_t& base)
	{
		if (key_count == 0 || entity == NULL_ENTITY_ID || !_world->is_alive(entity))
			return false;

		u16		target_slot = SEQUENCE_CAMERA_CUT_NONE_SLOT;
		vec3f_t offset		= vec3f_t::zero;
		f32		weight		= 0.0f;
		bool	stepped		= false;

		sequence_sample_look_at(keys, key_count, time, target_slot, offset, weight, stepped);

		if (target_slot == SEQUENCE_CAMERA_CUT_NONE_SLOT || weight <= MATH_EPS || target_slot >= slot_entities.size)
		{
			_world->set_entity_rot_local(entity, base);
			return true;
		}

		const entity_id_t target_entity = slot_entities.data[target_slot];

		if (target_entity == NULL_ENTITY_ID || target_entity == entity || !_world->is_alive(target_entity))
		{
			_world->set_entity_rot_local(entity, base);
			return true;
		}

		const ecs_component_table_t& sys_trans_table = _world->get_component_table<component_system_transform_t>();
		const vec3f_t				 source_pos		 = sys_trans_table.get_as_const<component_system_transform_t>(entity).abs_pos;
		const vec3f_t				 target_pos		 = sys_trans_table.get_as_const<component_system_transform_t>(target_entity).abs_pos + offset;

		if (vec3f_t::distance_sqr(source_pos, target_pos) <= 1e-6f)
		{
			_world->set_entity_rot_local(entity, base);
			return true;
		}

		const quat_t				 world_rot = quat_t::look_at(source_pos, target_pos, vec3f_t::up);
		const component_hierarchy_t& hierarchy = _world->get_component_table<component_hierarchy_t>().get_as_const<component_hierarchy_t>(entity);
		quat_t						 local_rot = world_rot;

		if (hierarchy.parent != NULL_ENTITY_ID && _world->is_alive(hierarchy.parent))
		{
			const quat_t parent_rot = sys_trans_table.get_as_const<component_system_transform_t>(hierarchy.parent).abs_rot;
			local_rot				= (parent_rot.inverse() * world_rot).normalized();
		}

		if (weight < 1.0f - MATH_EPS)
			local_rot = quat_t::slerp(base, local_rot, weight);

		_world->set_entity_rot_local(entity, local_rot);

		if (stepped)
			_world->mark_entity_teleported(entity);

		return true;
	}

	void world_sequence_controller_t::stop_runtime_audio(component_system_sequence_player_t& runtime)
	{
		if (!runtime.bindings)
			return;

		for (resolved_track_t& track : _aux.get<bindings_t>(runtime.bindings)->tracks)
		{
			if (track.kind != sequence_track_kind_e::audio_trigger)
				continue;

			_world->get_audio_controller().stop_clip(track.voice);
			track.active_audio_key = UINT32_MAX;
		}
	}

	void world_sequence_controller_t::apply_clips(bindings_t& bindings, resolved_track_t& resolved, const sequence_key_t* keys, u32 count, const evaluation_t& sample)
	{
		const clip_t*		   clips		= bindings.clips.data + resolved.clip_offset;
		const auto			   end			= std::upper_bound(keys, keys + count, sample.time, [](f32 time, const sequence_key_t& key) { return time < key.time; });
		u32					   cursor		= static_cast<u32>(end - keys);
		animation_clip_input_t active[2]	= {};
		u32					   active_count = 0;
		u32					   audio_key	= UINT32_MAX;

		// the prefix maximum also covers long clips spanning several shorter ones
		while (cursor != 0 && active_count < 2)
		{
			--cursor;
			const clip_t& clip = clips[cursor];

			if (clip.latest_end <= sample.time)
				break;

			if (clip.end <= sample.time)
				continue;

			if (resolved.kind == sequence_track_kind_e::audio_trigger)
			{
				if (sample.sound)
					audio_key = cursor;

				break;
			}

			const sequence_animation_clip_t animation = keys[cursor].get_animation_clip();
			const f32						elapsed	  = sample.time - keys[cursor].time;
			f32								weight	  = 1.0f;

			if (animation.blend_in > MATH_EPS)
				weight = math::min(weight, elapsed / animation.blend_in);

			if (animation.blend_out > MATH_EPS)
				weight = math::min(weight, (clip.end - sample.time) / animation.blend_out);

			if (weight <= MATH_EPS)
				continue;

			const f32 time = animation.trim + elapsed * animation.speed;

			active[active_count++] = {
				.animation	 = clip.resource,
				.sample_time = animation.loop && clip.length > 0.0f ? math::fmodf(time, clip.length) : math::min(time, clip.length),
				.weight		 = weight,
				.in_place	 = animation.in_place,
			};
		}

		if (resolved.kind == sequence_track_kind_e::audio_trigger)
		{
			world_audio_controller_t& audio = _world->get_audio_controller();

			if (sample.seek || sample.wrapped || resolved.active_audio_key != audio_key)
				audio.stop_clip(resolved.voice);

			resolved.active_audio_key = audio_key;

			if (audio_key != UINT32_MAX)
			{
				const clip_t&	   clip = clips[audio_key];
				const audio_clip_t sound{.resource = clip.resource, .volume = clip.volume, .pitch = clip.pitch, .looping = clip.loop};
				audio.update_clip(resolved.voice, resolved.entity, sound, sample.time - keys[audio_key].time, sample.speed, sample.preview);
			}

			return;
		}

		if (active_count == 0)
		{
			_world->get_animation_processor().clear_pose_override(resolved.entity, bindings.owner);
			return;
		}

		const f32 weight = math::min(active[0].weight + (active_count > 1 ? active[1].weight : 0.0f), 1.0f);

		if (!_world->get_animation_processor().set_pose_override(resolved.entity, bindings.owner, active, active_count, weight))
		{
			_world->get_animation_processor().clear_pose_override(resolved.entity, bindings.owner);

			if (sample.preview && !_world->get_component_table<component_system_skeleton_t>().has(resolved.entity))
				bindings.pending_skeleton = resolved.entity;
		}
	}

	void world_sequence_controller_t::apply_track_triggers(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 prev_time, f32 curr_time)
	{
		if (key_count == 0 || resolved.entity == NULL_ENTITY_ID || !_world->is_alive(resolved.entity))
			return;

		const auto first = std::upper_bound(keys, keys + key_count, prev_time, [](f32 time, const sequence_key_t& key) { return time < key.time; });

		for (const sequence_key_t* it = first; it != keys + key_count; ++it)
		{
			const sequence_key_t& key = *it;

			if (key.time > curr_time)
				break;

			const sequence_trigger_action_e action = static_cast<sequence_trigger_action_e>(key.flags);

			if (resolved.kind == sequence_track_kind_e::particle_trigger)
			{
				component_particle_emitter_t* emitter = _world->get_component_table<component_particle_emitter_t>().find_as<component_particle_emitter_t>(resolved.entity);

				if (emitter == nullptr)
					continue;

				if (action == sequence_trigger_action_e::play)
				{
					_world->get_particle_simulation().play(resolved.entity);
				}
				else if (action == sequence_trigger_action_e::stop)
				{
					_world->get_particle_simulation().stop(resolved.entity, key.raw_value != 0);
				}
				else if (action == sequence_trigger_action_e::burst)
				{
					_world->get_particle_simulation().restart(resolved.entity, static_cast<u32>(key.raw_value));
				}
			}
		}
	}

	void world_sequence_controller_t::dispatch_events(entity_id_t player_entity, const sequence_event_t* events, u32 event_count, f32 prev_time, f32 curr_time)
	{
		if (event_count == 0)
			return;

		const auto first = std::upper_bound(events, events + event_count, prev_time, [](f32 time, const sequence_event_t& event) { return time < event.time; });

		for (const sequence_event_t* it = first; it != events + event_count && it->time <= curr_time; ++it)
		{
			if (it->event_id != NULL_SID)
				_world->on_sequence_callback(player_entity, *it);

			if (!_world->is_alive(player_entity))
				break;
		}
	}

	entity_id_t world_sequence_controller_t::resolve_slot_entity(entity_id_t player_entity, const component_sequence_player_t& player, const sequence_slot_t& slot) const
	{
		if (slot.bind_to_self)
			return player_entity;

		const sid_t slot_id = slot.slot_id != NULL_SID ? slot.slot_id : (slot.name[0] != '\0' ? hashing_t::to_sid(static_cast<const char*>(slot.name)) : NULL_SID);

		if (slot_id == NULL_SID)
			return NULL_ENTITY_ID;

		const entity_guid_t target = player.get_binding(slot_id);
		return target == NULL_ENTITY_GUID ? NULL_ENTITY_ID : _world->find_by_guid(target);
	}
}
