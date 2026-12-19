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
#include "core/data/frame_vector.hpp"
#include "core/data/span.hpp"
#include "core/math/vec2f.hpp"

namespace sfg::ui
{
	/// <summary>Writes the 4 clockwise corners of the axis-aligned rectangle [<paramref name="min"/>, <paramref name="max"/>] into <paramref name="out_path"/>.</summary>
	SFG_API void vg_path_sharp_rect(frame_vector_t<vec2f_t>& out_path, const vec2f_t& min, const vec2f_t& max);

	/// <summary>Generates a rounded-rectangle outline with corner radius <paramref name="rounding"/> (clamped to half the shorter edge) and <paramref name="segments"/> per corner (0 defaults to 10).</summary>
	SFG_API void vg_path_rounded_rect(frame_vector_t<vec2f_t>& out_path, const vec2f_t& min, const vec2f_t& max, f32 rounding, u32 segments);

	/// <summary>Writes a 4-corner rectangle inset inward on all sides by <paramref name="amount"/> pixels.</summary>
	SFG_API void vg_path_inset_rect_4(frame_vector_t<vec2f_t>& out_path, const vec2f_t& min, const vec2f_t& max, f32 amount);

	/// <summary>Offsets a closed 2D polygon <paramref name="base_path"/> outward (or inward when negative) by <paramref name="expand"/> pixels along vertex miter normals.</summary>
	SFG_API void vg_path_expand(frame_vector_t<vec2f_t>& out_path, span_t<const vec2f_t> base_path, f32 expand);

	/// <summary>Generates a closed circle polygon centered at <paramref name="center"/> with <paramref name="radius"/> and <paramref name="segments"/> vertices (minimum 3).</summary>
	SFG_API void vg_path_circle(frame_vector_t<vec2f_t>& out_path, const vec2f_t& center, f32 radius, u32 segments);

	/// <summary>Generates an open circular arc polyline from angle <paramref name="start"/> to <paramref name="end"/> (in radians) with <c>segments + 1</c> points.</summary>
	SFG_API void vg_path_arc(frame_vector_t<vec2f_t>& out_path, const vec2f_t& center, f32 radius, f32 start, f32 end, u32 segments);

	/// <summary>Evaluates a 2D cubic Bezier curve (<paramref name="p0"/>.. <paramref name="p3"/>) at parameter <paramref name="t"/> in [0, 1].</summary>
	SFG_API vec2f_t vg_cubic_bezier_point(const vec2f_t& p0, const vec2f_t& p1, const vec2f_t& p2, const vec2f_t& p3, f32 t);

	/// <summary>Samples a 2D cubic Bezier curve into <c>segments + 1</c> polyline vertices in <paramref name="out_path"/>. Asserts <c>segments != 0</c>.</summary>
	SFG_API void vg_path_cubic_bezier(frame_vector_t<vec2f_t>& out_path, const vec2f_t& p0, const vec2f_t& p1, const vec2f_t& p2, const vec2f_t& p3, u32 segments);
}
