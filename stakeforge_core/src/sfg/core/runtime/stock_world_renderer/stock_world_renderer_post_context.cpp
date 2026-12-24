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

#include "stock_world_renderer_post_context.hpp"
#include "stock_world_renderer_snapshot.hpp"

#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/texture.hpp"

#include <algorithm>
#include <stdexcept>

#define FFX_CPU
#include <FidelityFX/gpu/ffx_core.h>

namespace
{
	u32 lpm_v2_control[24][4] = {};

	void LpmSetupOut(u32 index, u32* value)
	{
		for (u32 channel = 0; channel < 4; ++channel)
			lpm_v2_control[index][channel] = value[channel];
	}
}
#include <FidelityFX/gpu/lpm/ffx_lpm.h>

namespace sfg
{
	void stock_world_renderer_post_context_t::init(bool record_timings)
	{
		_record_timings			= record_timings;
		_bloom_created			= false;
		_exposure_created		= false;
		_exposure_history_valid = false;
		_smaa_created			= false;
		_lpm_valid				= false;
		_exposure_camera_id		= NULL_ENTITY_ID;
		_exposure_volume_id		= NULL_ENTITY_ID;

		resource_desc_t tonemap_desc = {};
		tonemap_desc.size			 = static_cast<u32>(sizeof(stock_world_renderer_gpu_tonemap_t));
		tonemap_desc.flags			 = resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
		tonemap_desc.set_name("world_tonemap_cbv");

		for (buffer_gpu_t& cbv : _tonemap_cbvs)
			cbv.create(tonemap_desc);

		const resource_manager_t& rm			   = resource_manager_t::get();
		const render_resources_t& render_resources = render_resources_t::get();

		const texture_internals_t* aces		   = rm.find_internals<texture_internals_t>("textures/tonemapping/aces_2_sdr.png"_hs);
		const texture_internals_t* smaa_area   = rm.find_internals<texture_internals_t>("textures/smaa/area.png"_hs);
		const texture_internals_t* smaa_search = rm.find_internals<texture_internals_t>("textures/smaa/search.png"_hs);

		SFG_ASSERT(aces != nullptr && smaa_area != nullptr && smaa_search != nullptr);

		_tonemap_data.aces_index = render_resources.get_texture_gpu_index(aces->texture, 0);
		_smaa_area_index		 = render_resources.get_texture_gpu_index(smaa_area->texture, 0);
		_smaa_search_index		 = render_resources.get_texture_gpu_index(smaa_search->texture, 0);
	}

	void stock_world_renderer_post_context_t::uninit()
	{
		if (_smaa_created)
			destroy_smaa_resources();

		if (_exposure_created)
			destroy_exposure_resources();

		if (_bloom_created)
			destroy_bloom_resources();

		for (buffer_gpu_t& cbv : _tonemap_cbvs)
			cbv.destroy();

		_tonemap_data	   = {};
		_lpm			   = {};
		_smaa_area_index   = NULL_GPU_INDEX;
		_smaa_search_index = NULL_GPU_INDEX;
		_lpm_valid		   = false;
		_record_timings	   = false;
	}

	void stock_world_renderer_post_context_t::create_bloom_resources(vec2u16_t size)
	{
		SFG_ASSERT(!_bloom_created);

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			bloom_frame_data_t& frame = _bloom_pfd[i];

			frame.cmd_bloom		  = backend.create_command_buffer({
				.type			= command_type_e::compute,
				.debug_name		= "world_bloom",
				.record_timings = _record_timings,
			});
			frame.semaphore		  = backend.create_semaphore();
			frame.semaphore_value = 0;
		}

