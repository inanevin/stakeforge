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

#include "core/runtime/world/world.hpp"
#include "core/runtime/world/world_debug_draw.hpp"
#include "core/runtime/world/world_util.hpp"

#include "core/data/frame_string.hpp"
#include "core/io/assert.hpp"
#include "core/input/input_common.hpp"
#include "core/input/input_mappings.hpp"
#include "core/math/math.hpp"
#include "core/math/color.hpp"
#include "core/memory/memory.hpp"
#include "core/platform/common_window.hpp"
#include "core/platform/time.hpp"
#include "core/runtime/engine/perf_metrics.hpp"
#include "core/runtime/physics/physics_config.hpp"
#include "core/runtime/physics/physics_world.hpp"
#include "core/runtime/world_renderer/world_renderer_camera.hpp"
#include "core/reflection/reflection_registry.hpp"
#include "core/runtime/resources/prefab.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/sequence.hpp"
#include "core/runtime/resources/world_cook.hpp"
#include "core/runtime/resources/world_cook_entity_header.hpp"
#include "core/runtime/plugin/game_plugin_runtime.hpp"
#include "core/runtime/world/ecs.hpp"
#include "core/runtime/world/engine_components.hpp"
#include "core/runtime/world/system_components.hpp"
#include "core/runtime/world/world_init_config.hpp"
#include "core/vendor/nhlohmann/json.hpp"
#include <tracy/Tracy.hpp>

namespace sfg
{
#define WORLD_STATS_UPDATE_INTERVAL_US 1000000
#define WORLD_STATS_METRIC_MAX_AGE_US  5000000

	world_t::world_t()	= default;
	world_t::~world_t() = default;

	void world_t::init(const world_init_config_t& config)
	{
		_debug_draw.init(config.debug_draw);

		_component_tables.reserve(64);
		_entity_free_list.reserve(1024);
		_used_resources.reserve(512);
		_screen.init(config.render_resolution);

		const reflection_registry_t& registry = reflection_registry_t::get();

		for (const vector_t<reflected_type_t>* types : {&registry.get_types(), &registry.get_game_plugin_types()})
		{
			for (const reflected_type_t& type : *types)
			{
				const bool is_component		   = type.flags.is_set(reflected_type_flag_component);
				const bool is_tag_component	   = type.flags.is_set(reflected_type_flag_tag_component);
				const bool is_system_component = type.flags.is_set(reflected_type_flag_system_component);

				if (!is_component && !is_tag_component && !is_system_component)
					continue;

				add_component_table(ecs_component_table_t::make_component_desc(type.type_id, is_tag_component ? 0 : type.size, is_tag_component ? 1 : type.alignment, is_tag_component ? ecs_component_type_flags_tag : ecs_component_type_flags_none, type.name));
			}
		}

		refresh_component_table_cache();

		_animation_processor.init(*this, config.animation_processor_page_size);
		_audio_controller.init(*this);
		_canvas_controller.init(*this);
		_particle_simulation.init(*this, config.particle_simulation);
		_sequence_controller.init(*this);

		if (config.physics.physics_enabled)
			_physics_world.init(*this, config.physics);
	}

	void world_t::uninit()
	{
		SFG_ASSERT(!_is_playing);
		SFG_ASSERT(_active_component_query_count == 0);

		_sequence_controller.uninit();
		_particle_simulation.uninit();
		_canvas_controller.uninit();
		_screen.uninit();
		_audio_controller.uninit();
		_animation_processor.uninit();

		if (_physics_world.is_init())
			_physics_world.uninit();

		_debug_draw.uninit();
		_stats_debug_type = world_stats_debug_type_e::none;
		_debug_view		  = environment_debug_view_e::none;
		_wireframe		  = false;
		_stats_debug	  = {};

		for (ecs_component_table_t& table : _component_tables)
			table.uninit();

		_used_resources.resize(0);
		_component_tables.resize(0);
		_entity_free_list.resize(0);
		_engine_components			  = {};
		_system_components			  = {};
		_tick_count					  = 0;
		_entity_head				  = 0;
		_main_camera_entity			  = NULL_ENTITY_ID;
		_play_resource_count		  = 0;
		_active_component_query_count = 0;
		_elapsed_time				  = 0.0f;
		_real_elapsed_time			  = 0.0f;
		_is_playing					  = false;
		_time_scale					  = 1.0f;

		for (key_state_t& state : _key_states)
			state = {};

		_world_name			  = NULL_SID;
		_requested_level_load = NULL_SID;
	}

