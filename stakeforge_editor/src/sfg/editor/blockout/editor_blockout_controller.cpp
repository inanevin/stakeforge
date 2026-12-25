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
#include "editor/editor_world_controller.hpp"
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

		struct blockout_state_t
		{
			static inline constexpr size_t SETTINGS_OFFSET = offsetof(component_blockout_brush_t, size);
			static inline constexpr size_t SETTINGS_SIZE   = offsetof(component_blockout_brush_t, smooth_stair_collision) + sizeof(bool) - SETTINGS_OFFSET;

			resource_handle_t mesh					  = NULL_RESOURCE_HANDLE;
			resource_handle_t collision				  = NULL_RESOURCE_HANDLE;
			u64				  polygon_hash			  = 0;
			u8				  settings[SETTINGS_SIZE] = {};
			mat4x3_t		  world_matrix			  = mat4x3_t::identity;
		};

		void release_outputs(const blockout_state_t& state)
		{
			resource_manager_t& rm = resource_manager_t::get();

			if (state.mesh != NULL_RESOURCE_HANDLE)
				rm.unload_resource(state.mesh);

			if (state.collision != NULL_RESOURCE_HANDLE)
				rm.unload_resource(state.collision);
		}

		template <typename Cooker, typename Def> bool acquire_output(resource_handle_t handle, resource_type_e type, const Def* def, ostream_t& stream)
		{
			resource_manager_t& rm = resource_manager_t::get();

			if (def == nullptr)
				return rm.load_resource(handle, type) == resource_state_e::ready;

			resource_header_t header = {};

			if (!Cooker::cook_from_def(*def, header, stream, false))
				return false;

			istream_t input = {};
			input.open(stream.get_raw(), stream.get_size());
			return rm.load_resource_runtime(handle, type, input) == resource_state_e::ready;
		}

		bool update_outputs(blockout_state_t& state, const component_blockout_brush_t& brush, const mat4x3_t& matrix, const char* name, bool optimize, blockout_build_context_t& build, ostream_t& stream)
		{
			using builder								   = editor_blockout_mesh_builder_t;
			resource_manager_t&			  rm			   = resource_manager_t::get();
			const resource_handle_t		  mesh			   = builder::derive_mesh_guid(builder::hash_brush_recipe(brush, matrix, false));
			const resource_handle_t		  collision		   = brush.auto_collider ? builder::derive_collision_guid(builder::hash_brush_recipe(brush, matrix, true)) : NULL_RESOURCE_HANDLE;
			const bool					  change_mesh	   = mesh != state.mesh;
			const bool					  change_collision = collision != state.collision;
			mesh_def_t*					  build_mesh	   = change_mesh && !rm.is_ready(mesh) ? &build.mesh : nullptr;
			physics_collision_mesh_def_t* build_collision  = change_collision && brush.auto_collider && !rm.is_ready(collision) ? &build.collision : nullptr;

			if (!builder::build_defs(brush, matrix, name, optimize, build.solid, build_mesh, build_collision))
				return false;

			if (change_mesh && !acquire_output<mesh_cooker_t>(mesh, resource_type_e::mesh, build_mesh, stream))
				return false;

			if (change_collision && brush.auto_collider && !acquire_output<physics_collision_mesh_cooker_t>(collision, resource_type_e::physics_collision_mesh, build_collision, stream))
			{
				if (change_mesh)
					rm.unload_resource(mesh);

				return false;
			}

			if (change_mesh && state.mesh != NULL_RESOURCE_HANDLE)
				rm.unload_resource(state.mesh);

			if (change_collision && state.collision != NULL_RESOURCE_HANDLE)
				rm.unload_resource(state.collision);

			state.mesh		= mesh;
			state.collision = collision;
			return true;
		}
	}

	void editor_blockout_controller_t::init()
	{
		_states.init(ecs_component_table_t::make_component_desc("component_system_blockout"_hs, sizeof(blockout_state_t), alignof(blockout_state_t), ecs_component_type_flags_none, "component_system_blockout"));
	}

	void editor_blockout_controller_t::uninit()
	{
		const ecs_component_table_ref_t refs[] = {_states.ref()};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			release_outputs(row.get<blockout_state_t>(0));

		_states.uninit();
		_build = {};
		_payload.destroy();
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

		const component_blockout_brush_t& brush		= brush_table.get_as_const<component_blockout_brush_t>(entity);
		blockout_solid_t				  scratch	= {};
		const bool						  collision = brush.auto_collider && out_collision_def != nullptr;

		if (!editor_blockout_mesh_builder_t::build_defs(brush, world_mat, entity_name, optimize_mesh, scratch, &out_mesh_def, collision ? out_collision_def : nullptr))
			return false;

		out_has_collision = collision;
		return true;
	}

	bool editor_blockout_controller_t::sync(world_t& world, bool interactive_drag, editor_world_edit_context_t* edit_context)
	{
		ecs_component_table_t& brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);

		if (brush_table.is_empty() && _states.is_empty())
			return true;

		ecs_component_table_t&			mesh_table				  = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
		ecs_component_table_t&			physical_table			  = world.get_component_table(type_id_t<component_physical_t>::value);
		const ecs_component_table_t&	sys_xform_table			  = world.get_component_table(type_id_t<component_system_transform_t>::value);
		const span_t<const entity_id_t> selected_entities		  = edit_context != nullptr ? edit_context->get_selected_entities() : span_t<const entity_id_t>{};
		bool							selected_component_added  = false;
		bool							selected_mesh_changed	  = false;
		bool							selected_phys_changed	  = false;
		bool							needs_world_resource_load = false;

		auto is_selected = [&](entity_id_t entity) -> bool { return selected_entities.size != 0 && std::find(selected_entities.data, selected_entities.data + selected_entities.size, entity) != selected_entities.data + selected_entities.size; };

		bool							selected_brush_changed = false;
		bool							success				   = true;
		const ecs_component_table_ref_t removed_refs[]		   = {_states.ref(), !brush_table.ref()};
		frame_vector_t<entity_id_t>		removed				   = {};

		for (const ecs_query_row_t& row : ecs_t::inner_join({.data = removed_refs, .size = std::size(removed_refs)}))
			removed.push_back(row.id);

		for (entity_id_t entity : removed)
		{
			const blockout_state_t&	   state	= _states.get_as_const<blockout_state_t>(entity);
			component_mesh_renderer_t* renderer = mesh_table.find_as<component_mesh_renderer_t>(entity);
			component_physical_t*	   physical = physical_table.find_as<component_physical_t>(entity);

			if (renderer != nullptr && state.mesh != NULL_RESOURCE_HANDLE && renderer->mesh == state.mesh)
			{
				renderer->mesh = NULL_RESOURCE_HANDLE;
				selected_mesh_changed |= is_selected(entity);
			}

			if (physical != nullptr && state.collision != NULL_RESOURCE_HANDLE && physical->collision_mesh == state.collision)
			{
				physical->collision_mesh = NULL_RESOURCE_HANDLE;
				selected_phys_changed |= is_selected(entity);
			}

			release_outputs(state);
			_states.remove(entity);
		}

		const ecs_component_table_ref_t refs[] = {
			brush_table.ref(),
			sys_xform_table.ref(),
			_states.ref().optional(),
			mesh_table.ref().optional(),
			physical_table.ref().optional(),
		};

		frame_vector_t<entity_id_t> changed = {};

		for (ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
		{
			const entity_id_t				 entity	  = row.id;
			component_blockout_brush_t&		 brush	  = row.get_mutable<component_blockout_brush_t>(0);
			const mat4x3_t&					 matrix	  = row.get<component_system_transform_t>(1).abs_mat;
			const blockout_state_t*			 state	  = static_cast<const blockout_state_t*>(row.components[2]);
			const component_mesh_renderer_t* renderer = static_cast<const component_mesh_renderer_t*>(row.components[3]);
			const component_physical_t*		 physical = static_cast<const component_physical_t*>(row.components[4]);
			const bool						 polygon  = brush.shape == blockout_shape_e::poly_extrude;

			if (polygon && brush.poly_points.size() < 3)
			{
				editor_blockout_mesh_builder_t::ensure_default_poly_points(brush);
				selected_brush_changed |= is_selected(entity);
			}

			if (state == nullptr || renderer == nullptr || renderer->mesh != state->mesh || renderer->materials.empty() ||
				(brush.auto_collider && (physical == nullptr || physical->shape != physics_shape_type_e::mesh || physical->motion_type != physics_motion_type_e::static_body || physical->collision_mesh != state->collision)))
			{
				changed.push_back(entity);
				continue;
			}

			const u8* settings = reinterpret_cast<const u8*>(&brush) + blockout_state_t::SETTINGS_OFFSET;

			if (state->mesh == NULL_RESOURCE_HANDLE || SFG_MEMCMP(state->settings, settings, sizeof(state->settings)) != 0 || (brush.uv_mode == blockout_uv_mode_e::world_box && SFG_MEMCMP(&matrix, &state->world_matrix, sizeof(matrix)) != 0) ||
				(polygon && state->polygon_hash != hashing_t::hash_u64(brush.poly_points.data(), brush.poly_points.size() * sizeof(blockout_poly_point_t))))
				changed.push_back(entity);
		}

		for (entity_id_t entity : changed)
		{
			const component_blockout_brush_t& brush				 = brush_table.get_as_const<component_blockout_brush_t>(entity);
			const mat4x3_t&					  matrix			 = sys_xform_table.get_as_const<component_system_transform_t>(entity).abs_mat;
			blockout_state_t&				  state				 = _states.add_or_get_as<blockout_state_t>(entity);
			const resource_handle_t			  previous_collision = state.collision;
			const bool						  first				 = state.mesh == NULL_RESOURCE_HANDLE;

			if (!update_outputs(state, brush, matrix, world.get_entity_name(entity), !interactive_drag, _build, _payload))
			{
				SFG_ERR("failed to generate blockout resources for {0}", world.get_entity_name(entity));
				success = false;
				continue;
			}

			state.polygon_hash = brush.shape == blockout_shape_e::poly_extrude ? hashing_t::hash_u64(brush.poly_points.data(), brush.poly_points.size() * sizeof(blockout_poly_point_t)) : 0;
			state.world_matrix = matrix;
			SFG_MEMCPY(state.settings, reinterpret_cast<const u8*>(&brush) + blockout_state_t::SETTINGS_OFFSET, sizeof(state.settings));

			const bool				   selected = is_selected(entity);
			component_mesh_renderer_t* renderer = mesh_table.find_as<component_mesh_renderer_t>(entity);
			component_physical_t*	   physical = physical_table.find_as<component_physical_t>(entity);

			if (renderer == nullptr)
			{
				renderer = &mesh_table.add_or_get_as<component_mesh_renderer_t>(entity);
				selected_component_added |= selected;
			}

			const bool default_material = renderer->materials.empty();

			if (default_material)
				renderer->materials.push_back(DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);

			if (renderer->mesh != state.mesh || default_material)
			{
				renderer->mesh = state.mesh;
				selected_mesh_changed |= selected;
			}

			if (first || default_material)
			{
				for (resource_handle_t material : renderer->materials)
				{
					if (material != NULL_RESOURCE_HANDLE)
						needs_world_resource_load |= world.add_resource(resource_type_e::material, material);
				}
			}

			if (brush.auto_collider)
			{
				if (physical == nullptr)
				{
					physical = &physical_table.add_or_get_as<component_physical_t>(entity);
					selected_component_added |= selected;
				}

				if (physical->motion_type != physics_motion_type_e::static_body || physical->shape != physics_shape_type_e::mesh || physical->collision_mesh != state.collision)
				{
					physical->motion_type	 = physics_motion_type_e::static_body;
					physical->shape			 = physics_shape_type_e::mesh;
					physical->collision_mesh = state.collision;
					selected_phys_changed |= selected;
				}

				if ((first || previous_collision == NULL_RESOURCE_HANDLE) && physical->physical_material != NULL_RESOURCE_HANDLE)
					needs_world_resource_load |= world.add_resource(resource_type_e::physical_material, physical->physical_material);
			}
			else if (physical != nullptr && previous_collision != NULL_RESOURCE_HANDLE && physical->collision_mesh == previous_collision)
			{
				physical->collision_mesh = NULL_RESOURCE_HANDLE;
				selected_phys_changed |= selected;
			}
		}

		if (needs_world_resource_load)
			world.load_all_used_resources();

		if (selected_component_added)
			edit_context->notify_selected_component_changed(NULL_SID);
		else
		{
			if (selected_mesh_changed)
				edit_context->notify_selected_component_changed(type_id_t<component_mesh_renderer_t>::value);

			if (selected_phys_changed)
				edit_context->notify_selected_component_changed(type_id_t<component_physical_t>::value);

			if (selected_brush_changed)
				edit_context->notify_selected_component_changed(type_id_t<component_blockout_brush_t>::value);
		}

		return success;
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

		while (file_system_t::exists((target_dir + mesh_stem + ".sfg_asset").c_str()) || file_system_t::exists((target_dir + mesh_stem + ".sfg_mesh").c_str()) ||
			   (has_col && (file_system_t::exists((target_dir + mesh_stem + "_collision.sfg_asset").c_str()) || file_system_t::exists((target_dir + mesh_stem + "_collision.sfg_col").c_str()))))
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

		mesh_cook_config_t mesh_cook_cfg = {.optimize_mesh = true};
		nlohmann::json	   mesh_cook_j	 = nlohmann::json::object();

		if (!reflection_registry_t::get().type_to_json(type_id_t<mesh_cook_config_t>::value, &mesh_cook_cfg, nullptr, mesh_cook_j))
			return false;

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
			const string_t col_stem		  = mesh_stem + "_collision";
			const string_t col_blob_path  = target_dir + col_stem + ".sfg_col";
			ostream_t	   raw_col_stream = {};

			if (!physics_collision_mesh_cooker_t::serialize_raw_blob(col_def, raw_col_stream) || !write_compressed_raw_blob(col_blob_path.c_str(), raw_col_stream))
				return false;

			physics_collision_mesh_cook_config_t col_cfg = {.optimize_mesh = true};
			nlohmann::json						 col_j	 = nlohmann::json::object();

			if (!reflection_registry_t::get().type_to_json(type_id_t<physics_collision_mesh_cook_config_t>::value, &col_cfg, nullptr, col_j))
				return false;

			const string_t col_source_rel  = string_t("blockout/") + col_stem + ".sfg_col";
			const sid_t	   col_source_guid = TO_SID(col_source_rel);

			if (!editor_asset_importer_t::write_asset_and_emit(assets_path, target_dir.c_str(), col_stem.c_str(), "physics_collision_mesh"_hs, col_source_guid, col_source_rel, folder_guid, {}, col_j.dump(), {}, true, empty_callbacks, &baked_col_guid))
				return false;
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

		if (!cook_baked_asset(baked_mesh_guid) || (has_col && (baked_col_guid == NULL_SID || !cook_baked_asset(baked_col_guid))))
		{
			SFG_ERR("failed to cook baked blockout resources for mesh {0}", baked_mesh_guid);
			return false;
		}

		sid_t		 created_guids[2] = {baked_mesh_guid, baked_col_guid};
		const size_t created_count	  = baked_col_guid != NULL_SID ? 2u : 1u;
		asset_manager.get_operations().notify_assets_action(editor_asset_action_e::created, {.data = created_guids, .size = created_count});
		asset_manager.get_operations().notify_assets_action(editor_asset_action_e::cooked, {.data = created_guids, .size = created_count});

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
