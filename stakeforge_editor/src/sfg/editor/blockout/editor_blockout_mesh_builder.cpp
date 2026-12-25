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

#include "editor/blockout/editor_blockout_mesh_builder.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/memory/bump_allocator.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/mesh_util.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_def.hpp>

#include <algorithm>
#include <cmath>

namespace sfg
{
#define BLOCKOUT_MIN_EXTENT		  0.02f
#define BLOCKOUT_RECIPE_VERSION	  1u
#define BLOCKOUT_CREASE_ANGLE_DEG 50.0f
#define BLOCKOUT_MAX_SLOTS		  16u

	namespace
	{
		enum class extrude_axis_e : u8
		{
			along_x,
			along_y,
			along_z,
		};

		u8 classify_slot(const vec3f_t& normal, const component_blockout_brush_t& brush)
		{
			if (normal.y > 0.5f)
				return brush.material_slot_top;

			if (normal.y < -0.5f)
				return brush.material_slot_bottom;

			return brush.material_slot_side;
		}

		void push_solid_tri(blockout_solid_t& solid, u32 a, u32 b, u32 c, u8 slot)
		{
			if (a == b || b == c || c == a)
				return;

			solid.indices.push_back(a);
			solid.indices.push_back(b);
			solid.indices.push_back(c);
			solid.tri_slots.push_back(slot);
		}

		void push_solid_quad(blockout_solid_t& solid, u32 a, u32 b, u32 c, u32 d, u8 slot)
		{
			push_solid_tri(solid, a, b, c, slot);
			push_solid_tri(solid, a, c, d, slot);
		}

		f32 polygon_signed_area(span_t<const vec2f_t> pts)
		{
			f32 area = 0.0f;

			for (size_t i = 0; i < pts.size; ++i)
			{
				const vec2f_t& p0 = pts.data[i];
				const vec2f_t& p1 = pts.data[(i + 1) % pts.size];
				area += p0.x * p1.y - p1.x * p0.y;
			}

			return area * 0.5f;
		}

		f32 cross_2d(const vec2f_t& a, const vec2f_t& b, const vec2f_t& c)
		{
			return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
		}

		bool point_in_triangle_2d(const vec2f_t& p, const vec2f_t& a, const vec2f_t& b, const vec2f_t& c)
		{
			const f32 c0 = cross_2d(a, b, p);
			const f32 c1 = cross_2d(b, c, p);
			const f32 c2 = cross_2d(c, a, p);
			return c0 >= -1e-6f && c1 >= -1e-6f && c2 >= -1e-6f;
		}

		void triangulate_polygon_2d(span_t<const vec2f_t> ccw_pts, vector_t<u32>& out_tris, vector_t<u32>& remaining)
		{
			out_tris.resize(0);

			if (ccw_pts.size < 3)
				return;

			remaining.resize(0);
			remaining.reserve(ccw_pts.size);

			for (u32 i = 0; i < static_cast<u32>(ccw_pts.size); ++i)
				remaining.push_back(i);

			u32 guard = static_cast<u32>(ccw_pts.size) * static_cast<u32>(ccw_pts.size) + 8;

			while (remaining.size() > 3 && guard-- > 0)
			{
				bool		 ear_found = false;
				const size_t n		   = remaining.size();

				for (size_t i = 0; i < n; ++i)
				{
					const u32	   i_prev = remaining[(i + n - 1) % n];
					const u32	   i_curr = remaining[i];
					const u32	   i_next = remaining[(i + 1) % n];
					const vec2f_t& a	  = ccw_pts.data[i_prev];
					const vec2f_t& b	  = ccw_pts.data[i_curr];
					const vec2f_t& c	  = ccw_pts.data[i_next];

					if (cross_2d(a, b, c) <= 1e-6f)
						continue;

					bool contains_other = false;

					for (size_t j = 0; j < n; ++j)
					{
						const u32 idx = remaining[j];

						if (idx == i_prev || idx == i_curr || idx == i_next)
							continue;

						if (point_in_triangle_2d(ccw_pts.data[idx], a, b, c))
						{
							contains_other = true;
							break;
						}
					}

					if (contains_other)
						continue;

					out_tris.push_back(i_prev);
					out_tris.push_back(i_curr);
					out_tris.push_back(i_next);
					remaining.erase(remaining.begin() + static_cast<ptrdiff_t>(i));
					ear_found = true;
					break;
				}

				if (!ear_found)
				{
					// fallback clip largest positive cross vertex to avoid stalling on near-collinear loops
					size_t best_idx	  = 0;
					f32	   best_cross = -1e30f;

					for (size_t i = 0; i < n; ++i)
					{
						const u32 i_prev = remaining[(i + n - 1) % n];
						const u32 i_curr = remaining[i];
						const u32 i_next = remaining[(i + 1) % n];
						const f32 cr	 = cross_2d(ccw_pts.data[i_prev], ccw_pts.data[i_curr], ccw_pts.data[i_next]);

						if (cr > best_cross)
						{
							best_cross = cr;
							best_idx   = i;
						}
					}

					const u32 i_prev = remaining[(best_idx + n - 1) % n];
					const u32 i_curr = remaining[best_idx];
					const u32 i_next = remaining[(best_idx + 1) % n];

					if (best_cross > 1e-7f)
					{
						out_tris.push_back(i_prev);
						out_tris.push_back(i_curr);
						out_tris.push_back(i_next);
					}

					remaining.erase(remaining.begin() + static_cast<ptrdiff_t>(best_idx));
				}
			}

			if (remaining.size() == 3)
			{
				out_tris.push_back(remaining[0]);
				out_tris.push_back(remaining[1]);
				out_tris.push_back(remaining[2]);
			}
		}

		vec3f_t map_extrude_point(const vec2f_t& p, f32 depth, extrude_axis_e axis)
		{
			if (axis == extrude_axis_e::along_x)
				return {depth, p.y, p.x};

			if (axis == extrude_axis_e::along_y)
				return {p.x, depth, p.y};

			return {p.x, p.y, depth};
		}