	void world_t::draw_stats(resource_handle_t font)
	{
		if (_stats_debug_type == world_stats_debug_type_e::none)
			return;

		const i64 now_us = time_t::get_cpu_microseconds();

		if (now_us >= _stats_debug.next_refresh_us)
		{
			const perf_metrics_t&			  metrics								= perf_metrics_t::get();
			const span_t<const perf_metric_t> sources[]								= {metrics.get_main_metrics(), metrics.get_render_metrics()};
			const char*						  category_names[]						= {"Main thread", "Render thread", "GPU", "Memory", "Draw", "Other"};
			frame_string_t<char>			  categories[std::size(category_names)] = {};
			char							  text[160]								= {};

			for (const span_t<const perf_metric_t>& source : sources)
			{
				for (const perf_metric_t& metric : source)
				{
					if (metric.name[0] == '\0')
						continue;

					if (now_us - metric._last_update_cpu_microseconds > WORLD_STATS_METRIC_MAX_AGE_US)
						continue;

					if (_stats_debug_type == world_stats_debug_type_e::light && metric.detail_type == perf_metric_detail_type_e::detailed)
						continue;

					const char* queue = "";

					switch (metric.queue)
					{
					case gpu_timing_queue_e::none:
						break;
					case gpu_timing_queue_e::graphics:
						queue = " [graphics]";
						break;
					case gpu_timing_queue_e::compute:
						queue = " [compute]";
						break;
					case gpu_timing_queue_e::transfer:
						queue = " [transfer]";
						break;
					}

					const char* unit_label	 = PERF_METRIC_UNIT_LABELS[static_cast<u8>(metric.unit)];
					const char* unit_spacing = metric.unit == perf_metric_unit_e::count ? "" : " ";

					switch (metric.unit)
					{
					case perf_metric_unit_e::milliseconds:
						std::snprintf(text, sizeof(text), "\n%s%s: %.2f %s", metric.name, queue, static_cast<double>(metric.value) / 1000.0, unit_label);
						break;
					case perf_metric_unit_e::megabyte:
						std::snprintf(text, sizeof(text), "\n%s%s: %.2f %s", metric.name, queue, static_cast<double>(metric.value) / 1000000.0, unit_label);
						break;
					case perf_metric_unit_e::microseconds:
					case perf_metric_unit_e::count:
					case perf_metric_unit_e::byte:
						std::snprintf(text, sizeof(text), "\n%s%s: %lld%s%s", metric.name, queue, static_cast<long long>(metric.value), unit_spacing, unit_label);
						break;
					}

					categories[static_cast<u8>(metric.category)] += text;
				}
			}

			if (_stats_debug_type == world_stats_debug_type_e::detailed)
			{
				const char* unit_label = PERF_METRIC_UNIT_LABELS[static_cast<u8>(perf_metric_unit_e::megabyte)];

				std::snprintf(text, sizeof(text), "\nRAM: %.2f %s\nVRAM: %.2f %s", static_cast<double>(metrics.get_ram_usage_bytes()) / 1000000.0, unit_label, static_cast<double>(metrics.get_vram_usage_bytes()) / 1000000.0, unit_label);

				categories[static_cast<u8>(perf_metric_category_e::memory)] += text;
			}

			const vec2u16_t resolution = _screen.get_render_size();
			std::snprintf(text, sizeof(text), "\nResolution: %u x %u", static_cast<u32>(resolution.x), static_cast<u32>(resolution.y));
			categories[static_cast<u8>(perf_metric_category_e::draw)] += text;

			_stats_debug.text.resize(0);

			for (u32 category = 0; category < std::size(categories); ++category)
			{
				if (categories[category].empty())
					continue;

				if (!_stats_debug.text.empty())
					_stats_debug.text += "\n\n";

				_stats_debug.text += category_names[category];
				_stats_debug.text += categories[category].c_str();
			}

			_stats_debug.next_refresh_us = now_us + WORLD_STATS_UPDATE_INTERVAL_US;
		}

		const vec2f_t position{static_cast<f32>(_screen.get_render_size().x) - 12.0f, 12.0f};
		_debug_draw.draw_text_2d(position + vec2f_t(1.0f, 1.0f), _stats_debug.text.c_str(), color_t::black, 16.0f, debug_draw_text_alignment_e::top_right, font);
		_debug_draw.draw_text_2d(position, _stats_debug.text.c_str(), color_t::white, 16.0f, debug_draw_text_alignment_e::top_right, font);
	}

	void world_t::begin_play()
	{
		SFG_ASSERT(!_is_playing);

		_play_resource_count = static_cast<u32>(_used_resources.size());
		_is_playing			 = true;
		_elapsed_time		 = 0.0f;
		_real_elapsed_time	 = 0.0f;

		update_world_transforms();
		_audio_controller.set_time_scale(_time_scale);
		_audio_controller.begin_play();
		_particle_simulation.begin_play();
		_sequence_controller.begin_play();
		_canvas_controller.sync_create_destroy_canvases();

		if (_physics_world.is_init())
			_physics_world.sync_body_create_destroy();

		game_plugin_runtime_t::get().begin_play(*this);
	}

	void world_t::end_play()
	{
		SFG_ASSERT(_is_playing);

		flush_pressed_keys();
		game_plugin_runtime_t::get().end_play(*this);
		_screen.reset_cursor();
		_canvas_controller.clear_widgets();

		_sequence_controller.end_play();
		_audio_controller.end_play();
		_particle_simulation.end_play();

		if (_physics_world.is_init())
			_physics_world.clear();

		resource_manager_t& resource_manager = resource_manager_t::get();

		for (size_t i = _used_resources.size(); i > _play_resource_count; --i)
		{
			world_resource_t& resource = _used_resources[i - 1];

			if (resource.loaded)
				resource_manager.unload_resource(resource.handle, false);
		}

		_used_resources.resize(_play_resource_count);
		_play_resource_count = 0;
		_is_playing			 = false;

		set_time_scale(1.0f);

		_requested_level_load = NULL_SID;
	}

	void world_t::pause_audio()
	{
		SFG_ASSERT(_is_playing);

		_audio_controller.pause_all();
	}

	void world_t::resume_audio()
	{
		SFG_ASSERT(_is_playing);

		_audio_controller.resume_all();
	}

	void world_t::set_time_scale(f32 time_scale)
	{
		_time_scale = math::max(0.0f, time_scale);

		_audio_controller.set_time_scale(_time_scale);
	}

	void world_t::load_level(sid_t name_hash)
	{
		SFG_ASSERT(name_hash != NULL_SID);

		_requested_level_load = name_hash;
	}

	sid_t world_t::consume_requested_level_load()
	{
		const sid_t requested = _requested_level_load;

		_requested_level_load = NULL_SID;

		return requested;
	}

	void world_t::reset_world_state()
	{
		SFG_ASSERT(!_is_playing);
		_stats_debug.next_refresh_us = 0;

		if (_physics_world.is_init())
			_physics_world.clear();

		_sequence_controller.clear();
		_particle_simulation.clear();
		_animation_processor.clear();
		_audio_controller.clear();
		_canvas_controller.clear();

		_debug_draw.begin_frame();

		for (ecs_component_table_t& table : _component_tables)
			table.clear();

		_entity_free_list.resize(0);
		_tick_count			= 0;
		_elapsed_time		= 0.0f;
		_real_elapsed_time	= 0.0f;
		_time_scale			= 1.0f;
		_entity_head		= 0;
		_main_camera_entity = NULL_ENTITY_ID;
		_screen.clear_camera();
		_audio_controller.set_time_scale(_time_scale);

		for (key_state_t& state : _key_states)
			state = {};

		_requested_level_load = NULL_SID;
	}

	void world_t::tick_physics(f32 dt)
	{
		ZoneScoped;

		const f32 scaled_dt = dt * _time_scale;

		if (_physics_world.is_init())
		{
			_physics_world.tick(scaled_dt);
			update_world_transforms_from_physics();
		}

		if (!_is_playing)
			return;

		game_plugin_runtime_t& plugin = game_plugin_runtime_t::get();

		if (_physics_world.is_init())
		{
			for (const physics_contact_event_t& contact : _physics_world.get_contact_events())
				plugin.physics_contact(*this, contact);
		}

		plugin.tick_post_physics(*this, scaled_dt);
	}

