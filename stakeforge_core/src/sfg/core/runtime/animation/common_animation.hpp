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

#include "core/math/vec3f.hpp"
#include "core/math/quat.hpp"

namespace sfg
{
	/// <summary>Maximum number of concurrent animation layers supported by an animation library.</summary>
#define MAX_ANIMATION_LIBRARY_LAYERS 6

	/// <summary>Maximum number of clips contained in a single animation library state.</summary>
#define MAX_ANIMATION_LIBRARY_STATE_CLIPS 8

	/// <summary>Maximum number of notify events attached to an animation clip.</summary>
#define MAX_CLIP_EVENTS 8

	/// <summary>Fixed internal animation sampling resolution in ticks per second.</summary>
#define ANIMATION_TICKS_PER_SECOND 1000.0f

	/// <summary>Blend-space dimensionality used to mix clips within an animation state.</summary>
	enum class animation_library_blend_type_e : u8
	{
		no_blend,
		blend_1d,
		blend_2d,
	};

	/// <summary>Local TRS (translation, rotation, scale) pose of a single skeleton bone prior to matrix recomposition.</summary>
	struct decomposed_bone_t
	{
		vec3f_t position = vec3f_t::zero;
		quat_t	rotation = quat_t::identity;
		vec3f_t scale	 = vec3f_t::one;
	};
}