		bool extrude_2d_polygon(vector_t<vec2f_t>& pts, f32 min_depth, f32 max_depth, extrude_axis_e axis, const component_blockout_brush_t& brush, blockout_solid_t& out_solid)
		{
			if (pts.size() < 3)
				return false;

			size_t	count	 = 0;
			vec2f_t previous = pts.back();

			for (const vec2f_t& point : pts)
			{
				if ((point - previous).magnitude_sqr() > 1e-8f)
					pts[count++] = point;

				previous = point;
			}

			pts.resize(count);

			if (pts.size() < 3)
				return false;

			const f32 area = polygon_signed_area({.data = pts.data(), .size = pts.size()});

			if (std::fabs(area) < 1e-6f)
				return false;

			if (area < 0.0f)
				std::reverse(pts.begin(), pts.end());

			vector_t<u32>& cap_tris = out_solid.cap_tris;
			cap_tris.reserve((pts.size() - 2) * 3);
			triangulate_polygon_2d({.data = pts.data(), .size = pts.size()}, cap_tris, out_solid.remaining);

			if (cap_tris.empty())
				return false;

			// determine basis handedness so cap and side normals always point strictly outward
			const vec3f_t p_o	  = map_extrude_point({0.0f, 0.0f}, min_depth, axis);
			const vec3f_t p_u	  = map_extrude_point({1.0f, 0.0f}, min_depth, axis) - p_o;
			const vec3f_t p_v	  = map_extrude_point({0.0f, 1.0f}, min_depth, axis) - p_o;
			const vec3f_t p_d	  = map_extrude_point({0.0f, 0.0f}, max_depth, axis) - p_o;
			const bool	  rh_caps = vec3f_t::dot(vec3f_t::cross(p_u, p_v), p_d) > 0.0f;

			const u32 n		   = static_cast<u32>(pts.size());
			const u32 base_min = static_cast<u32>(out_solid.positions.size());
			const u32 base_max = base_min + n;
			out_solid.positions.reserve(out_solid.positions.size() + n * 2);
			out_solid.indices.reserve(out_solid.indices.size() + cap_tris.size() * 2 + n * 6);
			out_solid.tri_slots.reserve(out_solid.tri_slots.size() + (cap_tris.size() / 3) * 2 + n * 2);

			for (u32 i = 0; i < n; ++i)
				out_solid.positions.push_back(map_extrude_point(pts[i], min_depth, axis));

			for (u32 i = 0; i < n; ++i)
				out_solid.positions.push_back(map_extrude_point(pts[i], max_depth, axis));

			const vec3f_t min_cap_normal = (p_d.normalized()) * -1.0f;
			const vec3f_t max_cap_normal = p_d.normalized();
			const u8	  min_cap_slot	 = classify_slot(min_cap_normal, brush);
			const u8	  max_cap_slot	 = classify_slot(max_cap_normal, brush);

			for (size_t t = 0; t + 2 < cap_tris.size(); t += 3)
			{
				const u32 a = cap_tris[t];
				const u32 b = cap_tris[t + 1];
				const u32 c = cap_tris[t + 2];

				if (rh_caps)
				{
					push_solid_tri(out_solid, base_min + a, base_min + c, base_min + b, min_cap_slot);
					push_solid_tri(out_solid, base_max + a, base_max + b, base_max + c, max_cap_slot);
				}
				else
				{
					push_solid_tri(out_solid, base_min + a, base_min + b, base_min + c, min_cap_slot);
					push_solid_tri(out_solid, base_max + a, base_max + c, base_max + b, max_cap_slot);
				}
			}

			for (u32 i = 0; i < n; ++i)
			{
				const u32	  next = (i + 1) % n;
				const u32	  a0   = base_min + i;
				const u32	  b0   = base_min + next;
				const u32	  b1   = base_max + next;
				const u32	  a1   = base_max + i;
				const vec3f_t e1   = out_solid.positions[b0] - out_solid.positions[a0];
				const vec3f_t e2   = out_solid.positions[a1] - out_solid.positions[a0];
				const vec3f_t fn   = (rh_caps ? vec3f_t::cross(e1, e2) : vec3f_t::cross(e2, e1)).normalized();
				const u8	  slot = classify_slot(fn, brush);

				if (rh_caps)
					push_solid_quad(out_solid, a0, b0, b1, a1, slot);
				else
					push_solid_quad(out_solid, a0, a1, b1, b0, slot);
			}

			return true;
		}