	void world_t::tick_animation_logic(f32 dt)
	{
		ZoneScoped;

		const f32 scaled_dt = dt * _time_scale;

		_animation_processor.tick(scaled_dt);
		_animation_processor.calculate_skinning_matrices(scaled_dt);
		_sequence_controller.tick(scaled_dt);

		if (_is_playing)
			game_plugin_runtime_t::get().tick_post_animation(*this, scaled_dt);

		_animation_processor.apply_bone_overrides();
		_animation_processor.sync_slot_attachments();
	}

	void world_t::on_animation_callback(entity_id_t entity, sid_t event)
	{
		if (_is_playing)
			game_plugin_runtime_t::get().animation_event(*this, entity, event);
	}

	void world_t::on_sequence_callback(entity_id_t entity, sid_t event)
	{
		if (_is_playing)
			game_plugin_runtime_t::get().sequence_event(*this, entity, event);
	}

	void world_t::tick_logic(f32 dt)
	{
		ZoneScoped;

		SFG_ASSERT(_is_playing);

		const f32 scaled_dt = dt * _time_scale;

		_elapsed_time += scaled_dt;
		_real_elapsed_time += dt;

		game_plugin_runtime_t::get().tick_logic(*this, scaled_dt);

		world_util_t::sync_destroyers(*this, scaled_dt);
		_audio_controller.tick(scaled_dt);
	}

	void world_t::key_event(u16 key, u16 scan_code, u8 action)
	{
		SFG_ASSERT(_is_playing);

		const bool consumed = _canvas_controller.key_event(key, scan_code, action);

		if (consumed)
			return;

		update_key_state(key, scan_code, action);

		game_plugin_runtime_t::get().key_event(*this, static_cast<input_code_e>(key), scan_code, static_cast<input_action_e>(action));
	}

	void world_t::focus_event(bool focused)
	{
		SFG_ASSERT(_is_playing);

		if (!focused)
			flush_pressed_keys();

		game_plugin_runtime_t::get().focus_event(*this, focused);
	}

	void world_t::mouse_button_event(u8 button, u8 action, f32 position_x, f32 position_y)
	{
		SFG_ASSERT(_is_playing);

		const bool had_canvas_focus = _canvas_controller.is_keyboard_focus_active();
		const bool consumed			= _canvas_controller.mouse_button_event(button, action, {position_x, position_y});

		if (!had_canvas_focus && _canvas_controller.is_keyboard_focus_active())
			flush_pressed_keys();

		if (!consumed)
		{
			constexpr input_code_e button_codes[] = {input_code_e::mouse_0, input_code_e::mouse_1, input_code_e::mouse_2, input_code_e::mouse_3, input_code_e::mouse_4};
			SFG_ASSERT(button < std::size(button_codes));

			game_plugin_runtime_t::get().mouse_button_event(*this, button_codes[button], static_cast<input_action_e>(action), position_x, position_y);
		}
	}

	void world_t::mouse_move_event(f32 position_x, f32 position_y, f32 delta_x, f32 delta_y)
	{
		SFG_ASSERT(_is_playing);

		const bool consumed = _canvas_controller.mouse_move_event({position_x, position_y});

		if (!consumed)
			game_plugin_runtime_t::get().mouse_move_event(*this, position_x, position_y, delta_x, delta_y);
	}

	void world_t::mouse_wheel_event(f32 position_x, f32 position_y, f32 delta)
	{
		SFG_ASSERT(_is_playing);

		const bool consumed = _canvas_controller.mouse_wheel_event({position_x, position_y}, delta);

		if (!consumed)
			game_plugin_runtime_t::get().mouse_wheel_event(*this, position_x, position_y, delta);
	}

	void world_t::flush_pressed_keys()
	{
		for (u16 key = 0; key < std::size(_key_states); ++key)
		{
			key_state_t& state = _key_states[key];

			if (!state.pressed)
				continue;

			state.pressed = false;

			game_plugin_runtime_t::get().key_event(*this, static_cast<input_code_e>(key), state.scan_code, input_action_e::released);
		}
	}

	void world_t::update_key_state(u16 key, u16 scan_code, u8 action)
	{
		if (key >= std::size(_key_states))
			return;

		key_state_t& state = _key_states[key];

		if (action == static_cast<u8>(window_event_sub_type_e::press))
		{
			state.scan_code = scan_code;
			state.pressed	= true;
		}
		else if (action == static_cast<u8>(window_event_sub_type_e::release))
			state.pressed = false;
	}

	void world_t::tick_post(f32 dt)
	{
		ZoneScoped;

		++_tick_count;

		const f32 scaled_dt = dt * _time_scale;

		_particle_simulation.tick(scaled_dt);
		_canvas_controller.tick(dt);
		_canvas_controller.dispatch_events();
		world_util_t::sync_reflection_probes(*this, _tick_count);

		if (_is_playing)
			game_plugin_runtime_t::get().tick_post(*this, scaled_dt);
	}

	void world_t::update()
	{
		ZoneScoped;

		world_util_t::sync_sprite_renderers(*this);
		world_util_t::sync_aabbs(*this);

		if (_is_playing)
			game_plugin_runtime_t::get().update(*this);
	}

	bool world_t::refresh_main_camera(world_renderer_camera_t& out_view)
	{
		const entity_id_t			 previous_camera = _main_camera_entity;
		const ecs_component_table_t& camera_table	 = get_component_table(type_id_t<component_camera_t>::value);

		_main_camera_entity = world_util_t::get_active_camera(*this);

		if (_main_camera_entity == NULL_ENTITY_ID)
			return false;

		const ecs_component_table_t&		transform_table = get_component_table(type_id_t<component_system_transform_t>::value);
		const component_camera_t&			camera			= camera_table.get_as_const<component_camera_t>(_main_camera_entity);
		const component_system_transform_t& transform		= transform_table.get_as_const<component_system_transform_t>(_main_camera_entity);
		const bool							camera_cut		= previous_camera != NULL_ENTITY_ID && previous_camera != _main_camera_entity;

		out_view = {
			.pos		 = transform.abs_pos,
			.rot		 = transform.abs_rot,
			.prev_pos	 = camera_cut ? transform.abs_pos : transform.prev_abs_pos,
			.prev_rot	 = camera_cut ? transform.abs_rot : transform.prev_abs_rot,
			.near_plane	 = camera.near_plane,
			.far_plane	 = camera.far_plane,
			.fov_degrees = camera.fov_degrees,
		};

		return true;
	}

