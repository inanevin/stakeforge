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

#include "core/math/frustum.hpp"
#include "core/math/aabb.hpp"
#include "core/math/mat4x4.hpp"
#include "core/math/mat3x3.hpp"
#include "core/math/math.hpp"

namespace sfg
{
	frustum_result_e frustum_t::test(const frustum_t& fr, const aabb_t& world_box)
	{
		frustum_result_e test = frustum_result_e::inside;

		auto performTest = [&](const plane_t& p) {
			const vec3f_t normal = p.normal;

			if (vec3f_t::dot(normal, world_box.get_positive(normal)) + p.distance < 0.0f)
			{
				test = frustum_result_e::outside;
				return;
			}

			if (test != frustum_result_e::outside && vec3f_t::dot(normal, world_box.get_negative(normal)) + p.distance < 0.0f)
				test = frustum_result_e::intersects;
		};

		performTest(fr.left);
		if (test == frustum_result_e::outside)
			return test;

		performTest(fr.right);
		if (test == frustum_result_e::outside)
			return test;

		performTest(fr.top);
		if (test == frustum_result_e::outside)
			return test;

		performTest(fr.bottom);
		if (test == frustum_result_e::outside)
			return test;

		performTest(fr.near);
		if (test == frustum_result_e::outside)
			return test;

		performTest(fr.far);

		return test;
	}

	frustum_result_e frustum_t::test(const frustum_t& fr, const vec3f_t& position, f32 sphere_radius)
	{
		auto perf = [&](const plane_t& p) {
			const f32 distance = vec3f_t::dot(p.normal, position) + p.distance;

			if (distance < -sphere_radius)
				return frustum_result_e::outside;

			return frustum_result_e::inside;
		};

		if (perf(fr.left) == frustum_result_e::outside)
			return frustum_result_e::outside;

		if (perf(fr.right) == frustum_result_e::outside)
			return frustum_result_e::outside;

		if (perf(fr.top) == frustum_result_e::outside)
			return frustum_result_e::outside;

		if (perf(fr.bottom) == frustum_result_e::outside)
			return frustum_result_e::outside;

		if (perf(fr.near) == frustum_result_e::outside)
			return frustum_result_e::outside;

		if (perf(fr.far) == frustum_result_e::outside)
			return frustum_result_e::outside;

		return frustum_result_e::inside;
	}

	frustum_result_e frustum_t::test(const frustum_t& fr, const aabb_t& local_box, const mat3x3_t& linear_model, const vec3f_t& position)
	{
		const vec3f_t c_local = (local_box.bounds_min + local_box.bounds_max) * 0.5f;
		const vec3f_t e_local = (local_box.bounds_max - local_box.bounds_min) * 0.5f;

		frustum_result_e agg = frustum_result_e::inside;

		auto acc = [&](const plane_t& pl) {
			const frustum_result_e r = classify_obb_vs_plane(pl, c_local, e_local, linear_model, position);
			if (r == frustum_result_e::outside)
				return frustum_result_e::outside;
			if (r == frustum_result_e::intersects)
				agg = frustum_result_e::intersects;
			return agg;
		};

		if (acc(fr.left) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (acc(fr.right) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (acc(fr.top) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (acc(fr.bottom) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (acc(fr.near) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (acc(fr.far) == frustum_result_e::outside)
			return frustum_result_e::outside;

		return agg;
	}

	frustum_result_e frustum_t::test(const frustum_t& fr, const vec3f_t& center, const vec3f_t& half_axis_x, const vec3f_t& half_axis_y, const vec3f_t& half_axis_z)
	{
		frustum_result_e result		= frustum_result_e::inside;
		const auto		 test_plane = [&](const plane_t& plane) {
			const f32 radius   = math::abs(vec3f_t::dot(plane.normal, half_axis_x)) + math::abs(vec3f_t::dot(plane.normal, half_axis_y)) + math::abs(vec3f_t::dot(plane.normal, half_axis_z));
			const f32 distance = vec3f_t::dot(plane.normal, center) + plane.distance;
			if (distance < -radius)
				return frustum_result_e::outside;
			if (distance <= radius)
				result = frustum_result_e::intersects;
			return result;
		};

		if (test_plane(fr.left) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (test_plane(fr.right) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (test_plane(fr.top) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (test_plane(fr.bottom) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (test_plane(fr.near) == frustum_result_e::outside)
			return frustum_result_e::outside;
		if (test_plane(fr.far) == frustum_result_e::outside)
			return frustum_result_e::outside;

		return result;
	}

	frustum_result_e frustum_t::classify_obb_vs_plane(const plane_t& p, const vec3f_t& c_local, const vec3f_t& e_local, const mat3x3_t& linear_model, const vec3f_t& position)
	{
		// world-space center
		const vec3f_t c_world = linear_model * c_local + position;

		// r = |L^T * n| ? e_local
		const vec3f_t v = linear_model.transposed() * p.normal;
		const f32	  r = vec3f_t::dot(vec3f_t::abs(v), e_local);
		const f32	  s = vec3f_t::dot(p.normal, c_world) + p.distance;

		if (s < -r)
			return frustum_result_e::outside;
		if (s > r)
			return frustum_result_e::inside;
		return frustum_result_e::intersects;
	}

	frustum_t frustum_t::extract(const mat4x4_t& m)
	{
		frustum_t fr = {};
		fr.left		 = plane_t(m[3] + m[0], m[7] + m[4], m[11] + m[8], m[15] + m[12]);
		fr.right	 = plane_t(m[3] - m[0], m[7] - m[4], m[11] - m[8], m[15] - m[12]);
		fr.bottom	 = plane_t(m[3] + m[1], m[7] + m[5], m[11] + m[9], m[15] + m[13]);
		fr.top		 = plane_t(m[3] - m[1], m[7] - m[5], m[11] - m[9], m[15] - m[13]);
		// DirectX/Vulkan clip depth is 0..w, so the z >= 0 plane is row 2.
		// Using row 3 + row 2 here assumes OpenGL's -w..w convention and can
		// reject valid casters near either end of a shadow frustum.
		fr.near = plane_t(m[2], m[6], m[10], m[14]);
		fr.far	= plane_t(m[3] - m[2], m[7] - m[6], m[11] - m[10], m[15] - m[14]);
		fr.left.normalize();
		fr.right.normalize();
		fr.bottom.normalize();
		fr.near.normalize();
		fr.far.normalize();
		fr.top.normalize();
		return fr;
	}
}
