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

#include "core/audio/audio_engine.hpp"
#include "core/runtime/project/project_settings.hpp"
#include "core/runtime/resources/resource_file_system.hpp"

namespace sfg
{
	struct engine_global_config_t;
	struct engine_backend_config_t;

	/// <summary>
	/// Process-wide engine runtime singleton owning global subsystem initialization, the active <see cref="resource_file_system_t"/>, and active <see cref="project_settings_t"/>.
	/// Lifecycle methods (<c>init_*</c>/<c>uninit_*</c>/<c>tick</c>) are managed by the host application or editor.
	/// </summary>
	class SFG_API engine_runtime_t final
	{
	public:
		/// <summary>Returns the process-wide <see cref="engine_runtime_t"/> singleton instance.</summary>
		static engine_runtime_t& get();

		engine_runtime_t()									 = default;
		~engine_runtime_t()									 = default;
		engine_runtime_t(const engine_runtime_t&)			 = delete;
		engine_runtime_t& operator=(const engine_runtime_t&) = delete;

		/// <summary>[Engine Internal] Initializes core CPU subsystems (physics, time, process, FreeType, resource manager) using <paramref name="config"/>, recording the calling thread as the main thread.</summary>
		void init_globals(const engine_global_config_t& config);

		/// <summary>[Engine Internal] Shuts down core CPU subsystems in reverse initialization order and clears the recorded main thread ID.</summary>
		void uninit_globals();

		/// <summary>[Engine Internal] Initializes the graphics backend, global bind layouts, glyph atlases, and render resources using <paramref name="config"/>.</summary>
		bool init_backend(const engine_backend_config_t& config);

		/// <summary>[Engine Internal] Unloads remaining GPU resources, destroys glyph atlases, render resources, global bind layouts, and shuts down the graphics backend.</summary>
		void uninit_backend();

		/// <summary>[Engine Internal] Initializes runtime services (audio engine) after globals and backend are ready.</summary>
		bool init();

		/// <summary>[Engine Internal] Shuts down runtime services initialized by <see cref="init"/>.</summary>
		void uninit();

		/// <summary>[Engine Internal] Advances per-frame runtime services (audio engine tick) on the main thread.</summary>
		void tick();

		/// <summary>[Engine Internal] Replaces and normalizes the active <see cref="project_settings_t"/>.</summary>
		void update_project_settings(const project_settings_t& settings);

		/// <summary>Returns the active <see cref="resource_file_system_t"/> used to resolve cooked and packaged asset paths.</summary>
		inline resource_file_system_t& get_resource_file_system()
		{
			return _resource_file_system;
		}

		/// <summary>Returns the currently active, normalized <see cref="project_settings_t"/>.</summary>
		inline const project_settings_t& get_project_settings() const
		{
			return _project_settings;
		}

	private:
		resource_file_system_t _resource_file_system;
		project_settings_t	   _project_settings = {};
		audio_engine_config_t  _audio_config	 = {};
	};
}
