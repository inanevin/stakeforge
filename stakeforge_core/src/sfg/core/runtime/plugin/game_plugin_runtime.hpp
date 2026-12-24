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

#include "core/common/sfg_exports.hpp"
#include "core/data/string.hpp"
#include "core/data/unique.hpp"
#include "core/runtime/plugin/game_plugin_api.hpp"

namespace sfg
{
	struct plugin_type_schema_delta_t;
	/// <summary>[Engine Internal] Notification callback invoked during <see cref="game_plugin_runtime_t::activate_staged"/> with the schema diff for live-reload migration.</summary>
	using game_plugin_activated_fn = void (*)(const plugin_type_schema_t& previous, const plugin_type_schema_t& current, const plugin_type_schema_delta_t& delta);

	/// <summary>
	/// [Engine Internal] Host-side singleton managing game plugin DLL loading, staging/hot-reload, schema validation, and callback dispatch.
	/// Managed by the engine/editor host; game plugin code should not call into this class.
	/// </summary>
	class SFG_API game_plugin_runtime_t final
	{
	public:
		game_plugin_runtime_t();
		~game_plugin_runtime_t();
		game_plugin_runtime_t(const game_plugin_runtime_t& other)			 = delete;
		game_plugin_runtime_t& operator=(const game_plugin_runtime_t& other) = delete;

		/// <summary>[Engine Internal] Returns the process-wide <see cref="game_plugin_runtime_t"/> singleton instance.</summary>
		static game_plugin_runtime_t& get()
		{
			static game_plugin_runtime_t instance = {};

			return instance;
		}

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Stages and immediately activates the game plugin DLL at <paramref name="path"/>. Asserts no plugin is currently loaded.</summary>
		bool load(const char* path, string_t& diagnostics);

		/// <summary>[Engine Internal] Deactivates and unloads the active (and any staged) game plugin DLL.</summary>
		bool unload(string_t& diagnostics);

		/// <summary>[Engine Internal] Loads, ABI-checks, and validates the type schema of a candidate plugin DLL at <paramref name="path"/> without activating it yet.</summary>
		bool stage(const char* path, string_t& diagnostics);

		/// <summary>[Engine Internal] Swaps the staged plugin into the active slot, updates reflection types, invokes <paramref name="activated"/>, and calls the plugin's <c>load</c> callback.</summary>
		bool activate_staged(string_t& diagnostics, game_plugin_activated_fn activated = nullptr);

		/// <summary>[Engine Internal] Unloads the currently staged plugin DLL and clears staged state.</summary>
		bool discard_staged(string_t& diagnostics);

		/// <summary>[Engine Internal] Creates a <see cref="world_renderer_t"/> via the plugin callback (or falls back to the stock world renderer).</summary>
		world_renderer_t* create_world_renderer(world_t& world);

		/// <summary>[Engine Internal] Destroys a <see cref="world_renderer_t"/> created by <see cref="create_world_renderer"/>.</summary>
		void destroy_world_renderer(world_renderer_t* renderer);

		/// <summary>[Engine Internal] Tracks an active playing world and dispatches the plugin's <c>begin_play</c> callback.</summary>
		void begin_play(world_t& world);

		/// <summary>[Engine Internal] Dispatches the plugin's <c>end_play</c> callback and decrements the active playing-world count.</summary>
		void end_play(world_t& world);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Dispatches the plugin's <c>editor_tick</c> callback.</summary>
		void editor_tick(world_t& world, f32 dt);

		/// <summary>[Engine Internal] Dispatches the plugin's <c>tick_logic</c> callback.</summary>
		void tick_logic(world_t& world, f32 dt);

		/// <summary>[Engine Internal] Dispatches the plugin's <c>tick_post_physics</c> callback.</summary>
		void tick_post_physics(world_t& world, f32 dt);

		/// <summary>[Engine Internal] Dispatches the plugin's <c>tick_post_animation</c> callback.</summary>
		void tick_post_animation(world_t& world, f32 dt);

		/// <summary>[Engine Internal] Dispatches the plugin's <c>tick_post</c> callback.</summary>
		void tick_post(world_t& world, f32 dt);

		/// <summary>[Engine Internal] Dispatches the plugin's per-frame <c>update</c> callback.</summary>
		void update(world_t& world);

