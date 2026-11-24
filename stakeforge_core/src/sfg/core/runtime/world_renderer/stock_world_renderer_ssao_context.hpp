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
#include "core/gfx/common/gfx_constants.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/vec4f.hpp"

namespace sfg
{
	struct stock_world_renderer_render_pass_data_ssao_gpu_t
	{
		mat4x4_t view_matrix				 = mat4x4_t::identity;
		vec4f_t	 uv_to_view					 = vec4f_t::zero;
		u32		 full_size[2]				 = {};
		u32		 quarter_size[2]			 = {};
		f32		 inv_full[2]				 = {};
		f32		 depth_unpack[2]			 = {};
		f32		 radius_to_screen			 = 0.0f;
		f32		 negative_inv_radius_squared = 0.0f;
		f32		 bias						 = 0.0f;
		f32		 intensity					 = 0.0f;
		f32		 power						 = 0.0f;
		f32		 blur_sharpness				 = 0.0f;
		f32		 small_scale				 = 0.0f;
		f32		 large_scale				 = 0.0f;
		u32		 num_dirs					 = 0;
		u32		 num_steps					 = 0;
		f32		 random_rot_strength		 = 0.0f;
		f32		 padding					 = 0.0f;
	};
	static_assert(sizeof(stock_world_renderer_render_pass_data_ssao_gpu_t) == 160);

	class SFG_API stock_world_renderer_ssao_context_t final
	{
	public:
		stock_world_renderer_ssao_context_t()															 = default;
		~stock_world_renderer_ssao_context_t()															 = default;
		stock_world_renderer_ssao_context_t(const stock_world_renderer_ssao_context_t& other)			 = delete;
		stock_world_renderer_ssao_context_t& operator=(const stock_world_renderer_ssao_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init(bool record_timings);
		void uninit();
		void create_resources(vec2u16_t size);
		void destroy_resources();
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------
		bool is_created() const
		{
			return _resources_created;
		}

		inline gfx_handle_t get_command_buffer_ssao(u8 frame_index) const
		{
			return _pfd[frame_index].cmd_ssao;
		}

		inline gfx_handle_t get_ao_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ao_texture;
		}

		inline gfx_handle_t get_ao_raw_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ao_raw_texture;
		}

		inline gfx_handle_t get_ao_blur_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ao_blur_texture;
		}

		inline gfx_handle_t get_ssao_depth_texture(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_depth_texture;
		}

		inline gfx_handle_t get_ssao_semaphore(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_semaphore;
		}

		inline u64 next_ssao_semaphore_value(u8 frame_index) const
		{
			return ++_pfd[frame_index].ssao_semaphore_value;
		}

		inline gpu_index_t get_ao_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_texture_index;
		}

		inline gpu_index_t get_ao_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_texture_uav_index;
		}

		inline gpu_index_t get_ao_raw_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_raw_texture_index;
		}

		inline gpu_index_t get_ao_blur_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_blur_texture_index;
		}

		inline gpu_index_t get_ssao_depth_texture_index(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_depth_texture_index;
		}

		inline gpu_index_t get_ao_raw_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_raw_texture_uav_index;
		}

		inline gpu_index_t get_ao_blur_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ao_blur_texture_uav_index;
		}

		inline gpu_index_t get_ssao_depth_texture_uav_index(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_depth_texture_uav_index;
		}

		inline gfx_handle_t get_ssao_shader() const
		{
			return _shaders.ssao;
		}

		inline gfx_handle_t get_ssao_blur_shader() const
		{
			return _shaders.ssao_blur;
		}

		inline gfx_handle_t get_ssao_deinterleave_shader() const
		{
			return _shaders.ssao_deinterleave;
		}

		inline u8* get_mapped_ssao_render_pass_data(u8 frame_index) const
		{
			return _pfd[frame_index].mapped_ssao_render_pass_data;
		}

		inline gpu_index_t get_ssao_render_pass_data_index(u8 frame_index) const
		{
			return _pfd[frame_index].ssao_render_pass_data_index;
		}

	private:
		void create_texture(vec2u16_t size);
		void destroy_texture();

		struct frame_data_t
		{
			u8*			 mapped_ssao_render_pass_data = nullptr;
			gfx_handle_t cmd_ssao					  = {};
			gfx_handle_t ssao_render_pass_data		  = {};
			gfx_handle_t ao_texture					  = {};
			gfx_handle_t ao_raw_texture				  = {};
			gfx_handle_t ao_blur_texture			  = {};
			gfx_handle_t ssao_depth_texture			  = {};
			gfx_handle_t ssao_semaphore				  = {};
			mutable u64	 ssao_semaphore_value		  = 0;
			gpu_index_t	 ao_texture_index			  = NULL_GPU_INDEX;
			gpu_index_t	 ao_texture_uav_index		  = NULL_GPU_INDEX;
			gpu_index_t	 ao_raw_texture_index		  = NULL_GPU_INDEX;
			gpu_index_t	 ao_blur_texture_index		  = NULL_GPU_INDEX;
			gpu_index_t	 ssao_depth_texture_index	  = NULL_GPU_INDEX;
			gpu_index_t	 ao_raw_texture_uav_index	  = NULL_GPU_INDEX;
			gpu_index_t	 ao_blur_texture_uav_index	  = NULL_GPU_INDEX;
			gpu_index_t	 ssao_depth_texture_uav_index = NULL_GPU_INDEX;
			gpu_index_t	 ssao_render_pass_data_index  = NULL_GPU_INDEX;
		};

		struct shaders_t
		{
			gfx_handle_t ssao			   = {};
			gfx_handle_t ssao_blur		   = {};
			gfx_handle_t ssao_deinterleave = {};
		};

		frame_data_t _pfd[BACK_BUFFER_COUNT] = {};
		shaders_t	 _shaders				 = {};
		bool		 _resources_created		 = false;
		bool		 _record_timings		 = false;
	};
}
