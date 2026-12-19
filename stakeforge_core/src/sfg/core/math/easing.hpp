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
	/// <summary>
	/// Scalar interpolation, critically damped spring smoothing, and easing curves (<c>alpha</c> / <c>amt</c> in <c>[0, 1]</c>).
	/// </summary>
	class SFG_API easing_t
	{
	public:
		/// <summary>Critically damped spring-damper moving <paramref name="current"/> toward <paramref name="target"/> over <paramref name="delta_time"/> seconds, updating <paramref name="current_velocity"/> in place.</summary>
		static f32 smooth_damp(f32 current, f32 target, f32* current_velocity, f32 smooth_time, f32 max_speed, f32 delta_time);

		/// <summary>Linearly interpolates from <paramref name="val1"/> to <paramref name="val2"/> by <paramref name="amt"/>.</summary>
		static f32 lerp(f32 val1, f32 val2, f32 amt);

		/// <summary>Smoothstep-style cubic interpolation from <paramref name="val1"/> to <paramref name="val2"/> by <paramref name="amt"/>.</summary>
		static f32 cubic_lerp(f32 val1, f32 val2, f32 amt);

		/// <summary>Catmull-Rom / cubic spline interpolation between <paramref name="val1"/> and <paramref name="val2"/> using neighbor control points <paramref name="val0"/> and <paramref name="val3"/>.</summary>
		static f32 cubic_interp(f32 val0, f32 val1, f32 val2, f32 val3, f32 amt);

		/// <summary>Cubic Hermite interpolation between <paramref name="val1"/> and <paramref name="val2"/> with explicit tangents <paramref name="tan1"/> and <paramref name="tan2"/>.</summary>
		static f32 cubic_interp_tangents(f32 val1, f32 tan1, f32 val2, f32 tan2, f32 amt);

		/// <summary>Bilinear interpolation across four corner samples by <paramref name="amt_x"/> and <paramref name="amt_y"/>.</summary>
		static f32 bilerp(f32 val00, f32 val10, f32 val01, f32 val11, f32 amt_x, f32 amt_y);

		/// <summary>Returns <c>0.0f</c> if <paramref name="x"/> &lt; <paramref name="edge"/>, otherwise <c>1.0f</c>.</summary>
		static f32 step(f32 edge, f32 x);

		/// <summary>Quadratic ease-in interpolation from <paramref name="start"/> to <paramref name="end"/>.</summary>
		static f32 ease_in(f32 start, f32 end, f32 alpha);

		/// <summary>Quadratic ease-out interpolation from <paramref name="start"/> to <paramref name="end"/>.</summary>
		static f32 ease_out(f32 start, f32 end, f32 alpha);

		/// <summary>Quadratic ease-in-out interpolation from <paramref name="start"/> to <paramref name="end"/>.</summary>
		static f32 ease_in_out(f32 start, f32 end, f32 alpha);

		/// <summary>Cubic ease-in-out interpolation from <paramref name="start"/> to <paramref name="end"/>.</summary>
		static f32 cubic(f32 start, f32 end, f32 alpha);

		/// <summary>Exponential ease-in-out interpolation from <paramref name="start"/> to <paramref name="end"/>.</summary>
		static f32 exponential(f32 start, f32 end, f32 alpha);

		/// <summary>Bounce ease-out interpolation from <paramref name="start"/> to <paramref name="end"/>.</summary>
		static f32 bounce(f32 start, f32 end, f32 alpha);

		/// <summary>Sinusoidal ease-in-out interpolation from <paramref name="start"/> to <paramref name="end"/>.</summary>
		static f32 sinusoidal(f32 start, f32 end, f32 alpha);
	};
}
