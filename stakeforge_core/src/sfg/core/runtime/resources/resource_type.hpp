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
#include "core/common/type_id.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO				   "reflection_resource_subtype_audio"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_FONT				   "reflection_resource_subtype_font"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_MESH				   "reflection_resource_subtype_mesh"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_SKELETON			   "reflection_resource_subtype_skeleton"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION			   "reflection_resource_subtype_animation"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_MATERIAL			   "reflection_resource_subtype_material"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_SHADER				   "reflection_resource_subtype_shader"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_TEXTURE				   "reflection_resource_subtype_texture"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_TEXTURE_SAMPLER		   "reflection_resource_subtype_texture_sampler"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_PHYSICAL_MATERIAL	   "reflection_resource_subtype_physical_material"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_PREFAB				   "reflection_resource_subtype_prefab"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_CUBEMAP				   "reflection_resource_subtype_cubemap"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_PHYSICS_COLLISION_MESH "reflection_resource_subtype_physics_collision_mesh"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_CURVE				   "reflection_resource_subtype_curve"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_RAGDOLL				   "reflection_resource_subtype_ragdoll"_hs

#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION_LIBRARY "reflection_resource_subtype_animation_library"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_DATA_TABLE		  "reflection_resource_subtype_data_table"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_WIDGET			  "reflection_resource_subtype_widget"_hs
#define SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_SEQUENCE		  "reflection_resource_subtype_sequence"_hs

	/// <summary>
	/// Discriminator identifying the asset type managed by <see cref="resource_manager_t"/>.
	/// </summary>
	enum class resource_type_e : u8
	{
		invalid,
		audio,
		font,
		mesh,
		skeleton,
		animation,
		material,
		shader,
		texture,
		texture_sampler,
		physical_material,
		prefab,
		cubemap,
		physics_collision_mesh,
		curve,
		ragdoll,
		animation_library,
		data_table,
		widget,
		sequence,
		count,
	};

	/// <summary>Total number of <see cref="resource_type_e"/> enumerators (including <c>invalid</c>).</summary>
	inline constexpr u8 RESOURCE_TYPE_MAX = static_cast<u8>(resource_type_e::count);

	/// <summary>Maps a reflection field sub-type hash (<c>SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_*</c>) to its <see cref="resource_type_e"/>, or <see cref="resource_type_e::invalid"/> if unrecognized.</summary>
	inline resource_type_e resource_type_from_reflection_sub_type_id(sid_t sub_type_id)
	{
		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO)
			return resource_type_e::audio;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_FONT)
			return resource_type_e::font;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_MESH)
			return resource_type_e::mesh;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_SKELETON)
			return resource_type_e::skeleton;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION)
			return resource_type_e::animation;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_MATERIAL)
			return resource_type_e::material;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_SHADER)
			return resource_type_e::shader;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_TEXTURE)
			return resource_type_e::texture;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_TEXTURE_SAMPLER)
			return resource_type_e::texture_sampler;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_PHYSICAL_MATERIAL)
			return resource_type_e::physical_material;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_PREFAB)
			return resource_type_e::prefab;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_CUBEMAP)
			return resource_type_e::cubemap;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_PHYSICS_COLLISION_MESH)
			return resource_type_e::physics_collision_mesh;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_CURVE)
			return resource_type_e::curve;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_RAGDOLL)
			return resource_type_e::ragdoll;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION_LIBRARY)
			return resource_type_e::animation_library;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_DATA_TABLE)
			return resource_type_e::data_table;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_WIDGET)
			return resource_type_e::widget;

		if (sub_type_id == SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_SEQUENCE)
			return resource_type_e::sequence;

		return resource_type_e::invalid;
	}

	SFG_DEFINE_TYPE_ID(resource_type_e);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, resource_type_e value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, resource_type_e& value);
}
