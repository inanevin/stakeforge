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

#include "core/common/type_id.hpp"

#include "core/runtime/resources/texture_compression.hpp"
#include "core/data/span.hpp"
#include "core/math/vec2u16.hpp"

namespace sfg
{
	class ostream_t;
	struct resource_header_t;

	/// <summary>
	/// Asset cooking options controlling compression, mipmap generation, color space, and streaming for a 2D texture.
	/// </summary>
	struct SFG_API texture_cook_config_t
	{
		/// <summary>Optional target dimensions when cooking from raw pixel data or overriding resize dimensions (<c>(0, 0)</c> preserves source size).</summary>
		vec2u16_t size = vec2u16_t::zero;

		texture_compression_e compression	   = texture_compression_e::block;
		bool				  generate_mipmaps = false;
		bool				  is_linear		   = false;
		bool				  use_streaming	   = true;
		bool				  force_4_channels = false;

		/// <summary>Compares all authored settings.</summary>
		bool operator==(const texture_cook_config_t&) const = default;
	};

	/// <summary>
	/// Cooks source image files or raw pixel buffers into mipmapped/compressed binary texture resources.
	/// </summary>
	class SFG_API texture_cooker_t final
	{
	public:
		texture_cooker_t() = delete;

		static constexpr u32 BLOB_WIRE_VERSION = 0;

		/// <summary>Cooks the image file at <paramref name="full_path"/> using <paramref name="cfg"/> into <paramref name="out_header"/> and <paramref name="stream"/>.</summary>
		static bool cook_from_file(const texture_cook_config_t& cfg, const char* full_path, resource_header_t& out_header, ostream_t& stream);

		/// <summary>Cooks raw pixel bytes in <paramref name="data"/> using dimensions and options in <paramref name="cfg"/> into <paramref name="out_header"/> and <paramref name="stream"/>.</summary>
		static bool cook_from_data(const texture_cook_config_t& cfg, span_t<u8> data, resource_header_t& out_header, ostream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(texture_cook_config_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="texture_cook_config_t"/>.</summary>
	struct texture_cook_config_reflection_t
	{
		texture_cook_config_reflection_t();
	};

}