	entity_guid_t world_t::generate_guid() const
	{
		entity_guid_t guid = NULL_ENTITY_GUID;
		do
		{
			guid = hashing_t::generate_guid64();
		} while (guid == NULL_ENTITY_GUID || find_by_guid(guid) != NULL_ENTITY_ID);
		return guid;
	}

	entity_id_t world_t::create_entity(const char* name, entity_guid_t guid)
	{
		entity_id_t id = NULL_ENTITY_ID;

		if (!_entity_free_list.empty())
		{
			id = _entity_free_list.back();
			_entity_free_list.pop_back();
		}
		else
		{
			SFG_ASSERT(_entity_head < ECS_MAX_ENTITIES);
			id = _entity_head;
			_entity_head++;
		}

		if (guid == NULL_ENTITY_GUID)
		{
			guid = generate_guid();
		}
		else
		{
			SFG_ASSERT(find_by_guid(guid) == NULL_ENTITY_ID);
		}

		_engine_components.alive_table->add(id);
		_engine_components.hierarchy_table->add_or_get_as<component_hierarchy_t>(id);
		_system_components.aabb_table->add_or_get_as<component_system_aabb_t>(id);

		component_guid_t& guid_component = _engine_components.guid_table->add_or_get_as<component_guid_t>(id);
		guid_component.guid				 = guid;

		_engine_components.transform_table->add_or_get_as<component_transform_t>(id);
		component_name_t& name_component = _engine_components.name_table->add_or_get_as<component_name_t>(id);

		if (name == nullptr)
			name_component.text[0] = '\0';
		else
		{
			const size_t name_len  = std::strlen(name);
			const size_t text_size = sizeof(name_component.text);
			const size_t copy_len  = name_len < text_size ? name_len : text_size - 1;
			SFG_MEMCPY((void*)name_component.text, name, copy_len);
			name_component.text[copy_len] = '\0';
		}

		component_system_transform_t& system_transform = _system_components.transform_table->add_or_get_as<component_system_transform_t>(id);
		system_transform.flags |= system_transform_flag_snap_interpolation;

		return id;
	}

	void world_t::destroy_entity(entity_id_t id)
	{
		SFG_ASSERT(is_alive(id));

		_sequence_controller.destroy_entity(id);
		_particle_simulation.destroy_entity(id);

		if (_physics_world.is_init())
			_physics_world.destroy_entity(id);

		_animation_processor.destroy_entity(id);
		_audio_controller.destroy_entity(id);
		_canvas_controller.destroy_entity(id);

		component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(id);
		SFG_ASSERT(hierarchy.first_child == NULL_ENTITY_ID);

		detach(id, false);

		for (ecs_component_table_t& t : _component_tables)
		{
			t.remove(id);
		}

		_entity_free_list.push_back(id);
	}

	void world_t::destroy_entity_tree(entity_id_t id)
	{
		SFG_ASSERT(is_alive(id));

		const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(id);

		for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
		{
			const component_hierarchy_t& child_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(child);
			const entity_id_t			 next_child		 = child_hierarchy.next_sibling;
			destroy_entity_tree(child);
			child = next_child;
		}

		destroy_entity(id);
	}

	void world_t::set_entity_name(entity_id_t id, const char* name)
	{
		SFG_ASSERT(is_alive(id));

		component_name_t& name_component = _engine_components.name_table->get_as<component_name_t>(id);

		if (name == nullptr)
			name_component.text[0] = '\0';
		else
		{
			const size_t name_len  = std::strlen(name);
			const size_t text_size = sizeof(name_component.text);
			const size_t copy_len  = name_len < text_size ? name_len : text_size - 1;
			SFG_MEMCPY((void*)name_component.text, name, copy_len);
			name_component.text[copy_len] = '\0';
		}
	}

	void world_t::set_entity_enabled(entity_id_t id, bool enabled, bool recurse_children)
	{
		SFG_ASSERT(is_alive(id));

		if (enabled)
			_engine_components.disabled_table->remove(id);
		else
			_engine_components.disabled_table->add(id);

		if (!recurse_children)
			return;

		const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as_const<component_hierarchy_t>(id);

		for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
		{
			const component_hierarchy_t& child_hierarchy = _engine_components.hierarchy_table->get_as_const<component_hierarchy_t>(child);
			set_entity_enabled(child, enabled, true);
			child = child_hierarchy.next_sibling;
		}
	}

	entity_id_t world_t::get_entity_parent(entity_id_t id) const
	{
		SFG_ASSERT(is_alive(id));
		const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as_const<component_hierarchy_t>(id);
		return hierarchy.parent;
	}

	entity_guid_t world_t::get_entity_guid(entity_id_t id) const
	{
		if (id == NULL_ENTITY_ID)
			return NULL_ENTITY_GUID;

		SFG_ASSERT(is_alive(id));
		const component_guid_t& guid = _engine_components.guid_table->get_as_const<component_guid_t>(id);
		return guid.guid;
	}

	entity_id_t world_t::find_by_guid(entity_guid_t guid) const
	{
		if (guid == NULL_ENTITY_GUID)
			return NULL_ENTITY_ID;

		const ecs_component_table_ref_t table_refs[] = {
			_engine_components.alive_table->ref(),
			_engine_components.guid_table->ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			const component_guid_t& g = row.get<component_guid_t>(1);

			if (g.guid == guid)
				return row.id;
		}

		return NULL_ENTITY_ID;
	}

	entity_id_t world_t::find_by_name(const char* name) const
	{
		if (name == nullptr)
			return NULL_ENTITY_ID;

		const ecs_component_table_ref_t table_refs[] = {
			_engine_components.alive_table->ref(),
			_engine_components.name_table->ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			if (std::strcmp(row.get<component_name_t>(1).text, name) == 0)
				return row.id;
		}

		return NULL_ENTITY_ID;
	}

	entity_id_t world_t::find_by_tag(u32 tag_index) const
	{
		if (tag_index >= ENTITY_TAG_MAX)
			return NULL_ENTITY_ID;

		const ecs_component_table_t* tags_table = find_component_table<component_entity_tags_t>();
		if (tags_table == nullptr)
			return NULL_ENTITY_ID;

		const ecs_component_table_ref_t table_refs[] = {
			_engine_components.alive_table->ref(),
			tags_table->ref(),
		};
		const u64 tag_bit = 1ull << tag_index;

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			if ((row.get<component_entity_tags_t>(1).tags & tag_bit) != 0)
				return row.id;
		}

