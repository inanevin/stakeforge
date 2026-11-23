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

#include "stock_world_renderer_tonemap_context.hpp"
#include "stock_world_renderer_snapshot.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/texture.hpp"

#define FFX_CPU
#include <FidelityFX/gpu/ffx_core.h>

namespace
{
	u32	 lpm_control[24][4] = {};
	void LpmSetupOut(u32 index, u32* value)
	{
		for (u32 channel = 0; channel < 4; ++channel)
			lpm_control[index][channel] = value[channel];
	}
}
#include <FidelityFX/gpu/lpm/ffx_lpm.h>

namespace sfg
{
	void stock_world_renderer_tonemap_context_t::init()
	{
		gfx_backend&	backend = gfx_backend::get();
		resource_desc_t desc{.size = sizeof(stock_world_renderer_tonemap_data_t), .flags = resource_flags::rf_constant_buffer | resource_flags::rf_cpu_visible};
		desc.set_name("world_tonemap_data");

		for (frame_data_t& frame : _pfd)
		{
			frame.buffer = backend.create_resource(desc);
			backend.map_resource(frame.buffer, frame.mapped);
			frame.index = backend.get_resource_gpu_index(frame.buffer);
		}

		const texture_internals_t* aces = resource_manager_t::get().find_internals<texture_internals_t>("textures/tonemapping/aces_2_sdr.png"_hs);
		_data.aces_index				= render_resources_t::get().get_texture_gpu_index(aces->texture, 0);
	}

	void stock_world_renderer_tonemap_context_t::uninit()
	{
		gfx_backend& backend = gfx_backend::get();

		for (frame_data_t& frame : _pfd)
		{
			backend.destroy_resource(frame.buffer);
			frame = {};
		}

		_data	   = {};
		_lpm_valid = false;
	}

	void stock_world_renderer_tonemap_context_t::update(const stock_world_renderer_post_process_t& settings, gpu_index_t exposure_index, u8 frame_index)
	{
		SFG_ASSERT(SFG_IS_RENDER_THREAD() || !SFG_IS_RENDER_RUNNING());

		if (settings.tonemap_mode == tonemap_mode_e::amd_lpm)
		{
			if (!_lpm_valid || SFG_MEMCMP(&_lpm, &settings.lpm, sizeof(_lpm)) != 0)
			{
				_lpm						= settings.lpm;
				const f32	 saturation		= std::clamp(_lpm.saturation, -0.9f, 1.0f);
				const f32	 crosstalk		= std::clamp(_lpm.crosstalk, 0.001f, 1.0f);
				FfxFloat32x3 saturation_rgb = {saturation, saturation, saturation};
				FfxFloat32x3 crosstalk_rgb	= {1.0f, crosstalk, crosstalk};
				_data.lpm_shoulder			= _lpm.shoulder != 1.0f;

				FfxCalculateLpmConsts(_data.lpm_shoulder != 0,
									  LPM_CONFIG_709_709,
									  LPM_COLORS_709_709,
									  0.0f,
									  std::max(_lpm.hdr_max, 1.0f),
									  std::clamp(_lpm.exposure, 1.0f, 16.0f),
									  std::clamp(_lpm.contrast, 0.0f, 1.0f),
									  std::clamp(_lpm.shoulder, 1.0f, 1.5f),
									  saturation_rgb,
									  crosstalk_rgb);

				SFG_MEMCPY(_data.lpm_control, lpm_control, sizeof(_data.lpm_control));
				_lpm_valid = true;
			}
		}

		_data.exposure_index = exposure_index;
		_data.lut_index		 = settings.lut_texture.is_null() ? NULL_GPU_INDEX : render_resources_t::get().get_texture_gpu_index(settings.lut_texture, 0);
		_data.lut_strength	 = std::clamp(settings.lut_strength, 0.0f, 1.0f);

		SFG_MEMCPY(_pfd[frame_index].mapped, &_data, sizeof(_data));
	}
}
