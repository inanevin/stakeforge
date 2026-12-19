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

namespace sfg
{
	class mat4x4_t;
	struct vec2u16_t;
	struct vec3f_t;
	struct aabb_t;
	struct brixelizer_gi_settings_t;
	struct brixelizer_gi_backend_state_t;

	/// <summary>[Engine Internal] Handle tracking a mesh instance registered with the FidelityFX Brixelizer GI backend.</summary>
	struct brixelizer_gi_instance_t
	{
		static inline constexpr u32 INVALID_ID = UINT32_MAX;

		gfx_handle_t vertex_buffer = {};
		gfx_handle_t index_buffer  = {};
		u32			 id			   = INVALID_ID;

		/// <summary>[Engine Internal] Returns true if this handle refers to a registered Brixelizer GI instance.</summary>
		bool is_valid() const
		{
			return id != INVALID_ID;
		}
	};

	/// <summary>[Engine Internal] Geometry and transform descriptor used to register a mesh instance with <see cref="brixelizer_gi_backend_t"/>.</summary>
	struct brixelizer_gi_instance_desc_t
	{
		const mat4x4_t& transform;
		const aabb_t&	bounds;
		gfx_handle_t	vertex_buffer = {};
		gfx_handle_t	index_buffer  = {};
		u32				start_vertex  = 0;
		u32				start_index	  = 0;
		u32				index_count	  = 0;
		u32				vertex_stride = 0;
		u32				index_stride  = 0;
		bool			dynamic		  = false;
	};

	/// <summary>[Engine Internal] Per-frame camera, G-buffer, history, and ray-tracing inputs for dispatching Brixelizer GI.</summary>
	struct brixelizer_gi_dispatch_t
	{
		const mat4x4_t& view;
		const mat4x4_t& projection;
		const mat4x4_t& previous_view;
		const mat4x4_t& previous_projection;
		const vec3f_t&	camera_position;
		gfx_handle_t	depth						 = {};
		gfx_handle_t	normals						 = {};
		gfx_handle_t	roughness					 = {};
		gfx_handle_t	motion						 = {};
		gfx_handle_t	history_depth				 = {};
		gfx_handle_t	history_normals				 = {};
		gfx_handle_t	history_light				 = {};
		gfx_handle_t	diffuse						 = {};
		gfx_handle_t	specular					 = {};
		gfx_handle_t	environment					 = {};
		f32				environment_map_intensity	 = 1.0f;
		f32				max_ray_distance			 = 100.0f;
		f32				diffuse_ray_pushoff			 = 0.5f;
		f32				specular_ray_pushoff		 = 0.5f;
		f32				specular_roughness_threshold = 0.9f;
	};

	/// <summary>
	/// [Engine Internal] Wrapper around the FidelityFX Brixelizer GI SDK context owned by the stock world renderer.
	/// Callers must call <see cref="uninit"/> before destruction.
	/// </summary>
	class SFG_API brixelizer_gi_backend_t final
	{
	public:
		brixelizer_gi_backend_t() = default;
		~brixelizer_gi_backend_t();
		brixelizer_gi_backend_t(const brixelizer_gi_backend_t& other)			 = delete;
		brixelizer_gi_backend_t& operator=(const brixelizer_gi_backend_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Creates the underlying Brixelizer GI context for the given output <paramref name="resolution"/> and settings.</summary>
		bool init(vec2u16_t resolution, const brixelizer_gi_settings_t& config);

		/// <summary>[Engine Internal] Destroys the underlying Brixelizer GI context and frees its GPU resources.</summary>
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Advances per-frame internal state before registering/destroying instances or dispatching GI.</summary>
		bool begin_frame(u32 frame);

		/// <summary>[Engine Internal] Registers a mesh instance and writes its handle into <paramref name="instance"/>.</summary>
		bool create_instance(const brixelizer_gi_instance_desc_t& desc, brixelizer_gi_instance_t& instance);

		/// <summary>[Engine Internal] Queues removal of a previously created <paramref name="instance"/> and resets its ID to invalid.</summary>
		bool destroy_instance(brixelizer_gi_instance_t& instance);

		/// <summary>[Engine Internal] Records Brixelizer GI update and ray-marching passes into <paramref name="command"/>.</summary>
		bool dispatch(gfx_handle_t command, const brixelizer_gi_dispatch_t& desc);

	private:
		brixelizer_gi_backend_state_t* _state = nullptr;
	};
}
