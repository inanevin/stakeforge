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

#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/texture_compression.hpp"
#include "core/gfx/common/format.hpp"
#include "core/gfx/common/texture_buffer.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include <cstddef>

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Loader callbacks and wire format constants for <see cref="resource_type_e::texture"/> assets.
	/// </summary>
	class SFG_API texture_loader_t final
	{
	public:
		texture_loader_t() = delete;

		static constexpr u8	 MAX_MIPS	  = 16;
		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('T', 'E', 'X', 'R');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads a cooked texture header (and either streams or immediately uploads mips to the GPU).</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Releases CPU mip buffers and queues GPU texture destruction for <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>
	/// Serialized byte layout metadata for a single mip level inside a cooked texture resource.
	/// </summary>
	struct SFG_API texture_mip_header_t
	{
		u32		  byte_offset = 0;
		u32		  data_size	  = 0;
		u32		  row_pitch	  = 0;
		vec2u16_t size		  = vec2u16_t::zero;
		u8		  bpp		  = 0;

		/// <summary>[Engine Internal] Writes this mip header to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>[Engine Internal] Reads this mip header from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);
	};

	/// <summary>
	/// Serialized metadata header describing a cooked 2D texture's dimensions, format, compression, mip table, and average color.
	/// </summary>
	struct SFG_API texture_header_t
	{
		texture_mip_header_t  mips[texture_loader_t::MAX_MIPS] = {};
		vec4f_t				  average_color					   = vec4f_t::zero;
		format_e			  texture_format				   = format_e::undefined;
		texture_compression_e compression					   = texture_compression_e::block;
		vec2u16_t			  size							   = vec2u16_t::zero;
		u8					  bpp							   = 0;
		u8					  mip_count						   = 0;
		u8					  is_linear						   = 0;
		u8					  use_streaming					   = 1;

		/// <summary>[Engine Internal] Writes this texture header to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>[Engine Internal] Reads this texture header from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);
	};

	/// <summary>
	/// Current streaming/upload residency state of a loaded <see cref="texture_runtime_t"/>.
	/// </summary>
	enum class texture_residency_e : u8
	{
		placeholder,
		streaming,
		resident,
		failed,
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::texture"/> asset.
	/// </summary>
	struct texture_runtime_t
	{
		texture_buffer_t	mips[texture_loader_t::MAX_MIPS] = {};
		texture_header_t	header							 = {};
		u64					runtime_size_bytes				 = 0;
		texture_residency_e residency						 = texture_residency_e::placeholder;
	};

	/// <summary>
	/// [Engine Internal] Render-thread GPU texture handle owned by a loaded texture resource.
	/// </summary>
	struct texture_internals_t
	{
		render_resource_handle_t texture = {};
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for texture resources.</summary>
	extern SFG_API const resource_type_desc_t texture_resource_desc;
}