		return NULL_ENTITY_ID;
	}

	entity_id_t world_t::find_by_component(sid_t type_id) const
	{
		const ecs_component_table_t* component_table = find_component_table(type_id);
		if (component_table == nullptr)
			return NULL_ENTITY_ID;

		const ecs_component_table_ref_t table_refs[] = {
			_engine_components.alive_table->ref(),
			component_table->ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
			return row.id;

		return NULL_ENTITY_ID;
	}

	void world_t::attach_to(entity_id_t id, entity_id_t parent, bool keep_world_transform)
	{
		SFG_ASSERT(id != parent);
		SFG_ASSERT(is_alive(id));
		SFG_ASSERT(is_alive(parent));

		for (entity_id_t current = parent; current != NULL_ENTITY_ID;)
		{
			SFG_ASSERT(current != id);
			const component_hierarchy_t& current_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(current);
			current										   = current_hierarchy.parent;
		}

		component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(id);

		if (hierarchy.parent == parent)
			return;

		vec3f_t	 abs_pos	= vec3f_t::zero;
		quat_t	 abs_rot	= quat_t::identity;
		vec3f_t	 abs_scale	= vec3f_t::one;
		mat4x3_t abs_matrix = mat4x3_t::identity;

		if (keep_world_transform)
			calculate_entity_abs_transform(id, abs_pos, abs_rot, abs_scale, abs_matrix);

		detach(id, false);

		component_hierarchy_t& parent_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(parent);
		component_hierarchy_t& child_hierarchy	= _engine_components.hierarchy_table->get_as<component_hierarchy_t>(id);

		child_hierarchy.parent		 = parent;
		child_hierarchy.prev_sibling = NULL_ENTITY_ID;
		child_hierarchy.next_sibling = NULL_ENTITY_ID;

		if (parent_hierarchy.first_child == NULL_ENTITY_ID)
			parent_hierarchy.first_child = id;
		else
		{
			entity_id_t last_child = parent_hierarchy.first_child;

			while (true)
			{
				component_hierarchy_t& last_child_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(last_child);

				if (last_child_hierarchy.next_sibling == NULL_ENTITY_ID)
				{
					last_child_hierarchy.next_sibling = id;
					child_hierarchy.prev_sibling	  = last_child;
					break;
				}

				last_child = last_child_hierarchy.next_sibling;
			}
		}

		if (keep_world_transform)
		{
			vec3f_t	 parent_abs_pos	   = vec3f_t::zero;
			quat_t	 parent_abs_rot	   = quat_t::identity;
			vec3f_t	 parent_abs_scale  = vec3f_t::one;
			mat4x3_t parent_abs_matrix = mat4x3_t::identity;

			calculate_entity_abs_transform(parent, parent_abs_pos, parent_abs_rot, parent_abs_scale, parent_abs_matrix);

			component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);
			transform.pos					 = abs_pos_to_local(abs_pos, parent_abs_matrix);
			transform.rot					 = abs_rot_to_local(abs_rot, parent_abs_rot).normalized();
			transform.scale					 = abs_scale_to_local(abs_scale, parent_abs_scale);
		}
	}

	void world_t::detach(entity_id_t id, bool keep_world_transform)
	{
		SFG_ASSERT(is_alive(id));

		component_hierarchy_t& hierarchy	= _engine_components.hierarchy_table->get_as<component_hierarchy_t>(id);
		const entity_id_t	   parent		= hierarchy.parent;
		const entity_id_t	   next_sibling = hierarchy.next_sibling;
		const entity_id_t	   prev_sibling = hierarchy.prev_sibling;

		if (parent != NULL_ENTITY_ID)
		{
			if (keep_world_transform)
			{
				vec3f_t	 abs_pos	= vec3f_t::zero;
				quat_t	 abs_rot	= quat_t::identity;
				vec3f_t	 abs_scale	= vec3f_t::one;
				mat4x3_t abs_matrix = mat4x3_t::identity;

				calculate_entity_abs_transform(id, abs_pos, abs_rot, abs_scale, abs_matrix);

				component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);
				transform.pos					 = abs_pos;
				transform.rot					 = abs_rot;
				transform.scale					 = abs_scale;
			}

			component_hierarchy_t& parent_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(parent);

			if (parent_hierarchy.first_child == id)
				parent_hierarchy.first_child = next_sibling;
		}

		if (prev_sibling != NULL_ENTITY_ID)
		{
			component_hierarchy_t& prev_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(prev_sibling);
			prev_hierarchy.next_sibling			  = next_sibling;
		}

		if (next_sibling != NULL_ENTITY_ID)
		{
			component_hierarchy_t& next_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(next_sibling);
			next_hierarchy.prev_sibling			  = prev_sibling;
		}

		hierarchy.parent	   = NULL_ENTITY_ID;
		hierarchy.next_sibling = NULL_ENTITY_ID;
		hierarchy.prev_sibling = NULL_ENTITY_ID;

		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		system_transform.flags |= system_transform_flag_dirty;
	}

	void world_t::set_entity_pos_local(entity_id_t id, const vec3f_t& pos)
	{
		SFG_ASSERT(is_alive(id));

		component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);
		transform.pos					 = pos;

		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		system_transform.flags |= system_transform_flag_dirty;
	}

	void world_t::set_entity_rot_local(entity_id_t id, const quat_t& rot)
	{
		SFG_ASSERT(is_alive(id));

		component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);
		transform.rot					 = rot;

		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		system_transform.flags |= system_transform_flag_dirty;
	}

	void world_t::set_entity_scale_local(entity_id_t id, const vec3f_t& scale)
	{
		SFG_ASSERT(is_alive(id));

		component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);
		transform.scale					 = scale;

		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		system_transform.flags |= system_transform_flag_dirty;
	}

	void world_t::mark_entity_teleported(entity_id_t id)
	{
		SFG_ASSERT(is_alive(id));
		set_entity_snap_interpolation_recursive(id);
	}

	const vec3f_t& world_t::get_entity_pos_local(entity_id_t id) const
	{
		SFG_ASSERT(is_alive(id));

		const component_transform_t& transform = _engine_components.transform_table->get_as_const<component_transform_t>(id);
		return transform.pos;
	}

	const quat_t& world_t::get_entity_rot_local(entity_id_t id) const
	{
		SFG_ASSERT(is_alive(id));

		const component_transform_t& transform = _engine_components.transform_table->get_as_const<component_transform_t>(id);
		return transform.rot;
	}

	const vec3f_t& world_t::get_entity_scale_local(entity_id_t id) const
	{
		SFG_ASSERT(is_alive(id));

		const component_transform_t& transform = _engine_components.transform_table->get_as_const<component_transform_t>(id);
		return transform.scale;
	}

	void world_t::calculate_entity_abs_transform(entity_id_t id, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, mat4x3_t& out_matrix) const
	{
		ZoneScoped;

		SFG_ASSERT(is_alive(id));

		out_matrix = mat4x3_t::identity;
		out_rot	   = quat_t::identity;
		out_scale  = vec3f_t::one;

		for (entity_id_t current = id; current != NULL_ENTITY_ID;)
		{
			const component_transform_t& transform = _engine_components.transform_table->get_as_const<component_transform_t>(current);
			const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as_const<component_hierarchy_t>(current);

			out_matrix = mat4x3_t::transform(transform.pos, transform.rot, transform.scale) * out_matrix;
			out_rot	   = (transform.rot * out_rot).normalized();
			out_scale  = transform.scale * out_scale;
			current	   = hierarchy.parent;
		}

		out_pos = out_matrix.get_translation();
	}

	void world_t::calculate_entity_parent_abs_transform(entity_id_t id, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale, mat4x3_t& out_matrix) const
	{
		ZoneScoped;

		SFG_ASSERT(is_alive(id));

		const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as_const<component_hierarchy_t>(id);

		if (hierarchy.parent == NULL_ENTITY_ID)
		{
			out_pos	   = vec3f_t::zero;
			out_rot	   = quat_t::identity;
			out_scale  = vec3f_t::one;
			out_matrix = mat4x3_t::identity;

			return;
		}

		calculate_entity_abs_transform(hierarchy.parent, out_pos, out_rot, out_scale, out_matrix);
	}

	mat4x3_t world_t::calculate_entity_abs_matrix(entity_id_t id) const
	{
		ZoneScoped;

		SFG_ASSERT(is_alive(id));

		mat4x3_t matrix = mat4x3_t::identity;

		for (entity_id_t current = id; current != NULL_ENTITY_ID;)
		{
			const component_transform_t& transform = _engine_components.transform_table->get_as_const<component_transform_t>(current);
			const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as_const<component_hierarchy_t>(current);

			matrix	= mat4x3_t::transform(transform.pos, transform.rot, transform.scale) * matrix;
			current = hierarchy.parent;
		}

		return matrix;
	}

	mat4x3_t world_t::calculate_entity_parent_abs_matrix(entity_id_t id) const
	{
		ZoneScoped;

		SFG_ASSERT(is_alive(id));

		const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as_const<component_hierarchy_t>(id);
		return hierarchy.parent == NULL_ENTITY_ID ? mat4x3_t::identity : calculate_entity_abs_matrix(hierarchy.parent);
	}

	void world_t::update_world_transforms()
	{
		ZoneScoped;

		const ecs_component_table_ref_t table_refs[] = {
			_engine_components.transform_table->ref(),
			_engine_components.hierarchy_table->ref(),
			_system_components.transform_table->ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			const component_hierarchy_t& hierarchy = row.get<component_hierarchy_t>(1);

			if (hierarchy.parent != NULL_ENTITY_ID)
				continue;

			update_entity_transform(row.id, hierarchy, quat_t::identity, vec3f_t::one, mat4x3_t::identity, false);
		}
	}

	void world_t::update_world_transforms_for_tick()
	{
		ZoneScoped;

		const ecs_component_table_ref_t table_refs[] = {
			_engine_components.transform_table->ref(),
			_engine_components.hierarchy_table->ref(),
			_system_components.transform_table->ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			const component_hierarchy_t& hierarchy = row.get<component_hierarchy_t>(1);

			if (hierarchy.parent != NULL_ENTITY_ID)
				continue;

			update_entity_transform_for_tick(row.id, hierarchy, quat_t::identity, vec3f_t::one, mat4x3_t::identity, false);
		}
	}

	void world_t::update_world_transforms_from_physics()
	{
		ZoneScoped;

		const ecs_component_table_ref_t table_refs[] = {
			_engine_components.transform_table->ref(),
			_engine_components.hierarchy_table->ref(),
			_system_components.transform_table->ref(),
		};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = table_refs, .size = std::size(table_refs)}))
		{
			const component_hierarchy_t& hierarchy = row.get<component_hierarchy_t>(1);

			if (hierarchy.parent != NULL_ENTITY_ID)
				continue;

			update_entity_transform_from_physics(row.id, hierarchy, quat_t::identity, vec3f_t::one, mat4x3_t::identity, false);
		}
	}

	bool world_t::add_resource(resource_type_e type, resource_handle_t handle)
	{
		auto it = std::find_if(_used_resources.begin(), _used_resources.end(), [handle](const world_resource_t& r) -> bool { return r.handle == handle; });
		if (it != _used_resources.end())
			return false;
		if (handle == 0)
			return false;
		_used_resources.push_back({.handle = handle, .type = type});
		return true;
	}

	void world_t::scan_for_resources(entity_id_t entity, bool omit_children)
	{
		SFG_ASSERT(is_alive(entity));

		reflection_registry_t& registry = reflection_registry_t::get();
		bool				   added	= false;

		const auto scan_reflected_object = [&](const auto& self, const reflected_type_t& type, u8* object) -> void {
			for (u32 i = type.fields.start; i < type.fields.end; ++i)
			{
				const reflected_field_t* field = registry.get_field(i);
				SFG_ASSERT(field != nullptr);

				u8* field_ptr = object + field->offset;

				if (field->value_type == reflected_value_type_e::u64)
				{
					const resource_type_e resource_type = resource_type_from_reflection_sub_type_id(field->sub_type_id);

					if (resource_type == resource_type_e::invalid)
						continue;

					const resource_handle_t handle = *reinterpret_cast<const resource_handle_t*>(field_ptr);

					if (handle != NULL_RESOURCE_HANDLE)
						added = add_resource(resource_type, handle) || added;

					continue;
				}

				if (field->value_type == reflected_value_type_e::object)
				{
					const reflected_type_t* object_type = registry.find_type(field->sub_type_id);
					SFG_ASSERT(object_type != nullptr);

					self(self, *object_type, field_ptr);
					continue;
				}

				if (field->value_type != reflected_value_type_e::container)
					continue;

				const reflected_value_type_e element_value_type = field->container_ops.element_value_type;

				if (element_value_type != reflected_value_type_e::u64 && element_value_type != reflected_value_type_e::object)
					continue;

				const u32 element_count = static_cast<u32>(field->container_ops.get_element_size_fn(field_ptr));

				if (element_value_type == reflected_value_type_e::u64)
				{
					const resource_type_e resource_type = resource_type_from_reflection_sub_type_id(field->container_ops.element_sub_type_id);

					if (resource_type == resource_type_e::invalid)
						continue;

					for (u32 j = 0; j < element_count; ++j)
					{
						const resource_handle_t handle = *reinterpret_cast<const resource_handle_t*>(field->container_ops.get_element_ptr_fn(field_ptr, j));

						if (handle != NULL_RESOURCE_HANDLE)
							added = add_resource(resource_type, handle) || added;
					}

					continue;
				}

				const reflected_type_t* element_type = registry.find_type(field->container_ops.element_sub_type_id);
				SFG_ASSERT(element_type != nullptr);

				for (u32 j = 0; j < element_count; ++j)
					self(self, *element_type, field->container_ops.get_element_ptr_fn(field_ptr, j));
			}
		};

		const auto scan = [&](const auto& self, entity_id_t current) -> void {
			for (ecs_component_table_t& component_table : _component_tables)
			{
				if (!component_table.has(current))
					continue;

				const reflected_type_t* type = registry.find_type(component_table.get_type_id());

				if (type == nullptr || type->fields.start == type->fields.end)
					continue;

				void* component = component_table.get(current);
				SFG_ASSERT(component != nullptr);

				scan_reflected_object(scan_reflected_object, *type, static_cast<u8*>(component));
			}

			if (omit_children)
				return;

			const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
			{
				const component_hierarchy_t& child_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(child);
				const entity_id_t			 next_child		 = child_hierarchy.next_sibling;
				self(self, child);
				child = next_child;
			}
		};

		scan(scan, entity);

		if (added)
			load_all_used_resources();
	}

	void world_t::scan_sequence_resources(resource_handle_t sequence_handle)
	{
		const sequence_runtime_t* sequence = resource_manager_t::get().find_runtime<sequence_runtime_t>(sequence_handle);

		if (sequence == nullptr)
			return;

		for (u32 track_index = 0; track_index < sequence->track_count; ++track_index)
		{
			const sequence_track_runtime_t& track = sequence->tracks[track_index];

			if (track.key_count == 0)
				continue;

			resource_type_e resource_type = resource_type_e::invalid;

			if (track.kind == sequence_track_kind_e::audio_trigger)
				resource_type = resource_type_e::audio;
			else if (track.value_type == sequence_value_type_e::resource_handle)
				resource_type = resource_type_from_reflection_sub_type_id(track.resource_sub_type_id);

			if (resource_type == resource_type_e::invalid)
				continue;

			const span_t<const sequence_key_t> keys = sequence->get_track_keys(track);

			for (size_t key_index = 0; key_index < keys.size; ++key_index)
			{
				const resource_handle_t handle = static_cast<resource_handle_t>(keys.data[key_index].raw_value);

				if (handle != NULL_RESOURCE_HANDLE)
					add_resource(resource_type, handle);
			}
		}
	}

	void world_t::load_all_used_resources()
	{
		resource_manager_t& rm = resource_manager_t::get();

		for (size_t i = 0; i < _used_resources.size(); ++i)
		{
			if (_used_resources[i].loaded)
				continue;

			const resource_handle_t handle = _used_resources[i].handle;
			const resource_type_e	type   = _used_resources[i].type;
			const bool				loaded = rm.load_resource(handle, type) != resource_state_e::failed;
			_used_resources[i].loaded	   = loaded;

			if (loaded && type == resource_type_e::sequence)
				scan_sequence_resources(handle);
		}
	}

	void world_t::unload_all_used_resources()
	{
		resource_manager_t& rm = resource_manager_t::get();

		for (auto it = _used_resources.rbegin(); it != _used_resources.rend(); ++it)
		{
			if (!it->loaded)
				continue;

			rm.unload_resource(it->handle, false);
			it->loaded = false;
		}
	}

	void world_t::clear_used_resources()
	{
		SFG_ASSERT(!_is_playing);

		unload_all_used_resources();
		_used_resources.resize(0);
	}

	void world_t::update_entity_transform(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty)
	{
		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		const bool					  dirty			   = parent_dirty || (system_transform.flags & system_transform_flag_dirty) != 0;

		if (dirty)
		{
			const component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);

			system_transform.abs_rot   = (parent_abs_rot * transform.rot).normalized();
			system_transform.abs_scale = parent_abs_scale * transform.scale;
			system_transform.abs_mat   = parent_abs_mat * mat4x3_t::transform(transform.pos, transform.rot, transform.scale);
			system_transform.abs_pos   = system_transform.abs_mat.get_translation();

			system_transform.flags &= ~system_transform_flag_dirty;
			system_transform.flags |= system_transform_flag_physics_pose_pending;
		}

		if ((system_transform.flags & system_transform_flag_snap_interpolation) != 0)
		{
			system_transform.prev_abs_mat	= system_transform.abs_mat;
			system_transform.prev_abs_rot	= system_transform.abs_rot;
			system_transform.prev_abs_pos	= system_transform.abs_pos;
			system_transform.prev_abs_scale = system_transform.abs_scale;

			system_transform.flags &= ~system_transform_flag_snap_interpolation;
		}

		for (entity_id_t child = own_hierarchy.first_child; child != NULL_ENTITY_ID;)
		{
			const component_hierarchy_t& child_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(child);
			update_entity_transform(child, child_hierarchy, system_transform.abs_rot, system_transform.abs_scale, system_transform.abs_mat, dirty);
			child = child_hierarchy.next_sibling;
		}
	}

	void world_t::update_entity_transform_for_tick(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty)
	{
		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		const bool					  dirty			   = parent_dirty || (system_transform.flags & system_transform_flag_dirty) != 0;

		system_transform.prev_abs_mat	= system_transform.abs_mat;
		system_transform.prev_abs_rot	= system_transform.abs_rot;
		system_transform.prev_abs_pos	= system_transform.abs_pos;
		system_transform.prev_abs_scale = system_transform.abs_scale;

		if (dirty)
		{
			const component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);

			system_transform.abs_rot   = (parent_abs_rot * transform.rot).normalized();
			system_transform.abs_scale = parent_abs_scale * transform.scale;
			system_transform.abs_mat   = parent_abs_mat * mat4x3_t::transform(transform.pos, transform.rot, transform.scale);
			system_transform.abs_pos   = system_transform.abs_mat.get_translation();

			system_transform.flags &= ~system_transform_flag_dirty;
			system_transform.flags |= system_transform_flag_physics_pose_pending;
		}

		if ((system_transform.flags & system_transform_flag_snap_interpolation) != 0)
		{
			system_transform.prev_abs_mat	= system_transform.abs_mat;
			system_transform.prev_abs_rot	= system_transform.abs_rot;
			system_transform.prev_abs_pos	= system_transform.abs_pos;
			system_transform.prev_abs_scale = system_transform.abs_scale;

			system_transform.flags &= ~system_transform_flag_snap_interpolation;
		}

		for (entity_id_t child = own_hierarchy.first_child; child != NULL_ENTITY_ID;)
		{
			const component_hierarchy_t& child_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(child);
			update_entity_transform_for_tick(child, child_hierarchy, system_transform.abs_rot, system_transform.abs_scale, system_transform.abs_mat, dirty);
			child = child_hierarchy.next_sibling;
		}
	}

	void world_t::update_entity_transform_from_physics(entity_id_t id, const component_hierarchy_t& own_hierarchy, const quat_t& parent_abs_rot, const vec3f_t& parent_abs_scale, const mat4x3_t& parent_abs_mat, bool parent_dirty)
	{
		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		const bool					  dirty			   = parent_dirty || (system_transform.flags & system_transform_flag_dirty) != 0;

		if (dirty)
		{
			const component_transform_t& transform = _engine_components.transform_table->get_as<component_transform_t>(id);

			system_transform.abs_rot   = (parent_abs_rot * transform.rot).normalized();
			system_transform.abs_scale = parent_abs_scale * transform.scale;
			system_transform.abs_mat   = parent_abs_mat * mat4x3_t::transform(transform.pos, transform.rot, transform.scale);
			system_transform.abs_pos   = system_transform.abs_mat.get_translation();

			system_transform.flags &= ~system_transform_flag_dirty;
		}

		if ((system_transform.flags & system_transform_flag_snap_interpolation) != 0)
		{
			system_transform.prev_abs_mat	= system_transform.abs_mat;
			system_transform.prev_abs_rot	= system_transform.abs_rot;
			system_transform.prev_abs_pos	= system_transform.abs_pos;
			system_transform.prev_abs_scale = system_transform.abs_scale;

			system_transform.flags &= ~system_transform_flag_snap_interpolation;
		}

		for (entity_id_t child = own_hierarchy.first_child; child != NULL_ENTITY_ID;)
		{
			const component_hierarchy_t& child_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(child);
			update_entity_transform_from_physics(child, child_hierarchy, system_transform.abs_rot, system_transform.abs_scale, system_transform.abs_mat, dirty);
			child = child_hierarchy.next_sibling;
		}
	}

	void world_t::set_entity_snap_interpolation_recursive(entity_id_t id)
	{
		component_system_transform_t& system_transform = _system_components.transform_table->get_as<component_system_transform_t>(id);
		system_transform.flags |= system_transform_flag_snap_interpolation;

		const component_hierarchy_t& hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(id);

		for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
		{
			const component_hierarchy_t& child_hierarchy = _engine_components.hierarchy_table->get_as<component_hierarchy_t>(child);
			set_entity_snap_interpolation_recursive(child);
			child = child_hierarchy.next_sibling;
		}
	}

	ecs_component_table_t& world_t::add_component_table(const ecs_component_type_desc_t& desc)
	{
		SFG_ASSERT(find_component_table(desc.type_id) == nullptr);
		SFG_ASSERT(!is_component_query_active());

		ecs_component_table_t& table = _component_tables.emplace_back();
		table.init(desc);
		return table;
	}

	void world_t::refresh_component_table_cache()
	{
		_engine_components.hierarchy_table = &get_component_table(type_id_t<component_hierarchy_t>::value);
		_engine_components.guid_table	   = &get_component_table(type_id_t<component_guid_t>::value);
		_engine_components.transform_table = &get_component_table(type_id_t<component_transform_t>::value);
		_engine_components.name_table	   = &get_component_table(type_id_t<component_name_t>::value);
		_engine_components.alive_table	   = &get_component_table(type_id_t<component_alive_t>::value);
		_engine_components.disabled_table  = &get_component_table(type_id_t<component_disabled_t>::value);
		_engine_components.prefab_table	   = &get_component_table(type_id_t<component_prefab_reference_t>::value);
		_system_components.transform_table = &get_component_table(type_id_t<component_system_transform_t>::value);
		_system_components.aabb_table	   = &get_component_table(type_id_t<component_system_aabb_t>::value);
	}

	const ecs_component_table_t* world_t::find_component_table(sid_t type_id) const
	{
		for (const ecs_component_table_t& table : _component_tables)
		{
			if (table.get_type_desc().type_id == type_id)
				return &table;
		}

		return nullptr;
	}

	ecs_component_table_t* world_t::find_component_table(sid_t type_id)
	{
		for (ecs_component_table_t& table : _component_tables)
		{
			if (table.get_type_desc().type_id == type_id)
				return &table;
		}

		return nullptr;
	}

	const ecs_component_table_t& world_t::get_component_table(sid_t type_id) const
	{
		for (const ecs_component_table_t& table : _component_tables)
		{
			if (table.get_type_desc().type_id == type_id)
				return table;
		}

		SFG_ASSERT(false);
		return _component_tables[0];
	}

	ecs_component_table_t& world_t::get_component_table(sid_t type_id)
	{
		for (ecs_component_table_t& table : _component_tables)
		{
			if (table.get_type_desc().type_id == type_id)
				return table;
		}

		SFG_ASSERT(false);
		return _component_tables[0];
	}

	const vector_t<ecs_component_table_t>& world_t::get_component_tables() const
	{
		return _component_tables;
	}

	const char* world_t::get_entity_name(entity_id_t id) const
	{
		SFG_ASSERT(is_alive(id));

		const component_name_t& name = _engine_components.name_table->get_as_const<component_name_t>(id);
		return name.text;
	}
}
