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

#include "core/common/type_id.hpp"

#include "core/runtime/resources/shader_data_definition.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include "core/data/string.hpp"
#include "core/data/vector.hpp"

namespace sfg
{
	class ostream_t;
	struct resource_header_t;

	/// <summary>
	/// Asset cooking configuration for HLSL shader files.
	/// </summary>
	struct SFG_API shader_cook_config_t
	{
		vector_t<string_t> include_dirs = {};

		/// <summary>Plugin-defined custom shader recipe name used when <see cref="type"/> is <see cref="shader_type_e::custom_shader"/>.</summary>
		string_t custom_type_name = {};

		shader_type_e type = shader_type_e::invalid;
	};

	/// <summary>
	/// Parses material metadata blocks, tracks HLSL include dependencies, and compiles HLSL files into cooked binary shader resources.
	/// </summary>
	class SFG_API shader_cooker_t final
	{
	public:
		shader_cooker_t() = delete;

		/// <summary>Parses only the material interface metadata (<see cref="shader_data_definition_t"/>) from the shader file at <paramref name="full_path"/>.</summary>
		static bool parse_data_definition_from_file(const char* full_path, shader_data_definition_t& out_definition);

		/// <summary>Compiles all required variants for the shader at <paramref name="full_path"/> using <paramref name="cfg"/> into <paramref name="out_header"/>, <paramref name="stream"/>, and <paramref name="out_definition"/>.</summary>
		static bool cook_from_file(const shader_cook_config_t& cfg, const char* full_path, resource_header_t& out_header, ostream_t& stream, shader_data_definition_t& out_definition);

		/// <summary>Returns the newest modification timestamp across <paramref name="full_path"/> and all recursively included HLSL files resolved using <paramref name="cfg"/>.</summary>
		static u64 collect_source_tick(const shader_cook_config_t& cfg, const char* full_path);

		/// <summary>Returns the newest modification timestamp across <paramref name="full_path"/> and its default-resolved includes.</summary>
		static u64 collect_source_tick(const char* full_path);
	};

	SFG_DEFINE_TYPE_ID(shader_cook_config_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="shader_cook_config_t"/>.</summary>
	struct shader_cook_config_reflection_t
	{
		shader_cook_config_reflection_t();
	};

}
