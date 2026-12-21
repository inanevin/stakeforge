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
#include "editor/commands/editor_command_component_edit.hpp"
#include "editor/commands/editor_command_entity_util.hpp"
#include "editor/commands/editor_command_prefab_spawn.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_util.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_def.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/material.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/shader_types.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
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
			vec3f_t				  surface_normal													  = vec3f_t::up;
			chunk_handle32_t	  name																  = {};
			chunk_handle32_t	  previous_selection												  = {};
			editor_world_handle_t world																  = {};
			entity_guid_t		  parent_guid														  = NULL_ENTITY_GUID;
			entity_guid_t		  previous_anchor_guid												  = NULL_ENTITY_GUID;
			u32					  material_count													  = 0;
			bool				  skinned															  = false;
			bool				  place																  = false;
			bool				  align_to_surface													  = false;
			bool				  surface_offset_applied											  = false;
		};

		static_assert(std::is_trivially_copyable_v<asset_spawn_payload_t>);
		static_assert(decltype(component_mesh_renderer_t::materials)::capacity == decltype(component_skinned_mesh_renderer_t::materials)::capacity);

		shader_type_e resolve_material_shader_type(const editor_asset_t& asset)
		{
			sid_t shader_guid = NULL_SID;

			if (const material_runtime_t* runtime = resource_manager_t::get().find_runtime<material_runtime_t>(asset.guid))
				shader_guid = runtime->shader_guid;
			else if (!asset.embedded_source.empty())
			{
				const nlohmann::json source = nlohmann::json::parse(asset.embedded_source, nullptr, false);

				if (!source.is_discarded() && source.is_object())
				{
					material_def_t def = {};

					try
					{
						source.get_to(def);
						shader_guid = def.shader;
					}
					catch (const nlohmann::json::exception& err)
					{
					}
				}
			}

			if (shader_guid == NULL_SID)
				return shader_type_e::invalid;

			if (const shader_runtime_t* shader_runtime = resource_manager_t::get().find_runtime<shader_runtime_t>(shader_guid))
				return shader_runtime->type;

			const editor_asset_t* shader_asset = editor_asset_manager_t::get().find_asset(shader_guid);

			if (shader_asset == nullptr || shader_asset->cook_options.empty())
				return shader_type_e::invalid;

			const nlohmann::json options = nlohmann::json::parse(shader_asset->cook_options, nullptr, false);

			if (options.is_discarded() || !options.is_object())
				return shader_type_e::invalid;

			return static_cast<shader_type_e>(options.value<u8>("type", static_cast<u8>(shader_type_e::invalid)));
		}

		template <typename component_t, typename mutate_fn_t> bool edit_single_component(editor_world_handle_t world_handle, world_t& world, entity_id_t entity, mutate_fn_t&& mutate)
		{
			ecs_component_table_t& table	 = world.get_component_table(type_id_t<component_t>::value);
			component_t*		   component = table.find_as<component_t>(entity);

			if (component == nullptr)
				return false;

			ostream_t previous_stream = {};

			if (!reflection_registry_t::get().type_to_stream(type_id_t<component_t>::value, component, nullptr, previous_stream))
			{
				SFG_ERR("failed to serialize previous component state for entity {0}", entity);
				return false;
			}

			const component_t backup = *component;

			if (!mutate(*component))
				return true;

			ostream_t post_stream = {};

			if (!reflection_registry_t::get().type_to_stream(type_id_t<component_t>::value, component, nullptr, post_stream))
			{
				*component = backup;
				SFG_ERR("failed to serialize updated component state for entity {0}", entity);
				return false;
			}

			const bool edited = editor_command_component_edit_t::edit(world_handle, {.data = &entity, .size = 1}, type_id_t<component_t>::value, {.data = &previous_stream, .size = 1}, {.data = &post_stream, .size = 1});

			if (!edited)
			{
				*component = backup;
				return false;
			}

			return true;
		}

		bool assign_material_to_entity(editor_world_handle_t world_handle, entity_id_t target_entity, const editor_asset_t& asset, u8 material_slot)
		{
			editor_world_t&				 editor_world = *editor_world_controller_t::get().get_editor_world(world_handle);
			world_t&					 world		  = editor_world.get_world();
			editor_world_edit_context_t& context	  = editor_world.get_edit_context();

			if (target_entity == NULL_ENTITY_ID || !world.is_alive(target_entity) || !context.is_entity_mutation_allowed(world, target_entity))
				return false;

			const shader_type_e shader_type = resolve_material_shader_type(asset);

			if (shader_type == shader_type_e::object_shader)
			{
				if (world.get_component_table<component_mesh_renderer_t>().has(target_entity))
				{
					return edit_single_component<component_mesh_renderer_t>(world_handle, world, target_entity, [material = asset.guid, material_slot](component_mesh_renderer_t& renderer) -> bool {
						if (renderer.materials.empty())
						{
							renderer.materials.push_back(material);
							return true;
						}

						const u32 slot = material_slot < renderer.materials.size() ? static_cast<u32>(material_slot) : 0u;

						if (renderer.materials[slot] == material)
							return false;

						renderer.materials[slot] = material;
						return true;
					});
				}

				if (world.get_component_table<component_skinned_mesh_renderer_t>().has(target_entity))
				{
					return edit_single_component<component_skinned_mesh_renderer_t>(world_handle, world, target_entity, [material = asset.guid, material_slot](component_skinned_mesh_renderer_t& renderer) -> bool {
						if (renderer.materials.empty())
						{
							renderer.materials.push_back(material);
							return true;
						}

						const u32 slot = material_slot < renderer.materials.size() ? static_cast<u32>(material_slot) : 0u;

						if (renderer.materials[slot] == material)
							return false;

						renderer.materials[slot] = material;
						return true;
					});
				}

				return false;
			}

			if (shader_type == shader_type_e::sprite_lit_shader || shader_type == shader_type_e::sprite_unlit_shader)
			{
				return edit_single_component<component_sprite_renderer_t>(world_handle, world, target_entity, [material = asset.guid](component_sprite_renderer_t& renderer) -> bool {
					if (renderer.material == material)
						return false;

					renderer.material = material;
					return true;
				});
			}

			if (shader_type == shader_type_e::decal_shader)
			{
				return edit_single_component<component_decal_renderer_t>(world_handle, world, target_entity, [material = asset.guid](component_decal_renderer_t& renderer) -> bool {
					if (renderer.material == material)
						return false;

					renderer.material = material;
					return true;
				});
			}

			if (shader_type == shader_type_e::line_shader)
			{
				return edit_single_component<component_line_renderer_t>(world_handle, world, target_entity, [material = asset.guid](component_line_renderer_t& renderer) -> bool {
					if (renderer.material == material)
						return false;

					renderer.material = material;
					return true;
				});
			}

			if (shader_type == shader_type_e::particle_shader)
			{
				return edit_single_component<component_particle_emitter_t>(world_handle, world, target_entity, [material = asset.guid](component_particle_emitter_t& emitter) -> bool {
					if (emitter.material == material)
						return false;

					emitter.material = material;
					return true;
				});
			}

			return false;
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
				world.attach_to(entity, parent, false);

			if (payload.place)
			{
				const mat4x3_t parent_matrix = world.calculate_entity_parent_abs_matrix(entity);
				world.set_entity_pos_local(entity, world_t::abs_pos_to_local(payload.position, parent_matrix));
			}

			if (payload.descriptor == "sequence"_hs)
			{
				world.get_component_table<component_sequence_player_t>().add_or_get_as<component_sequence_player_t>(entity).sequence = payload.asset;
			}
			else if (payload.skinned)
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

			if (payload.place && payload.align_to_surface && !payload.surface_offset_applied)
			{
				world.update_world_transforms();

				aabb_t mesh_bounds = {};

				if (editor_world_util_t::get_entity_tree_mesh_bounds(world, entity, mesh_bounds))
				{
					payload.position += editor_world_util_t::calculate_surface_offset(mesh_bounds, payload.position, payload.surface_normal);

					const mat4x3_t parent_matrix = world.calculate_entity_parent_abs_matrix(entity);
					world.set_entity_pos_local(entity, world_t::abs_pos_to_local(payload.position, parent_matrix));
					world.update_world_transforms();
				}

				payload.surface_offset_applied = true;
			}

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
				return editor_command_prefab_spawn_t::spawn(desc.world, asset.guid, desc.parent, desc.world_position, desc.surface_normal) != NULL_ENTITY_ID;

			if (asset.descriptor == "material"_hs)
			{
				if (desc.target_entity != NULL_ENTITY_ID && assign_material_to_entity(desc.world, desc.target_entity, asset, desc.target_material_slot))
					return true;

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
			else if (asset.descriptor == "sequence"_hs)
			{
			}
			else
			{
				return false;
			}

			if (asset.descriptor != "material"_hs && asset.descriptor != "sequence"_hs)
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
					payload.skeleton = assets.resolve_mesh_preview_skeleton(payload.mesh);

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

				if (desc.surface_normal != nullptr)
				{
					payload.surface_normal	 = *desc.surface_normal;
					payload.align_to_surface = true;
				}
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

		if (desc.payload->type == editor_payload_type_e::asset)
		{
			const sid_t asset_guid = *static_cast<const sid_t*>(desc.payload->user_ptr);
			return spawn_from_assets({.data = &asset_guid, .size = 1}, desc);
		}

		if (desc.payload->type == editor_payload_type_e::asset_multi)
		{
			const vector_t<sid_t>& guids = *static_cast<const vector_t<sid_t>*>(desc.payload->user_ptr);
			return spawn_from_assets({.data = guids.data(), .size = guids.size()}, desc);
		}

		return false;
	}

	bool editor_asset_spawn_t::spawn_from_assets(span_t<const sid_t> asset_guids, const editor_asset_spawn_desc_t& desc)
	{
		if (asset_guids.size == 0)
			return false;

		editor_world_controller_t& controller = editor_world_controller_t::get();

		if (desc.world.is_null() || desc.world != controller.get_main_world_handle())
			return false;

		editor_world_t& world = *controller.get_editor_world(desc.world);

		if (world.get_edit_context().get_edit_type() != editor_world_edit_type_e::full_control || !world.is_editor_control_enabled())
			return false;

		if (desc.parent != NULL_ENTITY_ID && !world.get_edit_context().is_entity_child_insertion_allowed(world.get_world(), desc.parent))
			return false;

		const editor_asset_manager_t& assets  = editor_asset_manager_t::get();
		bool						  spawned = false;

		for (size_t i = 0; i < asset_guids.size; ++i)
		{
			const editor_asset_t* asset = assets.find_asset(asset_guids.data[i]);

			if (asset != nullptr)
				spawned = spawn_asset(desc, *asset) || spawned;
		}

		return spawned;
	}

	bool editor_asset_spawn_t::is_material_payload(const editor_payload_t& payload)
	{
		if (payload.user_ptr == nullptr)
			return false;

		const editor_asset_manager_t& assets = editor_asset_manager_t::get();

		if (payload.type == editor_payload_type_e::asset)
		{
			const sid_t			  guid	= *static_cast<const sid_t*>(payload.user_ptr);
			const editor_asset_t* asset = assets.find_asset(guid);
			return asset != nullptr && asset->descriptor == "material"_hs;
		}

		if (payload.type == editor_payload_type_e::asset_multi)
		{
			const vector_t<sid_t>& guids = *static_cast<const vector_t<sid_t>*>(payload.user_ptr);

			if (guids.empty())
				return false;

			const editor_asset_t* asset = assets.find_asset(guids.front());
			return asset != nullptr && asset->descriptor == "material"_hs;
		}

		return false;
	}

	bool editor_asset_spawn_t::resolve_material_assignment_slot(editor_world_handle_t world_handle, entity_id_t target_entity, u8 requested_slot, u8& out_slot, bool& out_uses_slot)
	{
		out_slot	  = 0;
		out_uses_slot = false;

		editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(world_handle);
		const world_t&		  world		   = editor_world->get_world();

		if (target_entity == NULL_ENTITY_ID || !world.is_alive(target_entity) || !editor_world->get_edit_context().is_entity_mutation_allowed(world, target_entity))
			return false;

		if (const component_mesh_renderer_t* mesh_renderer = world.get_component_table<component_mesh_renderer_t>().find_as_const<component_mesh_renderer_t>(target_entity))
		{
			out_slot	  = requested_slot < mesh_renderer->materials.size() ? requested_slot : 0;
			out_uses_slot = mesh_renderer->materials.size() > 1;
			return true;
		}

		if (const component_skinned_mesh_renderer_t* skinned_renderer = world.get_component_table<component_skinned_mesh_renderer_t>().find_as_const<component_skinned_mesh_renderer_t>(target_entity))
		{
			out_slot	  = requested_slot < skinned_renderer->materials.size() ? requested_slot : 0;
			out_uses_slot = skinned_renderer->materials.size() > 1;
			return true;
		}

		return world.get_component_table<component_sprite_renderer_t>().has(target_entity) || world.get_component_table<component_decal_renderer_t>().has(target_entity) || world.get_component_table<component_line_renderer_t>().has(target_entity) ||
			   world.get_component_table<component_particle_emitter_t>().has(target_entity);
	}
}
