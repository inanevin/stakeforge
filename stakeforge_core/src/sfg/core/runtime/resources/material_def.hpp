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

#include "core/runtime/resources/material_limits.hpp"
#include "core/runtime/resources/shader_data_definition.hpp"
#include "core/common/type_id.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/data/string.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
	/// <summary>
	/// Surface blending mode controlling whether a material renders in the deferred opaque pass or the sorted forward pass.
	/// </summary>
	enum class material_blend_mode_e : u8
	{
		opaque,
		alpha,
		premultiplied_alpha,
		additive,
	};

	SFG_DEFINE_TYPE_ID(material_blend_mode_e);

	class istream_t;
	class ostream_t;

	/// <summary>
	/// Authored texture slot binding inside a <see cref="material_def_t"/>.
	/// </summary>
	struct material_texture_value_t
	{
		string_t			  name		= {};
		resource_handle_t	  texture	= NULL_RESOURCE_HANDLE;
		sid_t				  name_hash = NULL_SID;
		shader_texture_type_e type		= shader_texture_type_e::texture2d;
	};

	/// <summary>
	/// Authored sampler slot binding inside a <see cref="material_def_t"/>.
	/// </summary>
	struct material_sampler_value_t
	{
		string_t		  name		= {};
		resource_handle_t sampler	= NULL_RESOURCE_HANDLE;
		sid_t			  name_hash = NULL_SID;
	};

	/// <summary>
	/// Authored scalar/vector parameter value and editor UI range inside a <see cref="material_def_t"/>.
	/// </summary>
	struct material_param_value_t
	{
		string_t name	   = {};
		sid_t	 name_hash = NULL_SID;
		union {
			f32 value[4] = {};
			u32 value_u32[4];
		};
		union {
			f32 min_value[4] = {};
			u32 min_value_u32[4];
		};
		union {
			f32 max_value[4] = {};
			u32 max_value_u32[4];
		};
		shader_param_type_e type = shader_param_type_e::invalid;
		shader_param_hint_e hint = shader_param_hint_e::none;
	};

	/// <summary>
	/// Authored material definition describing shader reference, render state flags, and texture/sampler/parameter values.
	/// </summary>
	struct SFG_API material_def_t
	{
		inplace_vector_t<material_texture_value_t, SFG_MATERIAL_MAX_TEXTURES> textures			= {};
		inplace_vector_t<material_sampler_value_t, SFG_MATERIAL_MAX_TEXTURES> samplers			= {};
		inplace_vector_t<material_param_value_t, SFG_MATERIAL_MAX_PARAMS>	  parameters		= {};
		resource_handle_t													  shader			= NULL_RESOURCE_HANDLE;
		material_blend_mode_e												  blend_mode		= material_blend_mode_e::opaque;
		bool																  write_shadows		= false;
		bool																  write_reflections = false;
		bool																  double_sided		= false;
		bool																  use_alpha_cutoff	= false;

		/// <summary>[Engine Internal] Writes this material definition to binary <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>[Engine Internal] Reads this material definition from binary <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(material_def_t);

	/// <summary>Constructs a default <see cref="material_def_t"/> populated with every texture, sampler, and parameter declared in <paramref name="shader_def"/>.</summary>
	SFG_API material_def_t material_def_from_shader_def(const shader_data_definition_t& shader_def, resource_handle_t shader);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const material_texture_value_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, material_texture_value_t& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const material_sampler_value_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, material_sampler_value_t& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const material_param_value_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, material_param_value_t& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, material_blend_mode_e value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, material_blend_mode_e& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const material_def_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, material_def_t& value);
}
