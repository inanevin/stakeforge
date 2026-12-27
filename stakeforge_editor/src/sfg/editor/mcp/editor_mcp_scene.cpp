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

#include "editor/mcp/editor_mcp_scene.hpp"
#include "editor/assets/editor_asset_creator.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_command_prefab_spawn.hpp"
#include "editor/commands/editor_commands_component.hpp"
#include "editor/commands/editor_commands_entity.hpp"
#include "editor/commands/editor_commands_entity_info.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <new>

namespace sfg
{
#define EDITOR_MCP_SCENE_DEFAULT_ENTITY_LIMIT 200u
#define EDITOR_MCP_SCENE_MAX_ENTITY_LIMIT	  2000u

	namespace
	{
		string_t to_lower_copy(const string_t& input)
		{
			string_t result = input;

			for (char& ch : result)
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

			return result;
		}

		string_t normalize_rel_path(const string_t& input)
		{
			string_t result = input;
			file_system_t::fix_path(result);

			while (!result.empty() && result.front() == '/')
				result.erase(result.begin());

			while (!result.empty() && result.back() == '/')
				result.pop_back();

			return result;
		}

		void merge_json_objects(nlohmann::json& target, const nlohmann::json& patch)
		{
			if (!target.is_object() || !patch.is_object())
			{
				target = patch;
				return;
			}

			for (auto it = patch.begin(); it != patch.end(); ++it)
			{
				if (it.value().is_object() && target.contains(it.key()) && target[it.key()].is_object())
					merge_json_objects(target[it.key()], it.value());
				else
					target[it.key()] = it.value();
			}
		}

		bool parse_vec3(const nlohmann::json& j, vec3f_t& out_vec)
		{
			if (j.is_array() && j.size() == 3 && j[0].is_number() && j[1].is_number() && j[2].is_number())
			{
				out_vec = vec3f_t(j[0].get<f32>(), j[1].get<f32>(), j[2].get<f32>());
				return true;
			}

			if (j.is_object() && j.contains("x") && j.contains("y") && j.contains("z") && j["x"].is_number() && j["y"].is_number() && j["z"].is_number())
			{
				out_vec = vec3f_t(j["x"].get<f32>(), j["y"].get<f32>(), j["z"].get<f32>());
				return true;
			}

			return false;
		}

		bool parse_quat(const nlohmann::json& j, quat_t& out_quat)
		{
			if (j.is_array() && j.size() == 4 && j[0].is_number() && j[1].is_number() && j[2].is_number() && j[3].is_number())
			{
				out_quat = quat_t(j[0].get<f32>(), j[1].get<f32>(), j[2].get<f32>(), j[3].get<f32>()).normalized();
				return true;
			}

			if (j.is_object() && j.contains("x") && j.contains("y") && j.contains("z") && j.contains("w") && j["x"].is_number() && j["y"].is_number() && j["z"].is_number() && j["w"].is_number())
			{
				out_quat = quat_t(j["x"].get<f32>(), j["y"].get<f32>(), j["z"].get<f32>(), j["w"].get<f32>()).normalized();
				return true;
			}

			return false;
		}

		nlohmann::json vec3_to_json(const vec3f_t& v)
		{
			return nlohmann::json::array({v.x, v.y, v.z});
		}

		nlohmann::json quat_to_json(const quat_t& q)
		{
			return nlohmann::json::array({q.x, q.y, q.z, q.w});
		}

		bool require_main_world(editor_world_handle_t& out_handle, editor_world_t*& out_editor_world, string_t& out_error)
		{
			editor_world_controller_t& worlds = editor_world_controller_t::get();
			out_handle						  = worlds.get_main_world_handle();

			if (out_handle.is_null())
			{
				out_error = "no main world is currently loaded";
				return false;
			}

			out_editor_world = worlds.get_editor_world(out_handle);

			if (out_editor_world == nullptr)
			{
				out_error = "main editor world is unavailable";
				return false;
			}

			return true;
		}

		entity_id_t resolve_entity(const world_t& world, const nlohmann::json& params, string_t& out_error)
		{
			entity_guid_t guid = params.value<entity_guid_t>("guid", NULL_ENTITY_GUID);

			if (guid == NULL_ENTITY_GUID)
				guid = params.value<entity_guid_t>("entity_guid", NULL_ENTITY_GUID);

			if (guid != NULL_ENTITY_GUID)
			{
				const entity_id_t id = world.find_by_guid(guid);

				if (id == NULL_ENTITY_ID || !world.is_alive(id))
				{
					out_error = "entity not found for guid";
					return NULL_ENTITY_ID;
				}

				return id;
			}

			const string_t name = params.value<std::string>("name", "");

			if (!name.empty())
			{
				const entity_id_t id = world.find_by_name(name.c_str());

				if (id == NULL_ENTITY_ID || !world.is_alive(id))
				{
					out_error = "entity not found for name: " + name;
					return NULL_ENTITY_ID;
				}

				return id;
			}

			out_error = "entity lookup requires 'guid' or 'name'";
			return NULL_ENTITY_ID;
		}

		const reflected_type_t* resolve_component_type(const nlohmann::json& params, string_t& out_error)
		{
			const reflection_registry_t& registry  = reflection_registry_t::get();
			const sid_t					 type_id   = params.value<sid_t>("type_id", NULL_SID);
			const string_t				 type_name = params.value<std::string>("type", "");
			const reflected_type_t*		 found	   = nullptr;

			if (type_id != NULL_SID)
				found = registry.find_type(type_id);
			else if (!type_name.empty())
			{
				const auto search = [&](const vector_t<reflected_type_t>& list) -> const reflected_type_t* {
					for (const reflected_type_t& type : list)
					{
						if (type.name != nullptr && type_name == type.name)
							return &type;
					}

					return nullptr;
				};

				found = search(registry.get_game_plugin_types());

				if (found == nullptr)
					found = search(registry.get_types());
			}
			else
			{
				out_error = "component lookup requires 'type' (name) or 'type_id'";
				return nullptr;
			}

			if (found == nullptr)
			{
				out_error = "component type not found: " + type_name;
				return nullptr;
			}

			if (!found->flags.is_set(reflected_type_flag_component))
			{
				out_error = "reflected type is not an ECS component";
				return nullptr;
			}

			if (found->flags.is_set(reflected_type_flag_system_component))
			{
				out_error = "system-internal components cannot be edited directly";
				return nullptr;
			}

			return found;
		}

