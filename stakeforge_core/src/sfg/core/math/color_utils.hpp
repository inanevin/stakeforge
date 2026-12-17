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

#include <cstddef>
#include "core/common/size_definitions.hpp"
#include "core/data/string.hpp"

namespace sfg
{
	class color_t;

	/// <summary>
	/// Color space conversions (sRGB, linear, HSV), hex parsing/formatting, and perceptual brightness helpers.
	/// </summary>
	class SFG_API color_utils_t final
	{
	public:
		/// <summary>Component-wise linear interpolation between <paramref name="c1"/> and <paramref name="c2"/> by <paramref name="a"/>.</summary>
		static color_t lerp(const color_t& c1, const color_t& c2, f32 a);

		/// <summary>Parses a 7-character <c>"#RRGGBB"</c> hex string into an opaque color (returns <c>color_t::black</c> if malformed).</summary>
		static color_t from_hex(const string_t& hex);

		/// <summary>Formats RGB channels clamped to <c>[0, 1]</c> as an uppercase <c>"#RRGGBB"</c> string (alpha is omitted).</summary>
		static string_t to_hex(const color_t& color_t);

		/// <summary>Formats RGB channels as uppercase <c>"#RRGGBB"</c> into caller buffer <paramref name="out"/> of <paramref name="capacity"/> bytes.</summary>
		static void to_hex(const color_t& color_t, char* out, size_t capacity);

		/// <summary>Converts hue (<c>x</c>) and saturation (<c>y</c>) in <c>[0, 1]</c> at full value (1.0) to sRGB.</summary>
		static color_t hs_to_srgb(const color_t& color_t);

		/// <summary>Converts an sRGB color to HSV stored as <c>(x=H, y=S, z=V, w=A)</c> in <c>[0, 1]</c>.</summary>
		static color_t srgb_to_hsv(const color_t& color_t);

		/// <summary>Converts an HSV color stored as <c>(x=H, y=S, z=V, w=A)</c> in <c>[0, 1]</c> to sRGB.</summary>
		static color_t hsv_to_srgb(const color_t& color_t);

		/// <summary>Converts an sRGB color to linear space, preserving alpha.</summary>
		static color_t srgb_to_linear(const color_t& color_t);

		/// <summary>Converts a linear-space color to sRGB, preserving alpha.</summary>
		static color_t linear_to_srgb(const color_t& color_t);

		/// <summary>Returns a lighter copy of <paramref name="color_t"/> blended toward white by <paramref name="amt"/>.</summary>
		static color_t brighten(const color_t& color_t, f32 amt);

		/// <summary>Returns a darker copy of <paramref name="color_t"/> scaled toward black by <paramref name="amt"/>.</summary>
		static color_t darken(const color_t& color_t, f32 amt);
	};

} // namespace sfg
