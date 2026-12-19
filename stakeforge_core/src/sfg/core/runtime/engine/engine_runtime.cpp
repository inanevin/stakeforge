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

#include "core/runtime/engine/engine_runtime.hpp"
#include "core/runtime/engine/engine_runtime_config.hpp"
#include "core/audio/audio_engine.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/io/log.hpp"
#include "core/platform/process.hpp"
#include "core/platform/time.hpp"
#include "core/runtime/physics/physics_runtime.hpp"
#include "core/runtime/render/render_globals.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/engine/freetype_runtime.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/ui/glyph_atlas.hpp"

namespace sfg
{
	engine_runtime_t& engine_runtime_t::get()
	{
		static engine_runtime_t s_instance;
		return s_instance;
	}

	void engine_runtime_t::init_globals(const engine_global_config_t& config)
	{
		_audio_config					   = config.audio;
		g_engine_thread_ids.main_thread_id = SFG_THIS_THREAD_ID();
		physics_runtime_t::init();
		time_t::init();
		process_t::init();
		freetype_runtime_t::init();
		resource_manager_t::get().init(_resource_file_system, config.resource_manager);
	}

	void engine_runtime_t::uninit_globals()
	{
		resource_manager_t::get().uninit();
		freetype_runtime_t::uninit();
		physics_runtime_t::uninit();
		time_t::uninit();
		process_t::uninit();
		g_engine_thread_ids.main_thread_id = 0;
	}

	bool engine_runtime_t::init_backend(const engine_backend_config_t& config)
	{
		if (!gfx_backend_t::get().init(config.gfx))
			return false;

		render_globals_t::s_global_bind_layout		   = gfx_util_t::create_bind_layout_global(false);
		render_globals_t::s_global_compute_bind_layout = gfx_util_t::create_bind_layout_global(true);
		resource_manager_t::get().init_atlases(config.glyph_atlas);
		render_resources_t::get().init(config.render_resources);

		return true;
	}

	void engine_runtime_t::uninit_backend()
	{
		resource_manager_t& rm = resource_manager_t::get();
		rm.flush();
		rm.unload_all();
		rm.uninit_atlases();

		render_resources_t::get().uninit();

		gfx_backend_t& backend = gfx_backend_t::get();

		backend.destroy_bind_layout(render_globals_t::s_global_bind_layout);
		render_globals_t::s_global_bind_layout = {};
		backend.destroy_bind_layout(render_globals_t::s_global_compute_bind_layout);
		render_globals_t::s_global_compute_bind_layout = {};

		backend.uninit();
	}

	bool engine_runtime_t::init()
	{
		if (!audio_engine_t::get().init(_resource_file_system, _audio_config))
			return false;

		SFG_INFO("engine runtime initialized correctly.");
		return true;
	}

	void engine_runtime_t::uninit()
	{
		audio_engine_t::get().uninit();
		_audio_config = {};
	}

	void engine_runtime_t::tick()
	{
		audio_engine_t::get().tick();
	}

	void engine_runtime_t::update_project_settings(const project_settings_t& settings)
	{
		_project_settings = settings;
		_project_settings.normalize();
	}

}
