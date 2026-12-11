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

#include "editor/assets/editor_asset_spawn.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_command_entity_util.hpp"
#include "editor/commands/editor_command_prefab_spawn.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_def.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		struct asset_spawn_payload_t
		{
			resource_handle_t	  materials[decltype(component_mesh_renderer_t::materials)::capacity] = {};
			resource_handle_t	  mesh																  = NULL_RESOURCE_HANDLE;
			resource_handle_t	  skeleton															  = NULL_RESOURCE_HANDLE;
			resource_handle_t	  asset																  = NULL_RESOURCE_HANDLE;
			sid_t				  descriptor														  = NULL_SID;
			entity_guid_t		  guid																  = NULL_ENTITY_GUID;
			vec3f_t				  position															  = vec3f_t::zero;
			chunk_handle32_t	  name																  = {};
			chunk_handle32_t	  previous_selection												  = {};
			editor_world_handle_t world																  = {};
			entity_guid_t		  parent_guid														  = NULL_ENTITY_GUID;
			entity_guid_t		  previous_anchor_guid												  = NULL_ENTITY_GUID;
			u32					  material_count													  = 0;
			bool				  skinned															  = false;
			bool				  place																  = false;
		};

		static_assert(std::is_trivially_copyable_v<asset_spawn_payload_t>);
		static_assert(decltype(component_mesh_renderer_t::materials)::capacity == decltype(component_skinned_mesh_renderer_t::materials)::capacity);

		resource_handle_t find_skeleton_for_mesh(resource_handle_t mesh_guid)
		{
			if (mesh_guid == NULL_RESOURCE_HANDLE)
				return NULL_RESOURCE_HANDLE;

			resource_handle_t matched = NULL_RESOURCE_HANDLE;

			for (const auto& pair : editor_asset_manager_t::get().get_assets())
			{
				const editor_asset_t& asset = pair.second;

				if (asset.descriptor != "skeleton"_hs || asset.editor_metadata.empty())
					continue;

				const nlohmann::json metadata = nlohmann::json::parse(asset.editor_metadata, nullptr, false);

				if (metadata.is_discarded() || !metadata.is_object())
					continue;

				if (metadata.value<resource_handle_t>("preview_mesh", NULL_RESOURCE_HANDLE) != mesh_guid)
					continue;

				if (matched != NULL_RESOURCE_HANDLE)
					return NULL_RESOURCE_HANDLE;

				matched = asset.guid;
			}

			return matched;
		}

		bool asset_spawn_undo(editor_command_system_t& system, editor_command_t& command)
		{
			asset_spawn_payload_t& payload		= system.get_payload_as<asset_spawn_payload_t>(command);
			editor_world_t&		   editor_world = *editor_world_controller_t::get().get_editor_world(payload.world);
			const entity_id_t	   entity		= editor_world.get_world().find_by_guid(payload.guid);

			if (entity == NULL_ENTITY_ID)
				return false;

			editor_world.get_world().destroy_entity_tree(entity);

			editor_command_entity_util_t::restore_selection(payload.world, system.get_aux_data(), payload.previous_selection, payload.previous_anchor_guid);

			return true;
		}

		bool asset_spawn_redo(editor_command_system_t& system, editor_command_t& command)
		{
			asset_spawn_payload_t& payload		= system.get_payload_as<asset_spawn_payload_t>(command);
			editor_world_t&		   editor_world = *editor_world_controller_t::get().get_editor_world(payload.world);
			world_t&			   world		= editor_world.get_world();
			const entity_id_t	   parent		= world.find_by_guid(payload.parent_guid);

			if (payload.parent_guid != NULL_ENTITY_GUID && parent == NULL_ENTITY_ID)
				return false;

			if (world.find_by_guid(payload.guid) != NULL_ENTITY_ID)
				return false;

			const entity_id_t entity = world.create_entity(system.get_aux_data().get_text(payload.name), payload.guid);

			if (parent != NULL_ENTITY_ID)
				world.attach_to(entity, parent);

			if (payload.place)
			{
				const mat4x3_t parent_matrix = world.calculate_entity_parent_abs_matrix(entity);
				world.set_entity_pos_local(entity, world_t::abs_pos_to_local(payload.position, parent_matrix));
			}

			if (payload.skinned)
			{
				component_skinned_mesh_renderer_t& renderer = world.get_component_table<component_skinned_mesh_renderer_t>().add_or_get_as<component_skinned_mesh_renderer_t>(entity);
				renderer.mesh								= payload.mesh;
				renderer.skeleton							= payload.skeleton;

				for (u32 i = 0; i < payload.material_count; ++i)
					renderer.materials.push_back(payload.materials[i]);
			}

			else
			{
				component_mesh_renderer_t& renderer = world.get_component_table<component_mesh_renderer_t>().add_or_get_as<component_mesh_renderer_t>(entity);
				renderer.mesh						= payload.mesh;

				for (u32 i = 0; i < payload.material_count; ++i)
					renderer.materials.push_back(payload.materials[i]);
			}

			if (payload.descriptor == "animation_library"_hs)
				world.get_component_table<component_animation_library_t>().add_or_get_as<component_animation_library_t>(entity).animation_library = payload.asset;
			else if (payload.descriptor == "animation"_hs)
				world.get_component_table<component_animation_player_t>().add_or_get_as<component_animation_player_t>(entity).animation = payload.asset;
			else if (payload.descriptor == "ragdoll"_hs)
				world.get_component_table<component_ragdoll_t>().add_or_get_as<component_ragdoll_t>(entity).ragdoll = payload.asset;

			world.scan_for_resources(entity, true);
			payload.guid = world.get_entity_guid(entity);
			editor_world.get_edit_context().apply_entity_selection({.data = &entity, .size = 1}, entity);

			return true;
		}

		bool asset_spawn_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			asset_spawn_payload_t& payload = system.get_payload_as<asset_spawn_payload_t>(command);
			system.get_aux_data().free(payload.name);

			if (payload.previous_selection)
				system.get_aux_data().free(payload.previous_selection);

			return true;
		}

		bool spawn_asset(const editor_asset_spawn_desc_t& desc, const editor_asset_t& asset)
		{
			const editor_asset_manager_t& assets = editor_asset_manager_t::get();
			const world_t&				  world	 = editor_world_controller_t::get().get_editor_world(desc.world)->get_world();
			asset_spawn_payload_t		  payload{.asset = asset.guid, .descriptor = asset.descriptor, .world = desc.world, .parent_guid = world.get_entity_guid(desc.parent)};

			if (asset.descriptor == "prefab"_hs)
				return editor_command_prefab_spawn_t::spawn(desc.world, asset.guid, desc.parent, desc.world_position) != NULL_ENTITY_ID;

			if (asset.descriptor == "material"_hs)
			{
				payload.mesh		   = DEFAULT_MESH_SPHERE_GUID;
				payload.materials[0]   = asset.guid;
				payload.material_count = 1;
			}
			else if (asset.descriptor == "mesh"_hs)
			{
				payload.mesh = asset.guid;
			}
			else if (asset.descriptor == "animation"_hs)
			{
				animation_def_t animation = {};

				if (!assets.load_animation_def(asset.guid, animation))
					return false;

				payload.mesh	 = animation.preview_mesh;
				payload.skeleton = animation.preview_skeleton;
			}
			else if (asset.descriptor == "animation_library"_hs)
			{
				animation_library_def_t library = {};
				const nlohmann::json	source	= asset.embedded_source.empty() ? nlohmann::json{} : nlohmann::json::parse(asset.embedded_source, nullptr, false);

				if (source.is_discarded() || !source.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<animation_library_def_t>::value, &library, nullptr, source))
				{
					SFG_ERR("failed to read animation library {0} for spawning", asset.guid);
					return false;
				}

				payload.skeleton = library.skeleton;
			}
			else if (asset.descriptor == "ragdoll"_hs)
			{
				ragdoll_def_t		 ragdoll = {};
				const nlohmann::json source	 = asset.embedded_source.empty() ? nlohmann::json{} : nlohmann::json::parse(asset.embedded_source, nullptr, false);

				if (source.is_discarded() || !source.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<ragdoll_def_t>::value, &ragdoll, nullptr, source))
				{
					SFG_ERR("failed to read ragdoll {0} for spawning", asset.guid);
					return false;
				}

				payload.skeleton = ragdoll.target_skeleton;
			}
			else
			{
				return false;
			}

			if (asset.descriptor != "material"_hs)
			{
				if (asset.descriptor != "mesh"_hs)
				{
					skeleton_def_t skeleton = {};

					if (!assets.load_skeleton_def(payload.skeleton, skeleton))
					{
						SFG_WARN("asset {0} needs a valid skeleton before it can be spawned", asset.guid);
						return false;
					}

					if (payload.mesh == NULL_RESOURCE_HANDLE)
						payload.mesh = skeleton.preview_mesh;
				}

				mesh_def_t mesh = {};

				if (!assets.load_mesh_def(payload.mesh, mesh))
				{
					SFG_WARN("asset {0} needs a valid preview mesh before it can be spawned", asset.guid);
					return false;
				}

				payload.skinned = !mesh.skinned_primitives.empty();

				if (payload.skinned && payload.skeleton == NULL_RESOURCE_HANDLE)
					payload.skeleton = find_skeleton_for_mesh(payload.mesh);

				if (payload.skinned && payload.skeleton == NULL_RESOURCE_HANDLE)
				{
					SFG_WARN("skinned mesh {0} needs a unique skeleton preview-mesh association before it can be spawned", payload.mesh);
					return false;
				}

				if (asset.descriptor == "ragdoll"_hs && !payload.skinned)
				{
					SFG_WARN("ragdoll {0} needs a skinned preview mesh", asset.guid);
					return false;
				}

				payload.material_count = 1;

				for (const primitive_static_def_t& primitive : mesh.static_primitives)
				{
					if (primitive.material_index != UINT32_MAX)
						payload.material_count = std::max(payload.material_count, primitive.material_index + 1);
				}

				for (const primitive_skinned_def_t& primitive : mesh.skinned_primitives)
				{
					if (primitive.material_index != UINT32_MAX)
						payload.material_count = std::max(payload.material_count, primitive.material_index + 1);
				}

				if (payload.material_count > std::size(payload.materials))
				{
					SFG_WARN("mesh {0} uses more material slots than a renderer supports", payload.mesh);
					return false;
				}

				for (u32 i = 0; i < payload.material_count; ++i)
					payload.materials[i] = i < mesh.preview_materials.size() && mesh.preview_materials[i] != NULL_RESOURCE_HANDLE ? mesh.preview_materials[i] : DEFAULT_OPAQUE_MATERIAL_ASSET_GUID;
			}

			if (desc.world_position != nullptr)
			{
				payload.position = *desc.world_position;
				payload.place	 = true;
			}

			editor_world_edit_context_t&	context	  = editor_world_controller_t::get().get_editor_world(desc.world)->get_edit_context();
			editor_command_system_t&		system	  = editor_command_system_t::get();
			const span_t<const entity_id_t> selection = context.get_selected_entities();
			const string_t					name	  = !asset.runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset.runtime.relative_path) : "Asset";
			payload.name							  = system.get_aux_data().allocate_text(!name.empty() ? name.c_str() : "Asset");
			payload.previous_anchor_guid			  = world.get_entity_guid(context.get_entity_anchor());

			payload.previous_selection = editor_command_entity_util_t::capture_entities(world, system.get_aux_data(), selection);

			const editor_command_handle_t command = system.issue_command(
				{
					.undo			   = asset_spawn_undo,
					.redo			   = asset_spawn_redo,
					.cleanup		   = asset_spawn_cleanup,
					.debug_name		   = "Spawn Asset",
					.type			   = editor_command_type_e::entity_create,
					.world			   = desc.world,
					.entity_generation = true,
				},
				payload);

			return !command.is_null();
		}
	}

	bool editor_asset_spawn_t::spawn_from_payload(const editor_asset_spawn_desc_t& desc)
	{
		if (desc.payload == nullptr || desc.payload->user_ptr == nullptr)
			return false;

		editor_world_controller_t& controller = editor_world_controller_t::get();

		if (desc.world.is_null() || desc.world != controller.get_main_world_handle())
			return false;

		editor_world_t& world = *controller.get_editor_world(desc.world);

		if (world.get_edit_context().get_edit_type() != editor_world_edit_type_e::full_control || !world.is_editor_control_enabled())
			return false;

		if (desc.parent != NULL_ENTITY_ID && !world.get_edit_context().is_entity_child_insertion_allowed(world.get_world(), desc.parent))
			return false;

		const editor_asset_manager_t& assets = editor_asset_manager_t::get();

		if (desc.payload->type == editor_payload_type_e::asset)
		{
			const sid_t			  asset_guid = *static_cast<const sid_t*>(desc.payload->user_ptr);
			const editor_asset_t* asset		 = assets.find_asset(asset_guid);

			return asset != nullptr && spawn_asset(desc, *asset);
		}

		bool spawned = false;

		if (desc.payload->type == editor_payload_type_e::asset_multi)
		{
			const vector_t<sid_t>& guids = *static_cast<const vector_t<sid_t>*>(desc.payload->user_ptr);

			for (const sid_t guid : guids)
			{
				const editor_asset_t* asset = assets.find_asset(guid);

				if (asset != nullptr)
					spawned = spawn_asset(desc, *asset) || spawned;
			}
		}

		return spawned;
	}
}
