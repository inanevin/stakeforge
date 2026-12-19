// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/audio/audio_engine.hpp"
#include "core/runtime/project/project_settings.hpp"
#include "core/runtime/resources/resource_file_system.hpp"

namespace sfg
{
	namespace ui
	{
		struct glyph_atlas_config_t;
	}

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

		/// <summary>[Engine Internal] Initializes core CPU subsystems (physics, time, process, FreeType, resource manager) using default global configuration.</summary>
		void init_globals();

		/// <summary>[Engine Internal] Initializes core CPU subsystems using the internal resource file system and custom resource manager page size <paramref name="resource_manager_memory"/> (bytes).</summary>
		void init_globals(size_t resource_manager_memory);

		/// <summary>[Engine Internal] Initializes core CPU subsystems bound to an external <paramref name="resource_file_system"/> and custom resource manager page size (bytes).</summary>
		void init_globals(resource_file_system_t& resource_file_system, size_t resource_manager_memory = 64ull * 1024ull * 1024ull);

		/// <summary>[Engine Internal] Initializes core CPU subsystems using the internal resource file system and <paramref name="config"/>.</summary>
		void init_globals(const engine_global_config_t& config);

		/// <summary>[Engine Internal] Initializes core CPU subsystems bound to <paramref name="resource_file_system"/> and <paramref name="config"/>, recording the calling thread as the main thread.</summary>
		void init_globals(resource_file_system_t& resource_file_system, const engine_global_config_t& config);

		/// <summary>[Engine Internal] Shuts down core CPU subsystems in reverse initialization order.</summary>
		void uninit_globals();

		/// <summary>[Engine Internal] Initializes the graphics backend, global bind layouts, glyph atlases, and render resources with default configuration.</summary>
		bool init_backend();

		/// <summary>[Engine Internal] Initializes the graphics backend, global bind layouts, glyph atlases, and render resources using <paramref name="config"/>.</summary>
		bool init_backend(const engine_backend_config_t& config);

		/// <summary>[Engine Internal] Initializes the graphics backend and render subsystems with a custom <paramref name="glyph_atlas_config"/>.</summary>
		bool init_backend(const ui::glyph_atlas_config_t& glyph_atlas_config);

		/// <summary>[Engine Internal] Destroys glyph atlases, render resources, global bind layouts, and the graphics backend, and clears the main thread ID.</summary>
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