		bool is_builtin_structural_component(sid_t type_id)
		{
			return type_id == type_id_t<component_alive_t>::value || type_id == type_id_t<component_guid_t>::value || type_id == type_id_t<component_hierarchy_t>::value || type_id == type_id_t<component_name_t>::value ||
				   type_id == type_id_t<component_transform_t>::value || type_id == type_id_t<component_disabled_t>::value || type_id == type_id_t<component_no_serialize_t>::value;
		}

		bool parse_entity_preset(const string_t& preset_str, editor_entity_preset_e& out_preset)
		{
			const string_t lower = to_lower_copy(preset_str);

			if (lower.empty() || lower == "empty")
			{
				out_preset = editor_entity_preset_e::empty;
				return true;
			}

			if (lower == "camera")
			{
				out_preset = editor_entity_preset_e::camera;
				return true;
			}

			if (lower == "directional_light")
			{
				out_preset = editor_entity_preset_e::directional_light;
				return true;
			}

			if (lower == "point_light")
			{
				out_preset = editor_entity_preset_e::point_light;
				return true;
			}

			if (lower == "spot_light")
			{
				out_preset = editor_entity_preset_e::spot_light;
				return true;
			}

			if (lower == "area_light")
			{
				out_preset = editor_entity_preset_e::area_light;
				return true;
			}

			if (lower == "ground")
			{
				out_preset = editor_entity_preset_e::ground;
				return true;
			}

			if (lower == "character")
			{
				out_preset = editor_entity_preset_e::character;
				return true;
			}

			if (lower == "decal")
			{
				out_preset = editor_entity_preset_e::decal;
				return true;
			}

			return false;
		}

		sid_t resolve_folder_guid_from_params(const nlohmann::json& params, bool create_if_missing, string_t& out_error)
		{
			const sid_t folder_guid = params.value<sid_t>("folder_guid", NULL_SID);

			if (folder_guid != NULL_SID)
			{
				if (editor_asset_manager_t::get().find_folder(folder_guid) == nullptr)
				{
					out_error = "target folder_guid not found";
					return NULL_SID;
				}

				return folder_guid;
			}

			const string_t folder_path = normalize_rel_path(params.value<std::string>("folder_path", ""));

			if (folder_path.empty())
				return NULL_SID;

			editor_asset_manager_t& manager = editor_asset_manager_t::get();

			for (const auto& [guid, folder] : manager.get_folders())
			{
				if (folder.is_engine_asset)
					continue;

				if (normalize_rel_path(folder.relative_path) == folder_path)
					return guid;
			}

			if (!create_if_missing)
			{
				out_error = "target folder_path not found: " + folder_path;
				return NULL_SID;
			}

			sid_t  current_parent = NULL_SID;
			size_t start		  = 0;

			while (start < folder_path.size())
			{
				const size_t   slash   = folder_path.find('/', start);
				const size_t   end	   = slash == string_t::npos ? folder_path.size() : slash;
				const string_t segment = folder_path.substr(start, end - start);
				const string_t prefix  = folder_path.substr(0, end);

				sid_t found = NULL_SID;

				for (const auto& [guid, folder] : manager.get_folders())
				{
					if (!folder.is_engine_asset && normalize_rel_path(folder.relative_path) == prefix)
					{
						found = guid;
						break;
					}
				}

				if (found == NULL_SID)
				{
					if (!manager.get_operations().create_folder(current_parent, segment.c_str(), &found))
					{
						out_error = "failed to create folder segment: " + segment;
						return NULL_SID;
					}
				}

				current_parent = found;
				start		   = slash == string_t::npos ? folder_path.size() : slash + 1;
			}

			return current_parent;
		}

		sid_t resolve_asset_guid_by_descriptor(const nlohmann::json& params, const char* guid_key, const char* path_key, sid_t required_descriptor, string_t& out_error)
		{
			const editor_asset_manager_t& manager = editor_asset_manager_t::get();
			const sid_t					  guid	  = params.value<sid_t>(guid_key, NULL_SID);

			if (guid != NULL_SID)
			{
				const editor_asset_t* asset = manager.find_asset(guid);

				if (asset == nullptr)
				{
					out_error = "asset not found for guid";
					return NULL_SID;
				}

				if (required_descriptor != NULL_SID && asset->descriptor != required_descriptor)
				{
					out_error = "asset has wrong descriptor type";
					return NULL_SID;
				}

				return guid;
			}

			const string_t rel_path = normalize_rel_path(params.value<std::string>(path_key, ""));

			if (rel_path.empty())
			{
				out_error = string_t("requires '") + guid_key + "' or '" + path_key + "'";
				return NULL_SID;
			}

			const string_t lower_target = to_lower_copy(rel_path);

			for (const auto& [asset_guid, asset] : manager.get_assets())
			{
				if (required_descriptor != NULL_SID && asset.descriptor != required_descriptor)
					continue;

				const string_t candidate = to_lower_copy(normalize_rel_path(asset.runtime.relative_path));

				if (candidate == lower_target || candidate == lower_target + ".sfg_asset")
					return asset_guid;
			}

			out_error = "asset not found at path: " + rel_path;
			return NULL_SID;
		}

