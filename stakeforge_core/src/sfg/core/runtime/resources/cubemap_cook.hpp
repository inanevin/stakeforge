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

	/// <summary>
	/// Compression encoding stored in a cooked cubemap asset.
	/// </summary>
	enum class cubemap_compression_e : u8
	{
		uncompressed,
		packed,
		block,
	};

	/// <summary>
	/// Asset cooking options controlling face resolution, compression, and mipmap generation for a cubemap.
	/// </summary>
	struct SFG_API cubemap_cook_config_t
	{
		/// <summary>Per-face width and height in pixels.</summary>
		u16 resolution = 512;

		cubemap_compression_e compression	   = cubemap_compression_e::block;
		bool				  generate_mipmaps = true;

		/// <summary>Compares all authored settings.</summary>
		bool operator==(const cubemap_cook_config_t&) const = default;
	};

	/// <summary>
	/// Cooks HDR/equirectangular environment images into 6-face mipmapped binary cubemap resources.
	/// </summary>
	class SFG_API cubemap_cooker_t final
	{
	public:
		cubemap_cooker_t() = delete;

		/// <summary>Cooks the environment image at <paramref name="full_path"/> using <paramref name="config"/> into <paramref name="out_header"/> and <paramref name="stream"/>.</summary>
		static bool cook_from_file(const cubemap_cook_config_t& config, const char* full_path, resource_header_t& out_header, ostream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(cubemap_cook_config_t);
	SFG_DEFINE_TYPE_ID(cubemap_compression_e);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="cubemap_cook_config_t"/> and <see cref="cubemap_compression_e"/>.</summary>
	struct cubemap_cook_config_reflection_t
	{
		cubemap_cook_config_reflection_t();
	};

}
