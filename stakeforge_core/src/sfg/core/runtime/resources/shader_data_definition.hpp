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
#include "core/data/inplace_vector.hpp"
#include "core/data/string.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
	/// <summary>Maximum null-terminated byte length for shader texture, sampler, and parameter names.</summary>
	static inline constexpr u32 SFG_SHADER_MATERIAL_NAME_SIZE = 64;

	enum class resource_type_e : u8;

	/// <summary>
	/// Expected GPU texture dimension for a material texture slot declared in a shader.
	/// </summary>
	enum class shader_texture_type_e : u8
	{
		invalid,
		texture2d,
		texture_cube,
	};

	/// <summary>
	/// Value type of a material constant-buffer parameter declared in a shader.
	/// </summary>
	enum class shader_param_type_e : u8
	{
		invalid,
		f32,
		vec2,
		vec4,
		u32,
	};

	/// <summary>
	/// Optional editor presentation and packing hint attached to a shader parameter declaration.
	/// </summary>
	enum class shader_param_hint_e : u8
	{
		none,
		color,
		color_hdr,
		pack_uint2,
		toggle,
	};

	/// <summary>
	/// Reflects a single named texture slot parsed from a shader's material metadata block.
	/// </summary>
	struct shader_texture_definition_t
	{
		char				  texture_name[SFG_SHADER_MATERIAL_NAME_SIZE] = {};
		shader_texture_type_e type										  = shader_texture_type_e::invalid;
	};

	/// <summary>
	/// Reflects a single named sampler slot parsed from a shader's material metadata block.
	/// </summary>
	struct shader_sampler_definition_t
	{
		char sampler_name[SFG_SHADER_MATERIAL_NAME_SIZE] = {};
	};

	/// <summary>
	/// Reflects a single named parameter, default value, UI range, type, and hint parsed from a shader's material metadata block.
	/// </summary>
	struct shader_param_definition_t
	{
		char param_name[SFG_SHADER_MATERIAL_NAME_SIZE] = {};
		union {
			f32 default_value[4] = {};
			u32 default_value_u32[4];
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
	/// Complete material interface (textures, samplers, and parameters) parsed from a shader source file.
	/// </summary>
	struct shader_data_definition_t
	{
		inplace_vector_t<shader_texture_definition_t, SFG_MATERIAL_MAX_TEXTURES> textures	= {};
		inplace_vector_t<shader_sampler_definition_t, SFG_MATERIAL_MAX_TEXTURES> samplers	= {};
		inplace_vector_t<shader_param_definition_t, SFG_MATERIAL_MAX_PARAMS>	 parameters = {};
	};

	/// <summary>Returns the serialized string name for <paramref name="type"/>.</summary>
	SFG_API const char* shader_texture_type_to_string(shader_texture_type_e type);

	/// <summary>Maps a <see cref="shader_texture_type_e"/> to the matching <see cref="resource_type_e"/> (<c>texture</c> or <c>cubemap</c>).</summary>
	SFG_API resource_type_e shader_texture_type_to_resource_type(shader_texture_type_e type);

	/// <summary>Returns the serialized string name for <paramref name="type"/>.</summary>
	SFG_API const char* shader_param_type_to_string(shader_param_type_e type);

	/// <summary>Returns the serialized string name for <paramref name="hint"/>.</summary>
	SFG_API const char* shader_param_hint_to_string(shader_param_hint_e hint);

	/// <summary>Parses a <see cref="shader_texture_type_e"/> from its string name, or returns <see cref="shader_texture_type_e::invalid"/>.</summary>
	SFG_API shader_texture_type_e shader_texture_type_from_string(const string_t& value);

	/// <summary>Parses a <see cref="shader_param_type_e"/> from its string name, or returns <see cref="shader_param_type_e::invalid"/>.</summary>
	SFG_API shader_param_type_e shader_param_type_from_string(const string_t& value);

	/// <summary>Parses a <see cref="shader_param_hint_e"/> from its string name, or returns <see cref="shader_param_hint_e::none"/>.</summary>
	SFG_API shader_param_hint_e shader_param_hint_from_string(const string_t& value);

	/// <summary>[Engine Internal] Serializes <paramref name="definition"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const shader_texture_definition_t& definition);

	/// <summary>[Engine Internal] Deserializes <paramref name="definition"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, shader_texture_definition_t& definition);

	/// <summary>[Engine Internal] Serializes <paramref name="definition"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const shader_sampler_definition_t& definition);

	/// <summary>[Engine Internal] Deserializes <paramref name="definition"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, shader_sampler_definition_t& definition);

	/// <summary>[Engine Internal] Serializes <paramref name="definition"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const shader_param_definition_t& definition);

	/// <summary>[Engine Internal] Deserializes <paramref name="definition"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, shader_param_definition_t& definition);

	/// <summary>[Engine Internal] Serializes <paramref name="definition"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const shader_data_definition_t& definition);

	/// <summary>[Engine Internal] Deserializes <paramref name="definition"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, shader_data_definition_t& definition);
}
