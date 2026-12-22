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

#include "editor/blockout/editor_blockout_controller.hpp"
#include "editor/blockout/editor_blockout_mesh_builder.hpp"

#include "editor/assets/editor_asset_cooker.hpp"
#include "editor/assets/editor_asset_importer.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_operations.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_def.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/world_cook_entity_header.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/serialization/compression.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		bool write_cached_mesh(const char* cache_dir, resource_handle_t guid, const mesh_def_t& def)
		{
			const string_t cache_path = string_t(cache_dir) + std::to_string(guid) + ".sfg_bin";

			if (file_system_t::exists(cache_path.c_str()))
				return true;

			if (!file_system_t::ensure_directory(cache_dir))
				return false;

			resource_header_t header  = {};
			ostream_t		  payload = {};

			if (!mesh_cooker_t::cook_from_def(def, header, payload, true))
				return false;

			header.set_debug_name(def.name.empty() ? "blockout_mesh" : def.name.c_str());
			header.fingerprint = guid;

			const ostream_t stream = header.make_stream(payload);
			return serializer_t::save_to_file_atomic(cache_path.c_str(), stream);
		}

		bool write_cached_collision(const char* cache_dir, resource_handle_t guid, const physics_collision_mesh_def_t& def, const char* debug_name)
		{
			const string_t cache_path = string_t(cache_dir) + std::to_string(guid) + ".sfg_bin";

			if (file_system_t::exists(cache_path.c_str()))
				return true;

			if (!file_system_t::ensure_directory(cache_dir))
				return false;

			resource_header_t header  = {};
			ostream_t		  payload = {};

			if (!physics_collision_mesh_cooker_t::cook_from_def(def, header, payload, true))
				return false;

			header.set_debug_name(debug_name != nullptr ? debug_name : "blockout_collision");
			header.fingerprint = guid;

			const ostream_t stream = header.make_stream(payload);
			return serializer_t::save_to_file_atomic(cache_path.c_str(), stream);
		}

		void append_unique_dependency(sid_t sid, resource_type_e type, vector_t<editor_asset_dependency_t>& out_dependencies)
		{
			if (sid == NULL_SID)
				return;

			for (const editor_asset_dependency_t& dep : out_dependencies)
			{
				if (dep.sid == sid)
					return;
			}

			out_dependencies.push_back({.sid = sid, .type = type});
		}

		bool write_compressed_raw_blob(const char* full_path, const ostream_t& raw_stream)
		{
			const ostream_t compressed = compressor_t::compress(raw_stream);

			if (compressed.get_size() == 0)
				return false;

			return serializer_t::save_to_file_atomic(full_path, compressed);
		}

		string_t sanitize_asset_stem(const char* raw_name)
		{
			string_t result = {};

			if (raw_name != nullptr)
			{
				for (const char* p = raw_name; *p != '\0'; ++p)
				{
					const char c = *p;

					if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
						result.push_back(c);
					else if (c == ' ')
						result.push_back('_');
				}
			}

			if (result.empty())
				result = "blockout_mesh";

			return result;
		}

		struct json_entity_node_t
		{
			world_cook_entity_header_t header	   = {};
			mat4x3_t				   world_mat   = mat4x3_t::identity;
			component_blockout_brush_t brush	   = {};
			bool					   has_brush   = false;
			bool					   world_ready = false;
		};

		const mat4x3_t& resolve_json_world_mat(vector_t<json_entity_node_t>& nodes, size_t idx)
		{
			json_entity_node_t& node = nodes[idx];

			if (node.world_ready)
				return node.world_mat;

			const mat4x3_t local = mat4x3_t::transform(node.header.local_pos, node.header.local_rot, node.header.local_scale);
			node.world_ready	 = true;

			if (node.header.parent_guid != NULL_ENTITY_GUID)
			{
				for (size_t i = 0; i < nodes.size(); ++i)
				{
					if (nodes[i].header.guid == node.header.parent_guid)
					{
						node.world_mat = resolve_json_world_mat(nodes, i) * local;
						return node.world_mat;
					}
				}
			}

			node.world_mat = local;
			return node.world_mat;
		}
	}

	void editor_blockout_controller_t::init()
	{
		_tracked_entities.clear();
		_runtime_mesh_refs.clear();
		_runtime_collision_refs.clear();
		_sync_frame = 0;
	}

	void editor_blockout_controller_t::uninit()
	{
		resource_manager_t& rm = resource_manager_t::get();

		for (const auto& [guid, count] : _runtime_mesh_refs)
		{
			if (count != 0 && rm.find_entry(guid) != nullptr)
				rm.unload_resource(guid);
		}

		for (const auto& [guid, count] : _runtime_collision_refs)
		{
			if (count != 0 && rm.find_entry(guid) != nullptr)
				rm.unload_resource(guid);
		}

		_tracked_entities.clear();
		_runtime_mesh_refs.clear();
		_runtime_collision_refs.clear();
		_sync_frame = 0;
	}

	bool editor_blockout_controller_t::evaluate_entity_defs(const world_t& world, entity_id_t entity, bool optimize_mesh, mesh_def_t& out_mesh_def, physics_collision_mesh_def_t* out_collision_def, bool& out_has_collision)
	{
		out_mesh_def	  = {};
		out_has_collision = false;

		const ecs_component_table_t& brush_table	 = world.get_component_table(type_id_t<component_blockout_brush_t>::value);
		const ecs_component_table_t& sys_xform_table = world.get_component_table(type_id_t<component_system_transform_t>::value);
		const mat4x3_t				 world_mat		 = sys_xform_table.has(entity) ? sys_xform_table.get_as_const<component_system_transform_t>(entity).abs_mat : mat4x3_t::identity;
		const char*					 entity_name	 = world.get_entity_name(entity);

		if (!brush_table.has(entity))
			return false;

		const component_blockout_brush_t& brush		   = brush_table.get_as_const<component_blockout_brush_t>(entity);
		blockout_solid_t				  visual_solid = {};

		if (!editor_blockout_mesh_builder_t::build_brush_solid(brush, visual_solid, false))
			return false;

		const blockout_uv_params_t uv_params{
			.world_matrix = world_mat,
			.uv_scale	  = brush.uv_scale,
			.uv_offset	  = brush.uv_offset,
			.uv_rotation  = brush.uv_rotation,
			.uv_mode	  = brush.uv_mode,
		};

		if (!editor_blockout_mesh_builder_t::build_mesh_def_from_solid(visual_solid, uv_params, entity_name, optimize_mesh, out_mesh_def))
			return false;

		if (brush.auto_collider && out_collision_def != nullptr)
		{
			if (brush.shape == blockout_shape_e::stairs && brush.smooth_stair_collision)
			{
				blockout_solid_t col_solid = {};

				if (editor_blockout_mesh_builder_t::build_brush_solid(brush, col_solid, true))
					out_has_collision = editor_blockout_mesh_builder_t::build_collision_def_from_solid(col_solid, *out_collision_def);
			}
			else
				out_has_collision = editor_blockout_mesh_builder_t::build_collision_def_from_solid(visual_solid, *out_collision_def);
		}

		return true;
	}

	void editor_blockout_controller_t::acquire_runtime_mesh(resource_handle_t guid, const mesh_def_t& mesh_def)
	{
		resource_manager_t&		rm	  = resource_manager_t::get();
		const resource_entry_t* entry = rm.find_entry(guid);
		u32&					refs  = _runtime_mesh_refs[guid];
		++refs;

		if (entry != nullptr && entry->state != resource_state_e::failed)
			return;

		resource_header_t header = {};
		ostream_t		  stream = {};

		if (!mesh_cooker_t::cook_from_def(mesh_def, header, stream, false))
		{
			SFG_ERR("failed to cook runtime blockout mesh {0}", guid);
			return;
		}

		istream_t istream = {};
		istream.open(stream.get_raw(), stream.get_size());

		if (entry == nullptr)
			rm.load_resource_runtime(guid, resource_type_e::mesh, istream);
		else
			rm.reload_resource_runtime(guid, istream);
	}

	void editor_blockout_controller_t::release_runtime_mesh(resource_handle_t guid)
	{
		if (guid == NULL_RESOURCE_HANDLE)
			return;

		auto it = _runtime_mesh_refs.find(guid);

		if (it == _runtime_mesh_refs.end() || it->second == 0)
			return;

		--it->second;

		if (it->second == 0)
		{
			_runtime_mesh_refs.erase(it);
			resource_manager_t& rm = resource_manager_t::get();

			if (rm.find_entry(guid) != nullptr)
				rm.unload_resource(guid);
		}
	}

	void editor_blockout_controller_t::acquire_runtime_collision(resource_handle_t guid, const physics_collision_mesh_def_t& collision_def)
	{
		resource_manager_t&		rm	  = resource_manager_t::get();
		const resource_entry_t* entry = rm.find_entry(guid);
		u32&					refs  = _runtime_collision_refs[guid];
		++refs;

		if (entry != nullptr && entry->state != resource_state_e::failed)
			return;

		resource_header_t header = {};
		ostream_t		  stream = {};

		if (!physics_collision_mesh_cooker_t::cook_from_def(collision_def, header, stream, false))
		{
			SFG_ERR("failed to cook runtime blockout collision {0}", guid);
			return;
		}

		istream_t istream = {};
		istream.open(stream.get_raw(), stream.get_size());

		if (entry == nullptr)
			rm.load_resource_runtime(guid, resource_type_e::physics_collision_mesh, istream);
		else
			rm.reload_resource_runtime(guid, istream);
	}

	void editor_blockout_controller_t::release_runtime_collision(resource_handle_t guid)
	{
		if (guid == NULL_RESOURCE_HANDLE)
			return;

		auto it = _runtime_collision_refs.find(guid);

		if (it == _runtime_collision_refs.end() || it->second == 0)
			return;

		--it->second;

		if (it->second == 0)
		{
			_runtime_collision_refs.erase(it);
			resource_manager_t& rm = resource_manager_t::get();

			if (rm.find_entry(guid) != nullptr)
				rm.unload_resource(guid);
		}
	}

	void editor_blockout_controller_t::sync(world_t& world, bool interactive_drag, const editor_world_edit_context_t* edit_context)
	{
		++_sync_frame;

		ecs_component_table_t&			mesh_table				  = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		ecs_component_table_t&			physical_table			  = world.get_component_table(type_id_t<component_physical_t>::value);
		const ecs_component_table_t&	brush_table				  = world.get_component_table(type_id_t<component_blockout_brush_t>::value);
		const ecs_component_table_t&	sys_xform_table			  = world.get_component_table(type_id_t<component_system_transform_t>::value);
		const ecs_component_table_t&	alive_table				  = world.get_component_table(type_id_t<component_alive_t>::value);
		resource_manager_t&				rm						  = resource_manager_t::get();
		const span_t<const entity_id_t> selected_entities		  = edit_context != nullptr ? edit_context->get_selected_entities() : span_t<const entity_id_t>{};
		bool							selected_component_added  = false;
		bool							selected_mesh_changed	  = false;
		bool							selected_phys_changed	  = false;
		bool							needs_world_resource_load = false;

		auto is_selected = [&](entity_id_t entity) -> bool { return selected_entities.size != 0 && std::find(selected_entities.data, selected_entities.data + selected_entities.size, entity) != selected_entities.data + selected_entities.size; };

		const auto apply_entity_resources = [&](entity_id_t entity, resource_handle_t new_mesh_guid, resource_handle_t new_col_guid, bool wants_collider, auto&& build_mesh_fn, auto&& build_col_fn) {
			tracked_entity_t& tracked = _tracked_entities[entity];
			tracked.seen_frame		  = _sync_frame;
			const bool entity_sel	  = is_selected(entity);

			const bool mesh_missing = new_mesh_guid != NULL_RESOURCE_HANDLE && !rm.is_ready(new_mesh_guid);

			if (tracked.mesh_guid != new_mesh_guid || mesh_missing)
			{
				const resource_handle_t old_mesh = tracked.mesh_guid;

				if (new_mesh_guid != NULL_RESOURCE_HANDLE)
				{
					if (rm.is_ready(new_mesh_guid))
					{
						if (tracked.mesh_guid != new_mesh_guid)
							++_runtime_mesh_refs[new_mesh_guid];
					}
					else
					{
						mesh_def_t mesh_def = {};

						if (build_mesh_fn(mesh_def))
							acquire_runtime_mesh(new_mesh_guid, mesh_def);
						else
							new_mesh_guid = NULL_RESOURCE_HANDLE;
					}
				}

				tracked.mesh_guid = new_mesh_guid;

				if (old_mesh != NULL_RESOURCE_HANDLE && old_mesh != new_mesh_guid)
					release_runtime_mesh(old_mesh);
			}

			const bool				   had_mesh = mesh_table.has(entity);
			component_mesh_renderer_t& renderer = mesh_table.add_or_get_as<component_mesh_renderer_t>(entity);

			if (!had_mesh && entity_sel)
				selected_component_added = true;

			if (renderer.materials.empty())
				renderer.materials.push_back(DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);

			for (const resource_handle_t mat : renderer.materials)
			{
				if (mat != NULL_RESOURCE_HANDLE && rm.find_entry(mat) == nullptr)
					needs_world_resource_load = world.add_resource(resource_type_e::material, mat) || needs_world_resource_load;
			}

			if (renderer.mesh != tracked.mesh_guid)
			{
				renderer.mesh = tracked.mesh_guid;

				if (entity_sel)
					selected_mesh_changed = true;
			}

			const resource_handle_t target_col	= wants_collider ? new_col_guid : NULL_RESOURCE_HANDLE;
			const bool				col_missing = target_col != NULL_RESOURCE_HANDLE && !rm.is_ready(target_col);

			if (tracked.collision_guid != target_col || col_missing)
			{
				const resource_handle_t old_col = tracked.collision_guid;

				if (target_col != NULL_RESOURCE_HANDLE)
				{
					if (rm.is_ready(target_col))
					{
						if (tracked.collision_guid != target_col)
							++_runtime_collision_refs[target_col];
					}
					else
					{
						physics_collision_mesh_def_t col_def = {};

						if (build_col_fn(col_def))
							acquire_runtime_collision(target_col, col_def);
						else
							new_col_guid = NULL_RESOURCE_HANDLE;
					}
				}

				tracked.collision_guid = wants_collider ? new_col_guid : NULL_RESOURCE_HANDLE;

				if (old_col != NULL_RESOURCE_HANDLE && old_col != tracked.collision_guid)
					release_runtime_collision(old_col);
			}

			if (wants_collider && tracked.collision_guid != NULL_RESOURCE_HANDLE)
			{
				const bool			  had_phys = physical_table.has(entity);
				component_physical_t& physical = physical_table.add_or_get_as<component_physical_t>(entity);

				if (!had_phys && entity_sel)
					selected_component_added = true;

				if (physical.motion_type != physics_motion_type_e::static_body || physical.shape != physics_shape_type_e::mesh || physical.collision_mesh != tracked.collision_guid)
				{
					physical.motion_type	= physics_motion_type_e::static_body;
					physical.shape			= physics_shape_type_e::mesh;
					physical.collision_mesh = tracked.collision_guid;

					if (entity_sel)
						selected_phys_changed = true;
				}

				if (physical.physical_material != NULL_RESOURCE_HANDLE && rm.find_entry(physical.physical_material) == nullptr)
					needs_world_resource_load = world.add_resource(resource_type_e::physical_material, physical.physical_material) || needs_world_resource_load;
			}
			else if (physical_table.has(entity))
			{
				component_physical_t& physical = physical_table.get_as<component_physical_t>(entity);

				if (physical.shape == physics_shape_type_e::mesh && editor_blockout_mesh_builder_t::is_derived_collision_guid(physical.collision_mesh))
				{
					physical.collision_mesh = NULL_RESOURCE_HANDLE;

					if (entity_sel)
						selected_phys_changed = true;
				}
			}
		};

		// sync blockout brushes
		{
			const ecs_component_table_ref_t refs[]	= {alive_table.ref(), brush_table.ref()};
			frame_vector_t<entity_id_t>		brushes = {};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
				brushes.push_back(row.id);

			for (entity_id_t brush_entity : brushes)
			{
				const component_blockout_brush_t& brush		= brush_table.get_as_const<component_blockout_brush_t>(brush_entity);
				const mat4x3_t					  world_mat = sys_xform_table.has(brush_entity) ? sys_xform_table.get_as_const<component_system_transform_t>(brush_entity).abs_mat : mat4x3_t::identity;
				const u64						  mesh_hash = editor_blockout_mesh_builder_t::hash_brush_recipe(brush, world_mat, false);
				const u64						  col_hash	= editor_blockout_mesh_builder_t::hash_brush_recipe(brush, world_mat, true);
				const resource_handle_t			  mesh_guid = editor_blockout_mesh_builder_t::derive_mesh_guid(mesh_hash);
				const resource_handle_t			  col_guid	= editor_blockout_mesh_builder_t::derive_collision_guid(col_hash);
				blockout_solid_t				  vis_solid = {};
				bool							  vis_built = false;

				auto build_brush_mesh = [&](mesh_def_t& out_def) -> bool {
					if (!vis_built)
						vis_built = editor_blockout_mesh_builder_t::build_brush_solid(brush, vis_solid, false);

					if (!vis_built)
						return false;

					const blockout_uv_params_t uv_params{
						.world_matrix = world_mat,
						.uv_scale	  = brush.uv_scale,
						.uv_offset	  = brush.uv_offset,
						.uv_rotation  = brush.uv_rotation,
						.uv_mode	  = brush.uv_mode,
					};

					return editor_blockout_mesh_builder_t::build_mesh_def_from_solid(vis_solid, uv_params, world.get_entity_name(brush_entity), !interactive_drag, out_def);
				};

				auto build_brush_col = [&](physics_collision_mesh_def_t& out_def) -> bool {
					if (brush.shape == blockout_shape_e::stairs && brush.smooth_stair_collision)
					{
						blockout_solid_t col_solid = {};

						if (!editor_blockout_mesh_builder_t::build_brush_solid(brush, col_solid, true))
							return false;

						return editor_blockout_mesh_builder_t::build_collision_def_from_solid(col_solid, out_def);
					}

					if (!vis_built)
						vis_built = editor_blockout_mesh_builder_t::build_brush_solid(brush, vis_solid, false);

					if (!vis_built)
						return false;

					return editor_blockout_mesh_builder_t::build_collision_def_from_solid(vis_solid, out_def);
				};

				apply_entity_resources(brush_entity, mesh_guid, col_guid, brush.auto_collider, build_brush_mesh, build_brush_col);
			}
		}

		// prune entities that were deleted or lost blockout components
		frame_vector_t<entity_id_t> stale_entities = {};

		for (const auto& [entity, tracked] : _tracked_entities)
		{
			if (tracked.seen_frame != _sync_frame)
				stale_entities.push_back(entity);
		}

		for (entity_id_t entity : stale_entities)
		{
			auto it = _tracked_entities.find(entity);

			if (it == _tracked_entities.end())
				continue;

			if (world.is_alive(entity))
			{
				if (mesh_table.has(entity))
				{
					component_mesh_renderer_t& renderer = mesh_table.get_as<component_mesh_renderer_t>(entity);

					if (editor_blockout_mesh_builder_t::is_derived_mesh_guid(renderer.mesh))
					{
						renderer.mesh = NULL_RESOURCE_HANDLE;

						if (is_selected(entity))
							selected_mesh_changed = true;
					}
				}

				if (physical_table.has(entity))
				{
					component_physical_t& physical = physical_table.get_as<component_physical_t>(entity);

					if (physical.shape == physics_shape_type_e::mesh && editor_blockout_mesh_builder_t::is_derived_collision_guid(physical.collision_mesh))
					{
						physical.collision_mesh = NULL_RESOURCE_HANDLE;

						if (is_selected(entity))
							selected_phys_changed = true;
					}
				}
			}

			release_runtime_mesh(it->second.mesh_guid);
			release_runtime_collision(it->second.collision_guid);
			_tracked_entities.erase(it);
		}

		if (needs_world_resource_load)
			world.load_all_used_resources();

		if (selected_component_added || selected_mesh_changed || selected_phys_changed)
		{
			editor_panel_t* const panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR);

			if (panel != nullptr)
			{
				editor_panel_inspector_t* const inspector = static_cast<editor_panel_inspector_t*>(panel);

				if (selected_component_added)
					inspector->refresh_display();
				else
				{
					if (selected_mesh_changed)
						inspector->refresh_component_reflection(type_id_t<component_mesh_renderer_t>::value);

					if (selected_phys_changed)
						inspector->refresh_component_reflection(type_id_t<component_physical_t>::value);
				}
			}
		}
	}

	bool editor_blockout_controller_t::cook_world_to_cache(world_t& world, const char* cache_dir)
	{
		if (cache_dir == nullptr || cache_dir[0] == '\0')
			return false;

		const ecs_component_table_t&	alive_table		= world.get_component_table(type_id_t<component_alive_t>::value);
		const ecs_component_table_t&	brush_table		= world.get_component_table(type_id_t<component_blockout_brush_t>::value);
		const ecs_component_table_t&	sys_xform_table = world.get_component_table(type_id_t<component_system_transform_t>::value);
		const ecs_component_table_ref_t refs[]			= {alive_table.ref(), brush_table.ref()};
		bool							all_ok			= true;

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const entity_id_t				  brush_entity = row.id;
			const component_blockout_brush_t& brush		   = row.get<component_blockout_brush_t>(1);
			const mat4x3_t					  world_mat	   = sys_xform_table.has(brush_entity) ? sys_xform_table.get_as_const<component_system_transform_t>(brush_entity).abs_mat : mat4x3_t::identity;
			const resource_handle_t			  mesh_guid	   = editor_blockout_mesh_builder_t::derive_mesh_guid(editor_blockout_mesh_builder_t::hash_brush_recipe(brush, world_mat, false));
			const resource_handle_t			  col_guid	   = editor_blockout_mesh_builder_t::derive_collision_guid(editor_blockout_mesh_builder_t::hash_brush_recipe(brush, world_mat, true));

			const string_t mesh_cache = string_t(cache_dir) + std::to_string(mesh_guid) + ".sfg_bin";
			const string_t col_cache  = string_t(cache_dir) + std::to_string(col_guid) + ".sfg_bin";

			if (file_system_t::exists(mesh_cache.c_str()) && (!brush.auto_collider || file_system_t::exists(col_cache.c_str())))
				continue;

			mesh_def_t					 mesh_def = {};
			physics_collision_mesh_def_t col_def  = {};
			bool						 has_col  = false;

			if (!evaluate_entity_defs(world, brush_entity, true, mesh_def, brush.auto_collider ? &col_def : nullptr, has_col))
				continue;

			all_ok = write_cached_mesh(cache_dir, mesh_guid, mesh_def) && all_ok;

			if (has_col)
				all_ok = write_cached_collision(cache_dir, col_guid, col_def, world.get_entity_name(brush_entity)) && all_ok;
		}

		return all_ok;
	}

	bool editor_blockout_controller_t::cook_entity_group_json_to_cache(const nlohmann::json& entity_group_json, const char* cache_dir, vector_t<editor_asset_dependency_t>& out_dependencies)
	{
		if (!entity_group_json.is_object() || cache_dir == nullptr || cache_dir[0] == '\0')
			return false;

		const nlohmann::json entities_json	 = entity_group_json.value<nlohmann::json>("local_entities", nlohmann::json::array());
		const nlohmann::json components_json = entity_group_json.value<nlohmann::json>("components", nlohmann::json::array());

		if (!entities_json.is_array() || !components_json.is_array())
			return true;

		vector_t<json_entity_node_t> nodes = {};
		nodes.reserve(entities_json.size());

		for (const nlohmann::json& e_json : entities_json)
		{
			json_entity_node_t node = {};
			e_json.get_to(node.header);
			nodes.push_back(std::move(node));
		}

		const sid_t			   brush_type_id = type_id_t<component_blockout_brush_t>::value;
		reflection_registry_t& registry		 = reflection_registry_t::get();

		for (const nlohmann::json& comp_json : components_json)
		{
			const sid_t			type_id		= comp_json.value<sid_t>("type", 0);
			const entity_guid_t entity_guid = comp_json.value<entity_guid_t>("entity", NULL_ENTITY_GUID);

			if (type_id != brush_type_id)
				continue;

			for (json_entity_node_t& node : nodes)
			{
				if (node.header.guid != entity_guid)
					continue;

				const nlohmann::json data = comp_json.value<nlohmann::json>("data", nlohmann::json::object());

				if (registry.type_from_json(brush_type_id, &node.brush, nullptr, data))
					node.has_brush = true;

				break;
			}
		}

		for (size_t i = 0; i < nodes.size(); ++i)
			resolve_json_world_mat(nodes, i);

		bool ok = true;

		for (size_t i = 0; i < nodes.size(); ++i)
		{
			const json_entity_node_t& node = nodes[i];

			if (!node.has_brush)
				continue;

			const resource_handle_t mesh_guid  = editor_blockout_mesh_builder_t::derive_mesh_guid(editor_blockout_mesh_builder_t::hash_brush_recipe(node.brush, node.world_mat, false));
			const resource_handle_t col_guid   = editor_blockout_mesh_builder_t::derive_collision_guid(editor_blockout_mesh_builder_t::hash_brush_recipe(node.brush, node.world_mat, true));
			const string_t			mesh_cache = string_t(cache_dir) + std::to_string(mesh_guid) + ".sfg_bin";
			const string_t			col_cache  = string_t(cache_dir) + std::to_string(col_guid) + ".sfg_bin";

			if (file_system_t::exists(mesh_cache.c_str()) && (!node.brush.auto_collider || file_system_t::exists(col_cache.c_str())))
			{
				append_unique_dependency(mesh_guid, resource_type_e::mesh, out_dependencies);

				if (node.brush.auto_collider)
					append_unique_dependency(col_guid, resource_type_e::physics_collision_mesh, out_dependencies);

				continue;
			}

			blockout_solid_t visual_solid = {};

			if (!editor_blockout_mesh_builder_t::build_brush_solid(node.brush, visual_solid, false))
				continue;

			const blockout_uv_params_t uv_params{
				.world_matrix = node.world_mat,
				.uv_scale	  = node.brush.uv_scale,
				.uv_offset	  = node.brush.uv_offset,
				.uv_rotation  = node.brush.uv_rotation,
				.uv_mode	  = node.brush.uv_mode,
			};

			mesh_def_t mesh_def = {};

			if (editor_blockout_mesh_builder_t::build_mesh_def_from_solid(visual_solid, uv_params, node.header.name.c_str(), true, mesh_def))
			{
				ok = write_cached_mesh(cache_dir, mesh_guid, mesh_def) && ok;
				append_unique_dependency(mesh_guid, resource_type_e::mesh, out_dependencies);
			}

			if (node.brush.auto_collider)
			{
				physics_collision_mesh_def_t col_def = {};
				bool						 built	 = false;

				if (node.brush.shape == blockout_shape_e::stairs && node.brush.smooth_stair_collision)
				{
					blockout_solid_t col_solid = {};

					if (editor_blockout_mesh_builder_t::build_brush_solid(node.brush, col_solid, true))
						built = editor_blockout_mesh_builder_t::build_collision_def_from_solid(col_solid, col_def);
				}
				else
					built = editor_blockout_mesh_builder_t::build_collision_def_from_solid(visual_solid, col_def);

				if (built)
				{
					ok = write_cached_collision(cache_dir, col_guid, col_def, node.header.name.c_str()) && ok;
					append_unique_dependency(col_guid, resource_type_e::physics_collision_mesh, out_dependencies);
				}
			}
		}

		return ok;
	}

	bool editor_blockout_controller_t::cook_world_json_to_cache(const nlohmann::json& world_json, const char* cache_dir, vector_t<editor_asset_dependency_t>& out_dependencies)
	{
		if (!world_json.is_object())
			return false;

		const nlohmann::json root_entities = world_json.value<nlohmann::json>("root_entities", nlohmann::json::array());

		if (!root_entities.is_array())
			return true;

		bool ok = true;

		for (const nlohmann::json& entity_group_json : root_entities)
			ok = cook_entity_group_json_to_cache(entity_group_json, cache_dir, out_dependencies) && ok;

		return ok;
	}

	bool editor_blockout_controller_t::bake_entity_to_static_mesh(editor_world_handle_t world_handle, entity_id_t entity, blockout_bake_result_t* out_result)
	{
		if (out_result != nullptr)
			*out_result = {};

		if (world_handle.is_null() || entity == NULL_ENTITY_ID)
			return false;

		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(world_handle);

		if (editor_world == nullptr)
			return false;

		world_t& world = editor_world->get_world();

		if (!world.is_alive(entity))
			return false;

		const entity_id_t target = entity;

		mesh_def_t					 mesh_def = {};
		physics_collision_mesh_def_t col_def  = {};
		bool						 has_col  = false;

		if (!evaluate_entity_defs(world, target, false, mesh_def, &col_def, has_col))
		{
			SFG_ERR("failed to evaluate blockout geometry for static mesh bake");
			return false;
		}

		editor_asset_manager_t& asset_manager = editor_asset_manager_t::get();
		const string_t&			assets_path	  = editor_project_t::get()._runtime.assets_path;
		const string_t			target_dir	  = assets_path + "blockout/";

		if (!file_system_t::ensure_directory(target_dir.c_str()))
		{
			SFG_ERR("failed to create blockout export directory: {0}", target_dir.c_str());
			return false;
		}

		asset_manager.get_operations().rescan_folders();

		const string_t base_stem = sanitize_asset_stem(world.get_entity_name(target));
		string_t	   mesh_stem = base_stem;
		u32			   suffix	 = 1;

		while (file_system_t::exists((target_dir + mesh_stem + ".sfg_asset").c_str()) || file_system_t::exists((target_dir + mesh_stem + ".sfg_mesh").c_str()))
		{
			mesh_stem = base_stem + "_" + std::to_string(suffix);
			++suffix;
		}

		// write raw .sfg_mesh and its .sfg_asset
		ostream_t raw_mesh_stream = {};

		if (!mesh_cooker_t::serialize_raw_blob(mesh_def, raw_mesh_stream))
			return false;

		const string_t mesh_blob_path = target_dir + mesh_stem + ".sfg_mesh";

		if (!write_compressed_raw_blob(mesh_blob_path.c_str(), raw_mesh_stream))
			return false;

		const mesh_cook_config_t mesh_cook_cfg = {.optimize_mesh = true};
		nlohmann::json			 mesh_cook_j   = nlohmann::json::object();
		reflection_registry_t::get().type_to_json(type_id_t<mesh_cook_config_t>::value, const_cast<mesh_cook_config_t*>(&mesh_cook_cfg), nullptr, mesh_cook_j);

		nlohmann::json mesh_meta	   = nlohmann::json::object();
		mesh_meta["preview_materials"] = nlohmann::json::array();

		const ecs_component_table_t& mesh_table = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);

		if (mesh_table.has(target))
		{
			const component_mesh_renderer_t& renderer = mesh_table.get_as_const<component_mesh_renderer_t>(target);

			for (resource_handle_t mat : renderer.materials)
				mesh_meta["preview_materials"].push_back(mat);
		}

		const string_t					mesh_source_rel	 = string_t("blockout/") + mesh_stem + ".sfg_mesh";
		const sid_t						mesh_source_guid = TO_SID(mesh_source_rel);
		const sid_t						folder_guid		 = TO_SID("blockout/");
		editor_asset_import_callbacks_t empty_callbacks	 = {};
		sid_t							baked_mesh_guid	 = NULL_SID;

		if (!editor_asset_importer_t::write_asset_and_emit(assets_path, target_dir.c_str(), mesh_stem.c_str(), "mesh"_hs, mesh_source_guid, mesh_source_rel, folder_guid, {}, mesh_cook_j.dump(), mesh_meta.dump(), true, empty_callbacks, &baked_mesh_guid))
			return false;

		// optionally write raw .sfg_col and its .sfg_asset
		sid_t baked_col_guid = NULL_SID;

		if (has_col)
		{
			ostream_t raw_col_stream = {};

			if (physics_collision_mesh_cooker_t::serialize_raw_blob(col_def, raw_col_stream))
			{
				const string_t col_stem		 = mesh_stem + "_collision";
				const string_t col_blob_path = target_dir + col_stem + ".sfg_col";

				if (write_compressed_raw_blob(col_blob_path.c_str(), raw_col_stream))
				{
					const physics_collision_mesh_cook_config_t col_cfg = {.optimize_mesh = true};
					nlohmann::json							   col_j   = nlohmann::json::object();
					reflection_registry_t::get().type_to_json(type_id_t<physics_collision_mesh_cook_config_t>::value, const_cast<physics_collision_mesh_cook_config_t*>(&col_cfg), nullptr, col_j);

					const string_t col_source_rel  = string_t("blockout/") + col_stem + ".sfg_col";
					const sid_t	   col_source_guid = TO_SID(col_source_rel);

					editor_asset_importer_t::write_asset_and_emit(assets_path, target_dir.c_str(), col_stem.c_str(), "physics_collision_mesh"_hs, col_source_guid, col_source_rel, folder_guid, {}, col_j.dump(), {}, true, empty_callbacks, &baked_col_guid);
				}
			}
		}

		// register the newly written source and asset files into the asset manager
		asset_manager.get_operations().rescan_folders();
		asset_manager.get_operations().rescan_sources();
		asset_manager.get_operations().rescan_assets();

		// cook synchronously once with the real asset fingerprint before binding in the world,
		// avoiding any Windows file-sharing race between background cook replacement and main-thread resource loading
		string_t project_cache = editor_project_t::get()._runtime.cache_path;
		file_system_t::fix_path_end_slash(project_cache);

		const auto cook_baked_asset = [&](sid_t guid) -> bool {
			const editor_asset_t*			 asset		= asset_manager.find_asset(guid);
			const editor_asset_descriptor_t* descriptor = asset != nullptr ? asset_manager.find_descriptor(asset->descriptor) : nullptr;

			if (asset == nullptr || descriptor == nullptr || descriptor->cook_fn == nullptr)
				return false;

			string_t source_full_path = {};

			if (descriptor->file_source && !asset_manager.resolve_source_full_path(asset->source_guid, source_full_path))
				return false;

			const string_t asset_name  = !asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset->runtime.relative_path) : string_t("asset");
			const u64	   fingerprint = editor_asset_cooker_t::compute_cook_fingerprint(*descriptor, source_full_path.c_str(), asset->embedded_source, asset->cook_options);
			const string_t cache_path  = project_cache + std::to_string(guid) + ".sfg_bin";

			const editor_asset_cook_context_t ctx = {
				.asset_name		  = asset_name.c_str(),
				.source_full_path = source_full_path.c_str(),
				.embedded_source  = &asset->embedded_source,
				.cook_options	  = &asset->cook_options,
				.user_data		  = descriptor->cook_user_data,
				.asset_guid		  = guid,
			};

			const bool cooked = editor_asset_cooker_t::cook_to_cache(descriptor->cook_fn, ctx, fingerprint, project_cache.c_str(), cache_path.c_str());
			asset_manager.on_asset_cook_finished(guid, fingerprint, cooked);
			return cooked;
		};

		const bool mesh_cooked = cook_baked_asset(baked_mesh_guid);
		const bool col_cooked  = baked_col_guid != NULL_SID ? cook_baked_asset(baked_col_guid) : false;

		if (!mesh_cooked)
		{
			SFG_ERR("failed to cook baked blockout mesh {0}", baked_mesh_guid);
			return false;
		}

		sid_t		 created_guids[2] = {baked_mesh_guid, baked_col_guid};
		const size_t created_count	  = baked_col_guid != NULL_SID ? 2u : 1u;
		asset_manager.get_operations().notify_assets_action(editor_asset_action_e::created, {.data = created_guids, .size = created_count});

		sid_t  cooked_guids[2] = {baked_mesh_guid, col_cooked ? baked_col_guid : NULL_SID};
		size_t cooked_count	   = col_cooked ? 2u : 1u;
		asset_manager.get_operations().notify_assets_action(editor_asset_action_e::cooked, {.data = cooked_guids, .size = cooked_count});

		// swap entity to static mesh + static collision and strip blockout component
		ecs_component_table_t& mut_mesh_table  = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		ecs_component_table_t& mut_phys_table  = world.get_component_table(type_id_t<component_physical_t>::value);
		ecs_component_table_t& mut_brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);

		component_mesh_renderer_t& renderer = mut_mesh_table.add_or_get_as<component_mesh_renderer_t>(target);
		renderer.mesh						= baked_mesh_guid;

		if (baked_col_guid != NULL_SID)
		{
			component_physical_t& physical = mut_phys_table.add_or_get_as<component_physical_t>(target);
			physical.motion_type		   = physics_motion_type_e::static_body;
			physical.shape				   = physics_shape_type_e::mesh;
			physical.collision_mesh		   = baked_col_guid;
		}

		if (mut_brush_table.has(target))
			mut_brush_table.remove(target);

		editor_world->get_blockout_controller().sync(world, false, &editor_world->get_edit_context());
		world.scan_for_resources(target, true);
		editor_world->get_edit_context().apply_entity_selection({.data = &target, .size = 1}, target);
		editor_world_controller_t::get().mark_world_dirty(world_handle);
		editor_world->get_input_controller().show_toast("Baked to assets/blockout/", 2.0f);

		if (out_result != nullptr)
		{
			const editor_asset_t* mesh_asset = asset_manager.find_asset(baked_mesh_guid);
			const editor_asset_t* col_asset	 = baked_col_guid != NULL_SID ? asset_manager.find_asset(baked_col_guid) : nullptr;

			out_result->target_entity			= target;
			out_result->mesh_asset_guid			= baked_mesh_guid;
			out_result->collision_asset_guid	= baked_col_guid;
			out_result->mesh_relative_path		= mesh_asset != nullptr ? mesh_asset->runtime.relative_path : "";
			out_result->collision_relative_path = col_asset != nullptr ? col_asset->runtime.relative_path : "";
		}

		return true;
	}
}
