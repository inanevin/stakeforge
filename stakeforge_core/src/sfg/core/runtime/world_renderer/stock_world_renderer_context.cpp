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

#include "stock_world_renderer_context.hpp"
#include "stock_world_renderer_snapshot.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include <tracy/Tracy.hpp>

namespace sfg
{
	void stock_world_renderer_context_t::init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config)
	{
		_core.init(config, debug_draw_config);
		_smaa.init();
		_ssao.init(config.record_timings);
		_bloom.init(config.record_timings);
		_exposure.init();
		_tonemap.init();
		_gi.init(config);
		_retire_semaphore = gfx_backend::get().create_semaphore();
	}

	void stock_world_renderer_context_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());
		_gi.uninit();
		_tonemap.uninit();
		_exposure.uninit();
		_bloom.uninit();
		_ssao.uninit();
		_smaa.uninit();
		_core.uninit();
		gfx_backend::get().destroy_semaphore(_retire_semaphore);
		_retire_semaphore = {};
		_retire_value	  = 0;

		for (u64& value : _retire_values)
			value = 0;
	}

	void stock_world_renderer_context_t::resize(vec2u16_t size)
	{
		_core.resize(size);
		_exposure.reset();
		size = _core.get_size();
		if (_retire_values[0] != 0)
			_smaa.destroy_resources();
		else
			_smaa.resize(size);
		if (_retire_values[1] != 0)
			_ssao.destroy_resources();
		else
			_ssao.resize(size);
		if (_retire_values[2] != 0)
			_bloom.destroy_resources();
		else
			_bloom.resize(size);
		if (_retire_values[3] != 0)
			_gi.destroy_resources();
		else
			_gi.resize(size);
		if (_retire_values[4] != 0)
			_exposure.destroy_resources();

		for (u64& value : _retire_values)
			value = 0;
	}

	void stock_world_renderer_context_t::tick(const stock_world_renderer_snapshot_t& snapshot)
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());
		const bool requested[5] = {snapshot.post_process.smaa.enabled != 0, snapshot.post_process.ssao.enabled != 0, snapshot.post_process.bloom.enabled != 0, snapshot.environment.gi.enabled, snapshot.post_process.exposure_mode == exposure_mode_e::automatic};
		const bool created[5]	= {_smaa.is_created(), _ssao.is_created(), _bloom.is_created(), _gi.is_created(), _exposure.is_created()};
		gfx_backend& backend	= gfx_backend::get();
		u8			 release_mask = 0;
		u8			 retire_mask  = 0;

		// retire resources only after older graphics and dependent compute work completes
		for (u8 i = 0; i < 5; ++i)
		{
			if (requested[i])
				_retire_values[i] = 0;
			else if (created[i])
			{
				if (_retire_values[i] == 0)
					retire_mask |= static_cast<u8>(1u << i);
				else if (backend.get_completed_semaphore_value(_retire_semaphore) >= _retire_values[i])
				{
					release_mask |= static_cast<u8>(1u << i);
					_retire_values[i] = 0;
				}
			}
		}

		if (retire_mask != 0)
		{
			++_retire_value;
			backend.queue_signal(backend.get_queue_gfx(), &_retire_semaphore, &_retire_value, 1);
			for (u8 i = 0; i < 5; ++i)
				if ((retire_mask & (1u << i)) != 0)
					_retire_values[i] = _retire_value;
		}

		if ((release_mask & 1u) != 0)
			_smaa.destroy_resources();
		if ((release_mask & 2u) != 0)
			_ssao.destroy_resources();
		if ((release_mask & 4u) != 0)
			_bloom.destroy_resources();
		if ((release_mask & 8u) != 0)
			_gi.destroy_resources();
		if ((release_mask & 16u) != 0)
			_exposure.destroy_resources();

		const vec2u16_t size = _core.get_size();
		if (requested[0] && !created[0])
			_smaa.create_resources(size);
		if (requested[1] && !created[1])
			_ssao.create_resources(size);
		if (requested[2] && !created[2])
			_bloom.create_resources(size);
		if (requested[3] && !created[3])
			_gi.create_resources(size);
		if (requested[4] && !created[4])
			_exposure.create_resources();
	}
}
