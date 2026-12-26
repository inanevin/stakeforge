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

#include "editor/world/editor_world_placement_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_util.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_settings.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/physics/physics_types.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/world_cook_entity_header.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		bool snapping(const editor_world_edit_context_t& context)
		{
			const bool ctrl = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
			return (context.get_transform_snapping() == editor_transform_snapping_e::default_) != ctrl;
		}

		vec3f_t snap_plane(vec3f_t point, f32 step)
		{
			if (step > MATH_EPS)
			{
				point.x = std::round(point.x / step) * step;
				point.z = std::round(point.z / step) * step;
			}

			return point;
		}

		bool mesh_bounds(sid_t guid, aabb_t& bounds)
		{
			if (guid == NULL_SID)
				return false;

			const mesh_internals_t* mesh = resource_manager_t::get().find_internals<mesh_internals_t>(guid);

			if (mesh != nullptr)
			{
				bounds = mesh->local_bounds;
				return true;
			}

			mesh_def_t def = {};

			if (!editor_asset_io_t::load_mesh_def(guid, def))
				return false;

			bounds = def.local_bounds;
			return true;
		}

		bool prefab_bounds(const editor_asset_t& asset, aabb_t& bounds)
		{
			const nlohmann::json source = editor_asset_io_t::read_source(asset);

			if (!source.is_object())
				return false;

			try
			{
				const nlohmann::json&				entities = source.at("local_entities");
				hash_map_t<entity_guid_t, mat4x3_t> matrices = {};
				matrices.reserve(entities.size());

				for (const nlohmann::json& entity : entities)
				{
					world_cook_entity_header_t header = {};
					entity.get_to(header);
					const auto	   parent = matrices.find(header.parent_guid);
					const mat4x3_t local  = mat4x3_t::transform(parent == matrices.end() ? vec3f_t::zero : header.local_pos, header.local_rot, header.local_scale);
					matrices.emplace(header.guid, parent == matrices.end() ? local : parent->second * local);
				}

				bool					  found	 = false;
				hash_map_t<sid_t, aabb_t> meshes = {};

				for (const nlohmann::json& component : source.at("components"))
				{
					const sid_t type = component.at("type").get<sid_t>();

					if (type != type_id_t<component_mesh_renderer_t>::value && type != type_id_t<component_skinned_mesh_renderer_t>::value)
						continue;

					const sid_t mesh	  = component.at("data").value<sid_t>("mesh", NULL_SID);
					const auto	transform = matrices.find(component.at("entity").get<entity_guid_t>());

					if (mesh == NULL_SID || transform == matrices.end())
						continue;

					const auto [it, inserted] = meshes.emplace(mesh, aabb_t{});

					if (inserted && !mesh_bounds(mesh, it->second))
						return false;

					const aabb_t box  = editor_world_util_t::transform_bounds(it->second, transform->second);
					bounds.bounds_min = found ? vec3f_t::min(bounds.bounds_min, box.bounds_min) : box.bounds_min;
					bounds.bounds_max = found ? vec3f_t::max(bounds.bounds_max, box.bounds_max) : box.bounds_max;
					found			  = true;
				}

				bounds.update_half_extents();
				return found;
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_WARN("failed to read prefab preview {0}: {1}", asset.guid, error.what());
				return false;
			}
		}
	}

	vec3f_t editor_placement_t::resting_position(const aabb_t& bounds) const
	{
		const vec3f_t local_normal = rotation.inverse() * normal;
		return position - normal * vec3f_t::dot(local_normal, bounds.get_negative(local_normal));
	}

	void editor_placement_t::apply(world_t& world, entity_id_t root) const
	{
		vec3f_t	 parent_pos		 = vec3f_t::zero;
		vec3f_t	 parent_scale	 = vec3f_t::one;
		quat_t	 parent_rotation = quat_t::identity;
		mat4x3_t parent_matrix	 = mat4x3_t::identity;
		world.calculate_entity_parent_abs_transform(root, parent_pos, parent_rotation, parent_scale, parent_matrix);
		const quat_t orientation = rotation * world.get_entity_rot_local(root);
		world.set_entity_rot_local(root, world_t::abs_rot_to_local(orientation, parent_rotation));
		world.set_entity_pos_local(root, world_t::abs_pos_to_local(position, parent_matrix));
		world.update_world_transforms();

		const mat4x3_t to_plane = mat4x3_t::transform(position, rotation, vec3f_t::one).inverse();
		aabb_t		   bounds	= {};

		if (editor_world_util_t::get_entity_tree_mesh_bounds(world, root, bounds, &to_plane))
		{
			world.set_entity_pos_local(root, world_t::abs_pos_to_local(resting_position(bounds), parent_matrix));
			world.update_world_transforms();
		}
	}

	bool editor_placement_t::project(const physics_raycast_t& ray, f32 step, vec3f_t& point) const
	{
		const vec3f_t up		  = rotation.get_up();
		const f32	  denominator = vec3f_t::dot(up, ray.direction);

		if (math::abs(denominator) < 0.001f)
			return false;

		const f32 distance = vec3f_t::dot(up, position - ray.origin) / denominator;

		if (distance <= 0.0f || distance > 250.0f)
			return false;

		vec3f_t local = rotation.inverse() * (ray.origin + ray.direction * distance - position);
		local.y		  = 0.0f;
		point		  = position + rotation * snap_plane(local, step);
		return true;
	}

	void editor_world_placement_controller_t::toggle_alignment()
	{
		_surface = !_surface;
	}

	void editor_world_placement_controller_t::reset_angle()
	{
		_angle = 0.0f;
		_wheel = 0.0f;
	}

	void editor_world_placement_controller_t::rotate(f32 delta, const editor_world_edit_context_t& context)
	{
		const f32 snap = snapping(context) ? editor_settings_t::get().configurable.world_view_settings.snap_rotate : 0.0f;

		if (snap > MATH_EPS)
		{
			_wheel += delta;
			const f32 ticks = std::trunc(_wheel);

			if (ticks == 0.0f)
				return;

			_wheel -= ticks;
			_angle = (std::round(_angle / snap) + ticks) * snap;
		}
		else
		{
			_wheel = 0.0f;
			_angle += delta * 5.0f;
		}

		_angle = math::fmodf(_angle, 360.0f);

		if (_angle < 0.0f)
			_angle += 360.0f;
	}

	editor_placement_settings_t editor_world_placement_controller_t::settings(const editor_world_edit_context_t& context) const
	{
		const f32 step = snapping(context) ? editor_settings_t::get().configurable.world_view_settings.snap_translate : 0.0f;
		return {.angle = _angle, .step = step, .surface = _surface};
	}

	editor_placement_t editor_world_placement_controller_t::resolve(const editor_world_surface_hit_t& hit, const editor_placement_settings_t& settings)
	{
		const vec3f_t normal	= hit.world_normal.is_zero() ? vec3f_t::up : hit.world_normal.normalized();
		const vec3f_t reference = math::abs(vec3f_t::dot(normal, vec3f_t::forward)) > 0.999f ? vec3f_t::right : vec3f_t::forward;
		const quat_t  surface	= quat_t::look_at(vec3f_t::zero, reference - normal * vec3f_t::dot(reference, normal), normal);
		const quat_t  yaw		= quat_t::from_euler(0.0f, settings.angle, 0.0f);
		const vec3f_t position	= settings.step > MATH_EPS ? surface * snap_plane(surface.inverse() * hit.world_position, settings.step) : hit.world_position;
		return {.position = position, .normal = normal, .rotation = settings.surface ? surface * yaw : yaw};
	}

	void editor_world_placement_controller_t::preview_asset(sid_t guid)
	{
		if (_asset == guid)
			return;

		_asset		= guid;
		_has_bounds = false;

		if (guid == NULL_SID)
			return;

		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(guid);

		if (asset == nullptr)
			return;

		if (asset->descriptor == "mesh"_hs)
			_has_bounds = mesh_bounds(guid, _bounds);
		else if (asset->descriptor == "prefab"_hs)
			_has_bounds = prefab_bounds(*asset, _bounds);
	}

	void editor_world_placement_controller_t::draw(world_debug_draw_t& draw, const editor_placement_t& placement) const
	{
		const editor_theme_t& theme		 = editor_theme_t::get();
		const vec3f_t&		  point		 = placement.position;
		const vec3f_t		  axes[]	 = {placement.rotation.get_right(), placement.rotation.get_up(), placement.rotation.get_forward()};
		const vec4f_t		  colors[]	 = {theme.color_accent0, theme.color_accent_green, theme.color_accent1};
		const color_t		  ring_color = {theme.color_accent_green.x, theme.color_accent_green.y, theme.color_accent_green.z, 0.55f};

		draw.draw_circle(point, 0.3f, axes[1], ring_color, 2.0f, debug_draw_depth_e::always_visible, 32);

		for (u32 i = 0; i < std::size(axes); ++i)
		{
			const vec4f_t& color = colors[i];
			draw.draw_arrow(point, point + axes[i] * 0.65f, {color.x, color.y, color.z, color.w}, 0.12f, 0.05f, 2.0f, debug_draw_depth_e::always_visible);
		}

		if (_has_bounds)
		{
			const vec3f_t center	   = placement.resting_position(_bounds) + placement.rotation * ((_bounds.bounds_min + _bounds.bounds_max) * 0.5f);
			const color_t bounds_color = {theme.color_accent1.x, theme.color_accent1.y, theme.color_accent1.z, 1.0f};
			draw.draw_box(mat4x3_t::transform(center, placement.rotation, vec3f_t::one), _bounds.bounds_half_extent, bounds_color, 1.5f, debug_draw_depth_e::always_visible);
		}

		char  label[64] = {};
		char* cur		= label;
		char* end		= label + sizeof(label);
		char_util::append(cur, end, _surface ? "Surface  " : "World  ");
		char_util::append_double(cur, end, _angle, 1);
		char_util::append(cur, end, " deg");
		draw.draw_text_3d(point, label, color_t::white, theme.text_small_px_size * 1.35f, debug_draw_depth_e::always_visible, debug_draw_text_alignment_e::bottom_center, {0.0f, -18.0f});
	}
}