		bool build_box_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid)
		{
			const f32 hx = math::max(brush.size.x, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hy = math::max(brush.size.y, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hz = math::max(brush.size.z, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 b	 = math::clamp(brush.bevel_size, 0.0f, math::min(hx, math::min(hy, hz)) * 0.45f);

			const u32 triangle_count = b <= 1e-4f ? 12 : 44;
			out_solid.indices.reserve(triangle_count * 3);
			out_solid.tri_slots.reserve(triangle_count);

			if (b <= 1e-4f)
			{
				out_solid.positions = {
					{-hx, -hy, -hz},
					{+hx, -hy, -hz},
					{+hx, +hy, -hz},
					{-hx, +hy, -hz},
					{-hx, -hy, +hz},
					{+hx, -hy, +hz},
					{+hx, +hy, +hz},
					{-hx, +hy, +hz},
				};

				const u8 top_slot  = brush.material_slot_top;
				const u8 side_slot = brush.material_slot_side;
				const u8 bot_slot  = brush.material_slot_bottom;

				push_solid_quad(out_solid, 4, 5, 6, 7, side_slot);
				push_solid_quad(out_solid, 1, 0, 3, 2, side_slot);
				push_solid_quad(out_solid, 5, 1, 2, 6, side_slot);
				push_solid_quad(out_solid, 0, 4, 7, 3, side_slot);
				push_solid_quad(out_solid, 7, 6, 2, 3, top_slot);
				push_solid_quad(out_solid, 0, 1, 5, 4, bot_slot);
				return true;
			}

			// 24-vertex chamfered box: 3 vertices per octant (on X, Y, Z faces)
			out_solid.positions.resize(24);

			auto octant_base = [](int ox, int oy, int oz) -> u32 { return static_cast<u32>((ox > 0 ? 1 : 0) | (oy > 0 ? 2 : 0) | (oz > 0 ? 4 : 0)) * 3u; };

			for (int ox = -1; ox <= 1; ox += 2)
			{
				for (int oy = -1; oy <= 1; oy += 2)
				{
					for (int oz = -1; oz <= 1; oz += 2)
					{
						const u32 base = octant_base(ox, oy, oz);
						const f32 sx   = static_cast<f32>(ox);
						const f32 sy   = static_cast<f32>(oy);
						const f32 sz   = static_cast<f32>(oz);

						out_solid.positions[base + 0] = {sx * hx, sy * (hy - b), sz * (hz - b)};
						out_solid.positions[base + 1] = {sx * (hx - b), sy * hy, sz * (hz - b)};
						out_solid.positions[base + 2] = {sx * (hx - b), sy * (hy - b), sz * hz};
					}
				}
			}

			const u8 top_slot  = brush.material_slot_top;
			const u8 side_slot = brush.material_slot_side;
			const u8 bot_slot  = brush.material_slot_bottom;

			// 6 main faces
			push_solid_quad(out_solid, octant_base(-1, -1, +1) + 2, octant_base(+1, -1, +1) + 2, octant_base(+1, +1, +1) + 2, octant_base(-1, +1, +1) + 2, side_slot);
			push_solid_quad(out_solid, octant_base(+1, -1, -1) + 2, octant_base(-1, -1, -1) + 2, octant_base(-1, +1, -1) + 2, octant_base(+1, +1, -1) + 2, side_slot);
			push_solid_quad(out_solid, octant_base(+1, -1, +1) + 0, octant_base(+1, -1, -1) + 0, octant_base(+1, +1, -1) + 0, octant_base(+1, +1, +1) + 0, side_slot);
			push_solid_quad(out_solid, octant_base(-1, -1, -1) + 0, octant_base(-1, -1, +1) + 0, octant_base(-1, +1, +1) + 0, octant_base(-1, +1, -1) + 0, side_slot);
			push_solid_quad(out_solid, octant_base(-1, +1, +1) + 1, octant_base(+1, +1, +1) + 1, octant_base(+1, +1, -1) + 1, octant_base(-1, +1, -1) + 1, top_slot);
			push_solid_quad(out_solid, octant_base(-1, -1, -1) + 1, octant_base(+1, -1, -1) + 1, octant_base(+1, -1, +1) + 1, octant_base(-1, -1, +1) + 1, bot_slot);

			// 12 edge chamfers
			// 4 edges along X (connect Y face +1 and Z face +2)
			push_solid_quad(out_solid, octant_base(-1, +1, +1) + 2, octant_base(+1, +1, +1) + 2, octant_base(+1, +1, +1) + 1, octant_base(-1, +1, +1) + 1, top_slot);
			push_solid_quad(out_solid, octant_base(+1, +1, -1) + 2, octant_base(-1, +1, -1) + 2, octant_base(-1, +1, -1) + 1, octant_base(+1, +1, -1) + 1, top_slot);
			push_solid_quad(out_solid, octant_base(-1, -1, +1) + 1, octant_base(+1, -1, +1) + 1, octant_base(+1, -1, +1) + 2, octant_base(-1, -1, +1) + 2, bot_slot);
			push_solid_quad(out_solid, octant_base(+1, -1, -1) + 1, octant_base(-1, -1, -1) + 1, octant_base(-1, -1, -1) + 2, octant_base(+1, -1, -1) + 2, bot_slot);

			// 4 edges along Y (connect X face +0 and Z face +2)
			push_solid_quad(out_solid, octant_base(+1, -1, +1) + 2, octant_base(+1, -1, +1) + 0, octant_base(+1, +1, +1) + 0, octant_base(+1, +1, +1) + 2, side_slot);
			push_solid_quad(out_solid, octant_base(-1, -1, +1) + 0, octant_base(-1, -1, +1) + 2, octant_base(-1, +1, +1) + 2, octant_base(-1, +1, +1) + 0, side_slot);
			push_solid_quad(out_solid, octant_base(+1, -1, -1) + 0, octant_base(+1, -1, -1) + 2, octant_base(+1, +1, -1) + 2, octant_base(+1, +1, -1) + 0, side_slot);
			push_solid_quad(out_solid, octant_base(-1, -1, -1) + 2, octant_base(-1, -1, -1) + 0, octant_base(-1, +1, -1) + 0, octant_base(-1, +1, -1) + 2, side_slot);

			// 4 edges along Z (connect X face +0 and Y face +1)
			push_solid_quad(out_solid, octant_base(+1, +1, +1) + 0, octant_base(+1, +1, -1) + 0, octant_base(+1, +1, -1) + 1, octant_base(+1, +1, +1) + 1, top_slot);
			push_solid_quad(out_solid, octant_base(-1, +1, -1) + 0, octant_base(-1, +1, +1) + 0, octant_base(-1, +1, +1) + 1, octant_base(-1, +1, -1) + 1, top_slot);
			push_solid_quad(out_solid, octant_base(+1, -1, -1) + 0, octant_base(+1, -1, +1) + 0, octant_base(+1, -1, +1) + 1, octant_base(+1, -1, -1) + 1, bot_slot);
			push_solid_quad(out_solid, octant_base(-1, -1, +1) + 0, octant_base(-1, -1, -1) + 0, octant_base(-1, -1, -1) + 1, octant_base(-1, -1, +1) + 1, bot_slot);

			// 8 corner triangles
			for (int ox = -1; ox <= 1; ox += 2)
			{
				for (int oy = -1; oy <= 1; oy += 2)
				{
					for (int oz = -1; oz <= 1; oz += 2)
					{
						const u32 base = octant_base(ox, oy, oz);
						const u8  slot = oy > 0 ? top_slot : bot_slot;

						if (ox * oy * oz > 0)
							push_solid_tri(out_solid, base + 0, base + 1, base + 2, slot);
						else
							push_solid_tri(out_solid, base + 0, base + 2, base + 1, slot);
					}
				}
			}

			return true;
		}

		bool build_ramp_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid)
		{
			const f32 hx	= math::max(brush.size.x, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hy	= math::max(brush.size.y, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hz	= math::max(brush.size.z, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 curve = math::clamp(brush.curve, -1.0f, 1.0f);
			const u16 segs	= std::fabs(curve) > 1e-4f ? static_cast<u16>(math::clamp<u16>(brush.segments, 2, 96)) : 1;

			// 2D profile in (z, y) plane extruded along X
			const vec2f_t p0{hz, -hy};
			const vec2f_t p2{-hz, hy};
			const vec2f_t corner = curve < 0.0f ? vec2f_t{-hz, -hy} : vec2f_t{hz, hy};
			const vec2f_t p1	 = corner * (std::fabs(curve) * 0.92f);

			vector_t<vec2f_t>& profile = out_solid.profile;
			profile.resize(0);
			profile.reserve(static_cast<size_t>(segs) + 3);
			profile.push_back({-hz, -hy});

			for (u16 i = 0; i <= segs; ++i)
			{
				const f32	  t	  = static_cast<f32>(i) / static_cast<f32>(segs);
				const f32	  omt = 1.0f - t;
				const vec2f_t pt  = p0 * (omt * omt) + p1 * (2.0f * omt * t) + p2 * (t * t);
				profile.push_back(pt);
			}

			return extrude_2d_polygon(profile, -hx, hx, extrude_axis_e::along_x, brush, out_solid);
		}

		bool build_stairs_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid, bool smooth_collision)
		{
			const f32 hx	= math::max(brush.size.x, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hy	= math::max(brush.size.y, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hz	= math::max(brush.size.z, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const u16 steps = math::clamp<u16>(brush.step_count, 1, 128);

			if (smooth_collision)
			{
				vector_t<vec2f_t>& profile = out_solid.profile;
				profile.resize(0);

				if (brush.stair_style == blockout_stair_style_e::floating)
				{
					const f32 slab = math::clamp(brush.stair_slab_thickness, 0.05f, hy * 2.0f);
					profile.push_back({hz, -hy});
					profile.push_back({hz, -hy + math::min(slab, hy * 2.0f)});
					profile.push_back({-hz, hy});
					profile.push_back({-hz, math::max(-hy, hy - slab)});
				}
				else
				{
					profile.push_back({-hz, -hy});
					profile.push_back({hz, -hy});
					profile.push_back({-hz, hy});
				}

				return extrude_2d_polygon(profile, -hx, hx, extrude_axis_e::along_x, brush, out_solid);
			}

			const f32		   step_y  = (hy * 2.0f) / static_cast<f32>(steps);
			const f32		   step_z  = (hz * 2.0f) / static_cast<f32>(steps);
			vector_t<vec2f_t>& profile = out_solid.profile;
			profile.resize(0);
			profile.reserve(static_cast<size_t>(steps) * 2 + 4);

			if (brush.stair_style == blockout_stair_style_e::floating)
			{
				const f32 slab = math::clamp(brush.stair_slab_thickness, 0.05f, hy * 2.0f);
				profile.push_back({hz, -hy});

				for (u16 i = 0; i < steps; ++i)
				{
					const f32 z0 = hz - step_z * static_cast<f32>(i);
					const f32 z1 = hz - step_z * static_cast<f32>(i + 1);
					const f32 y1 = -hy + step_y * static_cast<f32>(i + 1);
					profile.push_back({z0, y1});
					profile.push_back({z1, y1});
				}

				const f32 back_under_y = math::max(-hy, hy - slab);
				profile.push_back({-hz, back_under_y});

				if (back_under_y > -hy + 1e-4f)
				{
					const f32 front_under_z = math::clamp(hz - step_z, -hz, hz);
					profile.push_back({front_under_z, -hy});
				}
			}
			else
			{
				profile.push_back({-hz, -hy});
				profile.push_back({hz, -hy});

				for (u16 i = 0; i < steps; ++i)
				{
					const f32 z0 = hz - step_z * static_cast<f32>(i);
					const f32 z1 = hz - step_z * static_cast<f32>(i + 1);
					const f32 y1 = -hy + step_y * static_cast<f32>(i + 1);
					profile.push_back({z0, y1});
					profile.push_back({z1, y1});
				}
			}

			return extrude_2d_polygon(profile, -hx, hx, extrude_axis_e::along_x, brush, out_solid);
		}

		bool build_arch_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid)
		{
			const f32 hx   = math::max(brush.size.x, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hy   = math::max(brush.size.y, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hz   = math::max(brush.size.z, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const u16 segs = math::clamp<u16>(brush.segments, 4, 64);

			// 2D profile in (x, y) plane extruded along Z
			vector_t<vec2f_t>& profile = out_solid.profile;
			profile.resize(0);

			if (brush.arch_mode == blockout_arch_mode_e::solid_plug)
			{
				const f32 spring_y = -hy + (hy * 2.0f) * math::clamp(brush.arch_height, 0.1f, 0.9f);
				const f32 arch_ry  = math::max(hy - spring_y, 0.01f);

				profile.reserve(static_cast<size_t>(segs) + 4);
				profile.push_back({-hx, -hy});
				profile.push_back({hx, -hy});

				for (u16 i = 0; i <= segs; ++i)
				{
					const f32 theta = (static_cast<f32>(i) / static_cast<f32>(segs)) * MATH_PI;
					profile.push_back({math::cos(theta) * hx, spring_y + math::sin(theta) * arch_ry});
				}
			}
			else
			{
				const f32 wall_t   = math::clamp(brush.arch_wall_thickness, 0.05f, math::min(hx * 0.85f, hy * 1.4f));
				const f32 open_hx  = math::max(hx - wall_t, 0.02f);
				const f32 open_top = math::max(hy - wall_t, -hy + 0.05f);
				const f32 spring_y = -hy + (open_top + hy) * math::clamp(brush.arch_height, 0.1f, 0.9f);
				const f32 arch_ry  = math::max(open_top - spring_y, 0.01f);

				profile.reserve(static_cast<size_t>(segs) + 8);
				profile.push_back({-hx, -hy});
				profile.push_back({-open_hx, -hy});

				// trace opening arch from left spring to right spring
				for (u16 i = 0; i <= segs; ++i)
				{
					const f32 theta = MATH_PI - (static_cast<f32>(i) / static_cast<f32>(segs)) * MATH_PI;
					profile.push_back({math::cos(theta) * open_hx, spring_y + math::sin(theta) * arch_ry});
				}

				profile.push_back({open_hx, -hy});
				profile.push_back({hx, -hy});
				profile.push_back({hx, hy});
				profile.push_back({-hx, hy});
			}

			return extrude_2d_polygon(profile, -hz, hz, extrude_axis_e::along_z, brush, out_solid);
		}

		bool build_cylinder_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid)
		{
			const f32  rx		  = math::max(brush.size.x, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32  hy		  = math::max(brush.size.y, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32  rz		  = math::max(brush.size.z, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32  max_inner  = math::min(rx, rz) * 0.94f;
			const f32  inner_r	  = math::clamp(brush.inner_radius, 0.0f, max_inner);
			const bool is_hollow  = inner_r > 1e-4f;
			const f32  sweep_deg  = math::clamp(brush.sweep_degrees, 15.0f, 360.0f);
			const bool is_full	  = sweep_deg >= 359.5f;
			const f32  sweep_rad  = sweep_deg * DEG_2_RAD;
			const u16  segs		  = math::clamp<u16>(brush.segments, 3, 96);
			const f32  bowl_curve = math::clamp(brush.bowl_curve, -1.0f, 1.0f);
			const u16  v_rings	  = std::fabs(bowl_curve) > 1e-4f ? static_cast<u16>(math::clamp<u16>(segs / 2, 4, 32)) : 1;
			const u32  ring_verts = is_full ? segs : static_cast<u32>(segs) + 1;
			const u8   top_slot	  = brush.material_slot_top;
			const u8   side_slot  = brush.material_slot_side;
			const u8   bot_slot	  = brush.material_slot_bottom;

			const u32 wall_count	 = is_hollow ? 2 : 1;
			const u32 cap_vertices	 = is_hollow ? 0 : (is_full ? 2 : v_rings + 1);
			const u32 triangle_count = 2 * segs * v_rings * wall_count + (is_hollow ? 4 : 2) * segs + (is_full ? 0 : 4 * v_rings);
			out_solid.positions.reserve(wall_count * (v_rings + 1) * ring_verts + cap_vertices);
			out_solid.indices.reserve(triangle_count * 3);
			out_solid.tri_slots.reserve(triangle_count);

			auto eval_bowl_scale = [bowl_curve](f32 v) -> f32 {
				if (std::fabs(bowl_curve) <= 1e-4f)
					return 1.0f;

				// quadratic profile flaring radius from base (v=0) to top (v=1)
				const f32 bulge = 1.0f + bowl_curve * 0.45f * (1.0f - (1.0f - v) * (1.0f - v));
				return math::max(bulge, 0.15f);
			};

			// emit outer rings
			const u32 outer_base = static_cast<u32>(out_solid.positions.size());

			for (u16 r = 0; r <= v_rings; ++r)
			{
				const f32 v		= static_cast<f32>(r) / static_cast<f32>(v_rings);
				const f32 py	= -hy + v * (hy * 2.0f);
				const f32 scale = is_hollow ? 1.0f : eval_bowl_scale(v);

				for (u32 i = 0; i < ring_verts; ++i)
				{
					const f32 theta = (static_cast<f32>(i) / static_cast<f32>(segs)) * sweep_rad;
					out_solid.positions.push_back({math::cos(theta) * rx * scale, py, math::sin(theta) * rz * scale});
				}
			}

			// outer cylindrical side faces (outward normal = +radial)
			for (u16 r = 0; r < v_rings; ++r)
			{
				const u32 row0 = outer_base + static_cast<u32>(r) * ring_verts;
				const u32 row1 = outer_base + static_cast<u32>(r + 1) * ring_verts;

				for (u16 i = 0; i < segs; ++i)
				{
					const u32 i_next = is_full ? ((i + 1) % segs) : (i + 1);
					push_solid_quad(out_solid, row0 + i, row1 + i, row1 + i_next, row0 + i_next, side_slot);
				}
			}

			if (!is_hollow)
			{
				const u32 bot_center = static_cast<u32>(out_solid.positions.size());
				out_solid.positions.push_back({0.0f, -hy, 0.0f});
				const u32 top_center = static_cast<u32>(out_solid.positions.size());
				out_solid.positions.push_back({0.0f, hy, 0.0f});

				const u32 bot_ring = outer_base;
				const u32 top_ring = outer_base + static_cast<u32>(v_rings) * ring_verts;

				for (u16 i = 0; i < segs; ++i)
				{
					const u32 i_next = is_full ? ((i + 1) % segs) : (i + 1);
					push_solid_tri(out_solid, bot_center, bot_ring + i, bot_ring + i_next, bot_slot);
					push_solid_tri(out_solid, top_center, top_ring + i_next, top_ring + i, top_slot);
				}

				if (!is_full)
				{
					// start cap (theta = 0) and end cap (theta = sweep_rad) with shared ring vertices
					if (v_rings == 1)
					{
						push_solid_quad(out_solid, bot_center, top_center, top_ring + 0, bot_ring + 0, side_slot);
						push_solid_quad(out_solid, bot_center, bot_ring + segs, top_ring + segs, top_center, side_slot);
					}
					else
					{
						const u32 axis_base = static_cast<u32>(out_solid.positions.size());

						for (u16 r = 1; r < v_rings; ++r)
						{
							const f32 v = static_cast<f32>(r) / static_cast<f32>(v_rings);
							out_solid.positions.push_back({0.0f, -hy + v * (hy * 2.0f), 0.0f});
						}

						auto axis_vert = [&](u16 r) -> u32 {
							if (r == 0)
								return bot_center;

							if (r == v_rings)
								return top_center;

							return axis_base + static_cast<u32>(r - 1);
						};

						for (u16 r = 0; r < v_rings; ++r)
						{
							const u32 c0 = axis_vert(r);
							const u32 c1 = axis_vert(r + 1);
							const u32 o0 = outer_base + static_cast<u32>(r) * ring_verts;
							const u32 o1 = outer_base + static_cast<u32>(r + 1) * ring_verts;
							push_solid_quad(out_solid, c0, c1, o1 + 0, o0 + 0, side_slot);
							push_solid_quad(out_solid, c0, o0 + segs, o1 + segs, c1, side_slot);
						}
					}
				}

				return true;
			}

			// hollow cylinder / bowl arc: emit inner wall rings
			const u32 inner_base = static_cast<u32>(out_solid.positions.size());
			const f32 irx_ratio	 = inner_r / rx;
			const f32 irz_ratio	 = inner_r / rz;

			for (u16 r = 0; r <= v_rings; ++r)
			{
				const f32 v	 = static_cast<f32>(r) / static_cast<f32>(v_rings);
				const f32 py = -hy + v * (hy * 2.0f);

				// when bowl_curve != 0, curve the inner face smoothly between inner_r and outer_r
				f32 mix_scale = 1.0f;

				if (std::fabs(bowl_curve) > 1e-4f)
				{
					const f32 curve_t = bowl_curve < 0.0f ? (1.0f - (1.0f - v) * (1.0f - v)) : (v * v);
					mix_scale		  = math::clamp(1.0f + std::fabs(bowl_curve) * 0.65f * (curve_t - 0.5f), 0.2f, 0.96f / math::max(irx_ratio, irz_ratio));
				}

				const f32 cur_irx = math::min(inner_r * mix_scale, rx * 0.96f);
				const f32 cur_irz = math::min(inner_r * mix_scale, rz * 0.96f);

				for (u32 i = 0; i < ring_verts; ++i)
				{
					const f32 theta = (static_cast<f32>(i) / static_cast<f32>(segs)) * sweep_rad;
					out_solid.positions.push_back({math::cos(theta) * cur_irx, py, math::sin(theta) * cur_irz});
				}
			}

			// inner cylindrical side faces (inward normal = -radial)
			for (u16 r = 0; r < v_rings; ++r)
			{
				const u32 row0 = inner_base + static_cast<u32>(r) * ring_verts;
				const u32 row1 = inner_base + static_cast<u32>(r + 1) * ring_verts;

				for (u16 i = 0; i < segs; ++i)
				{
					const u32 i_next = is_full ? ((i + 1) % segs) : (i + 1);
					push_solid_quad(out_solid, row0 + i, row0 + i_next, row1 + i_next, row1 + i, side_slot);
				}
			}

			// top & bottom annulus caps
			const u32 out_bot = outer_base;
			const u32 out_top = outer_base + static_cast<u32>(v_rings) * ring_verts;
			const u32 in_bot  = inner_base;
			const u32 in_top  = inner_base + static_cast<u32>(v_rings) * ring_verts;

			for (u16 i = 0; i < segs; ++i)
			{
				const u32 i_next = is_full ? ((i + 1) % segs) : (i + 1);
				push_solid_quad(out_solid, in_bot + i, out_bot + i, out_bot + i_next, in_bot + i_next, bot_slot);
				push_solid_quad(out_solid, out_top + i, in_top + i, in_top + i_next, out_top + i_next, top_slot);
			}

			// radial end-wall caps for partial sweep arcs
			if (!is_full)
			{
				for (u16 r = 0; r < v_rings; ++r)
				{
					const u32 o0 = outer_base + static_cast<u32>(r) * ring_verts;
					const u32 o1 = outer_base + static_cast<u32>(r + 1) * ring_verts;
					const u32 i0 = inner_base + static_cast<u32>(r) * ring_verts;
					const u32 i1 = inner_base + static_cast<u32>(r + 1) * ring_verts;
					push_solid_quad(out_solid, i0 + 0, i1 + 0, o1 + 0, o0 + 0, side_slot);
					push_solid_quad(out_solid, i0 + segs, o0 + segs, o1 + segs, i1 + segs, side_slot);
				}
			}

			return true;
		}

		bool build_poly_extrude_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid)
		{
			vector_t<vec2f_t>& expanded = out_solid.profile;
			editor_blockout_mesh_builder_t::build_expanded_poly_points(brush, expanded);

			if (expanded.size() < 3)
				return false;

			const f32 hy = math::max(brush.size.y, BLOCKOUT_MIN_EXTENT) * 0.5f;
			return extrude_2d_polygon(expanded, -hy, hy, extrude_axis_e::along_y, brush, out_solid);
		}

		vec2f_t project_box_uv(const vec3f_t& pos, const vec3f_t& face_normal, const blockout_uv_params_t& params)
		{
			const vec3f_t sample_pos = params.uv_mode == blockout_uv_mode_e::world_box ? (params.world_matrix * pos) : pos;
			vec3f_t		  n			 = face_normal;

			if (params.uv_mode == blockout_uv_mode_e::world_box)
			{
				const mat3x3_t lin = params.world_matrix.to_linear3x3();
				n				   = vec3f_t(lin.m[0] * face_normal.x + lin.m[3] * face_normal.y + lin.m[6] * face_normal.z,
											 lin.m[1] * face_normal.x + lin.m[4] * face_normal.y + lin.m[7] * face_normal.z,
											 lin.m[2] * face_normal.x + lin.m[5] * face_normal.y + lin.m[8] * face_normal.z)
										 .normalized();
			}

			const f32 ax = std::fabs(n.x);
			const f32 ay = std::fabs(n.y);
			const f32 az = std::fabs(n.z);
			vec2f_t	  uv = vec2f_t::zero;

			if (ay >= ax && ay >= az)
				uv = {sample_pos.x, sample_pos.z};
			else if (ax >= ay && ax >= az)
				uv = {sample_pos.z, -sample_pos.y};
			else
				uv = {sample_pos.x, -sample_pos.y};

			if (std::fabs(params.uv_rotation) > 1e-4f)
			{
				const f32 rad = params.uv_rotation * DEG_2_RAD;
				const f32 cs  = math::cos(rad);
				const f32 sn  = math::sin(rad);
				uv			  = {uv.x * cs - uv.y * sn, uv.x * sn + uv.y * cs};
			}

			return {uv.x * params.uv_scale.x + params.uv_offset.x, uv.y * params.uv_scale.y + params.uv_offset.y};
		}

		i32 quantize_f32(f32 value, f32 scale = 10000.0f)
		{
			return static_cast<i32>(std::llround(static_cast<double>(value) * static_cast<double>(scale)));
		}

		u64 hash_mat4x3(u64 seed, const mat4x3_t& mat)
		{
			for (int i = 0; i < 12; ++i)
				seed = hashing_t::hash_u64_combine(seed, quantize_f32(mat.m[i]));

			return seed;
		}
	}

	void editor_blockout_mesh_builder_t::ensure_default_poly_points(component_blockout_brush_t& brush)
	{
		if (brush.poly_points.size() >= 3)
			return;

		const f32 hx = math::max(brush.size.x, BLOCKOUT_MIN_EXTENT) * 0.5f;
		const f32 hz = math::max(brush.size.z, BLOCKOUT_MIN_EXTENT) * 0.5f;

		brush.poly_points.resize(0);
		brush.poly_points.push_back({.position = {-hx, -hz}, .fillet_radius = 0.0f});
		brush.poly_points.push_back({.position = {hx, -hz}, .fillet_radius = 0.0f});
		brush.poly_points.push_back({.position = {hx, hz}, .fillet_radius = 0.0f});
		brush.poly_points.push_back({.position = {-hx, hz}, .fillet_radius = 0.0f});
	}

	void editor_blockout_mesh_builder_t::build_expanded_poly_points(const component_blockout_brush_t& brush, vector_t<vec2f_t>& out_points)
	{
		out_points.resize(0);

		const u32 count = static_cast<u32>(brush.poly_points.size());

		if (count < 3)
		{
			const f32 hx = math::max(brush.size.x, BLOCKOUT_MIN_EXTENT) * 0.5f;
			const f32 hz = math::max(brush.size.z, BLOCKOUT_MIN_EXTENT) * 0.5f;
			out_points.push_back({-hx, -hz});
			out_points.push_back({hx, -hz});
			out_points.push_back({hx, hz});
			out_points.push_back({-hx, hz});
			return;
		}

		const u16 arc_segs = math::clamp<u16>(brush.segments, 2, 32);
		out_points.reserve(static_cast<size_t>(count) * (static_cast<size_t>(arc_segs) + 1));

		for (u32 i = 0; i < count; ++i)
		{
			const blockout_poly_point_t& p_prev = brush.poly_points[(i + count - 1) % count];
			const blockout_poly_point_t& p_curr = brush.poly_points[i];
			const blockout_poly_point_t& p_next = brush.poly_points[(i + 1) % count];

			if (p_curr.fillet_radius <= 1e-4f)
			{
				out_points.push_back(p_curr.position);
				continue;
			}

			const vec2f_t to_prev  = p_prev.position - p_curr.position;
			const vec2f_t to_next  = p_next.position - p_curr.position;
			const f32	  len_prev = to_prev.magnitude();
			const f32	  len_next = to_next.magnitude();

			if (len_prev < 1e-4f || len_next < 1e-4f)
			{
				out_points.push_back(p_curr.position);
				continue;
			}

			const vec2f_t d_prev   = to_prev / len_prev;
			const vec2f_t d_next   = to_next / len_next;
			const f32	  dot_val  = math::clamp(d_prev.x * d_next.x + d_prev.y * d_next.y, -0.9999f, 0.9999f);
			const f32	  angle	   = std::acos(dot_val);
			const f32	  half_ang = angle * 0.5f;
			const f32	  tan_half = std::tan(half_ang);

			if (tan_half < 1e-4f || angle > MATH_PI - 1e-3f)
			{
				out_points.push_back(p_curr.position);
				continue;
			}

			const f32 max_tangent = math::min(len_prev, len_next) * 0.45f;
			const f32 tangent_len = math::min(p_curr.fillet_radius / tan_half, max_tangent);
			const f32 radius	  = tangent_len * tan_half;

			if (radius < 1e-4f)
			{
				out_points.push_back(p_curr.position);
				continue;
			}

			const vec2f_t t0		= p_curr.position + d_prev * tangent_len;
			const vec2f_t t1		= p_curr.position + d_next * tangent_len;
			const vec2f_t bisector	= (d_prev + d_next).normalized();
			const f32	  center_d	= radius / math::max(std::sin(half_ang), 1e-4f);
			const vec2f_t center	= p_curr.position + bisector * center_d;
			const vec2f_t r0		= t0 - center;
			const vec2f_t r1		= t1 - center;
			const f32	  a0		= std::atan2(r0.y, r0.x);
			f32			  delta_ang = std::atan2(r1.y, r1.x) - a0;

			while (delta_ang > MATH_PI)
				delta_ang -= MATH_TWO_PI;

			while (delta_ang < -MATH_PI)
				delta_ang += MATH_TWO_PI;

			for (u16 s = 0; s <= arc_segs; ++s)
			{
				const f32 ang = a0 + delta_ang * (static_cast<f32>(s) / static_cast<f32>(arc_segs));
				out_points.push_back({center.x + math::cos(ang) * radius, center.y + math::sin(ang) * radius});
			}
		}
	}

	bool editor_blockout_mesh_builder_t::build_defs(const component_blockout_brush_t& brush, const mat4x3_t& world_matrix, const char* name, bool optimize_mesh, blockout_solid_t& scratch, mesh_def_t* mesh, physics_collision_mesh_def_t* collision)
	{
		const bool smooth = brush.shape == blockout_shape_e::stairs && brush.smooth_stair_collision;

		if (mesh != nullptr)
		{
			const blockout_uv_params_t uv_params{
				.world_matrix = world_matrix,
				.uv_scale	  = brush.uv_scale,
				.uv_offset	  = brush.uv_offset,
				.uv_rotation  = brush.uv_rotation,
				.uv_mode	  = brush.uv_mode,
			};

			if (!build_brush_solid(brush, scratch) || !build_mesh_def_from_solid(scratch, uv_params, name, optimize_mesh, *mesh))
				return false;
		}

		if (collision == nullptr)
			return true;

		if ((mesh == nullptr || smooth) && !build_brush_solid(brush, scratch, smooth))
			return false;

		return build_collision_def_from_solid(scratch, *collision);
	}

	bool editor_blockout_mesh_builder_t::build_brush_solid(const component_blockout_brush_t& brush, blockout_solid_t& out_solid, bool smooth_stair_collision)
	{
		out_solid.positions.resize(0);
		out_solid.indices.resize(0);
		out_solid.tri_slots.resize(0);

		switch (brush.shape)
		{
		case blockout_shape_e::box:
			return build_box_solid(brush, out_solid);
		case blockout_shape_e::ramp:
			return build_ramp_solid(brush, out_solid);
		case blockout_shape_e::stairs:
			return build_stairs_solid(brush, out_solid, smooth_stair_collision);
		case blockout_shape_e::cylinder:
			return build_cylinder_solid(brush, out_solid);
		case blockout_shape_e::arch:
			return build_arch_solid(brush, out_solid);
		case blockout_shape_e::poly_extrude:
			return build_poly_extrude_solid(brush, out_solid);
		default:
			return build_box_solid(brush, out_solid);
		}
	}

	bool editor_blockout_mesh_builder_t::build_mesh_def_from_solid(blockout_solid_t& solid, const blockout_uv_params_t& uv_params, const char* name, bool optimize_mesh, mesh_def_t& out_mesh_def)
	{
		if (solid.positions.empty() || solid.indices.size() < 3 || solid.indices.size() % 3 != 0)
			return false;

		const u32 vert_count = static_cast<u32>(solid.positions.size());
		const u32 tri_count	 = static_cast<u32>(solid.indices.size() / 3);

		// compute face normals, area weights, and CSR vertex->triangle adjacency for crease-aware smooth normals
		const size_t adjacency_bytes = tri_count * (sizeof(vec3f_t) + sizeof(f32) + 3 * sizeof(u32)) + (2 * vert_count + 1) * sizeof(u32);
		const size_t tangent_bytes	 = solid.indices.size() * 2 * sizeof(vec3f_t);
		const size_t aux_bytes		 = math::max(adjacency_bytes, tangent_bytes);

		if (solid.aux.size() < aux_bytes)
			solid.aux.resize(aux_bytes);

		bump_allocator_t aux = {};
		aux.init(solid.aux.data(), solid.aux.size());
		vec3f_t* face_normals					= aux.allocate<vec3f_t>(tri_count);
		f32*	 face_areas						= aux.allocate<f32>(tri_count);
		u32*	 adj_counts						= aux.allocate<u32>(vert_count);
		u32*	 adj_offsets					= aux.allocate<u32>(vert_count + 1);
		u32*	 adj_tris						= aux.allocate<u32>(solid.indices.size());
		u32		 slot_sizes[BLOCKOUT_MAX_SLOTS] = {};
		SFG_MEMSET(adj_counts, 0, vert_count * sizeof(u32));

		for (u32 t = 0; t < tri_count; ++t)
		{
			const u32	  i0	= solid.indices[t * 3 + 0];
			const u32	  i1	= solid.indices[t * 3 + 1];
			const u32	  i2	= solid.indices[t * 3 + 2];
			const vec3f_t cross = vec3f_t::cross(solid.positions[i1] - solid.positions[i0], solid.positions[i2] - solid.positions[i0]);
			const f32	  len	= cross.magnitude();
			face_areas[t]		= len * 0.5f;
			face_normals[t]		= len > 1e-7f ? (cross / len) : vec3f_t::up;

			const u8 slot = t < solid.tri_slots.size() ? math::min<u8>(solid.tri_slots[t], static_cast<u8>(BLOCKOUT_MAX_SLOTS - 1)) : 0;

			if (face_areas[t] >= 1e-8f)
				slot_sizes[slot] += 3;

			++adj_counts[i0];
			++adj_counts[i1];
			++adj_counts[i2];
		}

		adj_offsets[0] = 0;

		for (u32 v = 0; v < vert_count; ++v)
			adj_offsets[v + 1] = adj_offsets[v] + adj_counts[v];

		u32* adj_cursor = adj_counts;
		SFG_MEMCPY(adj_cursor, adj_offsets, sizeof(u32) * vert_count);

		for (u32 t = 0; t < tri_count; ++t)
		{
			adj_tris[adj_cursor[solid.indices[t * 3 + 0]]++] = t;
			adj_tris[adj_cursor[solid.indices[t * 3 + 1]]++] = t;
			adj_tris[adj_cursor[solid.indices[t * 3 + 2]]++] = t;
		}

		const f32 cos_crease					   = math::cos(BLOCKOUT_CREASE_ANGLE_DEG * DEG_2_RAD);
		u32		  slot_indices[BLOCKOUT_MAX_SLOTS] = {};
		u32		  primitive_count				   = 0;

		for (u32 slot = 0; slot < BLOCKOUT_MAX_SLOTS; ++slot)
		{
			if (slot_sizes[slot] != 0)
				slot_indices[slot] = primitive_count++;
		}

		out_mesh_def.preview_materials.resize(0);
		out_mesh_def.skinned_primitives.resize(0);
		out_mesh_def.static_primitives.resize(primitive_count);

		for (u32 slot = 0; slot < BLOCKOUT_MAX_SLOTS; ++slot)
		{
			if (slot_sizes[slot] == 0)
				continue;

			primitive_static_def_t& primitive = out_mesh_def.static_primitives[slot_indices[slot]];
			primitive.material_index		  = slot;
			primitive.vertices.resize(0);
			primitive.indices.resize(0);
			primitive.vertices.reserve(slot_sizes[slot]);
			primitive.indices.reserve(slot_sizes[slot]);
		}

		vec3f_t bounds_min = {1e30f, 1e30f, 1e30f};
		vec3f_t bounds_max = {-1e30f, -1e30f, -1e30f};

		for (u32 t = 0; t < tri_count; ++t)
		{
			if (face_areas[t] < 1e-8f)
				continue;

			const u8				slot = t < solid.tri_slots.size() ? math::min<u8>(solid.tri_slots[t], static_cast<u8>(BLOCKOUT_MAX_SLOTS - 1)) : 0;
			primitive_static_def_t& prim = out_mesh_def.static_primitives[slot_indices[slot]];

			const vec3f_t& fn	= face_normals[t];
			const u32	   base = static_cast<u32>(prim.vertices.size());

			for (u32 k = 0; k < 3; ++k)
			{
				const u32	   vi	 = solid.indices[t * 3 + k];
				const vec3f_t& pos	 = solid.positions[vi];
				vec3f_t		   accum = vec3f_t::zero;

				for (u32 idx = adj_offsets[vi]; idx < adj_offsets[vi + 1]; ++idx)
				{
					const u32 nt	  = adj_tris[idx];
					const u8  nt_slot = nt < solid.tri_slots.size() ? math::min<u8>(solid.tri_slots[nt], static_cast<u8>(BLOCKOUT_MAX_SLOTS - 1)) : 0;

					if (nt_slot != slot)
						continue;

					if (vec3f_t::dot(fn, face_normals[nt]) >= cos_crease)
						accum += face_normals[nt] * face_areas[nt];
				}

				const f32	  accum_len = accum.magnitude();
				const vec3f_t n			= accum_len > 1e-7f ? (accum / accum_len) : fn;
				const vec2f_t uv		= project_box_uv(pos, fn, uv_params);

				prim.vertices.push_back({
					.pos	= pos,
					.normal = n,
					.uv		= uv,
				});

				bounds_min = vec3f_t::min(bounds_min, pos);
				bounds_max = vec3f_t::max(bounds_max, pos);
			}

			prim.indices.push_back(static_cast<primitive_index_t>(base));
			prim.indices.push_back(static_cast<primitive_index_t>(base + 1));
			prim.indices.push_back(static_cast<primitive_index_t>(base + 2));
		}

		aux.reset();
		const span_t<vec3f_t> tangent_scratch = {.data = aux.allocate<vec3f_t>(solid.indices.size() * 2), .size = solid.indices.size() * 2};

		for (primitive_static_def_t& primitive : out_mesh_def.static_primitives)
		{
			if (!mesh_util_t::generate_tangents(primitive, tangent_scratch))
				return false;

			if (optimize_mesh)
				mesh_util_t::optimize(primitive);
		}

		if (out_mesh_def.static_primitives.empty())
			return false;

		out_mesh_def.name		  = name != nullptr ? name : "blockout_mesh";
		out_mesh_def.local_bounds = aabb_t(bounds_min, bounds_max);
		return true;
	}

	bool editor_blockout_mesh_builder_t::build_collision_def_from_solid(const blockout_solid_t& solid, physics_collision_mesh_def_t& out_collision_def)
	{
		if (solid.positions.empty() || solid.indices.size() < 3 || solid.indices.size() % 3 != 0)
			return false;

		out_collision_def.vertices = solid.positions;
		out_collision_def.indices.resize(0);
		out_collision_def.indices.reserve(solid.indices.size());

		for (u32 idx : solid.indices)
			out_collision_def.indices.push_back(static_cast<primitive_index_t>(idx));

		return true;
	}

	u64 editor_blockout_mesh_builder_t::hash_brush_recipe(const component_blockout_brush_t& brush, const mat4x3_t& world_matrix, bool for_collision)
	{
		u64 h = hashing_t::hash_u64_combine(0x9E3779B97F4A7C15ull, BLOCKOUT_RECIPE_VERSION, static_cast<u8>(brush.shape), for_collision ? static_cast<u8>(1) : static_cast<u8>(0));
		h	  = hashing_t::hash_u64_combine(h, quantize_f32(brush.size.x), quantize_f32(brush.size.y), quantize_f32(brush.size.z));

		if (brush.shape == blockout_shape_e::box)
			h = hashing_t::hash_u64_combine(h, quantize_f32(brush.bevel_size));
		else if (brush.shape == blockout_shape_e::ramp)
			h = hashing_t::hash_u64_combine(h, quantize_f32(brush.curve), brush.segments);
		else if (brush.shape == blockout_shape_e::stairs)
			h = hashing_t::hash_u64_combine(h, brush.step_count, static_cast<u8>(brush.stair_style), quantize_f32(brush.stair_slab_thickness), for_collision ? static_cast<u8>(brush.smooth_stair_collision ? 1 : 0) : static_cast<u8>(0));
		else if (brush.shape == blockout_shape_e::cylinder)
			h = hashing_t::hash_u64_combine(h, quantize_f32(brush.inner_radius), quantize_f32(brush.sweep_degrees), quantize_f32(brush.bowl_curve), brush.segments);
		else if (brush.shape == blockout_shape_e::arch)
			h = hashing_t::hash_u64_combine(h, static_cast<u8>(brush.arch_mode), quantize_f32(brush.arch_height), quantize_f32(brush.arch_wall_thickness), brush.segments);
		else if (brush.shape == blockout_shape_e::poly_extrude)
		{
			h = hashing_t::hash_u64_combine(h, brush.segments, static_cast<u32>(brush.poly_points.size()));

			for (const blockout_poly_point_t& pt : brush.poly_points)
				h = hashing_t::hash_u64_combine(h, quantize_f32(pt.position.x), quantize_f32(pt.position.y), quantize_f32(pt.fillet_radius));
		}

		if (!for_collision)
		{
			h = hashing_t::hash_u64_combine(h,
											static_cast<u8>(brush.uv_mode),
											quantize_f32(brush.uv_scale.x),
											quantize_f32(brush.uv_scale.y),
											quantize_f32(brush.uv_offset.x),
											quantize_f32(brush.uv_offset.y),
											quantize_f32(brush.uv_rotation),
											brush.material_slot_top,
											brush.material_slot_side,
											brush.material_slot_bottom);

			if (brush.uv_mode == blockout_uv_mode_e::world_box)
				h = hash_mat4x3(h, world_matrix);
		}

		return h;
	}

	resource_handle_t editor_blockout_mesh_builder_t::derive_mesh_guid(u64 recipe_hash)
	{
		const u64 mixed = hashing_t::hash_u64_combine(recipe_hash, "sfg_blockout_derived_mesh"_hs);
		return DERIVED_MESH_GUID_PREFIX | (mixed & ~DERIVED_GUID_MASK);
	}

	resource_handle_t editor_blockout_mesh_builder_t::derive_collision_guid(u64 collision_recipe_hash)
	{
		const u64 mixed = hashing_t::hash_u64_combine(collision_recipe_hash, "sfg_blockout_derived_col"_hs);
		return DERIVED_COLLISION_GUID_PREFIX | (mixed & ~DERIVED_GUID_MASK);
	}
}