		create_bloom_textures(size);
		_bloom_created = true;
	}

	void stock_world_renderer_post_context_t::destroy_bloom_resources()
	{
		SFG_ASSERT(_bloom_created);

		destroy_bloom_textures();

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			bloom_frame_data_t& frame = _bloom_pfd[i];
			backend.destroy_command_buffer(frame.cmd_bloom);
			backend.destroy_semaphore(frame.semaphore);
			frame = {};
		}

		_bloom_created = false;
	}

	void stock_world_renderer_post_context_t::resize_bloom(vec2u16_t size)
	{
		if (!_bloom_created)
			return;

		destroy_bloom_textures();
		create_bloom_textures(size);
	}

	void stock_world_renderer_post_context_t::create_exposure_resources()
	{
		SFG_ASSERT(!_exposure_created);

		gfx_backend_t& backend = gfx_backend_t::get();

		texture_desc_t desc{
			.texture_format = format_e::r32_uint,
			.initial_states = resource_state_non_ps_resource,
			.size			= {256, 1},
			.flags			= texture_flags_e::tf_sampled | texture_flags_e::tf_gpu_write | texture_flags_e::tf_is_2d,
			.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::gpu_write}},
			.view_count		= 2,
		};

		desc.set_name("world_exposure_histogram");

		_exposure_histogram = backend.create_texture(desc);

		if (_exposure_histogram.is_null())
		{
			SFG_ERR("failed to create v2 exposure histogram");
			throw std::runtime_error("failed to create v2 exposure histogram");
		}

		_exposure_histogram_index	  = backend.get_texture_gpu_index(_exposure_histogram, 0);
		_exposure_histogram_uav_index = backend.get_texture_gpu_index(_exposure_histogram, 1);

		desc.texture_format = format_e::r32_sfloat;
		desc.initial_states = resource_state_ps_resource;
		desc.size			= {1, 1};
		desc.set_name("world_exposure_history");

		_exposure_history = backend.create_texture(desc);

		if (_exposure_history.is_null())
		{
			backend.destroy_texture(_exposure_histogram);
			_exposure_histogram			  = {};
			_exposure_histogram_index	  = NULL_GPU_INDEX;
			_exposure_histogram_uav_index = NULL_GPU_INDEX;
			SFG_ERR("failed to create v2 exposure history");
			throw std::runtime_error("failed to create v2 exposure history");
		}

		_exposure_history_index		= backend.get_texture_gpu_index(_exposure_history, 0);
		_exposure_history_uav_index = backend.get_texture_gpu_index(_exposure_history, 1);

		resource_desc_t cbv_desc = {};
		cbv_desc.size			 = static_cast<u32>(sizeof(stock_world_renderer_gpu_exposure_t));
		cbv_desc.flags			 = resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
		cbv_desc.set_name("world_exposure_cbv");

		for (buffer_gpu_t& cbv : _exposure_cbvs)
			cbv.create(cbv_desc);

		_exposure_history_valid = false;
		_exposure_camera_id		= NULL_ENTITY_ID;
		_exposure_volume_id		= NULL_ENTITY_ID;
		_exposure_created		= true;
	}

	void stock_world_renderer_post_context_t::destroy_exposure_resources()
	{
		SFG_ASSERT(_exposure_created);

		gfx_backend_t& backend = gfx_backend_t::get();

		for (buffer_gpu_t& cbv : _exposure_cbvs)
			cbv.destroy();

		backend.destroy_texture(_exposure_histogram);
		backend.destroy_texture(_exposure_history);

		_exposure_histogram			  = {};
		_exposure_history			  = {};
		_exposure_histogram_index	  = NULL_GPU_INDEX;
		_exposure_histogram_uav_index = NULL_GPU_INDEX;
		_exposure_history_index		  = NULL_GPU_INDEX;
		_exposure_history_uav_index	  = NULL_GPU_INDEX;
		_exposure_history_valid		  = false;
		_exposure_camera_id			  = NULL_ENTITY_ID;
		_exposure_volume_id			  = NULL_ENTITY_ID;
		_exposure_created			  = false;
	}

	void stock_world_renderer_post_context_t::reset_exposure_history()
	{
		_exposure_history_valid = false;
	}

	void stock_world_renderer_post_context_t::create_smaa_resources(vec2u16_t size)
	{
		SFG_ASSERT(!_smaa_created);

		create_smaa_textures(size);
		_smaa_created = true;
	}

	void stock_world_renderer_post_context_t::destroy_smaa_resources()
	{
		SFG_ASSERT(_smaa_created);

		destroy_smaa_textures();
		_smaa_created = false;
	}

	void stock_world_renderer_post_context_t::resize_smaa(vec2u16_t size)
	{
		if (!_smaa_created)
			return;

		destroy_smaa_textures();
		create_smaa_textures(size);
	}

	void stock_world_renderer_post_context_t::update_exposure_cbv(u8 frame_index, const stock_world_renderer_snapshot_t& snapshot)
	{
		const stock_world_renderer_post_process_t& settings = snapshot.post_process;

		if (settings.exposure_mode == exposure_mode_e::fixed || !_exposure_created)
		{
			_exposure_history_valid = false;
			return;
		}

		const bool source_changed = _exposure_camera_id != snapshot.main_view.entity || _exposure_volume_id != settings.volume_id;

		stock_world_renderer_gpu_exposure_t data = {
			.settings	   = settings.auto_exposure,
			.reset_history = (!_exposure_history_valid || source_changed) ? 1u : 0u,
		};

		data.settings.min_ev		  = std::clamp(data.settings.min_ev, -16.0f, 16.0f);
		data.settings.max_ev		  = std::clamp(data.settings.max_ev, data.settings.min_ev, 16.0f);
		data.settings.low_percentile  = std::clamp(data.settings.low_percentile, 0.0f, 0.99f);
		data.settings.high_percentile = std::clamp(data.settings.high_percentile, data.settings.low_percentile + 0.001f, 1.0f);
		data.settings.middle_gray	  = std::max(data.settings.middle_gray, 0.001f);
		data.settings.brighten_speed  = std::max(data.settings.brighten_speed, 0.01f);
		data.settings.darken_speed	  = std::max(data.settings.darken_speed, 0.01f);

		_exposure_cbvs[frame_index].buffer_data(0, &data, sizeof(data));
		_exposure_camera_id		= snapshot.main_view.entity;
		_exposure_volume_id		= settings.volume_id;
		_exposure_history_valid = true;
	}

	void stock_world_renderer_post_context_t::update_tonemap_cbv(u8 frame_index, const stock_world_renderer_post_process_t& settings)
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
				_tonemap_data.lpm_shoulder	= _lpm.shoulder != 1.0f ? 1u : 0u;

				FfxCalculateLpmConsts(_tonemap_data.lpm_shoulder != 0,
									  LPM_CONFIG_709_709,
									  LPM_COLORS_709_709,
									  0.0f,
									  std::max(_lpm.hdr_max, 1.0f),
									  std::clamp(_lpm.exposure, 1.0f, 16.0f),
									  std::clamp(_lpm.contrast, 0.0f, 1.0f),
									  std::clamp(_lpm.shoulder, 1.0f, 1.5f),
									  saturation_rgb,
									  crosstalk_rgb);

				SFG_MEMCPY(_tonemap_data.lpm_control, lpm_v2_control, sizeof(_tonemap_data.lpm_control));
				_lpm_valid = true;
			}
		}

		const bool auto_exposure	 = settings.exposure_mode == exposure_mode_e::automatic && _exposure_created;
		_tonemap_data.exposure_index = auto_exposure ? _exposure_history_index : NULL_GPU_INDEX;
		_tonemap_data.lut_index		 = settings.lut_texture.is_null() ? NULL_GPU_INDEX : render_resources_t::get().get_texture_gpu_index(settings.lut_texture, 0);
		_tonemap_data.lut_strength	 = std::clamp(settings.lut_strength, 0.0f, 1.0f);

		_tonemap_cbvs[frame_index].buffer_data(0, &_tonemap_data, sizeof(_tonemap_data));
	}

	void stock_world_renderer_post_context_t::create_bloom_textures(vec2u16_t size)
	{
		texture_desc_t downsample_desc = {};
		downsample_desc.texture_format = format_e::r16g16b16a16_sfloat;
		downsample_desc.initial_states = resource_state_non_ps_resource;
		downsample_desc.size		   = {
			static_cast<u16>(std::max<u32>(1u, size.x / 2u)),
			static_cast<u16>(std::max<u32>(1u, size.y / 2u)),
		};
		downsample_desc.flags	   = texture_flags_e::tf_sampled | texture_flags_e::tf_gpu_write | texture_flags_e::tf_is_2d;
		downsample_desc.view_count = STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT * 2;
		downsample_desc.mip_levels = STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT;

		for (u8 level = 0; level < STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT; ++level)
		{
			downsample_desc.views[level] = {
				.type			= view_type_e::sampled,
				.base_mip_level = level,
				.mip_count		= 1,
			};
			downsample_desc.views[STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT + level] = {
				.type			= view_type_e::gpu_write,
				.base_mip_level = level,
				.mip_count		= 1,
			};
		}

		downsample_desc.set_name("world_bloom_downsample");

		texture_desc_t upsample_desc = downsample_desc;
		upsample_desc.set_name("world_bloom_upsample");

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			bloom_frame_data_t& frame = _bloom_pfd[i];
			frame.downsample		  = backend.create_texture(downsample_desc);
			frame.upsample			  = backend.create_texture(upsample_desc);

			for (u8 level = 0; level < STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT; ++level)
			{
				frame.downsample_index[level]	  = backend.get_texture_gpu_index(frame.downsample, level);
				frame.downsample_uav_index[level] = backend.get_texture_gpu_index(frame.downsample, STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT + level);
				frame.upsample_index[level]		  = backend.get_texture_gpu_index(frame.upsample, level);
				frame.upsample_uav_index[level]	  = backend.get_texture_gpu_index(frame.upsample, STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT + level);
			}
		}
	}

	void stock_world_renderer_post_context_t::destroy_bloom_textures()
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			bloom_frame_data_t& frame = _bloom_pfd[i];
			backend.destroy_texture(frame.downsample);
			backend.destroy_texture(frame.upsample);
			frame.downsample = {};
			frame.upsample	 = {};

			for (u8 level = 0; level < STOCK_WORLD_RENDERER_BLOOM_LEVEL_COUNT; ++level)
			{
				frame.downsample_index[level]	  = NULL_GPU_INDEX;
				frame.downsample_uav_index[level] = NULL_GPU_INDEX;
				frame.upsample_index[level]		  = NULL_GPU_INDEX;
				frame.upsample_uav_index[level]	  = NULL_GPU_INDEX;
			}
		}
	}

	void stock_world_renderer_post_context_t::create_smaa_textures(vec2u16_t size)
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		texture_desc_t input_desc{
			.texture_format = format_e::r8g8b8a8_srgb,
			.initial_states = resource_state_ps_resource,
			.size			= size,
			.flags			= texture_flags_e::tf_render_target | texture_flags_e::tf_sampled | texture_flags_e::tf_is_2d,
			.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::render_target}},
			.view_count		= 2,
		};
		input_desc.set_name("world_smaa_input");

		texture_desc_t edges_desc{
			.texture_format = format_e::r8g8_unorm,
			.initial_states = resource_state_ps_resource,
			.size			= size,
			.flags			= texture_flags_e::tf_render_target | texture_flags_e::tf_sampled | texture_flags_e::tf_is_2d,
			.views			= {{.type = view_type_e::sampled}, {.type = view_type_e::render_target}},
			.view_count		= 2,
			.clear_values	= {0.0f, 0.0f, 0.0f, 0.0f},
		};
		edges_desc.set_name("world_smaa_edges");

		texture_desc_t weights_desc = edges_desc;
		weights_desc.texture_format = format_e::r8g8b8a8_unorm;
		weights_desc.set_name("world_smaa_weights");

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			smaa_frame_data_t& frame = _smaa_pfd[i];

			SFG_ASSERT(frame.input_texture.is_null());
			SFG_ASSERT(frame.edges_texture.is_null());
			SFG_ASSERT(frame.weights_texture.is_null());

			frame.input_texture			= backend.create_texture(input_desc);
			frame.edges_texture			= backend.create_texture(edges_desc);
			frame.weights_texture		= backend.create_texture(weights_desc);
			frame.input_texture_index	= backend.get_texture_gpu_index(frame.input_texture, 0);
			frame.edges_texture_index	= backend.get_texture_gpu_index(frame.edges_texture, 0);
			frame.weights_texture_index = backend.get_texture_gpu_index(frame.weights_texture, 0);
		}
	}

	void stock_world_renderer_post_context_t::destroy_smaa_textures()
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			smaa_frame_data_t& frame = _smaa_pfd[i];
			backend.destroy_texture(frame.input_texture);
			backend.destroy_texture(frame.edges_texture);
			backend.destroy_texture(frame.weights_texture);
			frame = {};
		}
	}
}
