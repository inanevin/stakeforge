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

	/// <summary>Maximum number of per-joint gameplay bone override entries on a single entity.</summary>
#define MAX_BONE_OVERRIDES 16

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

	/// <summary>Coordinate space in which a <see cref="bone_override_entry_t"/> is authored.</summary>
	enum class bone_override_space_e : u8
	{
		/// <summary>Entity/component space, already incorporating the skeleton's skinning transform and <c>in_place</c> root offset.</summary>
		model,

		/// <summary>World absolute space, matching <see cref="world_t"/> <c>*_abs</c> entity transforms.</summary>
		world,
	};

	/// <summary>Selects which stage of the skeletal pose pipeline a bone transform query reads.</summary>
	enum class bone_pose_source_e : u8
	{
		/// <summary>Final rendered pose including gameplay bone overrides and active ragdolls.</summary>
		final,

		/// <summary>Pre-override animated pose (or bind pose when no animation is active); safe to read in <c>tick_post_animation</c> without feedback loops.</summary>
		animated,
	};
}