		nlohmann::json serialize_entity_summary(const world_t& world, entity_id_t entity)
		{
			const entity_guid_t guid		= world.get_entity_guid(entity);
			const char*			name		= world.get_entity_name(entity);
			const entity_id_t	parent_id	= world.get_entity_parent(entity);
			const entity_guid_t parent_guid = (parent_id != NULL_ENTITY_ID && world.is_alive(parent_id)) ? world.get_entity_guid(parent_id) : NULL_ENTITY_GUID;
			const vec3f_t&		local_pos	= world.get_entity_pos_local(entity);
			const quat_t&		local_rot	= world.get_entity_rot_local(entity);
			const vec3f_t&		local_scale = world.get_entity_scale_local(entity);
			const vec3f_t		euler_deg	= quat_t::to_euler(local_rot);

			vec3f_t	 abs_pos   = vec3f_t::zero;
			quat_t	 abs_rot   = quat_t::identity;
			vec3f_t	 abs_scale = vec3f_t::one;
			mat4x3_t abs_mat   = mat4x3_t::identity;
			world.calculate_entity_abs_transform(entity, abs_pos, abs_rot, abs_scale, abs_mat);

			nlohmann::json				 components = nlohmann::json::array();
			const reflection_registry_t& registry	= reflection_registry_t::get();

			for (const ecs_component_table_t& table : world.get_component_tables())
			{
				const sid_t type_id = table.get_type_id();

				if (is_builtin_structural_component(type_id) || !table.has(entity))
					continue;

				const reflected_type_t* reflected = registry.find_type(type_id);

				if (reflected == nullptr || reflected->flags.is_set(reflected_type_flag_system_component))
					continue;

				components.push_back(reflected->name != nullptr ? reflected->name : "");
			}

			nlohmann::json entry			  = nlohmann::json::object();
			entry["guid"]					  = guid;
			entry["name"]					  = name != nullptr ? name : "";
			entry["enabled"]				  = world.is_entity_enabled(entity);
			entry["parent_guid"]			  = parent_guid;
			entry["local_position"]			  = vec3_to_json(local_pos);
			entry["local_rotation_euler_deg"] = vec3_to_json(euler_deg);
			entry["local_rotation_quat"]	  = quat_to_json(local_rot);
			entry["local_scale"]			  = vec3_to_json(local_scale);
			entry["world_position"]			  = vec3_to_json(abs_pos);
			entry["components"]				  = components;
			return entry;
		}

		nlohmann::json serialize_entity_detail(world_t& world, entity_id_t entity)
		{
			nlohmann::json detail = serialize_entity_summary(world, entity);

			vec3f_t	 abs_pos   = vec3f_t::zero;
			quat_t	 abs_rot   = quat_t::identity;
			vec3f_t	 abs_scale = vec3f_t::one;
			mat4x3_t abs_mat   = mat4x3_t::identity;
			world.calculate_entity_abs_transform(entity, abs_pos, abs_rot, abs_scale, abs_mat);

			detail["world_rotation_euler_deg"] = vec3_to_json(quat_t::to_euler(abs_rot));
			detail["world_rotation_quat"]	   = quat_to_json(abs_rot);
			detail["world_scale"]			   = vec3_to_json(abs_scale);

			nlohmann::json				 children  = nlohmann::json::array();
			const component_hierarchy_t& hierarchy = world.get_component_table<component_hierarchy_t>().get_as_const<component_hierarchy_t>(entity);
			entity_id_t					 child	   = hierarchy.first_child;

			while (child != NULL_ENTITY_ID)
			{
				if (world.is_alive(child))
					children.push_back(world.get_entity_guid(child));

				child = world.get_component_table<component_hierarchy_t>().get_as_const<component_hierarchy_t>(child).next_sibling;
			}

			detail["children_guids"] = children;

			nlohmann::json		   component_data = nlohmann::json::object();
			reflection_registry_t& registry		  = reflection_registry_t::get();

			for (const ecs_component_table_t& const_table : world.get_component_tables())
			{
				const sid_t type_id = const_table.get_type_id();

				if (is_builtin_structural_component(type_id) || !const_table.has(entity))
					continue;

				const reflected_type_t* reflected = registry.find_type(type_id);

				if (reflected == nullptr || reflected->flags.is_set(reflected_type_flag_system_component) || reflected->name == nullptr)
					continue;

				if (reflected->flags.is_set(reflected_type_flag_tag_component) || reflected->size == 0)
				{
					component_data[reflected->name] = nlohmann::json::object();
					continue;
				}

				ecs_component_table_t* table = world.find_component_table(type_id);
				void*				   ptr	 = table != nullptr ? table->get(entity) : nullptr;

				if (ptr == nullptr)
					continue;

				nlohmann::json comp_json = nlohmann::json::object();

				if (registry.type_to_json(type_id, ptr, nullptr, comp_json))
					component_data[reflected->name] = comp_json;
			}

			detail["component_data"] = component_data;
			return detail;
		}

		bool patch_component_fields(editor_world_handle_t world_hdl, world_t& world, entity_id_t entity, const reflected_type_t& reflected, const nlohmann::json& fields_patch, nlohmann::json& out_updated_json, string_t& out_error)
		{
			if (world.get_component_table<component_prefab_reference_t>().has(entity))
			{
				out_error = "Break the prefab link before editing components.";
				return false;
			}

			if (reflected.flags.is_set(reflected_type_flag_tag_component) || reflected.size == 0)
			{
				out_updated_json = nlohmann::json::object();
				return true;
			}

			ecs_component_table_t* table = world.find_component_table(reflected.type_id);

			if (table == nullptr || !table->has(entity))
			{
				out_error = string_t("entity does not have component: ") + (reflected.name != nullptr ? reflected.name : "");
				return false;
			}

			void* comp_ptr = table->get(entity);

			if (comp_ptr == nullptr)
			{
				out_error = "component storage pointer is null";
				return false;
			}

			reflection_registry_t& registry = reflection_registry_t::get();

			// snapshot current component bytes and JSON
			ostream_t prev_stream = {};

			if (!registry.type_to_stream(reflected.type_id, comp_ptr, nullptr, prev_stream))
			{
				out_error = "failed to serialize current component state";
				return false;
			}

			nlohmann::json merged_json = nlohmann::json::object();

			if (!registry.type_to_json(reflected.type_id, comp_ptr, nullptr, merged_json))
			{
				out_error = "failed to serialize current component to JSON";
				return false;
			}

			merge_json_objects(merged_json, fields_patch);

			// validate JSON deserialization on an aligned scratch copy before mutating live ECS memory
			const size_t align	 = std::max<size_t>(reflected.alignment, alignof(std::max_align_t));
			void*		 scratch = ::operator new(reflected.size, std::align_val_t(align));
			SFG_MEMSET(scratch, 0, reflected.size);
			registry.initialize_type(reflected.type_id, scratch);

			bool restored_scratch = true;

			if (prev_stream.get_size() > 0)
			{
				istream_t prev_in = {};
				prev_in.open(const_cast<u8*>(prev_stream.get_raw()), prev_stream.get_size());
				restored_scratch = registry.type_from_stream(reflected.type_id, scratch, nullptr, prev_in);
			}

			if (!restored_scratch)
			{
				::operator delete(scratch, std::align_val_t(align));
				out_error = "failed to restore scratch component copy";
				return false;
			}

			const bool deserialized = registry.type_from_json(reflected.type_id, scratch, nullptr, merged_json);

			if (!deserialized)
			{
				::operator delete(scratch, std::align_val_t(align));
				out_error = "failed to apply JSON fields to component (check field names and types via reflection_get_type)";
				return false;
			}

			ostream_t  post_stream = {};
			const bool serialized  = world_cooker_t::component_to_stream(world, entity, reflected.type_id, scratch, post_stream);
			::operator delete(scratch, std::align_val_t(align));

			if (!serialized || post_stream.get_size() == 0)
			{
				out_error = "failed to serialize updated component stream";
				return false;
			}

			if (!editor_commands_component_t::paste(world_hdl, entity, reflected.type_id, post_stream.get_raw(), post_stream.get_size()))
			{
				out_error = "failed to commit component edit command";
				return false;
			}

			world_util_t::sync_resources(world);
			world.update_world_transforms();

			out_updated_json = nlohmann::json::object();
			void* updated	 = table->get(entity);

			if (updated != nullptr)
				registry.type_to_json(reflected.type_id, updated, nullptr, out_updated_json);

			return true;
		}

