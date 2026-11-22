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

#include "core/runtime/resources/cubemap.hpp"
#include "core/common/type_id.hpp"

namespace sfg
{
	class ostream_t;
	struct resource_header_t;

	enum class cubemap_compression_e : u8
	{
		block,
		compressed,
		raw,
	};

	struct cubemap_cook_config_t
	{
		f32					  resolution	   = 512.0f;
		cubemap_compression_e compression	   = cubemap_compression_e::block;
		bool				  generate_mipmaps = true;
	};

	class SFG_API cubemap_cooker final
	{
	public:
		static bool cook_from_file(const cubemap_cook_config_t& config, const char* full_path, resource_header_t& out_header, ostream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(cubemap_cook_config_t);
	SFG_DEFINE_TYPE_ID(cubemap_compression_e);

	struct cubemap_cook_config_reflection_t
	{
		cubemap_cook_config_reflection_t();
	};

}
