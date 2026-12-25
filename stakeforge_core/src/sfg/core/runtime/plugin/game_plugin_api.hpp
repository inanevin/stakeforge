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
#pragma once

#include "core/common/size_definitions.hpp"
#include "core/runtime/world/ecs_defs.hpp"

/// <summary>Export qualifier applied to the game plugin DLL entry function <c>sfg_get_game_plugin_callbacks</c>.</summary>
#ifdef SFG_PLATFORM_WINDOWS
#define SFG_GAME_PLUGIN_ENTRY extern "C" __declspec(dllexport)
#else
#define SFG_GAME_PLUGIN_ENTRY extern "C" __attribute__((visibility("default")))
#endif

namespace sfg
{
	class world_t;
	class world_renderer_t;
	class plugin_type_schema_t;
	enum class input_code_e : u16;
	enum class input_action_e : u8;
	struct physics_contact_event_t;
	struct canvas_event_t;
	struct sequence_event_t;
	struct vec2u16_t;
	struct world_config_t;
	struct shader_custom_cook_request_t;
	struct shader_custom_cook_result_t;
	enum class world_config_type_e : u8;

	/// <summary>ABI version passed to <see cref="game_plugin_entry_fn"/>; plugins must verify an exact match and return false on mismatch.</summary>
	inline constexpr u32 GAME_PLUGIN_API_VERSION = 27;

	/// <summary>
	/// Callback table populated by a game plugin DLL's exported <c>sfg_get_game_plugin_callbacks</c> entry point.
	/// All callbacks except <see cref="cook_custom_shader"/>, <see cref="get_world_config"/>, and the optional paired
	/// <see cref="create_world_renderer"/>/<see cref="destroy_world_renderer"/> must be non-null or staging fails.
	/// </summary>
	struct game_plugin_callbacks_t
	{
		/// <summary>Optional custom shader cooking hook invoked by the asset cooker for custom shaders.</summary>
		bool (*cook_custom_shader)(const shader_custom_cook_request_t& request, shader_custom_cook_result_t& result) = nullptr;

		/// <summary>Optional hook to customize <see cref="world_config_t"/> (capacity/render resolution) for a given <see cref="world_config_type_e"/>.</summary>
		bool (*get_world_config)(world_config_type_e type, vec2u16_t render_resolution, world_config_t& config) = nullptr;

		/// <summary>Optional factory for a custom <see cref="world_renderer_t"/>; if set, <see cref="destroy_world_renderer"/> must also be set.</summary>
		world_renderer_t* (*create_world_renderer)(world_t& world) = nullptr;

		/// <summary>Optional destructor paired with <see cref="create_world_renderer"/>.</summary>
		void (*destroy_world_renderer)(world_renderer_t* renderer) = nullptr;

		/// <summary>Registers all plugin-defined reflected types and components into <paramref name="schema"/> during staging.</summary>
		void (*register_types)(plugin_type_schema_t& schema) = nullptr;

		/// <summary>Invoked once when the staged plugin is activated and its reflection types are registered.</summary>
		void (*load)() = nullptr;

		/// <summary>Invoked before the plugin DLL is unloaded or hot-reloaded.</summary>
		void (*unload)() = nullptr;

		/// <summary>Invoked on the main thread each editor tick while editing (not playing) <paramref name="world"/>; <paramref name="dt"/> is in seconds.</summary>
		void (*editor_tick)(world_t& world, f32 dt) = nullptr;

		/// <summary>Invoked once when a play session begins for <paramref name="world"/>.</summary>
		void (*begin_play)(world_t& world) = nullptr;

		/// <summary>Invoked once when a play session ends for <paramref name="world"/>.</summary>
		void (*end_play)(world_t& world) = nullptr;

		/// <summary>Fixed-step gameplay logic tick run before physics simulation; <paramref name="dt"/> is in seconds.</summary>
		void (*tick_logic)(world_t& world, f32 dt) = nullptr;

		/// <summary>Fixed-step tick run immediately after physics simulation; <paramref name="dt"/> is in seconds.</summary>
		void (*tick_post_physics)(world_t& world, f32 dt) = nullptr;

		/// <summary>Fixed-step tick run immediately after skeletal animation evaluation; <paramref name="dt"/> is in seconds.</summary>
		void (*tick_post_animation)(world_t& world, f32 dt) = nullptr;

		void (*key_event)(world_t& world, input_code_e key, u16 scan_code, input_action_e action)							   = nullptr;
		void (*mouse_button_event)(world_t& world, input_code_e button, input_action_e action, f32 position_x, f32 position_y) = nullptr;
		void (*mouse_move_event)(world_t& world, f32 position_x, f32 position_y, f32 delta_x, f32 delta_y)					   = nullptr;
		void (*mouse_wheel_event)(world_t& world, f32 position_x, f32 position_y, f32 delta)								   = nullptr;
		void (*focus_event)(world_t& world, bool focused)																	   = nullptr;
		void (*physics_contact)(world_t& world, const physics_contact_event_t& contact)										   = nullptr;
		void (*animation_event)(world_t& world, entity_id_t entity, sid_t event)											   = nullptr;
		void (*sequence_started)(world_t& world, entity_id_t entity)														   = nullptr;
		void (*sequence_finished)(world_t& world, entity_id_t entity)														   = nullptr;
		void (*sequence_event)(world_t& world, entity_id_t entity, const sequence_event_t& event)							   = nullptr;
		void (*canvas_event)(world_t& world, const canvas_event_t& event)													   = nullptr;

		/// <summary>Late fixed-step tick run after animation and events; <paramref name="dt"/> is in seconds.</summary>
		void (*tick_post)(world_t& world, f32 dt) = nullptr;

		/// <summary>Per-frame variable-rate update invoked once per rendered frame.</summary>
		void (*update)(world_t& world) = nullptr;
	};

	/// <summary>Signature of the exported <c>sfg_get_game_plugin_callbacks</c> entry point required by every game plugin DLL.</summary>
	using game_plugin_entry_fn = bool (*)(u32 api_version, game_plugin_callbacks_t& callbacks);
}