		bool apply_entity_info_edits(editor_world_handle_t world_hdl, world_t& world, entity_id_t entity, const nlohmann::json& params, bool allow_world_space, string_t& out_error)
		{
			const auto* link = world.get_component_table<component_prefab_reference_t>().find_as_const<component_prefab_reference_t>(entity);

			if (link != nullptr && (!link->is_root || params.contains("enabled")))
			{
				out_error = "Only the name and transform of a linked prefab root can be edited here.";
				return false;
			}

			const editor_entity_info_data_t prev	= editor_commands_entity_info_t::read(world, entity);
			editor_entity_info_data_t		post	= prev;
			bool							changed = false;

			const string_t space = to_lower_copy(params.value<std::string>("space", "local"));

			if (space != "local" && space != "world")
			{
				out_error = "space must be 'local' or 'world'";
				return false;
			}

			const bool use_world_space = allow_world_space && space == "world";

			vec3f_t	 parent_pos	  = vec3f_t::zero;
			quat_t	 parent_rot	  = quat_t::identity;
			vec3f_t	 parent_scale = vec3f_t::one;
			mat4x3_t parent_mat	  = mat4x3_t::identity;

			if (use_world_space)
				world.calculate_entity_parent_abs_transform(entity, parent_pos, parent_rot, parent_scale, parent_mat);

			if (params.contains("new_name") && params["new_name"].is_string())
			{
				const string_t new_name = params["new_name"].get<std::string>();
				const size_t   n		= std::min<size_t>(new_name.size(), EDITOR_ENTITY_INFO_NAME_SIZE - 1);
				SFG_MEMSET(post.name, 0, sizeof(post.name));

				if (n > 0)
					SFG_MEMCPY(post.name, new_name.data(), n);

				changed = true;
			}
			else if (params.contains("name") && params["name"].is_string() && !params.contains("guid"))
			{
				// only treat 'name' as rename when caller isn't using 'name' to identify an existing entity (i.e. entity_create)
				const string_t new_name = params["name"].get<std::string>();
				const size_t   n		= std::min<size_t>(new_name.size(), EDITOR_ENTITY_INFO_NAME_SIZE - 1);
				SFG_MEMSET(post.name, 0, sizeof(post.name));

				if (n > 0)
					SFG_MEMCPY(post.name, new_name.data(), n);

				changed = true;
			}

			if (params.contains("position"))
			{
				vec3f_t pos = vec3f_t::zero;

				if (!parse_vec3(params["position"], pos))
				{
					out_error = "invalid 'position' (expected [x, y, z] or {x, y, z})";
					return false;
				}

				post.pos = use_world_space ? world_t::abs_pos_to_local(pos, parent_mat) : pos;
				changed	 = true;
			}

			if (params.contains("rotation_quat"))
			{
				quat_t rot = quat_t::identity;

				if (!parse_quat(params["rotation_quat"], rot))
				{
					out_error = "invalid 'rotation_quat' (expected [x, y, z, w] or {x, y, z, w})";
					return false;
				}

				post.rot = use_world_space ? world_t::abs_rot_to_local(rot, parent_rot).normalized() : rot;
				changed	 = true;
			}
			else if (params.contains("rotation_euler_degrees"))
			{
				vec3f_t euler = vec3f_t::zero;

				if (!parse_vec3(params["rotation_euler_degrees"], euler))
				{
					out_error = "invalid 'rotation_euler_degrees' (expected [pitch_x, yaw_y, roll_z])";
					return false;
				}

				const quat_t rot = quat_t::from_euler(euler.x, euler.y, euler.z).normalized();
				post.rot		 = use_world_space ? world_t::abs_rot_to_local(rot, parent_rot).normalized() : rot;
				changed			 = true;
			}

			if (params.contains("scale"))
			{
				vec3f_t scl = vec3f_t::one;

				if (!parse_vec3(params["scale"], scl))
				{
					out_error = "invalid 'scale' (expected [x, y, z] or {x, y, z})";
					return false;
				}

				post.scale = use_world_space ? world_t::abs_scale_to_local(scl, parent_scale) : scl;
				changed	   = true;
			}

			if (changed)
			{
				if (!editor_commands_entity_info_t::edit(world_hdl, {.data = &entity, .size = 1}, {.data = &prev, .size = 1}, {.data = &post, .size = 1}, true))
				{
					out_error = "failed to apply entity transform/name edit";
					return false;
				}

				world.update_world_transforms();
			}

			if (params.contains("enabled") && params["enabled"].is_boolean())
			{
				const bool recurse = params.value<bool>("recurse_children", true);
				world.set_entity_enabled(entity, params["enabled"].get<bool>(), recurse);
				editor_world_controller_t::get().mark_world_dirty(world_hdl);
			}

			return true;
		}

