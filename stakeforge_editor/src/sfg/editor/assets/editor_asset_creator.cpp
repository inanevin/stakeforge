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

#include "editor/assets/editor_asset_creator.hpp"
#include "editor/assets/editor_ragdoll_util.hpp"
#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/curve_def.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/runtime/resources/shader_types.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		struct shader_template_entry_t
		{
			const char*	  template_rel = nullptr;
			shader_type_e shader_type  = shader_type_e::object_shader;
		};

		const char* get_material_template_relative(sid_t item_id)
		{
			switch (item_id)
			{
			case "opaque"_hs:
				return "editor/templates/materials/material_opaque.sfg_asset";
			case "opaque_unlit"_hs:
				return "editor/templates/materials/material_opaque_unlit.sfg_asset";
			case "transparent"_hs:
				return "editor/templates/materials/material_transparent.sfg_asset";
			case "transparent_unlit"_hs:
				return "editor/templates/materials/material_transparent_unlit.sfg_asset";
			case "skybox"_hs:
				return "editor/templates/materials/material_skybox.sfg_asset";
			case "sprite_lit"_hs:
				return "editor/templates/materials/material_sprite_lit.sfg_asset";
			case "sprite_unlit"_hs:
				return "editor/templates/materials/material_sprite_unlit.sfg_asset";
			case "decal"_hs:
				return "editor/templates/materials/material_decal.sfg_asset";
			case "line"_hs:
				return "editor/templates/materials/material_line.sfg_asset";
			case "particle"_hs:
				return "editor/templates/materials/material_particle.sfg_asset";
			default:
				return nullptr;
			}
		}

		bool get_shader_template_entry(sid_t item_id, shader_template_entry_t& out_entry)
		{
			switch (item_id)
			{
			case "lit"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/object/object_lit.hlsl", .shader_type = shader_type_e::object_shader};
				return true;
			case "unlit"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/object/object_unlit.hlsl", .shader_type = shader_type_e::object_shader};
				return true;
			case "ui"_hs:
				out_entry = {.template_rel = "shaders/canvas/canvas_ui.hlsl", .shader_type = shader_type_e::canvas_ui};
				return true;
			case "ui_text"_hs:
				out_entry = {.template_rel = "shaders/canvas/canvas_ui_text.hlsl", .shader_type = shader_type_e::canvas_ui_text};
				return true;
			case "ui_texture"_hs:
				out_entry = {.template_rel = "shaders/canvas/canvas_ui_texture.hlsl", .shader_type = shader_type_e::canvas_ui_texture};
				return true;
			case "skybox"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/sky/skybox_cube.hlsl", .shader_type = shader_type_e::skybox_shader};
				return true;
			case "sprite_lit"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/sprite/sprite_lit.hlsl", .shader_type = shader_type_e::sprite_lit_shader};
				return true;
			case "sprite_unlit"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/sprite/sprite_unlit.hlsl", .shader_type = shader_type_e::sprite_unlit_shader};
				return true;
			case "decal"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/decal/decal.hlsl", .shader_type = shader_type_e::decal_shader};
				return true;
			case "line"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/line/line.hlsl", .shader_type = shader_type_e::line_shader};
				return true;
			case "particle"_hs:
				out_entry = {.template_rel = "shaders/stock_renderer/sprite/particle.hlsl", .shader_type = shader_type_e::particle_shader};
				return true;
			case "custom"_hs:
				out_entry = {.template_rel = "shaders/custom/custom.hlsl", .shader_type = shader_type_e::custom_shader};
				return true;
			default:
				return false;
			}
		}

		bool create_from_template(editor_asset_manager_t& manager, sid_t descriptor, const char* template_rel, sid_t parent_folder_guid, const char* name)
		{
			if (template_rel == nullptr || template_rel[0] == '\0')
				return false;

			string_t full_template_path = editor_directories_t::get_editor_assets();
			full_template_path += template_rel;

			if (!file_system_t::exists(full_template_path.c_str()))
			{
				SFG_ERR("asset template not found: {0}", full_template_path);
				return false;
			}

			const string_t		 template_text = file_system_t::read_file_as_string(full_template_path.c_str());
			const nlohmann::json template_doc  = nlohmann::json::parse(template_text, nullptr, false);

			if (template_doc.is_discarded())
			{
				SFG_ERR("failed to parse asset template: {0}", full_template_path);
				return false;
			}

			editor_asset_t template_asset = {};

			try
			{
				template_doc.get_to(template_asset);
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to deserialize asset template {0}: {1}", full_template_path, error.what());
				return false;
			}

			editor_asset_create_desc_t desc = {};
			desc.name						= name;
			desc.embedded_source			= std::move(template_asset.embedded_source);
			desc.cook_options				= std::move(template_asset.cook_options);
			desc.parent_folder_guid			= parent_folder_guid;
			desc.descriptor					= descriptor;

			if (descriptor == "material"_hs && !editor_asset_validator_t::validate_material_embedded_source(manager, desc.embedded_source))
				return false;

			return manager.get_operations().create_asset(desc);
		}

		template <typename def_t> bool create_from_reflected_def(editor_asset_operations_t& operations, sid_t descriptor, const char* schema, sid_t parent_folder_guid, const char* name)
		{
			def_t		   definition	   = {};
			nlohmann::json embedded_source = nlohmann::json::object();

			if (!reflection_registry_t::get().type_to_json(type_id_t<def_t>::value, &definition, nullptr, embedded_source))
			{
				SFG_ERR("failed to serialize initial definition for schema {0}", schema);
				return false;
			}

			embedded_source["schema"] = schema;

			editor_asset_create_desc_t desc = {};
			desc.name						= name;
			desc.embedded_source			= embedded_source.dump();
			desc.parent_folder_guid			= parent_folder_guid;
			desc.descriptor					= descriptor;

			return operations.create_asset(desc);
		}

		bool create_shader(editor_asset_operations_t& operations, sid_t item_id, sid_t parent_folder_guid, const char* name)
		{
			shader_template_entry_t entry = {};

			if (!get_shader_template_entry(item_id, entry))
			{
				SFG_ERR("unknown shader create menu item id: {0}", item_id);
				return false;
			}

			nlohmann::json cook_options	 = nlohmann::json::object();
			cook_options["schema"]		 = "sfg.schema.shader";
			cook_options["include_dirs"] = {"assets/shaders/"};
			cook_options["type"]		 = static_cast<u8>(entry.shader_type);

			if (entry.shader_type == shader_type_e::custom_shader)
				cook_options["custom_type_name"] = "";

			string_t source_template_full = editor_directories_t::get_editor_assets();
			source_template_full += entry.template_rel;

			editor_asset_create_desc_t desc = {};
			desc.name						= name;
			desc.source_template_full_path	= source_template_full.c_str();
			desc.source_extension			= "hlsl";
			desc.cook_options				= cook_options.dump();
			desc.parent_folder_guid			= parent_folder_guid;
			desc.descriptor					= "shader"_hs;

			return operations.create_asset(desc);
		}
	}

	bool editor_asset_creator_t::on_create_menu(sid_t descriptor, sid_t item_id, sid_t parent_folder_guid, const char* name, void* user_data)
	{
		editor_asset_manager_t&	   manager	  = user_data != nullptr ? *static_cast<editor_asset_manager_t*>(user_data) : editor_asset_manager_t::get();
		editor_asset_operations_t& operations = manager.get_operations();

		switch (descriptor)
		{
		case "material"_hs:
			return create_from_template(manager, descriptor, get_material_template_relative(item_id), parent_folder_guid, name);
		case "shader"_hs:
			return create_shader(operations, item_id, parent_folder_guid, name);
		case "texture_sampler"_hs:
			return create_from_template(manager, descriptor, "editor/templates/samplers/sampler_linear_repeat.sfg_asset", parent_folder_guid, name);
		case "physical_material"_hs:
			return create_from_template(manager, descriptor, "editor/templates/physical_materials/physical_material.sfg_asset", parent_folder_guid, name);
		case "world"_hs:
			return create_from_template(manager, descriptor, "editor/templates/worlds/world.sfg_asset", parent_folder_guid, name);
		case "curve"_hs:
			return create_from_reflected_def<curve_def_t>(operations, descriptor, "sfg.schema.curve", parent_folder_guid, name);
		case "animation_library"_hs:
			return create_from_reflected_def<animation_library_def_t>(operations, descriptor, "sfg.schema.animation_library", parent_folder_guid, name);
		case "ragdoll"_hs:
			return create_from_reflected_def<ragdoll_def_t>(operations, descriptor, "sfg.schema.ragdoll", parent_folder_guid, name);
		case "sequence"_hs:
			return create_from_reflected_def<sequence_def_t>(operations, descriptor, "sfg.schema.sequence", parent_folder_guid, name);
		case "data_table"_hs: {
			const data_table_def_t	   def	= {};
			const nlohmann::json	   json = def;
			editor_asset_create_desc_t desc = {};
			desc.name						= name;
			desc.embedded_source			= json.dump();
			desc.parent_folder_guid			= parent_folder_guid;
			desc.descriptor					= descriptor;
			return operations.create_asset(desc);
		}
		case "widget"_hs: {
			widget_def_t def = {};
			def.add_template_node(widget_node_type_e::rect, NULL_SID);

			const nlohmann::json	   json = def;
			editor_asset_create_desc_t desc = {};
			desc.name						= name;
			desc.embedded_source			= json.dump();
			desc.parent_folder_guid			= parent_folder_guid;
			desc.descriptor					= descriptor;
			return operations.create_asset(desc);
		}
		default:
			SFG_ERR("unhandled asset create menu descriptor: {0}", descriptor);
			return false;
		}
	}

	bool editor_asset_creator_t::create_prefab_from_entity(world_t& world, entity_id_t entity, sid_t parent_folder_guid, const char* name, bool allow_overwrite, sid_t* out_guid)
	{
		if (entity == NULL_ENTITY_ID || !world.is_alive(entity))
			return false;

		nlohmann::json prefab_json = {};

		if (!world_cooker_t::entity_to_prefab_json(world, entity, prefab_json))
		{
			SFG_ERR("failed to serialize entity {0} to prefab json", entity);
			return false;
		}

		const char* resolved_name = name;

		if (resolved_name == nullptr || resolved_name[0] == '\0')
		{
			const char* const entity_name = world.get_entity_name(entity);
			resolved_name				  = entity_name != nullptr && editor_directories_t::is_valid_asset_name(entity_name) ? entity_name : "prefab";
		}

		editor_asset_create_desc_t desc = {};
		desc.name						= resolved_name;
		desc.embedded_source			= prefab_json.dump();
		desc.parent_folder_guid			= parent_folder_guid;
		desc.descriptor					= "prefab"_hs;
		desc.allow_overwrite			= allow_overwrite;

		return editor_asset_manager_t::get().get_operations().create_asset(desc, out_guid);
	}

	bool editor_asset_creator_t::create_world_asset(editor_world_t& editor_world, sid_t parent_folder_guid, const char* name, sid_t existing_guid, bool allow_overwrite, sid_t* out_guid)
	{
		nlohmann::json world_json = nlohmann::json::object();

		if (!world_cooker_t::world_to_json(editor_world.get_world(), world_json))
		{
			SFG_ERR("failed to serialize world to json");
			return false;
		}

		editor_world.get_edit_context().write_folders_to_json(world_json["folders"]);
		editor_world.serialize_camera(world_json["editor_camera"]);

		editor_asset_create_desc_t desc = {};
		desc.name						= name;
		desc.embedded_source			= world_json.dump();
		desc.parent_folder_guid			= parent_folder_guid;
		desc.descriptor					= "world"_hs;
		desc.guid						= existing_guid;
		desc.allow_overwrite			= allow_overwrite;

		return editor_asset_manager_t::get().get_operations().create_asset(desc, out_guid);
	}

	bool editor_asset_creator_t::create_ragdoll_from_skeleton(sid_t skeleton_guid, sid_t* out_guid)
	{
		editor_asset_manager_t& manager		   = editor_asset_manager_t::get();
		const editor_asset_t*	skeleton_asset = manager.find_asset(skeleton_guid);

		if (skeleton_asset == nullptr || skeleton_asset->descriptor != "skeleton"_hs)
			return false;

		skeleton_def_t skeleton = {};
		ragdoll_def_t  ragdoll	= {};
		ragdoll.target_skeleton = skeleton_guid;

		if (!manager.load_skeleton_def(skeleton_guid, skeleton) || !editor_ragdoll_util_t::generate(skeleton, ragdoll))
		{
			SFG_ERR("failed to generate ragdoll definition from skeleton {0}", skeleton_guid);
			return false;
		}

		nlohmann::json definition = nlohmann::json::object();

		if (!reflection_registry_t::get().type_to_json(type_id_t<ragdoll_def_t>::value, &ragdoll, nullptr, definition))
		{
			SFG_ERR("failed to serialize generated ragdoll definition for skeleton {0}", skeleton_guid);
			return false;
		}

		definition["schema"] = "sfg.schema.ragdoll";

		const sid_t target_folder_guid = skeleton_asset->runtime.is_engine_asset ? NULL_SID : skeleton_asset->runtime.parent_folder_guid;
		string_t	target_folder_full = editor_project_t::get()._runtime.assets_path;

		if (target_folder_full.empty())
			return false;

		if (target_folder_guid != NULL_SID)
		{
			const editor_asset_folder_t* folder = manager.find_folder(target_folder_guid);

			if (folder == nullptr || folder->is_engine_asset)
				return false;

			target_folder_full += folder->relative_path;
			target_folder_full += '/';
		}

		const string_t skeleton_stem = !skeleton_asset->runtime.relative_path.empty() ? file_system_t::get_filename_from_path(skeleton_asset->runtime.relative_path) : string_t("skeleton");
		const string_t base_name	 = skeleton_stem + "_ragdoll";
		string_t	   name			 = base_name;
		string_t	   full_path	 = {};
		u64			   suffix		 = 1;

		while (true)
		{
			full_path = target_folder_full;
			full_path += name;
			full_path += ".sfg_asset";

			if (!file_system_t::exists(full_path.c_str()))
				break;

			char  suffix_text[32] = {};
			char* suffix_cur	  = suffix_text;

			if (!char_util::append_u64(suffix_cur, suffix_text + sizeof(suffix_text), suffix++))
				SFG_ASSERT(false);

			name = base_name;
			name += '_';
			name += suffix_text;
		}

		editor_asset_create_desc_t desc = {};
		desc.name						= name.c_str();
		desc.embedded_source			= definition.dump();
		desc.parent_folder_guid			= target_folder_guid;
		desc.descriptor					= "ragdoll"_hs;

		return manager.get_operations().create_asset(desc, out_guid);
	}
}
