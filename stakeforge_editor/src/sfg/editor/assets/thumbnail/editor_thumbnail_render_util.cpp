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

#include "editor/assets/thumbnail/editor_thumbnail_render_util.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/world/editor_world_util.hpp"

#include <sfg/core/io/assert.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/texture.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define EDITOR_THUMBNAIL_CAMERA_FOV 50

	namespace
	{
		shader_type_e resolve_material_shader_type(const editor_asset_t& material_asset)
		{
			if (material_asset.embedded_source.empty())
				return shader_type_e::object_shader;

			const nlohmann::json material_json = nlohmann::json::parse(material_asset.embedded_source, nullptr, false);

			if (material_json.is_discarded() || !material_json.is_object())
				return shader_type_e::object_shader;

			const sid_t shader_guid = material_json.value<sid_t>("shader", NULL_SID);

			if (shader_guid == NULL_SID)
				return shader_type_e::object_shader;

			const editor_asset_t* shader_asset = editor_asset_manager_t::get().find_asset(shader_guid);

			if (shader_asset == nullptr || shader_asset->cook_options.empty())
				return shader_type_e::object_shader;

			const nlohmann::json shader_opts = nlohmann::json::parse(shader_asset->cook_options, nullptr, false);

			if (shader_opts.is_discarded() || !shader_opts.is_object())
				return shader_type_e::object_shader;

			return static_cast<shader_type_e>(shader_opts.value<u8>("type", static_cast<u8>(shader_type_e::object_shader)));
		}
	}

	void editor_thumbnail_render_util_t::place_camera_for_aabb(world_t& world, entity_id_t camera_entity, const aabb_t& aabb)
	{
		const vec3f_t& half	  = aabb.bounds_half_extent;
		const vec3f_t  center = (aabb.bounds_min + aabb.bounds_max) * 0.5f;
		const f32	   rad	  = math::max(half.x, math::max(half.y, half.z));
		const f32	   dist	  = rad / math::sin(DEG_2_RAD * EDITOR_THUMBNAIL_CAMERA_FOV / 2.0f);

		world.set_entity_pos_local(camera_entity, center + vec3f_t(0.0f, 0.0f, dist));
	}

	void editor_thumbnail_render_util_t::setup_base_world(editor_thumbnail_world_t& thumbnail_world)
	{
		world_t& world = *thumbnail_world.world;

		thumbnail_world.environment_entity = editor_world_util_t::install_default_scene_light(world);

		thumbnail_world.camera_entity = world.create_entity("thumbnail_camera");
		component_camera_t& camera	  = world.get_component_table(type_id_t<component_camera_t>::value).add_or_get_as<component_camera_t>(thumbnail_world.camera_entity);
		camera.priority				  = -1;
		camera.fov_degrees			  = EDITOR_THUMBNAIL_CAMERA_FOV;
		camera.near_plane			  = 0.01f;
		camera.far_plane			  = 250.0f;

		world.get_component_table(type_id_t<component_post_process_t>::value).add_or_get_as<component_post_process_t>(thumbnail_world.camera_entity);

		setup_camera_for_asset(thumbnail_world);
	}

	void editor_thumbnail_render_util_t::setup_camera_for_asset(editor_thumbnail_world_t& thumbnail_world)
	{
		world_t& world = *thumbnail_world.world;
		world.set_entity_pos_local(thumbnail_world.camera_entity, vec3f_t(0.0f, 0.0f, 2.0f));
		world.set_entity_rot_local(thumbnail_world.camera_entity, quat_t::identity);
	}

	void editor_thumbnail_render_util_t::setup_world_for_asset(editor_thumbnail_world_t& thumbnail_world, sid_t descriptor, resource_handle_t asset_guid)
	{
		setup_base_world(thumbnail_world);

		if (descriptor == "prefab"_hs)
			setup_world_for_prefab(thumbnail_world, asset_guid);
		else if (descriptor == "material"_hs)
			setup_world_for_material(thumbnail_world, asset_guid);
		else if (descriptor == "mesh"_hs)
			setup_world_for_mesh(thumbnail_world, asset_guid);
		else if (descriptor == "physics_collision_mesh"_hs)
			setup_world_for_collision_mesh(thumbnail_world, asset_guid);
		else
			SFG_ASSERT(false);

		world_t&						world				 = *thumbnail_world.world;
		const ecs_component_table_ref_t environment_tables[] = {world.get_component_table<component_environment_t>().ref()};
		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = environment_tables, .size = std::size(environment_tables)}))
			row.get_mutable<component_environment_t>(0).gi.enabled = false;

		const ecs_component_table_ref_t post_process_tables[] = {world.get_component_table<component_post_process_t>().ref()};
		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = post_process_tables, .size = std::size(post_process_tables)}))
		{
			component_post_process_t& post_process = row.get_mutable<component_post_process_t>(0);
			post_process.ssao.enabled			   = 0;
			post_process.smaa.enabled			   = 0;
			post_process.bloom.enabled			   = 0;
		}
	}

	void editor_thumbnail_render_util_t::setup_world_for_prefab(editor_thumbnail_world_t& thumbnail_world, resource_handle_t asset_guid)
	{
		world_t& world				   = *thumbnail_world.world;
		thumbnail_world.display_entity = world_cooker_t::spawn_prefab(world, asset_guid, {});

		if (thumbnail_world.display_entity == NULL_ENTITY_ID)
			return;

		world.update_world_transforms();

		const ecs_component_table_t& hierarchy_table			 = world.get_component_table(type_id_t<component_hierarchy_t>::value);
		const ecs_component_table_t& mesh_renderer_table		 = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		const ecs_component_table_t& skinned_mesh_renderer_table = world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value);
		const ecs_component_table_t& transform_table			 = world.get_component_table(type_id_t<component_system_transform_t>::value);

		aabb_t prefab_aabb = {};
		bool   has_aabb	   = false;

		const auto add_point = [&](const vec3f_t& point) {
			if (!has_aabb)
			{
				prefab_aabb = aabb_t(point, point);
				has_aabb	= true;
				return;
			}

			prefab_aabb.bounds_min = vec3f_t::min(prefab_aabb.bounds_min, point);
			prefab_aabb.bounds_max = vec3f_t::max(prefab_aabb.bounds_max, point);
		};

		const auto add_mesh = [&](entity_id_t entity, resource_handle_t mesh) {
			if (mesh == NULL_RESOURCE_HANDLE)
				return;

			const mesh_internals_t* runtime = resource_manager_t::get().find_internals<mesh_internals_t>(mesh);

			if (runtime == nullptr)
				return;

			const component_system_transform_t& transform  = transform_table.get_as_const<component_system_transform_t>(entity);
			const vec3f_t&						bounds_min = runtime->local_bounds.bounds_min;
			const vec3f_t&						bounds_max = runtime->local_bounds.bounds_max;

			add_point(transform.abs_mat * vec3f_t(bounds_min.x, bounds_min.y, bounds_min.z));
			add_point(transform.abs_mat * vec3f_t(bounds_min.x, bounds_min.y, bounds_max.z));
			add_point(transform.abs_mat * vec3f_t(bounds_min.x, bounds_max.y, bounds_min.z));
			add_point(transform.abs_mat * vec3f_t(bounds_min.x, bounds_max.y, bounds_max.z));
			add_point(transform.abs_mat * vec3f_t(bounds_max.x, bounds_min.y, bounds_min.z));
			add_point(transform.abs_mat * vec3f_t(bounds_max.x, bounds_min.y, bounds_max.z));
			add_point(transform.abs_mat * vec3f_t(bounds_max.x, bounds_max.y, bounds_min.z));
			add_point(transform.abs_mat * vec3f_t(bounds_max.x, bounds_max.y, bounds_max.z));
		};

		const auto scan = [&](const auto& self, entity_id_t current) -> void {
			const component_mesh_renderer_t* mesh_renderer = mesh_renderer_table.find_as_const<component_mesh_renderer_t>(current);

			if (mesh_renderer != nullptr)
				add_mesh(current, mesh_renderer->mesh);

			const component_skinned_mesh_renderer_t* skinned_mesh_renderer = skinned_mesh_renderer_table.find_as_const<component_skinned_mesh_renderer_t>(current);

			if (skinned_mesh_renderer != nullptr)
				add_mesh(current, skinned_mesh_renderer->mesh);

			const component_hierarchy_t& hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(current);

			for (entity_id_t child = hierarchy.first_child; child != NULL_ENTITY_ID;)
			{
				const component_hierarchy_t& child_hierarchy = hierarchy_table.get_as_const<component_hierarchy_t>(child);
				const entity_id_t			 next_child		 = child_hierarchy.next_sibling;
				self(self, child);
				child = next_child;
			}
		};

		scan(scan, thumbnail_world.display_entity);

		if (has_aabb)
		{
			prefab_aabb.update_half_extents();
			place_camera_for_aabb(world, thumbnail_world.camera_entity, prefab_aabb);
		}
	}

	void editor_thumbnail_render_util_t::setup_world_for_material(editor_thumbnail_world_t& thumbnail_world, resource_handle_t asset_guid)
	{
		world_t&			  world = *thumbnail_world.world;
		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(asset_guid);

		if (asset == nullptr)
			return;

		const shader_type_e shader_type = resolve_material_shader_type(*asset);

		if (shader_type == shader_type_e::skybox_shader)
		{
			component_environment_t& environment = world.get_component_table(type_id_t<component_environment_t>::value).get_as<component_environment_t>(thumbnail_world.environment_entity);
			environment.skybox_material			 = asset_guid;
			environment.intensity				 = 1.0f;

			world.scan_for_resources(thumbnail_world.environment_entity, true);
			return;
		}

		if (shader_type == shader_type_e::decal_shader)
		{
			thumbnail_world.display_entity	= world.create_entity("thumbnail_decal_receiver");
			component_mesh_renderer_t& mesh = world.get_component_table<component_mesh_renderer_t>().add_or_get_as<component_mesh_renderer_t>(thumbnail_world.display_entity);
			mesh.mesh						= DEFAULT_MESH_CUBE_GUID;
			mesh.materials.push_back(DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);
			world.set_entity_scale_local(thumbnail_world.display_entity, {1.0f, 1.0f, 0.1f});
			world.scan_for_resources(thumbnail_world.display_entity, true);

			const entity_id_t			projector = world.create_entity("thumbnail_decal");
			component_decal_renderer_t& decal	  = world.get_component_table<component_decal_renderer_t>().add_or_get_as<component_decal_renderer_t>(projector);
			decal.material						  = asset_guid;
			decal.half_extents					  = {0.5f, 0.5f, 0.2f};
			world.scan_for_resources(projector, true);
			world.set_entity_pos_local(thumbnail_world.camera_entity, {0.0f, 0.0f, 1.5f});
			return;
		}

		if (shader_type == shader_type_e::line_shader)
		{
			thumbnail_world.display_entity	= world.create_entity("thumbnail_line");
			component_line_renderer_t& line = world.get_component_table<component_line_renderer_t>().add_or_get_as<component_line_renderer_t>(thumbnail_world.display_entity);
			line.material					= asset_guid;
			line.positions					= {{-0.5f, -0.3f, 0.0f}, {-0.2f, 0.3f, 0.0f}, {0.2f, -0.2f, 0.0f}, {0.5f, 0.3f, 0.0f}};
			world.scan_for_resources(thumbnail_world.display_entity, true);
			world.set_entity_pos_local(thumbnail_world.camera_entity, {0.0f, 0.0f, 1.5f});
			return;
		}

		thumbnail_world.display_entity = world.create_entity("thumbnail_material");

		component_mesh_renderer_t& mesh_renderer = world.get_component_table(type_id_t<component_mesh_renderer_t>::value).add_or_get_as<component_mesh_renderer_t>(thumbnail_world.display_entity);
		mesh_renderer.mesh						 = DEFAULT_MESH_SPHERE_GUID;
		mesh_renderer.materials.push_back(asset_guid);

		world.scan_for_resources(thumbnail_world.display_entity, true);
		world.set_entity_pos_local(thumbnail_world.camera_entity, vec3f_t(0, 0, 1.5f));
	}

	void editor_thumbnail_render_util_t::setup_world_for_mesh(editor_thumbnail_world_t& thumbnail_world, resource_handle_t asset_guid)
	{
		world_t& world = *thumbnail_world.world;
		world.add_resource(resource_type_e::mesh, asset_guid);
		world.load_all_used_resources();

		const mesh_internals_t* runtime = resource_manager_t::get().find_internals<mesh_internals_t>(asset_guid);

		if (runtime == nullptr)
			return;

		const editor_asset_t*		asset	  = editor_asset_manager_t::get().find_asset(asset_guid);
		vector_t<resource_handle_t> materials = {};

		if (asset != nullptr && !asset->editor_metadata.empty())
		{
			const nlohmann::json metadata = nlohmann::json::parse(asset->editor_metadata, nullptr, false);

			if (!metadata.is_discarded() && metadata.is_object() && metadata.contains("preview_materials") && metadata["preview_materials"].is_array())
			{
				for (const nlohmann::json& item : metadata["preview_materials"])
				{
					if (materials.size() >= decltype(component_mesh_renderer_t::materials)::capacity)
						break;

					if (item.is_number_unsigned())
						materials.push_back(item.get<resource_handle_t>());
				}
			}
		}

		if (materials.empty())
		{
			for (size_t i = 0; i < decltype(component_mesh_renderer_t::materials)::capacity; ++i)
				materials.push_back(DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);
		}

		thumbnail_world.display_entity = world.create_entity("thumbnail_mesh");

		if (runtime->is_skinned != 0)
		{
			component_skinned_mesh_renderer_t& skinned_renderer = world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value).add_or_get_as<component_skinned_mesh_renderer_t>(thumbnail_world.display_entity);
			skinned_renderer.mesh								= asset_guid;
			skinned_renderer.skeleton							= editor_asset_manager_t::get().resolve_mesh_preview_skeleton(asset_guid);

			for (const resource_handle_t material : materials)
				skinned_renderer.materials.push_back(material);
		}
		else
		{
			component_mesh_renderer_t& mesh_renderer = world.get_component_table(type_id_t<component_mesh_renderer_t>::value).add_or_get_as<component_mesh_renderer_t>(thumbnail_world.display_entity);
			mesh_renderer.mesh						 = asset_guid;

			for (const resource_handle_t material : materials)
				mesh_renderer.materials.push_back(material);
		}

		world.scan_for_resources(thumbnail_world.display_entity, true);

		const vec3f_t display_position{0.0f, -runtime->local_bounds.bounds_min.y, 0.0f};
		const aabb_t  display_bounds(runtime->local_bounds.bounds_min + display_position, runtime->local_bounds.bounds_max + display_position);

		world.set_entity_pos_local(thumbnail_world.display_entity, display_position);
		place_camera_for_aabb(world, thumbnail_world.camera_entity, display_bounds);
	}

	void editor_thumbnail_render_util_t::setup_world_for_collision_mesh(editor_thumbnail_world_t& thumbnail_world, resource_handle_t asset_guid)
	{
		world_t& world				   = *thumbnail_world.world;
		thumbnail_world.collision_mesh = asset_guid;

		world.add_resource(resource_type_e::physics_collision_mesh, asset_guid);
		world.load_all_used_resources();

		const physics_collision_mesh_runtime_t* collision_mesh = resource_manager_t::get().find_runtime<physics_collision_mesh_runtime_t>(asset_guid);

		if (collision_mesh == nullptr || collision_mesh->vertex_count == 0)
			return;

		const vec3f_t* vertices	  = resource_manager_t::get().get_memory().get<vec3f_t>(collision_mesh->vertices);
		vec3f_t		   bounds_min = vertices[0];
		vec3f_t		   bounds_max = vertices[0];

		for (u32 i = 1; i < collision_mesh->vertex_count; ++i)
		{
			bounds_min = vec3f_t::min(bounds_min, vertices[i]);
			bounds_max = vec3f_t::max(bounds_max, vertices[i]);
		}

		const vec3f_t collision_mesh_center = (bounds_min + bounds_max) * 0.5f;
		const aabb_t  display_bounds(bounds_min - collision_mesh_center, bounds_max - collision_mesh_center);

		thumbnail_world.collision_mesh_center = collision_mesh_center;
		place_camera_for_aabb(world, thumbnail_world.camera_entity, display_bounds);
	}

	void editor_thumbnail_render_util_t::collect_texture_resources(editor_thumbnail_world_t& thumbnail_world)
	{
		resource_manager_t& resource_manager = resource_manager_t::get();
		thumbnail_world.texture_resources.resize(0);

		const auto append_texture = [&](resource_handle_t handle) {
			if (handle == NULL_RESOURCE_HANDLE)
				return;

			auto it = std::find(thumbnail_world.texture_resources.begin(), thumbnail_world.texture_resources.end(), handle);
			if (it == thumbnail_world.texture_resources.end())
				thumbnail_world.texture_resources.push_back(handle);
		};

		const auto scan_dependencies = [&](const auto& self, resource_handle_t handle) -> void {
			const resource_entry_t* entry = resource_manager.find_entry(handle);
			if (entry == nullptr)
				return;

			if (entry->type == resource_type_e::texture)
				append_texture(handle);

			if (entry->dependency_count == 0)
				return;

			const resource_dependency_t* deps = resource_manager.get_memory().get<resource_dependency_t>(entry->dependencies);
			for (u32 i = 0; i < entry->dependency_count; ++i)
			{
				if (deps[i].type == resource_type_e::texture)
					append_texture(deps[i].handle);
				else
					self(self, deps[i].handle);
			}
		};

		for (const world_t::world_resource_t& world_resource : thumbnail_world.world->get_used_resources())
		{
			if (world_resource.type == resource_type_e::texture)
				append_texture(world_resource.handle);
			else
				scan_dependencies(scan_dependencies, world_resource.handle);
		}
	}

	void editor_thumbnail_render_util_t::write_collision_mesh_debug_draw(const editor_thumbnail_world_t& thumbnail_world)
	{
		if (thumbnail_world.collision_mesh == NULL_RESOURCE_HANDLE)
			return;

		const physics_collision_mesh_runtime_t* collision_mesh = resource_manager_t::get().find_runtime<physics_collision_mesh_runtime_t>(thumbnail_world.collision_mesh);

		if (collision_mesh == nullptr || collision_mesh->index_count < 3)
			return;

		const chunk_allocator_t& aux = resource_manager_t::get().get_memory();

		const vec3f_t*		   vertices	   = aux.get<vec3f_t>(collision_mesh->vertices);
		const primitive_index* indices	   = aux.get<primitive_index>(collision_mesh->indices);
		const u32			   index_count = math::min(collision_mesh->index_count, static_cast<u32>(DEBUG_TRIANGLE_INDEX_MAX / 3 * 3));

		world_debug_draw_t& debug_draw = thumbnail_world.world->get_debug_draw();
		const vec4f_t&		accent	   = editor_theme_t::get().color_accent1;
		const color_t		color(accent.x, accent.y, accent.z, accent.w);

		for (u32 i = 0; i < index_count; i += 3)
		{
			debug_draw.draw_triangle(vertices[indices[i]] - thumbnail_world.collision_mesh_center, vertices[indices[i + 1]] - thumbnail_world.collision_mesh_center, vertices[indices[i + 2]] - thumbnail_world.collision_mesh_center, color);
		}
	}

	bool editor_thumbnail_render_util_t::is_ready_to_render(const editor_thumbnail_world_t& thumbnail_world)
	{
		resource_manager_t& resource_manager = resource_manager_t::get();

		for (resource_handle_t texture : thumbnail_world.texture_resources)
		{
			const resource_entry_t* entry = resource_manager.find_entry(texture);

			if (entry == nullptr || entry->state == resource_state_e::failed)
				continue;

			const texture_runtime_t* runtime = resource_manager.find_runtime<texture_runtime_t>(texture);

			if (runtime == nullptr || runtime->residency != texture_residency_e::resident)
				return false;
		}

		return true;
	}

#undef EDITOR_THUMBNAIL_CAMERA_FOV
}