		bool handle_world_load(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_controller_t& worlds = editor_world_controller_t::get();

			if (worlds.get_play_session().is_playing() || worlds.get_play_session().is_play_requested())
			{
				out_error = "stop play mode before loading another world";
				return false;
			}

			const sid_t world_guid = resolve_asset_guid_by_descriptor(params, "guid", "path", "world"_hs, out_error);

			if (world_guid == NULL_SID)
				return false;

			if (worlds.is_main_world_dirty())
			{
				const bool save_current = params.value<bool>("save_current", false);

				if (!save_current)
				{
					out_error = "current main world has unsaved changes; pass save_current=true or call world_save first";
					return false;
				}

				if (!worlds.save_main_world())
				{
					out_error = "failed to save current main world before loading new world";
					return false;
				}
			}

			if (!worlds.load_main_world(world_guid, false))
			{
				out_error = "failed to load world asset";
				return false;
			}

			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(world_guid);

			out_result					= nlohmann::json::object();
			out_result["guid"]			= world_guid;
			out_result["name"]			= worlds.get_main_world_name();
			out_result["relative_path"] = asset != nullptr ? asset->runtime.relative_path : "";
			out_result["dirty"]			= worlds.is_main_world_dirty();
			return true;
		}

		bool handle_world_save(nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_controller_t& worlds = editor_world_controller_t::get();

			if (worlds.get_main_world_handle().is_null())
			{
				out_error = "no main world is currently loaded";
				return false;
			}

			if (worlds.get_play_session().is_playing() || worlds.get_play_session().is_play_requested())
			{
				out_error = "cannot save world while play mode is active; stop play mode first";
				return false;
			}

			if (!worlds.save_main_world())
			{
				out_error = "failed to save main world (unnamed worlds must be created as a world asset first)";
				return false;
			}

			const sid_t			  guid	= worlds.get_main_world_asset_guid();
			const editor_asset_t* asset = guid != NULL_SID ? editor_asset_manager_t::get().find_asset(guid) : nullptr;

			out_result					= nlohmann::json::object();
			out_result["saved"]			= true;
			out_result["guid"]			= guid;
			out_result["name"]			= worlds.get_main_world_name();
			out_result["relative_path"] = asset != nullptr ? asset->runtime.relative_path : "";
			out_result["dirty"]			= worlds.is_main_world_dirty();
			return true;
		}

