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

#include "core/runtime/resources/mesh_util.hpp"

#include "core/math/math.hpp"
#include "core/math/mat4x3.hpp"

#include <meshoptimizer.h>

namespace sfg
{
	namespace
	{
		template <typename primitive_t> void transform_impl(primitive_t& primitive, const mat4x3_t& matrix)
		{
			const mat3x3_t linear		 = matrix.to_linear3x3();
			const mat3x3_t normal_matrix = linear.inversed().transposed();
			const bool	   mirrored		 = linear.determinant() < 0.0f;
			const f32	   tangent_sign	 = mirrored ? -1.0f : 1.0f;

			for (auto& vertex : primitive.vertices)
			{
				vertex.pos		= matrix * vertex.pos;
				vertex.normal	= (normal_matrix * vertex.normal).normalized();
				vec3f_t tangent = linear * vec3f_t{vertex.tangent.x, vertex.tangent.y, vertex.tangent.z};
				tangent			= (tangent - vertex.normal * vec3f_t::dot(vertex.normal, tangent)).normalized();
				vertex.tangent	= {tangent.x, tangent.y, tangent.z, vertex.tangent.w * tangent_sign};
			}

			if (mirrored)
			{
				for (size_t i = 0; i < primitive.indices.size(); i += 3)
					std::swap(primitive.indices[i + 1], primitive.indices[i + 2]);
			}
		}

		template <typename vertex_t> void optimize_impl(vector_t<vertex_t>& vertices, vector_t<primitive_index_t>& indices)
		{
			vector_t<u32> remap = {};
			remap.resize(vertices.size());

			const size_t vertex_count = meshopt_generateVertexRemap(remap.data(), indices.data(), indices.size(), vertices.data(), vertices.size(), sizeof(vertex_t));
			meshopt_remapIndexBuffer(indices.data(), indices.data(), indices.size(), remap.data());
			meshopt_remapVertexBuffer(vertices.data(), vertices.data(), vertices.size(), sizeof(vertex_t), remap.data());
			vertices.resize(vertex_count);

			meshopt_optimizeVertexCache(indices.data(), indices.data(), indices.size(), vertices.size());
			meshopt_optimizeOverdraw(indices.data(), indices.data(), indices.size(), &vertices[0].pos.x, vertices.size(), sizeof(vertex_t), 1.05f);

			const size_t fetched_vertex_count = meshopt_optimizeVertexFetch(vertices.data(), indices.data(), indices.size(), vertices.data(), vertices.size(), sizeof(vertex_t));
			vertices.resize(fetched_vertex_count);
		}

		vec3f_t get_fallback_tangent(const vec3f_t& normal)
		{
			const vec3f_t n = normal.normalized();
			if (n.is_zero())
				return vec3f_t::zero;

			const vec3f_t axis = math::abs(n.z) < 0.999f ? vec3f_t{0.0f, 0.0f, 1.0f} : vec3f_t{0.0f, 1.0f, 0.0f};
			return vec3f_t::cross(axis, n).normalized();
		}

		// Eric Lengyel - https://terathon.com/blog/tangent-space.html
		template <typename vertex_t> bool generate_tangents_impl(vector_t<vertex_t>& vertices, const vector_t<primitive_index_t>& indices, span_t<vec3f_t> scratch)
		{
			if (indices.size() % 3 != 0 || scratch.size < 2 * vertices.size())
				return false;

			if (vertices.empty())
				return indices.empty();

			vec3f_t* tangents	= scratch.data;
			vec3f_t* bitangents = scratch.data + vertices.size();
			SFG_MEMSET(scratch.data, 0, 2 * vertices.size() * sizeof(vec3f_t));

			for (size_t i = 0; i < indices.size(); i += 3)
			{
				const primitive_index_t i0 = indices[i];
				const primitive_index_t i1 = indices[i + 1];
				const primitive_index_t i2 = indices[i + 2];

				if (static_cast<size_t>(i0) >= vertices.size() || static_cast<size_t>(i1) >= vertices.size() || static_cast<size_t>(i2) >= vertices.size())
					return false;

				const vertex_t& v0 = vertices[i0];
				const vertex_t& v1 = vertices[i1];
				const vertex_t& v2 = vertices[i2];

				const vec3f_t delta_pos1 = v1.pos - v0.pos;
				const vec3f_t delta_pos2 = v2.pos - v0.pos;
				const vec2f_t delta_uv1	 = v1.uv - v0.uv;
				const vec2f_t delta_uv2	 = v2.uv - v0.uv;
				const f32	  det		 = delta_uv1.x * delta_uv2.y - delta_uv1.y * delta_uv2.x;

				if (math::abs(det) <= MATH_EPS)
					continue;

				const f32	  inv_det	= 1.0f / det;
				const vec3f_t tangent	= (delta_pos1 * delta_uv2.y - delta_pos2 * delta_uv1.y) * inv_det;
				const vec3f_t bitangent = (delta_pos2 * delta_uv1.x - delta_pos1 * delta_uv2.x) * inv_det;

				tangents[i0] += tangent;
				tangents[i1] += tangent;
				tangents[i2] += tangent;
				bitangents[i0] += bitangent;
				bitangents[i1] += bitangent;
				bitangents[i2] += bitangent;
			}

			for (size_t i = 0; i < vertices.size(); ++i)
			{
				vertex_t&	  vertex  = vertices[i];
				const vec3f_t normal  = vertex.normal.normalized();
				vec3f_t		  tangent = tangents[i] - normal * vec3f_t::dot(normal, tangents[i]);

				if (tangent.magnitude_sqr() <= MATH_EPS * MATH_EPS)
					tangent = get_fallback_tangent(normal);
				else
					tangent.normalize();

				const f32 handedness = vec3f_t::dot(vec3f_t::cross(normal, tangent), bitangents[i]) < 0.0f ? -1.0f : 1.0f;

				vertex.tangent = {tangent.x, tangent.y, tangent.z, handedness};
			}

			return true;
		}
	}

	bool mesh_util_t::generate_tangents(primitive_static_def_t& primitive)
	{
		vector_t<vec3f_t> scratch(primitive.vertices.size() * 2);
		return generate_tangents(primitive, {.data = scratch.data(), .size = scratch.size()});
	}

	bool mesh_util_t::generate_tangents(primitive_static_def_t& primitive, span_t<vec3f_t> scratch)
	{
		return generate_tangents_impl(primitive.vertices, primitive.indices, scratch);
	}

	bool mesh_util_t::generate_tangents(primitive_skinned_def_t& primitive)
	{
		vector_t<vec3f_t> scratch(primitive.vertices.size() * 2);
		return generate_tangents_impl(primitive.vertices, primitive.indices, {.data = scratch.data(), .size = scratch.size()});
	}

	void mesh_util_t::transform(primitive_static_def_t& primitive, const mat4x3_t& matrix)
	{
		transform_impl(primitive, matrix);
	}

	void mesh_util_t::transform(primitive_skinned_def_t& primitive, const mat4x3_t& matrix)
	{
		transform_impl(primitive, matrix);
	}

	void mesh_util_t::optimize(primitive_static_def_t& primitive)
	{
		optimize_impl(primitive.vertices, primitive.indices);
	}

	void mesh_util_t::optimize(primitive_skinned_def_t& primitive)
	{
		optimize_impl(primitive.vertices, primitive.indices);
	}
}
