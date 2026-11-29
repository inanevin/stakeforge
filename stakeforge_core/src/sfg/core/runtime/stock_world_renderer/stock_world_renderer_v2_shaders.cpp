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

#include "stock_world_renderer_v2_shaders.hpp"

#include "core/io/assert.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include "core/runtime/resources/shader.hpp"

namespace sfg
{
	namespace
	{
		struct shader_binding_t
		{
			stock_world_renderer_v2_shader_e slot	   = stock_world_renderer_v2_shader_e::deferred_lighting;
			sid_t							 hash	   = NULL_SID;
			u8								 pso_index = 0;
		};
	}

	void stock_world_renderer_v2_shaders_t::init()
	{
		static constexpr shader_binding_t bindings[] = {
			{stock_world_renderer_v2_shader_e::deferred_lighting, "shaders/stock_renderer/lighting/deferred_lighting.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::deferred_lighting_gi, "shaders/stock_renderer/lighting/deferred_lighting.hlsl"_hs, 1},
			{stock_world_renderer_v2_shader_e::frustum_cull, "shaders/stock_renderer/culling/frustum_cull.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::clustered_light_culling, "shaders/stock_renderer/lighting/clustered_light_culling.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::reflection_diffuse_sh, "shaders/stock_renderer/lighting/reflection_diffuse_sh.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::reflection_specular_prefilter, "shaders/stock_renderer/lighting/reflection_specular_prefilter.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::ssao_deinterleave, "shaders/stock_renderer/lighting/ssao_deinterleave.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::ssao, "shaders/stock_renderer/lighting/ssao.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::ssao_blur, "shaders/stock_renderer/lighting/ssao_blur.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::brixelizer_prepare, "shaders/stock_renderer/lighting/brixelizer_prepare.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::brixelizer_environment, "shaders/stock_renderer/lighting/brixelizer_environment.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::bloom_downsample, "shaders/stock_renderer/bloom/bloom_downsample.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::bloom_upsample, "shaders/stock_renderer/bloom/bloom_upsample.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::exposure_histogram, "shaders/stock_renderer/exposure/exposure_histogram.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::exposure_reduce, "shaders/stock_renderer/exposure/exposure_reduce.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::post_combiner, "shaders/stock_renderer/post/post_combiner.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::smaa_edges, "shaders/stock_renderer/post/smaa.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::smaa_weights, "shaders/stock_renderer/post/smaa.hlsl"_hs, 1},
			{stock_world_renderer_v2_shader_e::smaa_blend, "shaders/stock_renderer/post/smaa.hlsl"_hs, 2},
			{stock_world_renderer_v2_shader_e::debug_line, "shaders/stock_renderer/debug/debug_line.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::debug_triangle, "shaders/stock_renderer/debug/debug_triangle.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::debug_text, "shaders/stock_renderer/debug/debug_text.hlsl"_hs, 0},
			{stock_world_renderer_v2_shader_e::debug_texture, "shaders/stock_renderer/debug/debug_texture.hlsl"_hs, 0},
		};

		static_assert(std::size(bindings) == SHADER_COUNT);

		const resource_manager_t& resource_manager = resource_manager_t::get();
		const render_resources_t& render_resources = render_resources_t::get();

		for (const shader_binding_t& binding : bindings)
		{
			const shader_internals_t* sh = resource_manager.find_internals<shader_internals_t>(binding.hash);
			SFG_ASSERT(sh != nullptr);
			SFG_ASSERT(binding.pso_index < sh->pso_count);

			const gfx_handle_t hw_handle = render_resources.get_shader_hw(sh->psos[binding.pso_index]);
			SFG_ASSERT(!hw_handle.is_null());

			_shaders[static_cast<u8>(binding.slot)] = hw_handle;
		}
	}

	void stock_world_renderer_v2_shaders_t::uninit()
	{
		for (gfx_handle_t& handle : _shaders)
			handle = {};
	}
}
