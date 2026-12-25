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

#include "core/data/span.hpp"
#include "core/runtime/resources/mesh_def.hpp"

namespace sfg
{
	class mat4x3_t;

	/// <summary>
	/// Geometry processing helpers for computing MikkTSpace tangents, optimizing vertex/index cache locality, and baking transforms into mesh primitives.
	/// </summary>
	class SFG_API mesh_util_t final
	{
	public:
		/// <summary>Generates per-vertex tangent vectors (with bitangent sign in <c>w</c>) for a static mesh primitive.</summary>
		static bool generate_tangents(primitive_static_def_t& primitive);

		/// <summary>Generates static mesh tangents using caller-provided storage for two vectors per vertex.</summary>
		static bool generate_tangents(primitive_static_def_t& primitive, span_t<vec3f_t> scratch);

		/// <summary>Generates per-vertex tangent vectors (with bitangent sign in <c>w</c>) for a skinned mesh primitive.</summary>
		static bool generate_tangents(primitive_skinned_def_t& primitive);

		/// <summary>Runs vertex deduplication, vertex cache, overdraw, and vertex fetch optimization on a static mesh primitive.</summary>
		static void optimize(primitive_static_def_t& primitive);

		/// <summary>Runs vertex deduplication, vertex cache, overdraw, and vertex fetch optimization on a skinned mesh primitive.</summary>
		static void optimize(primitive_skinned_def_t& primitive);

		/// <summary>Transforms positions, normals, and tangents of a static mesh primitive in place by <paramref name="matrix"/>.</summary>
		static void transform(primitive_static_def_t& primitive, const mat4x3_t& matrix);

		/// <summary>Transforms skinned geometry into the shared skeleton's bind space.</summary>
		static void transform(primitive_skinned_def_t& primitive, const mat4x3_t& matrix);
	};
}