		/// <summary>[Engine Internal] Dispatches a keyboard event to the active plugin.</summary>
		void key_event(world_t& world, input_code_e key, u16 scan_code, input_action_e action);

		/// <summary>[Engine Internal] Dispatches a mouse button event to the active plugin.</summary>
		void mouse_button_event(world_t& world, input_code_e button, input_action_e action, f32 position_x, f32 position_y);

		/// <summary>[Engine Internal] Dispatches a mouse motion event to the active plugin.</summary>
		void mouse_move_event(world_t& world, f32 position_x, f32 position_y, f32 delta_x, f32 delta_y);

		/// <summary>[Engine Internal] Dispatches a mouse wheel event to the active plugin.</summary>
		void mouse_wheel_event(world_t& world, f32 position_x, f32 position_y, f32 delta);

		/// <summary>[Engine Internal] Dispatches a window focus change event to the active plugin.</summary>
		void focus_event(world_t& world, bool focused);

		/// <summary>[Engine Internal] Dispatches a physics contact event to the active plugin.</summary>
		void physics_contact(world_t& world, const physics_contact_event_t& contact);

		/// <summary>[Engine Internal] Dispatches an animation notify event to the active plugin.</summary>
		void animation_event(world_t& world, entity_id_t entity, sid_t event);

		/// <summary>[Engine Internal] Dispatches a sequence-started lifecycle notification to the active plugin.</summary>
		void sequence_started(world_t& world, entity_id_t entity);

		/// <summary>[Engine Internal] Dispatches a sequence-finished lifecycle notification to the active plugin.</summary>
		void sequence_finished(world_t& world, entity_id_t entity);

		/// <summary>[Engine Internal] Dispatches a custom sequence event to the active plugin.</summary>
		void sequence_event(world_t& world, entity_id_t entity, const sequence_event_t& event);

		/// <summary>[Engine Internal] Dispatches a UI canvas event to the active plugin.</summary>
		void canvas_event(world_t& world, const canvas_event_t& event);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Resolves a <see cref="world_config_t"/> for <paramref name="type"/> and <paramref name="render_resolution"/>, allowing the plugin to customize it.</summary>
		world_config_t get_world_config(world_config_type_e type, vec2u16_t render_resolution) const;

		/// <summary>[Engine Internal] Resolves a <see cref="world_config_t"/> starting from <paramref name="defaults"/>, allowing the plugin to customize it.</summary>
		world_config_t get_world_config(world_config_type_e type, const world_config_t& defaults) const;

		/// <summary>[Engine Internal] Returns the currently active plugin callback table.</summary>
		const game_plugin_callbacks_t& get_callbacks() const
		{
			return _callbacks;
		}

		/// <summary>[Engine Internal] Returns true if a game plugin DLL is currently active.</summary>
		bool is_loaded() const
		{
			return _library != nullptr;
		}

		/// <summary>[Engine Internal] Returns true if a candidate plugin DLL is staged for activation.</summary>
		bool is_staged() const
		{
			return _staged_library != nullptr;
		}

		/// <summary>[Engine Internal] Returns the file path of the currently active plugin DLL.</summary>
		const string_t& get_path() const
		{
			return _path;
		}

		/// <summary>[Engine Internal] Returns the active plugin's registered type schema. Caller must ensure <see cref="is_loaded"/> is true.</summary>
		const plugin_type_schema_t& get_schema() const
		{
			return *_schema;
		}

		/// <summary>[Engine Internal] Returns the staged plugin's validated type schema. Caller must ensure <see cref="is_staged"/> is true.</summary>
		const plugin_type_schema_t& get_staged_schema() const
		{
			return *_staged_schema;
		}

	private:
		bool deactivate(string_t& diagnostics);

		unique_t<plugin_type_schema_t> _schema			 = {};
		unique_t<plugin_type_schema_t> _staged_schema	 = {};
		game_plugin_callbacks_t		   _staged_callbacks = {};
		string_t					   _staged_path		 = {};
		void*						   _staged_library	 = nullptr;
		game_plugin_callbacks_t		   _callbacks		 = {};
		string_t					   _path;
		void*						   _library				 = nullptr;
		u32							   _playing_world_count	 = 0;
		u32							   _world_renderer_count = 0;
	};
}
