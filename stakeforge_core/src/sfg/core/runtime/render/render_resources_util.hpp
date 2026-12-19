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
#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	enum class format_e : u8;
	class render_resources_t;
	struct vec2u16_t;

	/// <summary>Helper routines for creating and uploading common GPU textures through <see cref="render_resources_t"/>.</summary>
	struct SFG_API render_resources_util_t
	{
		/// <summary>
		/// Creates a 2D single-mip sampled texture and staging buffer, copies <paramref name="pixels"/> into an owned upload buffer, and enqueues an upload transitioning the texture to <c>resource_state_ps_resource</c>.
		/// Caller owns both the returned texture handle and <paramref name="out_staging"/> and must release them via <see cref="render_resources_t"/>.
		/// </summary>
		static render_resource_handle_t create_uploaded_texture(render_resources_t& resources, format_e format, vec2u16_t size, const u8* pixels, const char* name, render_resource_handle_t& out_staging);

		/// <summary>
		/// Generates a 128x128 RG16F split-sum GGX BRDF integration lookup texture on the CPU and enqueues its GPU upload.
		/// Caller owns both the returned texture handle and <paramref name="out_staging"/>.
		/// </summary>
		static render_resource_handle_t create_brdf_lut(render_resources_t& resources, render_resource_handle_t& out_staging);
	};
}
