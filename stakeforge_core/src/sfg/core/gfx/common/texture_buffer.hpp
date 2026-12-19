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

#include "core/math/vec2u16.hpp"

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>Non-owning CPU view of a single 2D texture image or mip level prepared for GPU upload or serialization.</summary>
	struct texture_buffer_t
	{
		u8* pixels = nullptr;

		/// <summary>Total byte size of the pixel buffer (may exceed width * height * bpp for block-compressed or padded layouts).</summary>
		u32 data_size = 0;

		/// <summary>Byte stride of a single pixel row (or block row for block-compressed formats); 0 lets uploaders compute pitch from width and bpp.</summary>
		u32 row_pitch = 0;

		vec2u16_t size = vec2u16_t::zero;

		/// <summary>Bytes per pixel for uncompressed formats (0 for block-compressed formats where <see cref="row_pitch"/> and <see cref="data_size"/> define layout).</summary>
		u8 bpp = 0;
	};

}
