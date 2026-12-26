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

namespace sfg
{
	class istream_t;
	class ostream_t;
	struct physics_collision_mesh_def_t;
	struct resource_header_t;

	/// <summary>
	/// Asset cooking options for physics collision mesh resources.
	/// </summary>
	struct SFG_API physics_collision_mesh_cook_config_t
	{
		bool optimize_mesh = true;

		/// <summary>Compares all authored settings.</summary>
		bool operator==(const physics_collision_mesh_cook_config_t&) const = default;
	};

	SFG_DEFINE_TYPE_ID(physics_collision_mesh_cook_config_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="physics_collision_mesh_cook_config_t"/>.</summary>
	struct physics_collision_mesh_cook_config_reflection_t
	{
		physics_collision_mesh_cook_config_reflection_t();
	};

	/// <summary>
	/// Serializes intermediate <see cref="physics_collision_mesh_def_t"/> blobs and cooks them into pre-baked binary physics collision meshes.
	/// </summary>
	class SFG_API physics_collision_mesh_cooker_t final
	{
	public:
		static constexpr u32 BLOB_WIRE_VERSION	   = 0;
		static constexpr u32 RAW_BLOB_WIRE_VERSION = 1;

		physics_collision_mesh_cooker_t() = delete;

		/// <summary>[Engine Internal] Serializes <paramref name="def"/> into a legacy intermediate definition blob.</summary>
		static bool serialize_def_blob(const physics_collision_mesh_def_t& def, ostream_t& stream);

		/// <summary>[Engine Internal] Deserializes a legacy intermediate definition blob into <paramref name="out"/>.</summary>
		static bool deserialize_def_blob(istream_t& stream, physics_collision_mesh_def_t& out);

		/// <summary>Serializes <paramref name="def"/> into a raw binary collision mesh definition blob.</summary>
		static bool serialize_raw_blob(const physics_collision_mesh_def_t& def, ostream_t& stream);

		/// <summary>Deserializes a raw binary collision mesh definition blob into <paramref name="out"/>.</summary>
		static bool deserialize_raw_blob(istream_t& stream, physics_collision_mesh_def_t& out);

		/// <summary>Loads an intermediate collision mesh definition file at <paramref name="full_path"/> and cooks it into <paramref name="out_header"/> and <paramref name="stream"/>.</summary>
		static bool cook_from_file(const char* full_path, resource_header_t& out_header, ostream_t& stream);

		/// <summary>Cooks <paramref name="def"/> into a pre-baked binary collision mesh written to <paramref name="out_header"/> and <paramref name="stream"/>.</summary>
		/// <param name="compress">If <c>true</c>, LZ4-compresses the cooked payload.</param>
		static bool cook_from_def(const physics_collision_mesh_def_t& def, resource_header_t& out_header, ostream_t& stream, bool compress = true);
	};
}
