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
#include "core/gfx/common/gfx_constants.hpp"
#include "core/io/assert.hpp"

namespace sfg
{
	/// <summary>
	/// Identifiers for the built-in pipeline states owned by <see cref="stock_world_renderer_shaders_t"/>.
	/// </summary>
	enum class stock_world_renderer_shader_e : u8
	{
		deferred_lighting = 0,
		deferred_lighting_gi,
		clustered_light_culling,
		reflection_diffuse_sh,
		reflection_specular_prefilter,
		ssao_deinterleave,
		ssao,
		ssao_blur,
		brixelizer_prepare,
		brixelizer_environment,
		bloom_downsample,
		bloom_upsample,
		exposure_histogram,
		exposure_reduce,
		post_combiner,
		smaa_edges,
		smaa_weights,
		smaa_blend,
		debug_line,
		debug_triangle,
		debug_text,
		debug_texture,
		screen_overlay,
		count,
	};

	/// <summary>
	/// Owns and indexes the built-in graphics and compute pipeline states used by <see cref="stock_world_renderer_t"/>.
	/// </summary>
	class SFG_API stock_world_renderer_shaders_t final
	{
	public:
		static constexpr u8 SHADER_COUNT = static_cast<u8>(stock_world_renderer_shader_e::count);

		stock_world_renderer_shaders_t()													   = default;
		~stock_world_renderer_shaders_t()													   = default;
		stock_world_renderer_shaders_t(const stock_world_renderer_shaders_t& other)			   = delete;
		stock_world_renderer_shaders_t& operator=(const stock_world_renderer_shaders_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Loads and compiles all built-in stock renderer pipeline states.</summary>
		void init();

		/// <summary>Destroys all loaded stock renderer pipeline states.</summary>
		void uninit();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the backend pipeline handle for <paramref name="shader"/>.</summary>
		inline gfx_handle_t get(stock_world_renderer_shader_e shader) const
		{
			const u8 index = static_cast<u8>(shader);
			SFG_ASSERT(index < SHADER_COUNT);
			return _shaders[index];
		}

		/// <summary>Shorthand for <see cref="get"/>.</summary>
		inline gfx_handle_t operator[](stock_world_renderer_shader_e shader) const
		{
			return get(shader);
		}

	private:
		gfx_handle_t _shaders[SHADER_COUNT] = {};
	};
}