		bool handle_entity_list(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t& world = editor_world->get_world();

			const string_t		name_filter		 = to_lower_copy(params.value<std::string>("name_contains", ""));
			const string_t		comp_filter_name = params.value<std::string>("component_type", "");
			const bool			has_parent_filt	 = params.contains("parent_guid") && params["parent_guid"].is_number_unsigned();
			const entity_guid_t parent_filt_guid = has_parent_filt ? params["parent_guid"].get<entity_guid_t>() : NULL_ENTITY_GUID;
			const bool			include_disabled = params.value<bool>("include_disabled", true);
			const u32			limit			 = std::clamp<u32>(params.value<u32>("limit", EDITOR_MCP_SCENE_DEFAULT_ENTITY_LIMIT), 1u, EDITOR_MCP_SCENE_MAX_ENTITY_LIMIT);
			const u32			offset			 = params.value<u32>("offset", 0u);

			const ecs_component_table_t* required_comp_table = nullptr;

			if (!comp_filter_name.empty())
			{
				nlohmann::json comp_lookup = {{"type", comp_filter_name}};
				string_t	   comp_err	   = {};

				const reflected_type_t* reflected = resolve_component_type(comp_lookup, comp_err);

				if (reflected == nullptr)
				{
					out_error = comp_err;
					return false;
				}

				required_comp_table = world.find_component_table(reflected->type_id);

				if (required_comp_table == nullptr)
				{
					out_result			   = nlohmann::json::object();
					out_result["total"]	   = 0;
					out_result["offset"]   = offset;
					out_result["returned"] = 0;
					out_result["entities"] = nlohmann::json::array();
					return true;
				}
			}

			const ecs_component_table_t& alive_table	  = world.get_component_table<component_alive_t>();
			const ecs_component_table_t& no_serialize_tbl = world.get_component_table<component_no_serialize_t>();
			ecs_component_table_ref_t	 refs[3]		  = {alive_table.ref(), !no_serialize_tbl.ref(), {}};
			const u32					 ref_count		  = required_comp_table != nullptr ? 3u : 2u;

			if (required_comp_table != nullptr)
				refs[2] = required_comp_table->ref();

			u32			   total_matches = 0;
			nlohmann::json entities_json = nlohmann::json::array();

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = ref_count}))
			{
				const entity_id_t entity = row.id;

				if (!include_disabled && !world.is_entity_enabled(entity))
					continue;

				if (has_parent_filt)
				{
					const entity_id_t	pid	  = world.get_entity_parent(entity);
					const entity_guid_t pguid = (pid != NULL_ENTITY_ID && world.is_alive(pid)) ? world.get_entity_guid(pid) : NULL_ENTITY_GUID;

					if (pguid != parent_filt_guid)
						continue;
				}

				if (!name_filter.empty())
				{
					const char*	   ename	   = world.get_entity_name(entity);
					const string_t ename_lower = to_lower_copy(ename != nullptr ? ename : "");

					if (ename_lower.find(name_filter) == string_t::npos)
						continue;
				}

				if (total_matches >= offset && entities_json.size() < limit)
					entities_json.push_back(serialize_entity_summary(world, entity));

				++total_matches;
			}

			out_result			   = nlohmann::json::object();
			out_result["total"]	   = total_matches;
			out_result["offset"]   = offset;
			out_result["returned"] = entities_json.size();
			out_result["entities"] = entities_json;
			return true;
		}

		bool handle_entity_get(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			out_result = serialize_entity_detail(world, entity);
			return true;
		}

		bool handle_particle_control(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world = editor_world->get_world();
			const entity_id_t root	= resolve_entity(world, params, out_error);

			if (root == NULL_ENTITY_ID)
				return false;

			const string_t action		 = params.value<std::string>("action", "");
			const bool	   pause_control = action == "pause" || action == "resume";
			const bool	   reset_control = action == "restart" || action == "stop" || action == "seek";

			if (!pause_control && !reset_control && action != "status")
			{
				out_error = "expected status, restart, pause, resume, seek or stop";
				return false;
			}

			const bool include_children = params.value<bool>("include_children", true);
			const bool clear_particles	= params.value<bool>("clear_particles", true);
			const f32  time_seconds		= params.value<f32>("time_seconds", -1.0f);

			if (action == "seek" && !(time_seconds >= 0.0f && time_seconds <= 60.0f))
			{
				out_error = "seek requires time_seconds between 0 and 60";
				return false;
			}

			world_particle_simulation_t& simulation = world.get_particle_simulation();
			const ecs_component_table_t& hierarchy	= world.get_component_table<component_hierarchy_t>();
			const ecs_component_table_t& emitters	= world.get_component_table<component_particle_emitter_t>();
			const ecs_component_table_t& systems	= world.get_component_table<component_system_particle_emitter_t>();

			if (action == "seek")
				world.update_world_transforms();

			frame_vector_t<entity_id_t> entities = {};
			entities.push_back(root);
			nlohmann::json results = nlohmann::json::array();
			u64			   total   = 0;

			for (size_t index = 0; index < entities.size(); ++index)
			{
				const entity_id_t entity = entities[index];

				if (include_children)
				{
					entity_id_t child = hierarchy.get_as_const<component_hierarchy_t>(entity).first_child;

					while (child != NULL_ENTITY_ID)
					{
						entities.push_back(child);
						child = hierarchy.get_as_const<component_hierarchy_t>(child).next_sibling;
					}
				}

				if (!emitters.has(entity))
					continue;

				const bool enabled = world.is_entity_enabled(entity);

				if (enabled)
				{
					if (action == "restart")
						simulation.restart(entity);
					else if (action == "seek")
						simulation.seek(entity, time_seconds);
					else if (pause_control)
						simulation.set_paused(entity, action == "pause");
					else if (action == "stop")
					{
						if (clear_particles || !systems.has(entity))
							simulation.restart(entity);

						simulation.stop(entity, clear_particles);
					}
				}

				const auto&	   emitter	= emitters.get_as_const<component_particle_emitter_t>(entity);
				const auto*	   system	= systems.find_as_const<component_system_particle_emitter_t>(entity);
				const char*	   name		= world.get_entity_name(entity);
				nlohmann::json entry	= nlohmann::json::object();
				entry["guid"]			= world.get_entity_guid(entity);
				entry["name"]			= name != nullptr ? name : "";
				entry["enabled"]		= enabled;
				entry["max_particles"]	= emitter.max_particles;
				entry["particle_count"] = 0;
				entry["bounds"]			= nullptr;
				entry["state"]			= enabled ? "pending" : "disabled";

				if (enabled && system != nullptr)
				{
					entry["particle_count"] = system->particle_count;
					entry["time_seconds"]	= system->elapsed_steps * simulation.get_fixed_step_seconds();
					entry["seed"]			= emitter.seed_mode == particle_seed_mode_e::fixed ? emitter.random_seed : system->instance_seed;
					entry["paused"]			= system->paused != 0;
					entry["playing"]		= system->playing != 0 && !system->paused;
					total += system->particle_count;

					if (system->paused)
						entry["state"] = "paused";
					else if (system->playing)
						entry["state"] = "playing";
					else
						entry["state"] = system->particle_count == 0 ? "stopped" : "draining";

					if (system->particle_count != 0)
						entry["bounds"] = {{"min", vec3_to_json(system->bounds.bounds_min)}, {"max", vec3_to_json(system->bounds.bounds_max)}};
				}

				results.push_back(std::move(entry));
			}

			if (results.empty())
			{
				out_error = "no particle emitters found in the requested selection";
				return false;
			}

			out_result["root_guid"]			 = world.get_entity_guid(root);
			out_result["particle_count"]	 = total;
			out_result["fixed_step_seconds"] = simulation.get_fixed_step_seconds();
			out_result["emitters"]			 = std::move(results);
			return true;
		}

		bool handle_entity_create(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t& world = editor_world->get_world();

			editor_entity_preset_e preset = editor_entity_preset_e::empty;

			if (!parse_entity_preset(params.value<std::string>("preset", "empty"), preset))
			{
				out_error = "invalid preset (expected: empty, camera, directional_light, point_light, spot_light, area_light, ground, character, decal)";
				return false;
			}

			entity_id_t			parent_id	= NULL_ENTITY_ID;
			const entity_guid_t parent_guid = params.value<entity_guid_t>("parent_guid", NULL_ENTITY_GUID);

			if (parent_guid != NULL_ENTITY_GUID)
			{
				parent_id = world.find_by_guid(parent_guid);

				if (parent_id == NULL_ENTITY_ID || !world.is_alive(parent_id))
				{
					out_error = "parent_guid not found";
					return false;
				}
			}

			const entity_id_t created = editor_commands_entity_t::create(world_hdl, parent_id, {}, preset);

			if (created == NULL_ENTITY_ID)
			{
				out_error = "failed to create entity";
				return false;
			}

			if (!apply_entity_info_edits(world_hdl, world, created, params, true, out_error))
				return false;

			if (params.contains("components") && params["components"].is_array())
			{
				for (const nlohmann::json& comp_spec : params["components"])
				{
					if (!comp_spec.is_object())
					{
						out_error = "each entry in 'components' must be an object with 'type' and optional 'fields'";
						return false;
					}

					const reflected_type_t* reflected = resolve_component_type(comp_spec, out_error);

					if (reflected == nullptr)
						return false;

					ecs_component_table_t* table = world.find_component_table(reflected->type_id);

					if (table == nullptr || !table->has(created))
					{
						if (!editor_commands_component_t::add(world_hdl, created, reflected->type_id))
						{
							out_error = string_t("failed to add component: ") + (reflected->name != nullptr ? reflected->name : "");
							return false;
						}
					}

					if (comp_spec.contains("fields") && comp_spec["fields"].is_object())
					{
						nlohmann::json ignored_json = nlohmann::json::object();

						if (!patch_component_fields(world_hdl, world, created, *reflected, comp_spec["fields"], ignored_json, out_error))
							return false;
					}
				}
			}

			world_util_t::sync_resources(world);
			world.update_world_transforms();

			out_result = serialize_entity_detail(world, created);
			return true;
		}

		bool handle_entity_delete(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&					world	= editor_world->get_world();
			frame_vector_t<entity_id_t> targets = {};

			if (params.contains("guids") && params["guids"].is_array())
			{
				for (const nlohmann::json& entry : params["guids"])
				{
					if (!entry.is_number_unsigned())
						continue;

					const entity_id_t id = world.find_by_guid(entry.get<entity_guid_t>());

					if (id != NULL_ENTITY_ID && world.is_alive(id))
						targets.push_back(id);
				}
			}
			else
			{
				const entity_id_t id = resolve_entity(world, params, out_error);

				if (id == NULL_ENTITY_ID)
					return false;

				targets.push_back(id);
			}

			if (targets.empty())
			{
				out_error = "no matching alive entities found to delete";
				return false;
			}

			if (!editor_commands_entity_t::destroy(world_hdl, targets))
			{
				out_error = "failed to destroy entities";
				return false;
			}

			out_result			  = nlohmann::json::object();
			out_result["deleted"] = targets.size();
			return true;
		}

		bool handle_entity_duplicate(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			const entity_id_t duplicated = editor_commands_entity_t::duplicate(world_hdl, entity);

			if (duplicated == NULL_ENTITY_ID)
			{
				out_error = "failed to duplicate entity";
				return false;
			}

			world.update_world_transforms();
			out_result = serialize_entity_detail(world, duplicated);
			return true;
		}

		bool handle_entity_reparent(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			entity_id_t			parent_id	= NULL_ENTITY_ID;
			const entity_guid_t parent_guid = params.value<entity_guid_t>("parent_guid", NULL_ENTITY_GUID);

			if (parent_guid != NULL_ENTITY_GUID)
			{
				parent_id = world.find_by_guid(parent_guid);

				if (parent_id == NULL_ENTITY_ID || !world.is_alive(parent_id))
				{
					out_error = "parent_guid not found";
					return false;
				}
			}

			frame_vector_t<entity_id_t> list = {};
			list.push_back(entity);

			if (!editor_commands_entity_t::reparent(world_hdl, list, parent_id))
			{
				out_error = "failed to reparent entity";
				return false;
			}

			world.update_world_transforms();
			out_result = serialize_entity_summary(world, entity);
			return true;
		}

		bool handle_entity_set_transform(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			if (!apply_entity_info_edits(world_hdl, world, entity, params, true, out_error))
				return false;

			out_result = serialize_entity_summary(world, entity);
			return true;
		}

		bool handle_component_add(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			if (world.get_component_table<component_prefab_reference_t>().has(entity))
			{
				out_error = "Break the prefab link before editing components.";
				return false;
			}

			const reflected_type_t* reflected = resolve_component_type(params, out_error);

			if (reflected == nullptr)
				return false;

			ecs_component_table_t* table = world.find_component_table(reflected->type_id);

			if (table != nullptr && table->has(entity))
			{
				out_error = string_t("entity already has component: ") + (reflected->name != nullptr ? reflected->name : "");
				return false;
			}

			if (!editor_commands_component_t::add(world_hdl, entity, reflected->type_id))
			{
				out_error = "failed to add component";
				return false;
			}

			nlohmann::json comp_json = nlohmann::json::object();

			if (params.contains("fields") && params["fields"].is_object())
			{
				if (!patch_component_fields(world_hdl, world, entity, *reflected, params["fields"], comp_json, out_error))
					return false;
			}
			else if (!reflected->flags.is_set(reflected_type_flag_tag_component) && reflected->size > 0)
			{
				table	  = world.find_component_table(reflected->type_id);
				void* ptr = table != nullptr ? table->get(entity) : nullptr;

				if (ptr != nullptr)
					reflection_registry_t::get().type_to_json(reflected->type_id, ptr, nullptr, comp_json);
			}

			out_result				  = nlohmann::json::object();
			out_result["entity_guid"] = world.get_entity_guid(entity);
			out_result["type"]		  = reflected->name != nullptr ? reflected->name : "";
			out_result["type_id"]	  = reflected->type_id;
			out_result["fields"]	  = comp_json;
			return true;
		}

		bool handle_component_remove(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			if (world.get_component_table<component_prefab_reference_t>().has(entity))
			{
				out_error = "Break the prefab link before editing components.";
				return false;
			}

			const reflected_type_t* reflected = resolve_component_type(params, out_error);

			if (reflected == nullptr)
				return false;

			if (!editor_commands_component_t::remove(world_hdl, entity, reflected->type_id))
			{
				out_error = "failed to remove component (entity may not have it)";
				return false;
			}

			out_result				  = nlohmann::json::object();
			out_result["entity_guid"] = world.get_entity_guid(entity);
			out_result["removed"]	  = reflected->name != nullptr ? reflected->name : "";
			return true;
		}

		bool handle_component_get(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			const reflected_type_t* reflected = resolve_component_type(params, out_error);

			if (reflected == nullptr)
				return false;

			ecs_component_table_t* table = world.find_component_table(reflected->type_id);

			if (table == nullptr || !table->has(entity))
			{
				out_error = "entity does not have the requested component";
				return false;
			}

			nlohmann::json comp_json = nlohmann::json::object();

			if (!reflected->flags.is_set(reflected_type_flag_tag_component) && reflected->size > 0)
			{
				void* ptr = table->get(entity);

				if (ptr == nullptr || !reflection_registry_t::get().type_to_json(reflected->type_id, ptr, nullptr, comp_json))
				{
					out_error = "failed to serialize component to JSON";
					return false;
				}
			}

			out_result				  = nlohmann::json::object();
			out_result["entity_guid"] = world.get_entity_guid(entity);
			out_result["type"]		  = reflected->name != nullptr ? reflected->name : "";
			out_result["type_id"]	  = reflected->type_id;
			out_result["fields"]	  = comp_json;
			return true;
		}

		bool handle_component_set(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			const reflected_type_t* reflected = resolve_component_type(params, out_error);

			if (reflected == nullptr)
				return false;

			if (!params.contains("fields") || !params["fields"].is_object())
			{
				out_error = "component_set requires a 'fields' JSON object";
				return false;
			}

			nlohmann::json updated_json = nlohmann::json::object();

			if (!patch_component_fields(world_hdl, world, entity, *reflected, params["fields"], updated_json, out_error))
				return false;

			out_result				  = nlohmann::json::object();
			out_result["entity_guid"] = world.get_entity_guid(entity);
			out_result["type"]		  = reflected->name != nullptr ? reflected->name : "";
			out_result["type_id"]	  = reflected->type_id;
			out_result["fields"]	  = updated_json;
			return true;
		}

		bool handle_prefab_spawn(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&	world		= editor_world->get_world();
			const sid_t prefab_guid = resolve_asset_guid_by_descriptor(params, "asset_guid", "asset_path", "prefab"_hs, out_error);

			if (prefab_guid == NULL_SID)
				return false;

			entity_id_t			parent_id	= NULL_ENTITY_ID;
			const entity_guid_t parent_guid = params.value<entity_guid_t>("parent_guid", NULL_ENTITY_GUID);

			if (parent_guid != NULL_ENTITY_GUID)
			{
				parent_id = world.find_by_guid(parent_guid);

				if (parent_id == NULL_ENTITY_ID || !world.is_alive(parent_id))
				{
					out_error = "parent_guid not found";
					return false;
				}
			}

			vec3f_t pos		= vec3f_t::zero;
			bool	has_pos = false;

			if (params.contains("position"))
			{
				if (!parse_vec3(params["position"], pos))
				{
					out_error = "invalid 'position'";
					return false;
				}

				has_pos = true;
			}

			const entity_id_t root = editor_command_prefab_spawn_t::spawn(world_hdl, prefab_guid, parent_id, has_pos ? &pos : nullptr, nullptr);

			if (root == NULL_ENTITY_ID)
			{
				out_error = "failed to spawn prefab";
				return false;
			}

			nlohmann::json post_edits = nlohmann::json::object();

			if (params.contains("rotation_euler_degrees"))
				post_edits["rotation_euler_degrees"] = params["rotation_euler_degrees"];

			if (params.contains("rotation_quat"))
				post_edits["rotation_quat"] = params["rotation_quat"];

			if (params.contains("scale"))
				post_edits["scale"] = params["scale"];

			if (params.contains("name") && params["name"].is_string())
				post_edits["new_name"] = params["name"];

			if (!post_edits.empty())
			{
				if (!apply_entity_info_edits(world_hdl, world, root, post_edits, false, out_error))
					return false;
			}

			world_util_t::sync_resources(world);
			world.update_world_transforms();

			out_result = serialize_entity_detail(world, root);
			return true;
		}

		bool handle_prefab_create(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			string_t	folder_err	= {};
			const sid_t folder_guid = resolve_folder_guid_from_params(params, true, folder_err);

			if (!folder_err.empty())
			{
				out_error = folder_err;
				return false;
			}

			const string_t name			   = params.value<std::string>("name", "");
			const bool	   allow_overwrite = params.value<bool>("allow_overwrite", false);
			sid_t		   prefab_guid	   = NULL_SID;

			if (!editor_asset_creator_t::create_prefab_from_entity(world, entity, folder_guid, name.empty() ? nullptr : name.c_str(), allow_overwrite, &prefab_guid))
			{
				out_error = "failed to create prefab asset from entity";
				return false;
			}

			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(prefab_guid);

			out_result					= nlohmann::json::object();
			out_result["asset_guid"]	= prefab_guid;
			out_result["relative_path"] = asset != nullptr ? asset->runtime.relative_path : "";
			out_result["entity_guid"]	= world.get_entity_guid(entity);
			return true;
		}
	}

	bool editor_mcp_dispatch_scene_method(const string_t& method, const nlohmann::json& params, bool& out_ok, nlohmann::json& out_result, string_t& out_error)
	{
		if (method == "world_load")
		{
			out_ok = handle_world_load(params, out_result, out_error);
			return true;
		}

		if (method == "world_save")
		{
			out_ok = handle_world_save(out_result, out_error);
			return true;
		}

		if (method == "entity_list")
		{
			out_ok = handle_entity_list(params, out_result, out_error);
			return true;
		}

		if (method == "entity_get")
		{
			out_ok = handle_entity_get(params, out_result, out_error);
			return true;
		}

		if (method == "particle_control")
		{
			try
			{
				out_ok = handle_particle_control(params, out_result, out_error);
			}
			catch (const nlohmann::json::exception& error)
			{
				out_ok	  = false;
				out_error = error.what();
			}

			return true;
		}

		if (method == "entity_create")
		{
			out_ok = handle_entity_create(params, out_result, out_error);
			return true;
		}

		if (method == "entity_delete")
		{
			out_ok = handle_entity_delete(params, out_result, out_error);
			return true;
		}

		if (method == "entity_duplicate")
		{
			out_ok = handle_entity_duplicate(params, out_result, out_error);
			return true;
		}

		if (method == "entity_reparent")
		{
			out_ok = handle_entity_reparent(params, out_result, out_error);
			return true;
		}

		if (method == "entity_set_transform")
		{
			out_ok = handle_entity_set_transform(params, out_result, out_error);
			return true;
		}

		if (method == "component_add")
		{
			out_ok = handle_component_add(params, out_result, out_error);
			return true;
		}

		if (method == "component_remove")
		{
			out_ok = handle_component_remove(params, out_result, out_error);
			return true;
		}

		if (method == "component_get")
		{
			out_ok = handle_component_get(params, out_result, out_error);
			return true;
		}

		if (method == "component_set")
		{
			out_ok = handle_component_set(params, out_result, out_error);
			return true;
		}

		if (method == "prefab_spawn")
		{
			out_ok = handle_prefab_spawn(params, out_result, out_error);
			return true;
		}

		if (method == "prefab_create")
		{
			out_ok = handle_prefab_create(params, out_result, out_error);
			return true;
		}

		return false;
	}
}
