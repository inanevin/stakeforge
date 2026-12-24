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
#include "core/memory/memory.hpp"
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
		void write_reflected_value(u8* dst, sequence_value_type_e value_type, const vec4f_t& float_value, u64 raw_value)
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

		void read_reflected_value(const u8* src, sequence_value_type_e value_type, vec4f_t& out_float, u64& out_raw)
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

		bool is_float_value_type(sequence_value_type_e value_type)
		{
			return value_type == sequence_value_type_e::f32 || value_type == sequence_value_type_e::vec2f || value_type == sequence_value_type_e::vec3f || value_type == sequence_value_type_e::vec4f || value_type == sequence_value_type_e::color;
		}
	}

	void world_sequence_controller_t::on_resource_reload(resource_manager_t& resource_manager, sid_t resource_id, resource_type_e resource_type, void* user_data)
	{
		if (resource_type != resource_type_e::sequence)
			return;

		world_sequence_controller_t* self = static_cast<world_sequence_controller_t*>(user_data);
		SFG_ASSERT(self != nullptr);

		self->invalidate_bindings();
	}

	void world_sequence_controller_t::init(world_t& world)
	{
		_world					  = &world;
		_resource_reload_listener = resource_manager_t::get().add_reload_listener(on_resource_reload, this);
		_camera_override		  = NULL_ENTITY_ID;
		_editor_camera_override	  = NULL_ENTITY_ID;
		_camera_blend			  = {};
		_editor_camera_blend	  = {};
		_runtimes.reserve(16);
	}

	void world_sequence_controller_t::uninit()
	{
		resource_manager_t::get().remove_reload_listener(_resource_reload_listener);
		_resource_reload_listener = {};
		_runtimes.clear();
		_camera_override		= NULL_ENTITY_ID;
		_editor_camera_override = NULL_ENTITY_ID;
		_camera_blend			= {};
		_editor_camera_blend	= {};
		_world					= nullptr;
	}

	void world_sequence_controller_t::clear()
	{
		_runtimes.resize(0);
		_camera_override		= NULL_ENTITY_ID;
		_editor_camera_override = NULL_ENTITY_ID;
		_camera_blend			= {};
		_editor_camera_blend	= {};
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

		ecs_component_table_t& system_table = _world->get_component_table<component_system_sequence_player_t>();
		system_table.clear();
		_runtimes.resize(0);
		_camera_override		= NULL_ENTITY_ID;
		_editor_camera_override = NULL_ENTITY_ID;
		_camera_blend			= {};
		_editor_camera_blend	= {};
	}

	void world_sequence_controller_t::destroy_entity(entity_id_t entity)
	{
		SFG_ASSERT(_world != nullptr);

		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t* sys			 = system_table.find_as<component_system_sequence_player_t>(entity);

		if (sys != nullptr)
		{
			if (sys->runtime_index != UINT32_MAX)
				free_runtime(sys->runtime_index);

			system_table.remove(entity);
		}

		bool camera_changed = false;

		for (player_runtime_t& runtime : _runtimes)
		{
			if (!runtime.in_use)
				continue;

			if (runtime.active_camera_entity == entity)
			{
				runtime.active_camera_entity = NULL_ENTITY_ID;
				camera_changed				 = true;
			}

			if (runtime.active_camera_blend.active && (runtime.active_camera_blend.from_camera == entity || runtime.active_camera_blend.to_camera == entity))
			{
				runtime.active_camera_blend = {};
				camera_changed				= true;
			}

			for (entity_id_t& slot_entity : runtime.slot_entities)
			{
				if (slot_entity == entity)
					slot_entity = NULL_ENTITY_ID;
			}

			for (resolved_track_t& resolved : runtime.resolved_tracks)
			{
				if (resolved.entity == entity)
				{
					resolved.entity = NULL_ENTITY_ID;
					resolved.valid	= false;
				}
			}
		}

		if (_editor_camera_override == entity)
			_editor_camera_override = NULL_ENTITY_ID;

		if (_editor_camera_blend.active && (_editor_camera_blend.from_camera == entity || _editor_camera_blend.to_camera == entity))
			_editor_camera_blend = {};

		if (camera_changed || _camera_override == entity || (_camera_blend.active && (_camera_blend.from_camera == entity || _camera_blend.to_camera == entity)))
			refresh_camera_override();
	}

	void world_sequence_controller_t::invalidate_bindings()
	{
		SFG_ASSERT(_world != nullptr);

		ecs_component_table_t& system_table = _world->get_component_table<component_system_sequence_player_t>();
		ecs_component_table_t& alive_table	= _world->get_component_table<component_alive_t>();

		const ecs_component_table_ref_t refs[] = {
			alive_table.ref(),
			system_table.ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			component_system_sequence_player_t& sys = system_table.get_as<component_system_sequence_player_t>(row.id);
			sys.bindings_dirty						= true;
		}
	}

	void world_sequence_controller_t::tick(f32 delta_time)
	{
		ZoneScoped;

		SFG_ASSERT(_world != nullptr);

		ecs_component_table_t& player_table	  = _world->get_component_table<component_sequence_player_t>();
		ecs_component_table_t& system_table	  = _world->get_component_table<component_system_sequence_player_t>();
		ecs_component_table_t& alive_table	  = _world->get_component_table<component_alive_t>();
		ecs_component_table_t& disabled_table = _world->get_component_table<component_disabled_t>();

		const ecs_component_table_ref_t refs[] = {
			alive_table.ref(),
			player_table.ref(),
			system_table.ref(),
			!disabled_table.ref(),
		};

		frame_vector_t<entity_id_t> active_entities = {};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const component_system_sequence_player_t& sys = row.get<component_system_sequence_player_t>(2);

			if (sys.playing)
				active_entities.push_back(row.id);
		}

		if (active_entities.empty())
			return;

		bool				any_transform_dirty = false;
		resource_manager_t& rm					= resource_manager_t::get();

		for (entity_id_t entity : active_entities)
		{
			if (!_world->is_alive(entity) || !_world->is_entity_enabled(entity))
				continue;

			const component_sequence_player_t*	player = player_table.find_as_const<component_sequence_player_t>(entity);
			component_system_sequence_player_t* sys	   = system_table.find_as<component_system_sequence_player_t>(entity);

			if (player == nullptr || sys == nullptr || !sys->playing)
				continue;

			if (player->sequence == NULL_RESOURCE_HANDLE)
			{
				stop(entity);
				continue;
			}

			const sequence_runtime_t* sequence = rm.find_runtime<sequence_runtime_t>(player->sequence);

			if (sequence == nullptr)
				continue;

			if (sys->runtime_index == UINT32_MAX)
			{
				sys->runtime_index	= allocate_runtime(entity);
				sys->bindings_dirty = true;
			}

			player_runtime_t& runtime = _runtimes[sys->runtime_index];

			if (sys->bindings_dirty || sys->sequence != player->sequence)
			{
				resolve_bindings(runtime, *player, *sequence);
				sys->sequence		= player->sequence;
				sys->bindings_dirty = false;
			}

			if (player->restore_on_stop && !runtime.snapshot_captured)
				capture_snapshot(runtime);

			const f32 prev_time = sys->previous_time;
			const f32 duration	= sequence->duration;
			const f32 step_dt	= delta_time * math::max(player->speed, 0.0f);
			f32		  curr_time = sys->current_time + step_dt;
			bool	  wrapped	= false;
			bool	  finished	= false;

			if (duration > 0.0f && curr_time >= duration)
			{
				if (player->loop)
				{
					curr_time = math::fmodf(curr_time, duration);
					wrapped	  = true;
				}
				else
				{
					curr_time = duration;
					finished  = true;
				}
			}
			else if (duration <= 0.0f)
			{
				curr_time = 0.0f;

				if (!player->loop)
					finished = true;
			}

			// evaluate continuous and discrete state tracks at curr_time
			bool has_look_at = false;

			for (resolved_track_t& resolved : runtime.resolved_tracks)
			{
				if (!resolved.valid)
					continue;

				const sequence_track_runtime_t&	   track = sequence->tracks[resolved.track_index];
				const span_t<const sequence_key_t> keys	 = sequence->get_track_keys(track);

				if (track.kind == sequence_track_kind_e::look_at)
				{
					has_look_at = true;
					continue;
				}

				if (track.kind == sequence_track_kind_e::animation_clip)
				{
					apply_anim_clip_track(resolved.entity, keys.data, static_cast<u32>(keys.size), curr_time);
					continue;
				}

				if (track.kind == sequence_track_kind_e::audio_trigger)
				{
					apply_audio_clip_track(resolved, keys.data, static_cast<u32>(keys.size), curr_time, wrapped);
					continue;
				}

				if (track.kind == sequence_track_kind_e::particle_trigger)
				{
					if (wrapped)
					{
						apply_track_triggers(resolved, keys.data, static_cast<u32>(keys.size), prev_time, duration);
						apply_track_triggers(resolved, keys.data, static_cast<u32>(keys.size), -1.0f, curr_time);
					}
					else
					{
						apply_track_triggers(resolved, keys.data, static_cast<u32>(keys.size), prev_time, curr_time);
					}

					continue;
				}

				if (apply_track_state(resolved, keys.data, static_cast<u32>(keys.size), curr_time))
					any_transform_dirty = true;
			}

			if (has_look_at)
			{
				if (any_transform_dirty)
				{
					_world->update_world_transforms();
					any_transform_dirty = false;
				}

				const span_t<const entity_id_t> slot_span{.data = runtime.slot_entities.data(), .size = runtime.slot_entities.size()};

				for (const resolved_track_t& resolved : runtime.resolved_tracks)
				{
					if (!resolved.valid || resolved.kind != sequence_track_kind_e::look_at)
						continue;

					const sequence_track_runtime_t&	   track = sequence->tracks[resolved.track_index];
					const span_t<const sequence_key_t> keys	 = sequence->get_track_keys(track);

					if (apply_look_at_track(resolved.entity, keys.data, static_cast<u32>(keys.size), curr_time, slot_span))
						any_transform_dirty = true;
				}
			}

			// update camera cut override and smooth blend state for this player
			const sequence_camera_cut_sample_t cut_sample = sequence->sample_camera_cut_blend(curr_time);
			const entity_id_t				   to_cam	  = (cut_sample.to_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut_sample.to_slot < runtime.slot_entities.size()) ? runtime.slot_entities[cut_sample.to_slot] : NULL_ENTITY_ID;
			const entity_id_t				   from_cam	  = (cut_sample.from_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut_sample.from_slot < runtime.slot_entities.size()) ? runtime.slot_entities[cut_sample.from_slot] : NULL_ENTITY_ID;

			runtime.active_camera_entity = to_cam;

			if (cut_sample.is_blending)
			{
				const bool same_blend = runtime.active_camera_blend.active && runtime.active_camera_blend.from_camera == from_cam && runtime.active_camera_blend.to_camera == to_cam;
				const f32  prev_alpha = same_blend ? runtime.active_camera_blend.alpha : cut_sample.blend_alpha;

				runtime.active_camera_blend = {
					.from_camera = from_cam,
					.to_camera	 = to_cam,
					.alpha		 = cut_sample.blend_alpha,
					.prev_alpha	 = prev_alpha,
					.active		 = true,
				};
			}
			else
			{
				runtime.active_camera_blend = {};
			}

			sys->previous_time = curr_time;
			sys->current_time  = curr_time;

			// dispatch custom events in (prev_time, curr_time]
			if (sequence->event_count > 0)
			{
				if (wrapped)
				{
					dispatch_events(entity, sequence->events, sequence->event_count, prev_time, duration);
					dispatch_events(entity, sequence->events, sequence->event_count, -1.0f, curr_time);
				}
				else
				{
					dispatch_events(entity, sequence->events, sequence->event_count, prev_time, curr_time);
				}
			}

			if (finished && _world->is_alive(entity))
			{
				component_system_sequence_player_t* post_sys = system_table.find_as<component_system_sequence_player_t>(entity);

				if (post_sys != nullptr && post_sys->playing)
				{
					stop(entity);

					if (_world->is_alive(entity))
						_world->on_sequence_finished(entity);
				}
			}
		}

		if (refresh_camera_override())
			any_transform_dirty = true;

		if (any_transform_dirty)
			_world->update_world_transforms();
	}

	bool world_sequence_controller_t::play(entity_id_t entity, bool restart)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return false;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return false;

		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys			 = system_table.add_or_get_as<component_system_sequence_player_t>(entity);

		if (sys.runtime_index == UINT32_MAX)
		{
			sys.runtime_index  = allocate_runtime(entity);
			sys.bindings_dirty = true;
		}

		player_runtime_t& runtime = _runtimes[sys.runtime_index];

		if (sys.bindings_dirty || sys.sequence != player->sequence)
		{
			resolve_bindings(runtime, *player, *sequence);
			sys.sequence	   = player->sequence;
			sys.bindings_dirty = false;
		}

		if (player->restore_on_stop && !runtime.snapshot_captured)
			capture_snapshot(runtime);

		if (restart)
		{
			stop_runtime_audio(runtime);
			sys.current_time  = 0.0f;
			sys.previous_time = -1.0f;
			runtime.started	  = false;
		}
		else if (_world->is_playing())
		{
			const ecs_component_table_t& sys_audio_table = _world->get_component_table<component_system_audio_source_t>();

			for (const resolved_track_t& resolved : runtime.resolved_tracks)
			{
				if (resolved.valid && resolved.kind == sequence_track_kind_e::audio_trigger && resolved.active_audio_key != UINT32_MAX && resolved.entity != NULL_ENTITY_ID && _world->is_alive(resolved.entity) && sys_audio_table.has(resolved.entity))
					_world->get_audio_controller().play(resolved.entity);
			}
		}

		sys.playing = true;

		if (!runtime.started)
		{
			runtime.started = true;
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

			if (sys->runtime_index != UINT32_MAX && _world->is_playing())
			{
				const player_runtime_t&		 runtime		 = _runtimes[sys->runtime_index];
				const ecs_component_table_t& sys_audio_table = _world->get_component_table<component_system_audio_source_t>();

				for (const resolved_track_t& resolved : runtime.resolved_tracks)
				{
					if (resolved.valid && resolved.kind == sequence_track_kind_e::audio_trigger && resolved.active_audio_key != UINT32_MAX && resolved.entity != NULL_ENTITY_ID && _world->is_alive(resolved.entity) && sys_audio_table.has(resolved.entity))
						_world->get_audio_controller().pause(resolved.entity);
				}
			}
		}
	}

	void world_sequence_controller_t::stop(entity_id_t entity)
	{
		SFG_ASSERT(_world != nullptr);

		const component_sequence_player_t*	player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);
		component_system_sequence_player_t* sys	   = _world->get_component_table<component_system_sequence_player_t>().find_as<component_system_sequence_player_t>(entity);

		if (sys == nullptr)
			return;

		sys->playing	   = false;
		sys->current_time  = 0.0f;
		sys->previous_time = -1.0f;

		if (sys->runtime_index != UINT32_MAX)
		{
			player_runtime_t& runtime = _runtimes[sys->runtime_index];
			stop_runtime_audio(runtime);
			runtime.active_camera_entity = NULL_ENTITY_ID;
			runtime.active_camera_blend	 = {};
			runtime.started				 = false;

			if (player != nullptr && player->restore_on_stop && runtime.snapshot_captured)
				restore_snapshot(runtime);
		}

		refresh_camera_override();
	}

	void world_sequence_controller_t::skip_to_end(entity_id_t entity, bool fire_remaining_events)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return;

		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys			 = system_table.add_or_get_as<component_system_sequence_player_t>(entity);

		if (sys.runtime_index == UINT32_MAX)
		{
			sys.runtime_index  = allocate_runtime(entity);
			sys.bindings_dirty = true;
		}

		player_runtime_t& runtime = _runtimes[sys.runtime_index];

		if (sys.bindings_dirty || sys.sequence != player->sequence)
		{
			resolve_bindings(runtime, *player, *sequence);
			sys.sequence	   = player->sequence;
			sys.bindings_dirty = false;
		}

		if (player->restore_on_stop && !runtime.snapshot_captured)
			capture_snapshot(runtime);

		const f32 prev_time = sys.previous_time;
		const f32 end_time	= math::max(sequence->duration, 0.0f);

		stop_runtime_audio(runtime);

		// land all state tracks in their final end-of-sequence pose
		bool any_transform_dirty = false;
		bool has_look_at		 = false;

		for (const resolved_track_t& resolved : runtime.resolved_tracks)
		{
			if (!resolved.valid)
				continue;

			const sequence_track_runtime_t&	   track = sequence->tracks[resolved.track_index];
			const span_t<const sequence_key_t> keys	 = sequence->get_track_keys(track);

			if (track.kind == sequence_track_kind_e::look_at)
			{
				has_look_at = true;
				continue;
			}

			if (track.kind == sequence_track_kind_e::animation_clip)
			{
				apply_anim_clip_track(resolved.entity, keys.data, static_cast<u32>(keys.size), end_time);
				continue;
			}

			if (track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger)
				continue;

			if (apply_track_state(resolved, keys.data, static_cast<u32>(keys.size), end_time))
				any_transform_dirty = true;
		}

		if (has_look_at)
		{
			if (any_transform_dirty)
			{
				_world->update_world_transforms();
				any_transform_dirty = false;
			}

			const span_t<const entity_id_t> slot_span{.data = runtime.slot_entities.data(), .size = runtime.slot_entities.size()};

			for (const resolved_track_t& resolved : runtime.resolved_tracks)
			{
				if (!resolved.valid || resolved.kind != sequence_track_kind_e::look_at)
					continue;

				const sequence_track_runtime_t&	   track = sequence->tracks[resolved.track_index];
				const span_t<const sequence_key_t> keys	 = sequence->get_track_keys(track);

				if (apply_look_at_track(resolved.entity, keys.data, static_cast<u32>(keys.size), end_time, slot_span))
					any_transform_dirty = true;
			}
		}

		if (any_transform_dirty)
			_world->update_world_transforms();

		sys.playing		  = false;
		sys.current_time  = end_time;
		sys.previous_time = end_time;

		runtime.active_camera_entity = NULL_ENTITY_ID;
		runtime.active_camera_blend	 = {};
		runtime.started				 = false;

		if (player->restore_on_stop && runtime.snapshot_captured)
			restore_snapshot(runtime);

		if (refresh_camera_override())
			_world->update_world_transforms();

		if (fire_remaining_events && sequence->event_count > 0 && prev_time < end_time)
			dispatch_events(entity, sequence->events, sequence->event_count, prev_time, end_time);

		if (_world->is_alive(entity))
			_world->on_sequence_finished(entity);
	}

	void world_sequence_controller_t::seek(entity_id_t entity, f32 time, bool evaluate)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return;

		const f32							clamped_time = math::clamp(time, 0.0f, math::max(sequence->duration, 0.0f));
		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys			 = system_table.add_or_get_as<component_system_sequence_player_t>(entity);
		sys.current_time								 = clamped_time;
		sys.previous_time								 = clamped_time;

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
		bool				updated		= false;

		for (size_t i = 0; i < player->bindings.size(); ++i)
		{
			if (player->bindings[i].slot_id == slot_id)
			{
				player->bindings[i].target_entity = target_guid;
				updated							  = true;
				break;
			}
		}

		if (!updated && player->bindings.size() < SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
			player->bindings.push_back({.slot_id = slot_id, .target_entity = target_guid});

		component_system_sequence_player_t* sys = _world->get_component_table<component_system_sequence_player_t>().find_as<component_system_sequence_player_t>(entity);

		if (sys != nullptr)
			sys->bindings_dirty = true;
	}

	void world_sequence_controller_t::evaluate_at_time(entity_id_t entity, f32 time)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (player == nullptr || player->sequence == NULL_RESOURCE_HANDLE)
			return;

		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(player->sequence);

		if (sequence == nullptr)
			return;

		ecs_component_table_t&				system_table = _world->get_component_table<component_system_sequence_player_t>();
		component_system_sequence_player_t& sys			 = system_table.add_or_get_as<component_system_sequence_player_t>(entity);

		if (sys.runtime_index == UINT32_MAX)
		{
			sys.runtime_index  = allocate_runtime(entity);
			sys.bindings_dirty = true;
		}

		player_runtime_t& runtime = _runtimes[sys.runtime_index];

		if (sys.bindings_dirty || sys.sequence != player->sequence)
		{
			resolve_bindings(runtime, *player, *sequence);
			sys.sequence	   = player->sequence;
			sys.bindings_dirty = false;
		}

		const f32 clamped_time		  = math::clamp(time, 0.0f, math::max(sequence->duration, 0.0f));
		bool	  any_transform_dirty = false;
		bool	  has_look_at		  = false;

		for (const resolved_track_t& resolved : runtime.resolved_tracks)
		{
			if (!resolved.valid)
				continue;

			const sequence_track_runtime_t& track = sequence->tracks[resolved.track_index];

			if (track.kind == sequence_track_kind_e::look_at)
			{
				has_look_at = true;
				continue;
			}

			if (track.kind == sequence_track_kind_e::animation_clip)
			{
				const span_t<const sequence_key_t> keys = sequence->get_track_keys(track);
				apply_anim_clip_track(resolved.entity, keys.data, static_cast<u32>(keys.size), clamped_time);
				continue;
			}

			if (track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger)
				continue;

			const span_t<const sequence_key_t> keys = sequence->get_track_keys(track);

			if (apply_track_state(resolved, keys.data, static_cast<u32>(keys.size), clamped_time))
				any_transform_dirty = true;
		}

		if (has_look_at)
		{
			if (any_transform_dirty)
			{
				_world->update_world_transforms();
				any_transform_dirty = false;
			}

			const span_t<const entity_id_t> slot_span{.data = runtime.slot_entities.data(), .size = runtime.slot_entities.size()};

			for (const resolved_track_t& resolved : runtime.resolved_tracks)
			{
				if (!resolved.valid || resolved.kind != sequence_track_kind_e::look_at)
					continue;

				const sequence_track_runtime_t&	   track = sequence->tracks[resolved.track_index];
				const span_t<const sequence_key_t> keys	 = sequence->get_track_keys(track);

				if (apply_look_at_track(resolved.entity, keys.data, static_cast<u32>(keys.size), clamped_time, slot_span))
					any_transform_dirty = true;
			}
		}

		const sequence_camera_cut_sample_t cut_sample = sequence->sample_camera_cut_blend(clamped_time);
		const entity_id_t				   to_cam	  = (cut_sample.to_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut_sample.to_slot < runtime.slot_entities.size()) ? runtime.slot_entities[cut_sample.to_slot] : NULL_ENTITY_ID;
		const entity_id_t				   from_cam	  = (cut_sample.from_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut_sample.from_slot < runtime.slot_entities.size()) ? runtime.slot_entities[cut_sample.from_slot] : NULL_ENTITY_ID;

		runtime.active_camera_entity = to_cam;

		if (cut_sample.is_blending)
		{
			runtime.active_camera_blend = {
				.from_camera = from_cam,
				.to_camera	 = to_cam,
				.alpha		 = cut_sample.blend_alpha,
				.prev_alpha	 = cut_sample.blend_alpha,
				.active		 = true,
			};
		}
		else
			runtime.active_camera_blend = {};

		if (refresh_camera_override())
			any_transform_dirty = true;

		if (any_transform_dirty)
			_world->update_world_transforms();
	}

	void world_sequence_controller_t::evaluate_def_at_time(entity_id_t entity, const sequence_def_t& def, f32 time, entity_id_t* out_camera_entity, sequence_camera_blend_t* out_camera_blend, span_t<const u8> track_solo)
	{
		SFG_ASSERT(_world != nullptr);
		SFG_ASSERT(_world->is_alive(entity));

		const component_sequence_player_t* player = _world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(entity);

		if (player == nullptr)
			return;

		frame_vector_t<entity_id_t> slot_entities = {};
		slot_entities.reserve(def.slots.size());

		for (const sequence_slot_t& slot : def.slots)
			slot_entities.push_back(resolve_slot_entity(entity, *player, slot));

		bool any_solo = false;

		for (size_t i = 0; i < track_solo.size; ++i)
		{
			if (track_solo.data[i] != 0)
			{
				any_solo = true;
				break;
			}
		}

		const f32 clamped_time		  = math::clamp(time, 0.0f, math::max(def.duration, 0.0f));
		bool	  any_transform_dirty = false;
		bool	  has_look_at		  = false;

		for (size_t track_index = 0; track_index < def.tracks.size(); ++track_index)
		{
			const sequence_track_def_t& track			 = def.tracks[track_index];
			const bool					is_solo			 = track_index < track_solo.size && track_solo.data[track_index] != 0;
			const bool					track_suppressed = any_solo ? !is_solo : track.muted;

			if (track_suppressed || track.keys.empty() || track.slot_index >= slot_entities.size())
				continue;

			if (track.kind == sequence_track_kind_e::look_at)
			{
				has_look_at = true;
				continue;
			}

			if (track.kind == sequence_track_kind_e::animation_clip)
			{
				const entity_id_t anim_entity = slot_entities[track.slot_index];

				if (anim_entity == NULL_ENTITY_ID || !_world->is_alive(anim_entity))
					continue;

				frame_vector_t<sequence_key_t> sorted_keys = {};
				sorted_keys.reserve(track.keys.size());

				for (const sequence_key_t& key : track.keys)
					sorted_keys.push_back(key);

				if (sorted_keys.size() > 1)
					std::stable_sort(sorted_keys.begin(), sorted_keys.end(), [](const sequence_key_t& left, const sequence_key_t& right) { return left.time < right.time; });

				apply_anim_clip_track(anim_entity, sorted_keys.data(), static_cast<u32>(sorted_keys.size()), clamped_time);
				continue;
			}

			if (track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger)
				continue;

			const entity_id_t target_entity = slot_entities[track.slot_index];

			if (target_entity == NULL_ENTITY_ID || !_world->is_alive(target_entity))
				continue;

			resolved_track_t resolved{
				.entity		 = target_entity,
				.track_index = static_cast<u32>(track_index),
				.kind		 = track.kind,
				.value_type	 = track.value_type,
				.use_spline	 = track.use_spline,
				.valid		 = true,
			};

			if (track.kind == sequence_track_kind_e::reflected_property)
			{
				if (!resolve_reflected_property(track.component_type_id, track.field_path, track.field_path_depth, resolved.table, resolved.byte_offset, resolved.byte_size))
					continue;

				resolved.is_transform = track.component_type_id == type_id_t<component_transform_t>::value;
			}

			frame_vector_t<sequence_key_t> sorted_keys = {};
			sorted_keys.reserve(track.keys.size());

			for (const sequence_key_t& key : track.keys)
				sorted_keys.push_back(key);

			if (sorted_keys.size() > 1)
				std::stable_sort(sorted_keys.begin(), sorted_keys.end(), [](const sequence_key_t& left, const sequence_key_t& right) { return left.time < right.time; });

			if (apply_track_state(resolved, sorted_keys.data(), static_cast<u32>(sorted_keys.size()), clamped_time))
				any_transform_dirty = true;
		}

		if (has_look_at)
		{
			if (any_transform_dirty)
			{
				_world->update_world_transforms();
				any_transform_dirty = false;
			}

			const span_t<const entity_id_t> slot_span{.data = slot_entities.data(), .size = slot_entities.size()};

			for (size_t track_index = 0; track_index < def.tracks.size(); ++track_index)
			{
				const sequence_track_def_t& track			 = def.tracks[track_index];
				const bool					is_solo			 = track_index < track_solo.size && track_solo.data[track_index] != 0;
				const bool					track_suppressed = any_solo ? !is_solo : track.muted;

				if (track_suppressed || track.keys.empty() || track.kind != sequence_track_kind_e::look_at || track.slot_index >= slot_entities.size())
					continue;

				const entity_id_t target_entity = slot_entities[track.slot_index];

				if (target_entity == NULL_ENTITY_ID || !_world->is_alive(target_entity))
					continue;

				frame_vector_t<sequence_key_t> sorted_keys = {};
				sorted_keys.reserve(track.keys.size());

				for (const sequence_key_t& key : track.keys)
					sorted_keys.push_back(key);

				if (sorted_keys.size() > 1)
					std::stable_sort(sorted_keys.begin(), sorted_keys.end(), [](const sequence_key_t& left, const sequence_key_t& right) { return left.time < right.time; });

				if (apply_look_at_track(target_entity, sorted_keys.data(), static_cast<u32>(sorted_keys.size()), clamped_time, slot_span))
					any_transform_dirty = true;
			}
		}

		if (out_camera_entity != nullptr)
			*out_camera_entity = NULL_ENTITY_ID;

		if (out_camera_blend != nullptr)
			*out_camera_blend = {};

		if ((out_camera_entity != nullptr || out_camera_blend != nullptr) && !def.camera_cuts.empty())
		{
			frame_vector_t<sequence_camera_cut_t> sorted_cuts = {};
			sorted_cuts.reserve(def.camera_cuts.size());

			for (const sequence_camera_cut_t& cut : def.camera_cuts)
				sorted_cuts.push_back(cut);

			if (sorted_cuts.size() > 1)
				std::stable_sort(sorted_cuts.begin(), sorted_cuts.end(), [](const sequence_camera_cut_t& left, const sequence_camera_cut_t& right) { return left.time < right.time; });

			const sequence_camera_cut_sample_t cut_sample = sequence_sample_camera_cut_blend(sorted_cuts.data(), static_cast<u32>(sorted_cuts.size()), clamped_time);
			const entity_id_t				   to_cam	  = (cut_sample.to_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut_sample.to_slot < slot_entities.size()) ? slot_entities[cut_sample.to_slot] : NULL_ENTITY_ID;
			const entity_id_t				   from_cam	  = (cut_sample.from_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut_sample.from_slot < slot_entities.size()) ? slot_entities[cut_sample.from_slot] : NULL_ENTITY_ID;

			if (out_camera_entity != nullptr)
				*out_camera_entity = to_cam;

			if (out_camera_blend != nullptr && cut_sample.is_blending)
			{
				*out_camera_blend = {
					.from_camera = from_cam,
					.to_camera	 = to_cam,
					.alpha		 = cut_sample.blend_alpha,
					.prev_alpha	 = cut_sample.blend_alpha,
					.active		 = true,
				};
			}
		}

		if (any_transform_dirty)
			_world->update_world_transforms();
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

	u32 world_sequence_controller_t::allocate_runtime(entity_id_t player_entity)
	{
		for (u32 i = 0; i < static_cast<u32>(_runtimes.size()); ++i)
		{
			if (!_runtimes[i].in_use)
			{
				_runtimes[i]			   = {};
				_runtimes[i].player_entity = player_entity;
				_runtimes[i].in_use		   = true;
				return i;
			}
		}

		const u32 index = static_cast<u32>(_runtimes.size());
		_runtimes.push_back({});
		_runtimes[index].player_entity = player_entity;
		_runtimes[index].in_use		   = true;
		return index;
	}

	void world_sequence_controller_t::free_runtime(u32 runtime_index)
	{
		SFG_ASSERT(runtime_index < _runtimes.size());

		player_runtime_t& runtime = _runtimes[runtime_index];
		stop_runtime_audio(runtime);
		runtime.slot_entities.resize(0);
		runtime.resolved_tracks.resize(0);
		runtime.captured_values.resize(0);
		runtime.sequence_handle		 = NULL_RESOURCE_HANDLE;
		runtime.player_entity		 = NULL_ENTITY_ID;
		runtime.active_camera_entity = NULL_ENTITY_ID;
		runtime.active_camera_blend	 = {};
		runtime.snapshot_captured	 = false;
		runtime.started				 = false;
		runtime.in_use				 = false;
	}

	void world_sequence_controller_t::resolve_bindings(player_runtime_t& runtime, const component_sequence_player_t& player, const sequence_runtime_t& sequence)
	{
		stop_runtime_audio(runtime);
		runtime.sequence_handle = player.sequence;
		runtime.slot_entities.resize(0);
		runtime.slot_entities.reserve(sequence.slot_count);

		for (u32 slot_index = 0; slot_index < sequence.slot_count; ++slot_index)
			runtime.slot_entities.push_back(resolve_slot_entity(runtime.player_entity, player, sequence.slots[slot_index]));

		runtime.resolved_tracks.resize(0);
		runtime.resolved_tracks.reserve(sequence.track_count);

		for (u32 track_index = 0; track_index < sequence.track_count; ++track_index)
		{
			const sequence_track_runtime_t& track = sequence.tracks[track_index];

			if (track.muted || track.key_count == 0 || track.slot_index >= runtime.slot_entities.size())
				continue;

			const entity_id_t target_entity = runtime.slot_entities[track.slot_index];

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
				if (!resolve_reflected_property(track.component_type_id, track.field_path, track.field_path_depth, resolved.table, resolved.byte_offset, resolved.byte_size))
					continue;

				resolved.is_transform = track.component_type_id == type_id_t<component_transform_t>::value;
			}

			runtime.resolved_tracks.push_back(resolved);
		}
	}

	void world_sequence_controller_t::capture_snapshot(player_runtime_t& runtime)
	{
		runtime.captured_values.resize(0);
		runtime.captured_values.reserve(runtime.resolved_tracks.size());

		for (const resolved_track_t& resolved : runtime.resolved_tracks)
		{
			if (!resolved.valid || !_world->is_alive(resolved.entity))
				continue;

			if (resolved.kind == sequence_track_kind_e::audio_trigger || resolved.kind == sequence_track_kind_e::particle_trigger)
				continue;

			captured_value_t captured{
				.table		  = resolved.table,
				.byte_offset  = resolved.byte_offset,
				.entity		  = resolved.entity,
				.kind		  = resolved.kind,
				.value_type	  = resolved.value_type,
				.byte_size	  = resolved.byte_size,
				.is_transform = resolved.is_transform,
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
				captured.raw_value = _world->is_entity_enabled(resolved.entity) ? 1 : 0;
				break;
			}
			case sequence_track_kind_e::animation_clip: {
				break;
			}
			case sequence_track_kind_e::reflected_property: {
				if (resolved.table == nullptr || !resolved.table->has(resolved.entity))
					continue;

				const u8* component_ptr = static_cast<const u8*>(resolved.table->get(resolved.entity));
				read_reflected_value(component_ptr + resolved.byte_offset, resolved.value_type, captured.float_value, captured.raw_value);
				break;
			}
			default:
				continue;
			}

			runtime.captured_values.push_back(captured);
		}

		runtime.snapshot_captured = true;
	}

	void world_sequence_controller_t::restore_snapshot(player_runtime_t& runtime)
	{
		bool any_transform_dirty = false;

		for (const captured_value_t& captured : runtime.captured_values)
		{
			if (captured.entity == NULL_ENTITY_ID || !_world->is_alive(captured.entity))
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
				_world->set_entity_enabled(captured.entity, captured.raw_value != 0, true);
				break;
			case sequence_track_kind_e::animation_clip:
				_world->get_animation_processor().clear_sequence_pose(captured.entity);
				break;
			case sequence_track_kind_e::reflected_property: {
				if (captured.table == nullptr || !captured.table->has(captured.entity))
					break;

				u8* component_ptr = static_cast<u8*>(captured.table->get(captured.entity));
				write_reflected_value(component_ptr + captured.byte_offset, captured.value_type, captured.float_value, captured.raw_value);

				if (captured.is_transform)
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

		runtime.captured_values.resize(0);
		runtime.snapshot_captured = false;

		if (any_transform_dirty)
			_world->update_world_transforms();
	}

	bool world_sequence_controller_t::apply_track_state(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 time)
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

			write_reflected_value(component_ptr + resolved.byte_offset, resolved.value_type, float_val, raw_val);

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

	bool world_sequence_controller_t::apply_look_at_track(entity_id_t entity, const sequence_key_t* keys, u32 key_count, f32 time, span_t<const entity_id_t> slot_entities)
	{
		if (key_count == 0 || entity == NULL_ENTITY_ID || !_world->is_alive(entity))
			return false;

		u16		target_slot = SEQUENCE_CAMERA_CUT_NONE_SLOT;
		vec3f_t offset		= vec3f_t::zero;
		f32		weight		= 0.0f;
		bool	stepped		= false;

		sequence_sample_look_at(keys, key_count, time, target_slot, offset, weight, stepped);

		if (target_slot == SEQUENCE_CAMERA_CUT_NONE_SLOT || weight <= MATH_EPS || target_slot >= slot_entities.size)
			return false;

		const entity_id_t target_entity = slot_entities.data[target_slot];

		if (target_entity == NULL_ENTITY_ID || target_entity == entity || !_world->is_alive(target_entity))
			return false;

		const ecs_component_table_t& sys_trans_table = _world->get_component_table<component_system_transform_t>();
		const vec3f_t				 source_pos		 = sys_trans_table.get_as_const<component_system_transform_t>(entity).abs_pos;
		const vec3f_t				 target_pos		 = sys_trans_table.get_as_const<component_system_transform_t>(target_entity).abs_pos + offset;

		if (vec3f_t::distance_sqr(source_pos, target_pos) <= 1e-6f)
			return false;

		const quat_t				 world_rot = quat_t::look_at(source_pos, target_pos, vec3f_t::up);
		const component_hierarchy_t& hierarchy = _world->get_component_table<component_hierarchy_t>().get_as_const<component_hierarchy_t>(entity);
		quat_t						 local_rot = world_rot;

		if (hierarchy.parent != NULL_ENTITY_ID && _world->is_alive(hierarchy.parent))
		{
			const quat_t parent_rot = sys_trans_table.get_as_const<component_system_transform_t>(hierarchy.parent).abs_rot;
			local_rot				= (parent_rot.inverse() * world_rot).normalized();
		}

		if (weight < 1.0f - MATH_EPS)
			local_rot = quat_t::slerp(_world->get_entity_rot_local(entity), local_rot, weight);

		_world->set_entity_rot_local(entity, local_rot);

		if (stepped)
			_world->mark_entity_teleported(entity);

		return true;
	}

	bool world_sequence_controller_t::apply_anim_clip_track(entity_id_t entity, const sequence_key_t* keys, u32 key_count, f32 time)
	{
		if (key_count == 0 || entity == NULL_ENTITY_ID || !_world->is_alive(entity))
			return false;

		resource_manager_t&				rm			 = resource_manager_t::get();
		animation_sequence_clip_input_t active[2]	 = {};
		u32								active_count = 0;

		for (u32 i = 0; i < key_count; ++i)
		{
			const sequence_key_t&	   key		   = keys[i];
			const resource_handle_t	   anim_handle = static_cast<resource_handle_t>(key.raw_value);
			const animation_runtime_t* anim		   = anim_handle != NULL_RESOURCE_HANDLE ? rm.find_runtime<animation_runtime_t>(anim_handle) : nullptr;

			if (anim == nullptr)
				continue;

			const f32 speed		 = key.float_value.y > 0.01f ? key.float_value.y : 1.0f;
			const f32 trim_start = static_cast<f32>(key.param_ms) * 0.001f;
			const f32 default_d	 = anim->duration > trim_start ? ((anim->duration - trim_start) / speed) : anim->duration;
			const f32 clip_dur	 = key.float_value.x > 0.01f ? key.float_value.x : math::max(default_d, 0.01f);
			const f32 elapsed	 = time - key.time;

			if (elapsed < 0.0f || elapsed >= clip_dur)
				continue;

			const bool loop		= (key.flags & SEQUENCE_ANIM_CLIP_FLAG_LOOP) != 0;
			const bool in_place = (key.flags & SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE) != 0;

			f32 sample_t = trim_start + elapsed * speed;

			if (anim->duration > 0.0f)
				sample_t = loop ? math::fmodf(sample_t, anim->duration) : math::clamp(sample_t, 0.0f, anim->duration);
			else
				sample_t = 0.0f;

			f32 weight = 1.0f;

			if (key.float_value.z > MATH_EPS && elapsed < key.float_value.z)
				weight = math::min(weight, elapsed / key.float_value.z);

			const f32 remaining = clip_dur - elapsed;

			if (key.float_value.w > MATH_EPS && remaining < key.float_value.w)
				weight = math::min(weight, remaining / key.float_value.w);

			weight = math::clamp(weight, 0.0f, 1.0f);

			if (weight <= MATH_EPS)
				continue;

			const animation_sequence_clip_input_t sample{
				.animation	 = anim_handle,
				.sample_time = sample_t,
				.weight		 = weight,
				.in_place	 = in_place,
			};

			if (active_count < 2)
			{
				active[active_count++] = sample;
			}
			else
			{
				// keep the two most recent overlapping clips
				active[0] = active[1];
				active[1] = sample;
			}
		}

		if (active_count == 0)
		{
			_world->get_animation_processor().clear_sequence_pose(entity);
			return false;
		}

		const f32 total_weight = math::min(active[0].weight + (active_count > 1 ? active[1].weight : 0.0f), 1.0f);
		return _world->get_animation_processor().apply_sequence_pose(entity, active, active_count, total_weight);
	}

	void world_sequence_controller_t::stop_runtime_audio(player_runtime_t& runtime)
	{
		const bool					 playing		 = _world->is_playing();
		const ecs_component_table_t& sys_audio_table = _world->get_component_table<component_system_audio_source_t>();

		for (resolved_track_t& resolved : runtime.resolved_tracks)
		{
			if (resolved.kind != sequence_track_kind_e::audio_trigger)
				continue;

			if (playing && resolved.active_audio_key != UINT32_MAX && resolved.entity != NULL_ENTITY_ID && _world->is_alive(resolved.entity) && sys_audio_table.has(resolved.entity))
				_world->get_audio_controller().stop(resolved.entity);

			resolved.active_audio_key = UINT32_MAX;
		}
	}

	void world_sequence_controller_t::apply_audio_clip_track(resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 curr_time, bool wrapped)
	{
		if (key_count == 0 || resolved.entity == NULL_ENTITY_ID || !_world->is_alive(resolved.entity) || !_world->is_playing())
			return;

		component_audio_source_t* audio = _world->get_component_table<component_audio_source_t>().find_as<component_audio_source_t>(resolved.entity);

		if (audio == nullptr)
			return;

		resource_manager_t& rm		   = resource_manager_t::get();
		u32					active_key = UINT32_MAX;
		f32					active_dur = 0.0f;
		f32					active_nat = 0.0f;

		for (u32 i = 0; i < key_count; ++i)
		{
			const sequence_key_t&	key	  = keys[i];
			const resource_handle_t res	  = key.raw_value != NULL_RESOURCE_HANDLE ? static_cast<resource_handle_t>(key.raw_value) : audio->audio;
			const f32				pitch = key.float_value.z > 0.01f ? key.float_value.z : (audio->pitch > 0.01f ? audio->pitch : 1.0f);
			f32						nat_d = 0.0f;

			if (res != NULL_RESOURCE_HANDLE)
			{
				const audio_runtime_t* ar = rm.find_runtime<audio_runtime_t>(res);

				if (ar != nullptr && ar->header.sample_rate != 0)
				{
					const f32 real_d = static_cast<f32>(ar->header.frame_count) / static_cast<f32>(ar->header.sample_rate);
					nat_d			 = math::max(real_d / math::max(pitch, 0.05f), 0.05f);
				}
			}

			const f32 clip_dur = key.float_value.x > 0.01f ? key.float_value.x : (nat_d > 0.01f ? nat_d : 0.75f);

			if (curr_time >= key.time && curr_time < key.time + clip_dur)
			{
				active_key = i;
				active_dur = clip_dur;
				active_nat = nat_d;
			}
		}

		ecs_component_table_t&			 sys_table = _world->get_component_table<component_system_audio_source_t>();
		component_system_audio_source_t* sys_audio = sys_table.find_as<component_system_audio_source_t>(resolved.entity);

		if (active_key == UINT32_MAX)
		{
			if (resolved.active_audio_key != UINT32_MAX)
			{
				if (sys_audio != nullptr)
					_world->get_audio_controller().stop(resolved.entity);

				resolved.active_audio_key = UINT32_MAX;
			}

			return;
		}

		if (active_key == resolved.active_audio_key && !wrapped)
			return;

		const sequence_key_t& key = keys[active_key];

		if (key.raw_value != NULL_RESOURCE_HANDLE)
			audio->audio = static_cast<resource_handle_t>(key.raw_value);

		if (key.float_value.y > 0.0f)
			audio->volume = key.float_value.y;

		if (key.float_value.z > 0.01f)
			audio->pitch = key.float_value.z;

		audio->looping = (active_nat > 0.01f && active_dur > active_nat + 0.01f) ? 1u : 0u;

		if (sys_audio != nullptr && sys_audio->audio != audio->audio)
		{
			if (audio_engine_t::get().is_voice_valid(sys_audio->voice))
				audio_engine_t::get().stop_voice(sys_audio->voice);

			sys_audio->play_requested = true;
		}
		else
		{
			if (sys_audio != nullptr)
				_world->get_audio_controller().stop(resolved.entity);

			_world->get_audio_controller().play(resolved.entity);
		}

		resolved.active_audio_key = active_key;
	}

	void world_sequence_controller_t::apply_track_triggers(const resolved_track_t& resolved, const sequence_key_t* keys, u32 key_count, f32 prev_time, f32 curr_time)
	{
		if (key_count == 0 || resolved.entity == NULL_ENTITY_ID || !_world->is_alive(resolved.entity))
			return;

		for (u32 i = 0; i < key_count; ++i)
		{
			const sequence_key_t& key = keys[i];

			if (key.time <= prev_time || key.time > curr_time)
				continue;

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
					if (key.raw_value != 0)
						emitter->burst_count = static_cast<u32>(key.raw_value);

					_world->get_particle_simulation().restart(resolved.entity);
				}
			}
		}
	}

	void world_sequence_controller_t::dispatch_events(entity_id_t player_entity, const sequence_event_t* events, u32 event_count, f32 prev_time, f32 curr_time)
	{
		for (u32 i = 0; i < event_count; ++i)
		{
			const sequence_event_t& ev = events[i];

			if (ev.time <= prev_time || ev.time > curr_time)
				continue;

			if (ev.event_id != NULL_SID)
			{
				_world->on_sequence_callback(player_entity, ev);
			}
			else if (ev.name[0] != '\0')
			{
				sequence_event_t resolved = ev;
				resolved.event_id		  = hashing_t::to_sid(static_cast<const char*>(resolved.name));
				_world->on_sequence_callback(player_entity, resolved);
			}
		}
	}

	bool world_sequence_controller_t::refresh_camera_override()
	{
		const entity_id_t previous	= _camera_override;
		const bool		  was_blend = _camera_blend.active;
		_camera_override			= NULL_ENTITY_ID;
		_camera_blend				= {};

		for (const player_runtime_t& runtime : _runtimes)
		{
			if (!runtime.in_use)
				continue;

			if (runtime.active_camera_blend.active)
				_camera_blend = runtime.active_camera_blend;

			if (runtime.active_camera_entity != NULL_ENTITY_ID && _world->is_alive(runtime.active_camera_entity))
				_camera_override = runtime.active_camera_entity;
		}

		if (!_camera_blend.active && !was_blend && _camera_override != NULL_ENTITY_ID && _camera_override != previous)
		{
			_world->mark_entity_teleported(_camera_override);
			return true;
		}

		return false;
	}

	entity_id_t world_sequence_controller_t::resolve_slot_entity(entity_id_t player_entity, const component_sequence_player_t& player, const sequence_slot_t& slot) const
	{
		if (slot.bind_to_self)
			return player_entity;

		const sid_t slot_id = slot.slot_id != NULL_SID ? slot.slot_id : (slot.name[0] != '\0' ? hashing_t::to_sid(static_cast<const char*>(slot.name)) : NULL_SID);

		if (slot_id == NULL_SID)
			return NULL_ENTITY_ID;

		for (size_t i = 0; i < player.bindings.size(); ++i)
		{
			if (player.bindings[i].slot_id != slot_id)
				continue;

			if (player.bindings[i].target_entity == NULL_ENTITY_GUID)
				return NULL_ENTITY_ID;

			return _world->find_by_guid(player.bindings[i].target_entity);
		}

		return NULL_ENTITY_ID;
	}

	bool world_sequence_controller_t::resolve_reflected_property(sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, ecs_component_table_t*& out_table, size_t& out_offset, u8& out_size) const
	{
		out_table  = nullptr;
		out_offset = 0;
		out_size   = 0;

		if (component_type_id == NULL_SID || field_path_depth == 0 || field_path_depth > SEQUENCE_MAX_FIELD_PATH_DEPTH)
			return false;

		ecs_component_table_t* table = _world->find_component_table(component_type_id);

		if (table == nullptr)
			return false;

		const reflection_registry_t& registry	  = reflection_registry_t::get();
		const reflected_type_t*		 current_type = registry.find_type(component_type_id);

		if (current_type == nullptr)
			return false;

		size_t total_offset = 0;

		for (u8 depth = 0; depth < field_path_depth; ++depth)
		{
			const sid_t				 target_field_id = field_path[depth];
			const reflected_field_t* matched_field	 = nullptr;

			for (u32 field_index = current_type->fields.start; field_index < current_type->fields.end; ++field_index)
			{
				const reflected_field_t* candidate = registry.get_field(field_index);

				if (candidate != nullptr && candidate->field_identifier == target_field_id)
				{
					matched_field = candidate;
					break;
				}
			}

			if (matched_field == nullptr)
				return false;

			total_offset += matched_field->offset;

			if (depth + 1 < field_path_depth)
			{
				if (matched_field->value_type != reflected_value_type_e::object)
					return false;

				current_type = registry.find_type(matched_field->sub_type_id);

				if (current_type == nullptr)
					return false;
			}
			else
			{
				out_table  = table;
				out_offset = total_offset;
				out_size   = static_cast<u8>(matched_field->size);
				return true;
			}
		}

		return false;
	}
}
