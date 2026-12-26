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
#include "core/common/size_definitions.hpp"
#include "core/data/span.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/buffer.hpp"
#include "core/gfx/common/brixelizer_gi_backend.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/mat4x3.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/vec2u16.hpp"
#include "core/runtime/project/rendering_project_settings.hpp"
#include "core/runtime/world/ecs_defs.hpp"
#include "core/runtime/world/world_gi_settings.hpp"

namespace sfg
{
	class stock_world_renderer_core_context_t;
	class stock_world_renderer_shaders_t;
	struct render_pass_color_attachment_t;
	struct stock_world_renderer_snapshot_t;
	struct world_render_context_config_t;
	struct world_renderer_view_t;
	enum class format_e : u8;

	/// <summary>
	/// Manages FidelityFX Brixelizer GI resources, dynamic instance updates, motion/feedback targets, and temporal history capture for <see cref="stock_world_renderer_t"/>.
	/// </summary>
	class SFG_API stock_world_renderer_gi_context_t final
	{
	public:
		stock_world_renderer_gi_context_t()													   = default;
		~stock_world_renderer_gi_context_t()												   = default;
		stock_world_renderer_gi_context_t(const stock_world_renderer_gi_context_t& other)	   = delete;
		stock_world_renderer_gi_context_t& operator=(const stock_world_renderer_gi_context_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Stores GI settings and timing configuration from <paramref name="config"/> without allocating resolution-dependent targets.</summary>
		void init(const world_render_context_config_t& config);

		/// <summary>Destroys all GI backend state, command buffers, semaphores, and textures.</summary>
		void uninit();

		/// <summary>Initializes the Brixelizer GI backend and allocates GI targets for <paramref name="size"/> (pixels).</summary>
		void create_resources(vec2u16_t size);

		/// <summary>Destroys the Brixelizer GI backend and releases all GI targets and instance registrations.</summary>
		void destroy_resources();

		/// <summary>Recreates resolution-dependent GI targets for <paramref name="size"/> (pixels) and invalidates temporal history.</summary>
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Updates Brixelizer mesh instances and active GI state from <paramref name="snapshot"/> and interpolated <paramref name="entity_models"/>.</summary>
		void prepare(const stock_world_renderer_snapshot_t& snapshot, span_t<const mat4x3_t> entity_models);

		/// <summary>Begins recording the async GI compute command buffer for <paramref name="frame_index"/>.</summary>
		void begin_compute(u8 frame_index);

		/// <summary>Dispatches Brixelizer GI preparation, environment cubemap capture, and diffuse/specular GI evaluation for <paramref name="frame_index"/>.</summary>
		void render(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& view, u8 frame_index, gpu_index_t global_cbv_index);

		/// <summary>Inserts synchronization barriers on <paramref name="command"/> so subsequent lighting passes can safely sample GI output textures.</summary>
		void finish_compute(const stock_world_renderer_core_context_t& core, gfx_handle_t command, u8 frame_index);

		/// <summary>Transitions the motion-vector texture for writing and populates <paramref name="attachment"/> for the G-buffer render pass.</summary>
		void prepare_motion(gfx_handle_t command, render_pass_color_attachment_t& attachment) const;

		/// <summary>Transitions the motion-vector texture back to shader-read state after the G-buffer render pass.</summary>
		void finish_motion(gfx_handle_t command) const;

		/// <summary>Transitions the history lighting texture for feedback writing and populates <paramref name="attachment"/>.</summary>
		void prepare_feedback(gfx_handle_t command, render_pass_color_attachment_t& attachment) const;

		/// <summary>Copies current depth, normals, and lit scene output into temporal history buffers for the next frame's GI evaluation.</summary>
		void capture_history(const stock_world_renderer_core_context_t& core, u8 frame_index);

		/// <summary>Returns the GPU execution duration (in microseconds) of GI passes for <paramref name="frame_index"/>.</summary>
		i64 collect_timings(u8 frame_index) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns <c>true</c> if GI GPU resources have been created.</summary>
		inline bool is_created() const
		{
			return _initialized;
		}

		/// <summary>Returns <c>true</c> if GI is initialized, enabled for the current frame, and has not encountered a backend failure.</summary>
		inline bool is_active() const
		{
			return _initialized && _active && !_failed;
		}

		/// <summary>Returns <c>true</c> if valid previous-frame history buffers are available for temporal reuse.</summary>
		inline bool is_history_valid() const
		{
			return _history_valid;
		}

		/// <summary>Returns the bindless SRV index of the resolved diffuse GI texture.</summary>
		inline gpu_index_t get_diffuse_texture_index() const
		{
			return _diffuse_index;
		}

		/// <summary>Returns the bindless SRV index of the resolved specular GI texture.</summary>
		inline gpu_index_t get_specular_texture_index() const
		{
			return _specular_index;
		}

		/// <summary>Returns the bindless SRV index of the screen-space motion-vector texture.</summary>
		inline gpu_index_t get_motion_texture_index() const
		{
			return _motion_index;
		}

	private:
		struct instance_t
		{
			mat4x4_t				 transform		  = mat4x4_t::identity;
			u64						 key			  = 0;
			brixelizer_gi_instance_t backend_instance = {};
			u32						 start_vertex	  = 0;
			u32						 start_index	  = 0;
			u32						 index_count	  = 0;
		};

		gfx_handle_t create_texture(format_e format, const char* name);
		gfx_handle_t prepare_environment(const stock_world_renderer_core_context_t& core, const stock_world_renderer_shaders_t& shaders, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gfx_handle_t command);
		bool		 update_instances(const stock_world_renderer_snapshot_t& snapshot, span_t<const mat4x3_t> entity_models);

		brixelizer_gi_backend_t	 _gi								  = {};
		brixelizer_gi_settings_t _config							  = {};
		world_gi_settings_t		 _settings							  = {};
		vector_t<instance_t>	 _instances							  = {};
		vector_t<instance_t>	 _next_instances					  = {};
		mat4x4_t				 _previous_view						  = mat4x4_t::identity;
		mat4x4_t				 _previous_projection				  = mat4x4_t::identity;
		u64						 _semaphore_values[BACK_BUFFER_COUNT] = {};
		gfx_handle_t			 _semaphores[BACK_BUFFER_COUNT]		  = {};
		gfx_handle_t			 _commands[BACK_BUFFER_COUNT]		  = {};
		gfx_handle_t			 _history_commands[BACK_BUFFER_COUNT] = {};
		buffer_gpu_t			 _env_cbvs[BACK_BUFFER_COUNT]		  = {};
		gfx_handle_t			 _normals							  = {};
		gfx_handle_t			 _motion							  = {};
		gfx_handle_t			 _history_depth						  = {};
		gfx_handle_t			 _history_normals					  = {};
		gfx_handle_t			 _history_light						  = {};
		gfx_handle_t			 _diffuse							  = {};
		gfx_handle_t			 _specular							  = {};
		gfx_handle_t			 _environment						  = {};
		gfx_handle_t			 _environment_source				  = {};
		gpu_index_t				 _normals_uav_index					  = NULL_GPU_INDEX;
		gpu_index_t				 _history_light_uav_index			  = NULL_GPU_INDEX;
		gpu_index_t				 _diffuse_index						  = NULL_GPU_INDEX;
		gpu_index_t				 _specular_index					  = NULL_GPU_INDEX;
		gpu_index_t				 _motion_index						  = NULL_GPU_INDEX;
		gpu_index_t				 _environment_uav_index				  = NULL_GPU_INDEX;
		u32						 _environment_capture_revision		  = 0;
		u32						 _mesh_capacity						  = 0;
		u32						 _frame								  = 0;
		entity_id_t				 _camera_id							  = NULL_ENTITY_ID;
		vec2u16_t				 _size								  = vec2u16_t::zero;
		bool					 _gi_backend_initialized			  = false;
		bool					 _initialized						  = false;
		bool					 _active							  = false;
		bool					 _failed							  = false;
		bool					 _history_valid						  = false;
		bool					 _compute_pending					  = false;
		bool					 _record_timings					  = false;
	};
}
