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

#include "stock_world_renderer_draw.hpp"
#include "stock_world_renderer_bone.hpp"
#include "stock_world_renderer_gpu_entity.hpp"
#include "core/data/hash_map.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/common/brixelizer_gi_backend.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/vec2u16.hpp"
#include "core/runtime/world/world_gi_settings.hpp"

namespace sfg
{
	class stock_world_renderer_context_t;
	struct stock_world_renderer_snapshot_t;
	struct stock_world_renderer_prep_data_t;
	enum class format_e : u8;

	struct stock_world_renderer_gi_state_t final
	{
		stock_world_renderer_gi_state_t()														 = default;
		~stock_world_renderer_gi_state_t()														 = default;
		stock_world_renderer_gi_state_t(const stock_world_renderer_gi_state_t& other)			 = delete;
		stock_world_renderer_gi_state_t& operator=(const stock_world_renderer_gi_state_t& other) = delete;

		struct instance_t
		{
			mat4x4_t						 transform		  = mat4x4_t::identity;
			stock_world_renderer_mesh_draw_t mesh			  = {};
			u64								 key			  = 0;
			brixelizer_gi_instance_t		 backend_instance = {};
			u32								 seen			  = 0;
		};

		struct entity_history_t
		{
			stock_world_renderer_gpu_entity_previous_t gpu		 = {};
			stock_world_renderer_skin_t				   skin		 = {};
			u32										   seen		 = UINT32_MAX;
			u32										   skin_seen = UINT32_MAX;
		};

		struct prepare_data_t
		{
			mat4x4_t	previous_view_proj = mat4x4_t::identity;
			u32			size[2]			   = {};
			gpu_index_t previous_entities  = NULL_GPU_INDEX;
			u32			reset_history	   = 0;
			gpu_index_t previous_bones	   = NULL_GPU_INDEX;
			u32			padding[3]		   = {};
		};

		static_assert(sizeof(prepare_data_t) == 96);
		static_assert(offsetof(prepare_data_t, previous_entities) == 72);
		static_assert(offsetof(prepare_data_t, previous_bones) == 80);

		hash_map_t<entity_guid_t, entity_history_t>		   entity_history								= {};
		vector_t<stock_world_renderer_gpu_bone_previous_t> bone_history									= {};
		u8*												   mapped_previous_entities[BACK_BUFFER_COUNT]	= {};
		u8*												   mapped_previous_bones[BACK_BUFFER_COUNT]		= {};
		gfx_handle_t									   previous_entities_staging[BACK_BUFFER_COUNT] = {};
		gfx_handle_t									   previous_bones_staging[BACK_BUFFER_COUNT]	= {};
		gfx_handle_t									   previous_entities[BACK_BUFFER_COUNT]			= {};
		gfx_handle_t									   previous_bones[BACK_BUFFER_COUNT]			= {};
		mat4x4_t										   previous_view								= mat4x4_t::identity;
		mat4x4_t										   previous_projection							= mat4x4_t::identity;
		vector_t<instance_t>							   instances									= {};
		hash_map_t<u64, u32>							   instance_indices								= {};
		brixelizer_gi_backend_t							   gi											= {};
		u8*												   mapped_constants[BACK_BUFFER_COUNT]			= {};
		world_gi_settings_t								   settings										= {};
		u64												   semaphore_values[BACK_BUFFER_COUNT]			= {};
		gfx_handle_t									   semaphores[BACK_BUFFER_COUNT]				= {};
		gfx_handle_t									   commands[BACK_BUFFER_COUNT]					= {};
		gfx_handle_t									   history_commands[BACK_BUFFER_COUNT]			= {};
		gfx_handle_t									   constants[BACK_BUFFER_COUNT]					= {};
		gfx_handle_t									   normals										= {};
		gfx_handle_t									   motion										= {};
		gfx_handle_t									   history_depth								= {};
		gfx_handle_t									   history_normals								= {};
		gfx_handle_t									   history_light								= {};
		gfx_handle_t									   diffuse										= {};
		gfx_handle_t									   specular										= {};
		gfx_handle_t									   environment									= {};
		gfx_handle_t									   environment_source							= {};
		u32												   environment_capture_revision					= 0;
		entity_id_t										   camera_id									= NULL_ENTITY_ID;
		vec2u16_t										   size											= vec2u16_t::zero;
		u32												   frame										= 0;
		bool											   gi_initialized								= false;
		bool											   history_valid								= false;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		bool init(vec2u16_t resolution, u32 mesh_capacity, u32 entity_capacity, u32 bone_capacity, const brixelizer_gi_settings_t& config, bool record_timings);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		gfx_handle_t prepare_environment(const stock_world_renderer_context_t& ctx, const stock_world_renderer_snapshot_t& snapshot, gfx_handle_t command, gfx_handle_t shader);
		void		 prepare_motion(const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data, u8 frame_index, gfx_handle_t command);
		bool		 update_instances(const stock_world_renderer_snapshot_t& snapshot, const stock_world_renderer_prep_data_t& prep_data);

	private:
		gfx_handle_t create_texture(format_e format, const char* name);
	};
}
