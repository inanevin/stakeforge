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

#include "stock_world_renderer_v2_shadow_context.hpp"
#include "stock_world_renderer_v2_gpu_data.hpp"
#include "stock_world_renderer_v2_snapshot.hpp"

#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/runtime/engine/engine_threads.hpp"

#include <algorithm>

namespace sfg
{
	void stock_world_renderer_v2_shadow_context_t::init(const stock_world_renderer_v2_shadow_context_config_t& config)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());
		SFG_ASSERT(config.view_max <= STOCK_WORLD_RENDERER_V2_SHADOW_VIEW_CAPACITY);

		_config = config;

		const u32 view_count = std::max<u32>(config.view_max, 1u);
		const u32 byte_size	 = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_shadow_view_t)) * view_count;

		resource_desc_t staging_desc = {};
		staging_desc.size			 = byte_size;
		staging_desc.flags			 = resource_flags::rf_cpu_visible;
		staging_desc.set_name("world_v2_shadow_views_staging");

		resource_desc_t gpu_desc = {};
		gpu_desc.size			 = byte_size;
		gpu_desc.structure_size	 = static_cast<u32>(sizeof(stock_world_renderer_v2_gpu_shadow_view_t));
		gpu_desc.structure_count = view_count;
		gpu_desc.flags			 = resource_flags::rf_storage_buffer | resource_flags::rf_gpu_only;
		gpu_desc.set_name("world_v2_shadow_views");

		gfx_backend& backend = gfx_backend::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];
			SFG_ASSERT(frame.cmd_shadows.is_null());

			frame.shadow_views.create(staging_desc, gpu_desc);

			if (config.view_max > 0)
			{
				frame.cmd_shadows = backend.create_command_buffer({
					.type			= command_type::graphics,
					.debug_name		= "world_v2_shadows",
					.record_timings = config.record_timings,
				});
			}
		}
	}

	void stock_world_renderer_v2_shadow_context_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING() || SFG_IS_RENDER_THREAD());

		gfx_backend& backend = gfx_backend::get();

		for (stock_world_renderer_v2_shadow_allocation_t& allocation : _allocations)
		{
			if (!allocation.texture.is_null())
				backend.destroy_texture(allocation.texture);

			allocation = {};
		}

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			frame_data_t& frame = _pfd[i];

			if (!frame.cmd_shadows.is_null())
				backend.destroy_command_buffer(frame.cmd_shadows);

			frame.shadow_views.destroy();
			frame = {};
		}

		_config		= {};
		_id_counter = 0;
	}

	void stock_world_renderer_v2_shadow_context_t::begin_allocations()
	{
		++_id_counter;

		gfx_backend& backend = gfx_backend::get();

		for (stock_world_renderer_v2_shadow_allocation_t& allocation : _allocations)
		{
			if (!allocation.texture.is_null() && allocation.retire_id != 0 && _id_counter - allocation.retire_id >= BACK_BUFFER_COUNT)
			{
				backend.destroy_texture(allocation.texture);
				allocation = {};
			}
		}
	}

	void stock_world_renderer_v2_shadow_context_t::end_allocations()
	{
		for (stock_world_renderer_v2_shadow_allocation_t& allocation : _allocations)
		{
			if (!allocation.texture.is_null() && allocation.last_used_id != _id_counter && allocation.retire_id == 0)
				allocation.retire_id = _id_counter;
		}
	}

	stock_world_renderer_v2_shadow_allocation_t* stock_world_renderer_v2_shadow_context_t::get_or_create_allocation(u32 stable_id, u8 type, vec2u16_t resolution, u8 layer_count)
	{
		for (stock_world_renderer_v2_shadow_allocation_t& allocation : _allocations)
		{
			if (allocation.stable_id == stable_id && allocation.type == type && allocation.resolution == resolution && allocation.layer_count == layer_count)
			{
				allocation.last_used_id = _id_counter;
				allocation.retire_id	= 0;
				return &allocation;
			}
		}

		stock_world_renderer_v2_shadow_allocation_t* allocation = nullptr;

		for (stock_world_renderer_v2_shadow_allocation_t& candidate : _allocations)
		{
			if (candidate.texture.is_null())
			{
				allocation = &candidate;
				break;
			}
		}

		if (allocation == nullptr)
			return nullptr;

		const bool is_cubemap = type == static_cast<u8>(stock_world_renderer_v2_light_type_e::point);

		texture_desc_t desc		  = {};
		desc.texture_format		  = format_e::r32_sfloat;
		desc.depth_stencil_format = format_e::d32_sfloat;
		desc.initial_states		  = resource_state_ps_resource;
		desc.size				  = resolution;
		desc.flags				  = texture_flags::tf_depth_texture | texture_flags::tf_typeless | texture_flags::tf_is_2d | texture_flags::tf_sampled;

		if (is_cubemap)
			desc.flags.set(texture_flags::tf_cubemap);

		desc.array_length = layer_count;
		desc.view_count	  = static_cast<u8>(layer_count + 1);

		for (u8 layer = 0; layer < layer_count; ++layer)
			desc.views[layer] = {.type = view_type::depth_stencil, .base_arr_level = layer, .level_count = 1};

		desc.views[layer_count] = {.type = view_type::sampled, .base_arr_level = 0, .level_count = layer_count, .is_cubemap = is_cubemap};
		desc.clear_values[0]	= 1.0f;
		desc.set_name("world_v2_shadow_map");

		gfx_backend& backend = gfx_backend::get();

		allocation->texture = backend.create_texture(desc);

		if (allocation->texture.is_null())
		{
			SFG_ERR("failed to create world v2 shadow map texture");
			*allocation = {};
			return nullptr;
		}

		allocation->texture_index = backend.get_texture_gpu_index(allocation->texture, layer_count);
		allocation->resolution	  = resolution;
		allocation->last_used_id  = _id_counter;
		allocation->stable_id	  = stable_id;
		allocation->type		  = type;
		allocation->layer_count	  = layer_count;

		return allocation;
	}

	const stock_world_renderer_v2_shadow_allocation_t* stock_world_renderer_v2_shadow_context_t::find_allocation(u32 stable_id, u8 type) const
	{
		for (const stock_world_renderer_v2_shadow_allocation_t& allocation : _allocations)
		{
			if (allocation.stable_id == stable_id && allocation.type == type && allocation.retire_id == 0)
				return &allocation;
		}

		return nullptr;
	}
}
