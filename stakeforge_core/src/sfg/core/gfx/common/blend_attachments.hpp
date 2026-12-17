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

namespace sfg
{
	struct color_blend_attachment_t;

	/// <summary>Factory helpers producing common <see cref="color_blend_attachment_t"/> preset configurations.</summary>
	class SFG_API blend_attachments_t
	{
	public:
		/// <summary>Returns an opaque blend state with blending disabled and all RGBA channels enabled for writes.</summary>
		static color_blend_attachment_t get_none();

		/// <summary>Returns standard straight-alpha blending (src * srcAlpha + dst * (1 - srcAlpha)).</summary>
		static color_blend_attachment_t get_alpha_blend();

		/// <summary>Returns blending state configured for LCD/glyph text compositing (premultiplied source over destination).</summary>
		static color_blend_attachment_t get_lcd_text();

		/// <summary>Returns premultiplied-alpha blending (src * 1 + dst * (1 - srcAlpha)).</summary>
		static color_blend_attachment_t get_premultiplied_alpha();

		/// <summary>Returns additive blending (src * srcAlpha + dst * 1), preserving destination alpha.</summary>
		static color_blend_attachment_t get_additive();

		/// <summary>Returns multiplicative blending (src * dst).</summary>
		static color_blend_attachment_t get_multiply();

		/// <summary>Returns screen blending (src + dst * (1 - src)).</summary>
		static color_blend_attachment_t get_screen();
	};
}
