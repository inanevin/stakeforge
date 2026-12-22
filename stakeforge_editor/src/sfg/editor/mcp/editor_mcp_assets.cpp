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

#include "editor/mcp/editor_mcp_assets.hpp"
#include "editor/assets/editor_asset_creator.hpp"
#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_importer.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_operations.hpp"
#include "editor/assets/editor_ragdoll_util.hpp"
#include "editor/commands/editor_command_project_settings.hpp"
#include "editor/commands/editor_commands_sequence.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_project_cook_options.hpp"
#include "editor/editor_project_cooker.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/plugin/editor_plugin_manager.hpp"
#include "editor/ui/panels/editor_panel_types.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/project/project_settings.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/world/entity_tags.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <unordered_set>

namespace sfg
{
#define EDITOR_MCP_ASSET_DEFAULT_LIST_LIMIT	 200u
#define EDITOR_MCP_ASSET_MAX_LIST_LIMIT		 2000u
#define EDITOR_MCP_IMPORT_DEFAULT_TIMEOUT_MS 120000u
#define EDITOR_MCP_IMPORT_MIN_TIMEOUT_MS	 5000u
#define EDITOR_MCP_IMPORT_MAX_TIMEOUT_MS	 600000u
#define EDITOR_MCP_COOK_DEFAULT_TIMEOUT_MS	 300000u
#define EDITOR_MCP_COOK_MIN_TIMEOUT_MS		 10000u
#define EDITOR_MCP_COOK_MAX_TIMEOUT_MS		 900000u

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

		const char* descriptor_sid_to_name(sid_t descriptor)
		{
			switch (descriptor)
			{
			case "audio"_hs:
				return "audio";
			case "font"_hs:
				return "font";
			case "mesh"_hs:
				return "mesh";
			case "skeleton"_hs:
				return "skeleton";
			case "animation"_hs:
				return "animation";
			case "material"_hs:
				return "material";
			case "shader"_hs:
				return "shader";
			case "texture"_hs:
				return "texture";
			case "texture_sampler"_hs:
				return "texture_sampler";
			case "physical_material"_hs:
				return "physical_material";
			case "prefab"_hs:
				return "prefab";
			case "cubemap"_hs:
				return "cubemap";
			case "physics_collision_mesh"_hs:
				return "physics_collision_mesh";
			case "curve"_hs:
				return "curve";
			case "ragdoll"_hs:
				return "ragdoll";
			case "animation_library"_hs:
				return "animation_library";
			case "data_table"_hs:
				return "data_table";
			case "widget"_hs:
				return "widget";
			case "sequence"_hs:
				return "sequence";
			case "world"_hs:
				return "world";
			default:
				break;
			}

			const editor_asset_descriptor_t* desc = editor_asset_manager_t::get().find_descriptor(descriptor);
			return desc != nullptr && desc->display_name[0] != '\0' ? desc->display_name : "unknown";
		}

		sid_t descriptor_name_to_sid(const string_t& type_name)
		{
			const string_t lower = to_lower_copy(type_name);

			if (lower.empty())
				return NULL_SID;

			return TO_SID(lower);
		}

		nlohmann::json issue_flags_to_json(u8 flags)
		{
			nlohmann::json arr = nlohmann::json::array();

			if ((flags & editor_asset_issue_missing_source) != 0)
				arr.push_back("missing_source");

			if ((flags & editor_asset_issue_missing_dependency) != 0)
				arr.push_back("missing_dependency");

			if ((flags & editor_asset_issue_invalid_data) != 0)
				arr.push_back("invalid_data");

			if ((flags & editor_asset_issue_cook_failed) != 0)
				arr.push_back("cook_failed");

			return arr;
		}

		nlohmann::json serialize_asset_summary(const editor_asset_t& asset)
		{
			nlohmann::json entry		 = nlohmann::json::object();
			entry["guid"]				 = asset.guid;
			entry["type"]				 = descriptor_sid_to_name(asset.descriptor);
			entry["descriptor_sid"]		 = asset.descriptor;
			entry["relative_path"]		 = asset.runtime.relative_path;
			entry["parent_folder_guid"]	 = asset.runtime.parent_folder_guid;
			entry["is_engine_asset"]	 = asset.runtime.is_engine_asset;
			entry["has_embedded_source"] = !asset.embedded_source.empty();
			entry["source_guid"]		 = asset.source_guid;
			entry["broken"]				 = asset.runtime.is_broken();

			if (asset.runtime.is_broken())
				entry["issues"] = issue_flags_to_json(asset.runtime.issue_flags);

			return entry;
		}

		nlohmann::json serialize_skeleton_joints(sid_t skeleton_guid)
		{
			nlohmann::json joints = nlohmann::json::array();
			skeleton_def_t def	  = {};

			if (!editor_asset_manager_t::get().load_skeleton_def(skeleton_guid, def))
				return joints;

			for (u32 i = 0; i < static_cast<u32>(def.joints.size()); ++i)
			{
				const skeleton_joint_def_t& j	  = def.joints[i];
				nlohmann::json				entry = nlohmann::json::object();
				entry["index"]					  = i;
				entry["name"]					  = j.name;
				entry["parent_index"]			  = j.parent_index == SKELETON_JOINT_NO_PARENT ? -1 : static_cast<i64>(j.parent_index);
				joints.push_back(entry);
			}

			return joints;
		}

		sid_t resolve_folder_guid(const nlohmann::json& params, bool create_if_missing, string_t& out_error)
		{
			editor_asset_manager_t& manager		= editor_asset_manager_t::get();
			const sid_t				folder_guid = params.value<sid_t>("folder_guid", NULL_SID);

			if (folder_guid != NULL_SID)
			{
				if (manager.find_folder(folder_guid) == nullptr)
				{
					out_error = "folder_guid not found";
					return NULL_SID;
				}

				return folder_guid;
			}

			const string_t folder_path = normalize_rel_path(params.value<std::string>("folder_path", ""));

			if (folder_path.empty())
				return NULL_SID;

			const string_t target_lower = to_lower_copy(folder_path);

			for (const auto& [guid, folder] : manager.get_folders())
			{
				if (!folder.is_engine_asset && to_lower_copy(normalize_rel_path(folder.relative_path)) == target_lower)
					return guid;
			}

			if (!create_if_missing)
			{
				out_error = "folder_path not found: " + folder_path;
				return NULL_SID;
			}

			sid_t  current_parent = NULL_SID;
			size_t start		  = 0;

			while (start < folder_path.size())
			{
				const size_t   slash   = folder_path.find('/', start);
				const size_t   end	   = slash == string_t::npos ? folder_path.size() : slash;
				const string_t segment = folder_path.substr(start, end - start);
				const string_t prefix  = to_lower_copy(folder_path.substr(0, end));

				sid_t found = NULL_SID;

				for (const auto& [guid, folder] : manager.get_folders())
				{
					if (!folder.is_engine_asset && to_lower_copy(normalize_rel_path(folder.relative_path)) == prefix)
					{
						found = guid;
						break;
					}
				}

				if (found == NULL_SID)
				{
					if (!manager.get_operations().create_folder(current_parent, segment.c_str(), &found))
					{
						out_error = "failed to create folder: " + segment;
						return NULL_SID;
					}
				}

				current_parent = found;
				start		   = slash == string_t::npos ? folder_path.size() : slash + 1;
			}

			return current_parent;
		}

		sid_t resolve_asset_guid(const nlohmann::json& params, const char* guid_key, const char* path_key, sid_t required_descriptor, string_t& out_error)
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
					out_error = string_t("asset is of type '") + descriptor_sid_to_name(asset->descriptor) + "', expected '" + descriptor_sid_to_name(required_descriptor) + "'";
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

		bool apply_embedded_or_cook_update(sid_t asset_guid, const nlohmann::json& params, string_t& out_error)
		{
			editor_asset_manager_t& manager = editor_asset_manager_t::get();
			const editor_asset_t*	asset	= manager.find_asset(asset_guid);

			if (asset == nullptr)
			{
				out_error = "asset not found";
				return false;
			}

			if (asset->runtime.is_engine_asset)
			{
				out_error = "engine built-in assets are read-only";
				return false;
			}

			const bool merge = params.value<bool>("merge", true);

			if (params.contains("embedded_source"))
			{
				string_t next_embedded = {};

				if (params["embedded_source"].is_string())
					next_embedded = params["embedded_source"].get<std::string>();
				else if (params["embedded_source"].is_object())
				{
					nlohmann::json next_doc = nlohmann::json::object();

					if (merge && !asset->embedded_source.empty())
					{
						const nlohmann::json cur_doc = nlohmann::json::parse(asset->embedded_source, nullptr, false);

						if (!cur_doc.is_discarded() && cur_doc.is_object())
							next_doc = cur_doc;
					}

					if (merge)
						merge_json_objects(next_doc, params["embedded_source"]);
					else
						next_doc = params["embedded_source"];

					// validate ragdoll_def_t when editing a ragdoll asset
					if (asset->descriptor == "ragdoll"_hs)
					{
						ragdoll_def_t def = {};

						if (!reflection_registry_t::get().type_from_json(type_id_t<ragdoll_def_t>::value, &def, nullptr, next_doc))
						{
							out_error = "invalid ragdoll_def_t JSON";
							return false;
						}

						if (!def.is_valid())
						{
							out_error = "ragdoll_def_t failed validation (check part indices, parent_part_index, radius > 0, half_height > 0)";
							return false;
						}

						if (!next_doc.contains("schema"))
							next_doc["schema"] = "sfg.schema.ragdoll";
					}

					next_embedded = next_doc.dump();
				}
				else
				{
					out_error = "'embedded_source' must be a JSON object or string";
					return false;
				}

				if (!manager.get_operations().save_embedded_source(asset_guid, next_embedded))
				{
					out_error = "failed to save embedded_source";
					return false;
				}
			}

			if (params.contains("cook_options"))
			{
				string_t next_cook = {};

				if (params["cook_options"].is_string())
					next_cook = params["cook_options"].get<std::string>();
				else if (params["cook_options"].is_object())
				{
					nlohmann::json next_doc = nlohmann::json::object();

					if (merge && !asset->cook_options.empty())
					{
						const nlohmann::json cur_doc = nlohmann::json::parse(asset->cook_options, nullptr, false);

						if (!cur_doc.is_discarded() && cur_doc.is_object())
							next_doc = cur_doc;
					}

					if (merge)
						merge_json_objects(next_doc, params["cook_options"]);
					else
						next_doc = params["cook_options"];

					next_cook = next_doc.dump();
				}
				else
				{
					out_error = "'cook_options' must be a JSON object or string";
					return false;
				}

				if (!manager.get_operations().save_cook_options(asset_guid, next_cook))
				{
					out_error = "failed to save cook_options";
					return false;
				}
			}

			return true;
		}

		bool handle_asset_list(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			(void)out_error;
			const editor_asset_manager_t& manager		  = editor_asset_manager_t::get();
			const string_t				  type_filter	  = to_lower_copy(params.value<std::string>("type", ""));
			const sid_t					  desc_filter	  = descriptor_name_to_sid(type_filter);
			const string_t				  text_filter	  = to_lower_copy(params.value<std::string>("filter", ""));
			const bool					  include_engine  = params.value<bool>("include_engine", false);
			const bool					  include_folders = params.value<bool>("include_folders", false);
			const u32					  limit			  = std::clamp<u32>(params.value<u32>("limit", EDITOR_MCP_ASSET_DEFAULT_LIST_LIMIT), 1u, EDITOR_MCP_ASSET_MAX_LIST_LIMIT);
			const u32					  offset		  = params.value<u32>("offset", 0u);

			vector_t<const editor_asset_t*> matched = {};
			matched.reserve(manager.get_assets().size());

			for (const auto& [guid, asset] : manager.get_assets())
			{
				(void)guid;

				if (!include_engine && asset.runtime.is_engine_asset)
					continue;

				if (desc_filter != NULL_SID && asset.descriptor != desc_filter)
					continue;

				if (!text_filter.empty())
				{
					const string_t rel_lower = to_lower_copy(asset.runtime.relative_path);

					if (rel_lower.find(text_filter) == string_t::npos)
						continue;
				}

				matched.push_back(&asset);
			}

			std::sort(matched.begin(), matched.end(), [](const editor_asset_t* a, const editor_asset_t* b) { return a->runtime.relative_path < b->runtime.relative_path; });

			nlohmann::json assets_json = nlohmann::json::array();

			for (size_t i = offset; i < matched.size() && assets_json.size() < limit; ++i)
				assets_json.push_back(serialize_asset_summary(*matched[i]));

			out_result			   = nlohmann::json::object();
			out_result["total"]	   = matched.size();
			out_result["offset"]   = offset;
			out_result["returned"] = assets_json.size();
			out_result["assets"]   = assets_json;

			if (include_folders)
			{
				nlohmann::json folders_json = nlohmann::json::array();

				for (const auto& [fguid, folder] : manager.get_folders())
				{
					if (!include_engine && folder.is_engine_asset)
						continue;

					nlohmann::json f	 = nlohmann::json::object();
					f["guid"]			 = fguid;
					f["relative_path"]	 = folder.relative_path;
					f["parent_guid"]	 = folder.parent_folder_guid;
					f["is_engine_asset"] = folder.is_engine_asset;
					folders_json.push_back(f);
				}

				out_result["folders"] = folders_json;
			}

			return true;
		}

		bool handle_asset_get(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t guid = resolve_asset_guid(params, "guid", "path", NULL_SID, out_error);

			if (guid == NULL_SID)
				return false;

			const editor_asset_manager_t& manager = editor_asset_manager_t::get();
			const editor_asset_t*		  asset	  = manager.find_asset(guid);

			if (asset == nullptr)
			{
				out_error = "asset not found";
				return false;
			}

			out_result = serialize_asset_summary(*asset);

			if (asset->source_guid != NULL_SID)
			{
				string_t full_source = {};

				if (manager.resolve_source_full_path(asset->source_guid, full_source))
					out_result["source_full_path"] = full_source;
			}

			if (!asset->embedded_source.empty())
			{
				const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);

				if (!parsed.is_discarded())
					out_result["embedded_source"] = parsed;
				else
					out_result["embedded_source_raw"] = asset->embedded_source;
			}

			if (!asset->cook_options.empty())
			{
				const nlohmann::json parsed = nlohmann::json::parse(asset->cook_options, nullptr, false);

				if (!parsed.is_discarded())
					out_result["cook_options"] = parsed;
				else
					out_result["cook_options_raw"] = asset->cook_options;
			}

			if (asset->descriptor == "skeleton"_hs)
				out_result["joints"] = serialize_skeleton_joints(guid);

			return true;
		}

		bool handle_asset_create(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const string_t type_name = to_lower_copy(params.value<std::string>("type", ""));
			const string_t name		 = params.value<std::string>("name", "");

			if (type_name.empty() || name.empty())
			{
				out_error = "asset_create requires 'type' and 'name'";
				return false;
			}

			string_t	folder_err	= {};
			const sid_t folder_guid = resolve_folder_guid(params, true, folder_err);

			if (!folder_err.empty())
			{
				out_error = folder_err;
				return false;
			}

			editor_asset_manager_t& manager = editor_asset_manager_t::get();

			if (type_name == "folder")
			{
				sid_t new_folder_guid = NULL_SID;

				if (!manager.get_operations().create_folder(folder_guid, name.c_str(), &new_folder_guid))
				{
					out_error = "failed to create folder: " + name;
					return false;
				}

				const editor_asset_folder_t* created_folder = manager.find_folder(new_folder_guid);

				out_result					= nlohmann::json::object();
				out_result["type"]			= "folder";
				out_result["guid"]			= new_folder_guid;
				out_result["relative_path"] = created_folder != nullptr ? created_folder->relative_path : "";
				return true;
			}

			const sid_t descriptor = descriptor_name_to_sid(type_name);
			string_t	variant	   = to_lower_copy(params.value<std::string>("variant", ""));

			if (variant.empty())
			{
				if (descriptor == "material"_hs)
					variant = "opaque";
				else if (descriptor == "shader"_hs)
					variant = "lit";
			}

			const sid_t item_id = variant.empty() ? NULL_SID : TO_SID(variant);

			// snapshot existing asset GUIDs so we can locate the exact newly created asset
			std::unordered_set<sid_t> before_guids = {};
			before_guids.reserve(manager.get_assets().size());

			for (const auto& [guid, asset] : manager.get_assets())
			{
				(void)asset;
				before_guids.insert(guid);
			}

			if (!editor_asset_creator_t::on_create_menu(descriptor, item_id, folder_guid, name.c_str(), &manager))
			{
				out_error = "failed to create asset of type '" + type_name + "' (variant '" + variant + "')";
				return false;
			}

			sid_t created_guid = NULL_SID;

			for (const auto& [guid, asset] : manager.get_assets())
			{
				(void)asset;

				if (before_guids.find(guid) == before_guids.end())
				{
					created_guid = guid;
					break;
				}
			}

			if (created_guid == NULL_SID)
			{
				out_error = "asset creation reported success but new asset was not registered";
				return false;
			}

			if (params.contains("embedded_source") || params.contains("cook_options"))
			{
				if (!apply_embedded_or_cook_update(created_guid, params, out_error))
					return false;
			}

			const editor_asset_t* created = manager.find_asset(created_guid);
			out_result					  = created != nullptr ? serialize_asset_summary(*created) : nlohmann::json::object();
			return true;
		}

		bool handle_asset_update(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t guid = resolve_asset_guid(params, "guid", "path", NULL_SID, out_error);

			if (guid == NULL_SID)
				return false;

			if (!params.contains("embedded_source") && !params.contains("cook_options"))
			{
				out_error = "asset_update requires 'embedded_source' and/or 'cook_options'";
				return false;
			}

			if (!apply_embedded_or_cook_update(guid, params, out_error))
				return false;

			const editor_asset_t* updated = editor_asset_manager_t::get().find_asset(guid);
			out_result					  = updated != nullptr ? serialize_asset_summary(*updated) : nlohmann::json::object();
			out_result["updated"]		  = true;
			return true;
		}

		bool handle_asset_move(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_asset_manager_t& manager		= editor_asset_manager_t::get();
			frame_vector_t<sid_t>	asset_guids = {};

			if (params.contains("guids") && params["guids"].is_array())
			{
				for (const nlohmann::json& g : params["guids"])
				{
					if (g.is_number_unsigned())
						asset_guids.push_back(g.get<sid_t>());
				}
			}
			else
			{
				const sid_t guid = resolve_asset_guid(params, "guid", "path", NULL_SID, out_error);

				if (guid == NULL_SID)
					return false;

				asset_guids.push_back(guid);
			}

			if (asset_guids.empty())
			{
				out_error = "no assets specified to move";
				return false;
			}

			string_t	folder_err	= {};
			const sid_t target_guid = resolve_folder_guid(params, params.value<bool>("create_folder", true), folder_err);

			if (!folder_err.empty())
			{
				out_error = folder_err;
				return false;
			}

			if (!manager.get_operations().move_assets({.data = asset_guids.data(), .size = asset_guids.size()}, target_guid))
			{
				out_error = "failed to move asset(s)";
				return false;
			}

			nlohmann::json moved = nlohmann::json::array();

			for (sid_t g : asset_guids)
			{
				const editor_asset_t* a = manager.find_asset(g);

				if (a != nullptr)
					moved.push_back(serialize_asset_summary(*a));
			}

			out_result			= nlohmann::json::object();
			out_result["moved"] = moved;
			return true;
		}

		bool handle_asset_rename(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t guid = resolve_asset_guid(params, "guid", "path", NULL_SID, out_error);

			if (guid == NULL_SID)
				return false;

			const string_t new_name = params.value<std::string>("new_name", "");

			if (new_name.empty())
			{
				out_error = "asset_rename requires 'new_name'";
				return false;
			}

			editor_asset_manager_t& manager = editor_asset_manager_t::get();

			if (!manager.get_operations().rename_asset(guid, new_name.c_str()))
			{
				out_error = "failed to rename asset (invalid name or collision)";
				return false;
			}

			const editor_asset_t* asset = manager.find_asset(guid);
			out_result					= asset != nullptr ? serialize_asset_summary(*asset) : nlohmann::json::object();
			return true;
		}

		bool handle_asset_delete(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_asset_manager_t& manager		= editor_asset_manager_t::get();
			frame_vector_t<sid_t>	asset_guids = {};

			if (params.contains("guids") && params["guids"].is_array())
			{
				for (const nlohmann::json& g : params["guids"])
				{
					if (g.is_number_unsigned())
						asset_guids.push_back(g.get<sid_t>());
				}
			}
			else
			{
				const sid_t guid = resolve_asset_guid(params, "guid", "path", NULL_SID, out_error);

				if (guid == NULL_SID)
					return false;

				asset_guids.push_back(guid);
			}

			if (asset_guids.empty())
			{
				out_error = "no assets specified to delete";
				return false;
			}

			if (!manager.get_operations().delete_assets({.data = asset_guids.data(), .size = asset_guids.size()}))
			{
				out_error = "failed to delete asset(s)";
				return false;
			}

			out_result			  = nlohmann::json::object();
			out_result["deleted"] = asset_guids.size();
			return true;
		}

		bool handle_asset_recook(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t guid = resolve_asset_guid(params, "guid", "path", NULL_SID, out_error);

			if (guid == NULL_SID)
				return false;

			if (!editor_asset_manager_t::get().get_importer().enqueue_cook(guid))
			{
				out_error = "failed to enqueue asset cook";
				return false;
			}

			out_result			   = nlohmann::json::object();
			out_result["guid"]	   = guid;
			out_result["enqueued"] = true;
			return true;
		}

		bool handle_ragdoll_create(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t skeleton_guid = resolve_asset_guid(params, "skeleton_guid", "skeleton_path", "skeleton"_hs, out_error);

			if (skeleton_guid == NULL_SID)
				return false;

			sid_t ragdoll_guid = NULL_SID;

			if (!editor_asset_creator_t::create_ragdoll_from_skeleton(skeleton_guid, &ragdoll_guid) || ragdoll_guid == NULL_SID)
			{
				out_error = "failed to generate ragdoll asset from skeleton";
				return false;
			}

			if (params.contains("embedded_source") || params.contains("overrides"))
			{
				nlohmann::json update_params	 = nlohmann::json::object();
				update_params["merge"]			 = params.value<bool>("merge", true);
				update_params["embedded_source"] = params.contains("embedded_source") ? params["embedded_source"] : params["overrides"];

				if (!apply_embedded_or_cook_update(ragdoll_guid, update_params, out_error))
					return false;
			}

			const editor_asset_t* ragdoll_asset = editor_asset_manager_t::get().find_asset(ragdoll_guid);

			out_result					  = ragdoll_asset != nullptr ? serialize_asset_summary(*ragdoll_asset) : nlohmann::json::object();
			out_result["skeleton_guid"]	  = skeleton_guid;
			out_result["skeleton_joints"] = serialize_skeleton_joints(skeleton_guid);

			if (ragdoll_asset != nullptr && !ragdoll_asset->embedded_source.empty())
			{
				const nlohmann::json parsed = nlohmann::json::parse(ragdoll_asset->embedded_source, nullptr, false);

				if (!parsed.is_discarded())
					out_result["ragdoll_def"] = parsed;
			}

			return true;
		}

		bool handle_sequencer_get(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));
			nlohmann::json		  panel_state = nlohmann::json::object();
			sid_t				  active_seq  = NULL_SID;

			if (world_panel != nullptr)
			{
				const editor_widget_sequencer_t& seq = world_panel->get_sequencer();
				active_seq							 = seq.get_active_sequence_guid();

				entity_guid_t	  player_guid = NULL_ENTITY_GUID;
				const entity_id_t player	  = seq.get_active_player_entity();

				if (player != NULL_ENTITY_ID)
				{
					const editor_world_handle_t wh = editor_world_controller_t::get().get_main_world_handle();
					const editor_world_t*		ew = !wh.is_null() ? editor_world_controller_t::get().get_editor_world(wh) : nullptr;

					if (ew != nullptr && ew->get_world().is_alive(player))
						player_guid = ew->get_world().get_entity_guid(player);
				}

				panel_state["open"]					= world_panel->is_sequencer_open();
				panel_state["active"]				= seq.is_active();
				panel_state["active_sequence_guid"] = active_seq;
				panel_state["active_player_guid"]	= player_guid;
				panel_state["cursor_time"]			= seq.get_cursor_time();
				panel_state["auto_key"]				= seq.is_auto_key_enabled();
				panel_state["pilot_camera"]			= seq.is_pilot_camera_enabled();
			}

			sid_t target_guid = NULL_SID;

			if (params.contains("guid") || params.contains("path"))
			{
				target_guid = resolve_asset_guid(params, "guid", "path", "sequence"_hs, out_error);

				if (target_guid == NULL_SID)
					return false;
			}
			else
				target_guid = active_seq;

			out_result			= nlohmann::json::object();
			out_result["panel"] = panel_state;

			if (target_guid != NULL_SID)
			{
				const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(target_guid);

				if (asset != nullptr)
				{
					out_result["asset"] = serialize_asset_summary(*asset);

					if (!asset->embedded_source.empty())
					{
						const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);

						if (!parsed.is_discarded())
							out_result["sequence_def"] = parsed;
					}
				}
			}

			return true;
		}

		bool handle_sequencer_edit(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			if (params.contains("open_panel") && params["open_panel"].is_boolean())
			{
				editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));

				if (world_panel != nullptr)
					world_panel->set_sequencer_open(params["open_panel"].get<bool>());
			}

			if (!params.contains("sequence_def"))
			{
				out_result			  = nlohmann::json::object();
				out_result["updated"] = true;
				return true;
			}

			if (!params["sequence_def"].is_object())
			{
				out_error = "'sequence_def' must be a JSON object";
				return false;
			}

			const sid_t seq_guid = resolve_asset_guid(params, "guid", "path", "sequence"_hs, out_error);

			if (seq_guid == NULL_SID)
				return false;

			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(seq_guid);

			if (asset == nullptr || asset->runtime.is_engine_asset)
			{
				out_error = "sequence asset not found or read-only";
				return false;
			}

			sequence_def_t previous = {};
			nlohmann::json cur_json = nlohmann::json::object();

			if (!asset->embedded_source.empty())
			{
				const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);

				if (!parsed.is_discarded() && parsed.is_object())
				{
					cur_json = parsed;
					reflection_registry_t::get().type_from_json(type_id_t<sequence_def_t>::value, &previous, nullptr, cur_json);
				}
			}

			const bool	   merge	 = params.value<bool>("merge", true);
			nlohmann::json next_json = merge ? cur_json : nlohmann::json::object();

			if (merge)
				merge_json_objects(next_json, params["sequence_def"]);
			else
				next_json = params["sequence_def"];

			sequence_def_t post = {};

			if (!reflection_registry_t::get().type_from_json(type_id_t<sequence_def_t>::value, &post, nullptr, next_json))
			{
				out_error = "failed to deserialize sequence_def_t JSON (inspect sequence_def_t via reflection_get_type)";
				return false;
			}

			if (!editor_command_sequence_edit_t::edit(seq_guid, previous, post, "MCP Sequence Edit"))
			{
				out_error = "failed to commit sequence edit command";
				return false;
			}

			nlohmann::json saved_json = nlohmann::json::object();
			reflection_registry_t::get().type_to_json(type_id_t<sequence_def_t>::value, &post, nullptr, saved_json);

			out_result				   = nlohmann::json::object();
			out_result["guid"]		   = seq_guid;
			out_result["updated"]	   = true;
			out_result["sequence_def"] = saved_json;
			return true;
		}

		i32 find_collision_layer_index(const physics_project_settings_t& physics, const nlohmann::json& selector)
		{
			if (selector.is_number_integer() || selector.is_number_unsigned())
			{
				const i64 slot = selector.get<i64>();

				for (size_t i = 0; i < physics.collision_layer_count && i < PHYSICS_COLLISION_LAYER_MAX; ++i)
				{
					if (static_cast<i64>(physics.collision_layers[i].slot) == slot)
						return static_cast<i32>(i);
				}

				return -1;
			}

			if (selector.is_string())
			{
				const string_t target = to_lower_copy(selector.get<std::string>());

				for (size_t i = 0; i < physics.collision_layer_count && i < PHYSICS_COLLISION_LAYER_MAX; ++i)
				{
					if (to_lower_copy(physics.collision_layers[i].name) == target)
						return static_cast<i32>(i);
				}
			}

			return -1;
		}

		nlohmann::json serialize_project_settings_response(const project_settings_t& settings)
		{
			nlohmann::json raw_json = nlohmann::json::object();
			reflection_registry_t::get().type_to_json(type_id_t<project_settings_t>::value, const_cast<project_settings_t*>(&settings), nullptr, raw_json);

			nlohmann::json tags_indexed = nlohmann::json::array();

			for (size_t i = 0; i < settings.tags.size() && i < ENTITY_TAG_MAX; ++i)
			{
				nlohmann::json entry = nlohmann::json::object();
				entry["index"]		 = i;
				entry["name"]		 = settings.tags[i];
				entry["bit_mask"]	 = (1ull << i);
				tags_indexed.push_back(entry);
			}

			nlohmann::json layers_json = nlohmann::json::array();

			for (size_t i = 0; i < settings.physics.collision_layer_count && i < PHYSICS_COLLISION_LAYER_MAX; ++i)
			{
				const physics_collision_layer_definition_t& layer = settings.physics.collision_layers[i];
				nlohmann::json								slots = nlohmann::json::array();
				nlohmann::json								names = nlohmann::json::array();

				for (size_t j = 0; j < settings.physics.collision_layer_count && j < PHYSICS_COLLISION_LAYER_MAX; ++j)
				{
					const physics_collision_layer_definition_t& other = settings.physics.collision_layers[j];

					if ((layer.collides_with & (1ull << other.slot)) != 0)
					{
						slots.push_back(other.slot);
						names.push_back(other.name);
					}
				}

				nlohmann::json entry		 = nlohmann::json::object();
				entry["slot"]				 = layer.slot;
				entry["identifier"]			 = layer.identifier;
				entry["name"]				 = layer.name;
				entry["collides_with_mask"]	 = layer.collides_with;
				entry["collides_with_slots"] = slots;
				entry["collides_with_names"] = names;
				layers_json.push_back(entry);
			}

			nlohmann::json result		   = nlohmann::json::object();
			result["settings"]			   = raw_json;
			result["tags_indexed"]		   = tags_indexed;
			result["collision_layers"]	   = layers_json;
			result["max_tags"]			   = ENTITY_TAG_MAX;
			result["max_collision_layers"] = PHYSICS_COLLISION_LAYER_MAX;
			return result;
		}

		bool handle_project_settings_get(nlohmann::json& out_result, string_t& out_error)
		{
			(void)out_error;
			const editor_command_project_settings_data_t current = editor_command_project_settings_t::read();
			out_result											 = serialize_project_settings_response(current.project.project_settings);
			return true;
		}

		bool handle_project_settings_set(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const editor_command_project_settings_data_t previous = editor_command_project_settings_t::read();
			editor_command_project_settings_data_t		 post	  = previous;

			if (params.contains("settings"))
			{
				if (!params["settings"].is_object())
				{
					out_error = "'settings' must be a JSON object";
					return false;
				}

				nlohmann::json merged = nlohmann::json::object();

				if (!reflection_registry_t::get().type_to_json(type_id_t<project_settings_t>::value, &post.project.project_settings, nullptr, merged))
				{
					out_error = "failed to serialize current project_settings_t";
					return false;
				}

				merge_json_objects(merged, params["settings"]);

				if (!reflection_registry_t::get().type_from_json(type_id_t<project_settings_t>::value, &post.project.project_settings, nullptr, merged))
				{
					out_error = "failed to deserialize patched project_settings_t JSON";
					return false;
				}
			}

			// tag helpers
			if (params.contains("set_tags") && params["set_tags"].is_array())
			{
				post.project.project_settings.tags.resize(0);

				for (const nlohmann::json& t : params["set_tags"])
				{
					if (t.is_string() && post.project.project_settings.tags.size() < ENTITY_TAG_MAX)
						post.project.project_settings.tags.push_back(t.get<std::string>());
				}
			}

			if (params.contains("add_tags") && params["add_tags"].is_array())
			{
				for (const nlohmann::json& t : params["add_tags"])
				{
					if (!t.is_string())
						continue;

					const string_t tag = t.get<std::string>();

					if (tag.empty())
						continue;

					const bool exists = std::find(post.project.project_settings.tags.begin(), post.project.project_settings.tags.end(), tag) != post.project.project_settings.tags.end();

					if (!exists)
					{
						if (post.project.project_settings.tags.size() >= ENTITY_TAG_MAX)
						{
							out_error = "maximum tag limit reached";
							return false;
						}

						post.project.project_settings.tags.push_back(tag);
					}
				}
			}

			if (params.contains("remove_tags") && params["remove_tags"].is_array())
			{
				for (const nlohmann::json& t : params["remove_tags"])
				{
					if (!t.is_string())
						continue;

					const string_t tag = t.get<std::string>();
					auto&		   vec = post.project.project_settings.tags;
					vec.erase(std::remove(vec.begin(), vec.end(), tag), vec.end());
				}
			}

			// collision layer helpers
			physics_project_settings_t& physics = post.project.project_settings.physics;

			if (params.contains("add_collision_layers") && params["add_collision_layers"].is_array())
			{
				for (const nlohmann::json& item : params["add_collision_layers"])
				{
					string_t	   layer_name			= {};
					bool		   has_custom_collides	= false;
					nlohmann::json custom_collides_list = nlohmann::json::array();

					if (item.is_string())
						layer_name = item.get<std::string>();
					else if (item.is_object() && item.contains("name") && item["name"].is_string())
					{
						layer_name = item["name"].get<std::string>();

						if (item.contains("collides_with") && item["collides_with"].is_array())
						{
							has_custom_collides	 = true;
							custom_collides_list = item["collides_with"];
						}
					}
					else
					{
						out_error = "each entry in 'add_collision_layers' must be a string or {name, collides_with?}";
						return false;
					}

					if (layer_name.empty())
						continue;

					if (find_collision_layer_index(physics, nlohmann::json(layer_name)) >= 0)
						continue;

					if (physics.collision_layer_count >= PHYSICS_COLLISION_LAYER_MAX)
					{
						out_error = "maximum collision layer limit reached";
						return false;
					}

					u64 used_slots = 0;

					for (size_t i = 0; i < physics.collision_layer_count; ++i)
						used_slots |= (1ull << physics.collision_layers[i].slot);

					u8 free_slot = 0;

					while (free_slot < PHYSICS_COLLISION_LAYER_MAX && (used_slots & (1ull << free_slot)) != 0)
						++free_slot;

					if (free_slot >= PHYSICS_COLLISION_LAYER_MAX)
					{
						out_error = "no free collision layer slot available";
						return false;
					}

					physics_collision_layer_definition_t& layer = physics.collision_layers[physics.collision_layer_count];
					layer										= {};
					layer.slot									= free_slot;
					layer.identifier							= physics.next_collision_layer_identifier++;
					std::snprintf(layer.name, sizeof(layer.name), "%s", layer_name.c_str());

					if (has_custom_collides)
					{
						u64 mask = 0;

						for (const nlohmann::json& target : custom_collides_list)
						{
							if (target.is_string() && to_lower_copy(target.get<std::string>()) == to_lower_copy(layer_name))
							{
								mask |= (1ull << free_slot);
								continue;
							}

							const i32 idx = find_collision_layer_index(physics, target);

							if (idx >= 0)
								mask |= (1ull << physics.collision_layers[idx].slot);
						}

						layer.collides_with = mask;
					}
					else
						layer.collides_with = used_slots | (1ull << free_slot);

					const u64 new_bit = (1ull << free_slot);

					for (size_t i = 0; i < physics.collision_layer_count; ++i)
					{
						const u64 other_bit = (1ull << physics.collision_layers[i].slot);

						if ((layer.collides_with & other_bit) != 0)
							physics.collision_layers[i].collides_with |= new_bit;
						else
							physics.collision_layers[i].collides_with &= ~new_bit;
					}

					++physics.collision_layer_count;
				}
			}

			if (params.contains("rename_collision_layer") && params["rename_collision_layer"].is_object())
			{
				const nlohmann::json& ren	   = params["rename_collision_layer"];
				const nlohmann::json  selector = ren.contains("slot") ? ren["slot"] : (ren.contains("from") ? ren["from"] : nlohmann::json(nullptr));
				const string_t		  new_name = ren.contains("to") && ren["to"].is_string() ? ren["to"].get<std::string>() : ren.value<std::string>("name", "");
				const i32			  idx	   = find_collision_layer_index(physics, selector);

				if (idx < 0 || new_name.empty())
				{
					out_error = "rename_collision_layer requires valid 'slot' or 'from', and non-empty 'name' or 'to'";
					return false;
				}

				std::snprintf(physics.collision_layers[idx].name, sizeof(physics.collision_layers[idx].name), "%s", new_name.c_str());
			}

			if (params.contains("remove_collision_layer"))
			{
				const i32 idx = find_collision_layer_index(physics, params["remove_collision_layer"]);

				if (idx < 0)
				{
					out_error = "collision layer not found for remove_collision_layer";
					return false;
				}

				if (physics.collision_layers[idx].slot == 0)
				{
					out_error = "cannot remove default collision layer (slot 0)";
					return false;
				}

				const u64 removed_bit = (1ull << physics.collision_layers[idx].slot);

				for (size_t i = static_cast<size_t>(idx); i + 1 < physics.collision_layer_count; ++i)
					physics.collision_layers[i] = physics.collision_layers[i + 1];

				--physics.collision_layer_count;
				physics.collision_layers[physics.collision_layer_count] = {};

				for (size_t i = 0; i < physics.collision_layer_count; ++i)
					physics.collision_layers[i].collides_with &= ~removed_bit;
			}

			if (params.contains("set_collision_matrix") && params["set_collision_matrix"].is_array())
			{
				for (const nlohmann::json& rule : params["set_collision_matrix"])
				{
					if (!rule.is_object() || !rule.contains("layer_a") || !rule.contains("layer_b") || !rule.contains("collides") || !rule["collides"].is_boolean())
					{
						out_error = "each entry in 'set_collision_matrix' requires {layer_a, layer_b, collides}";
						return false;
					}

					const i32 idx_a = find_collision_layer_index(physics, rule["layer_a"]);
					const i32 idx_b = find_collision_layer_index(physics, rule["layer_b"]);

					if (idx_a < 0 || idx_b < 0)
					{
						out_error = "unknown collision layer in 'set_collision_matrix'";
						return false;
					}

					const u64  bit_a	= (1ull << physics.collision_layers[idx_a].slot);
					const u64  bit_b	= (1ull << physics.collision_layers[idx_b].slot);
					const bool collides = rule["collides"].get<bool>();

					if (collides)
					{
						physics.collision_layers[idx_a].collides_with |= bit_b;
						physics.collision_layers[idx_b].collides_with |= bit_a;
					}
					else
					{
						physics.collision_layers[idx_a].collides_with &= ~bit_b;
						physics.collision_layers[idx_b].collides_with &= ~bit_a;
					}
				}
			}

			post.project.normalize(&previous.project);

			if (!editor_command_project_settings_t::edit(previous, post))
			{
				out_error = "failed to apply and save project settings";
				return false;
			}

			const editor_command_project_settings_data_t saved = editor_command_project_settings_t::read();
			out_result										   = serialize_project_settings_response(saved.project.project_settings);
			return true;
		}
	}

	bool editor_mcp_dispatch_asset_method(const string_t& method, const nlohmann::json& params, bool& out_ok, nlohmann::json& out_result, string_t& out_error)
	{
		if (method == "project_settings_get")
		{
			out_ok = handle_project_settings_get(out_result, out_error);
			return true;
		}

		if (method == "project_settings_set")
		{
			out_ok = handle_project_settings_set(params, out_result, out_error);
			return true;
		}
		if (method == "asset_list")
		{
			out_ok = handle_asset_list(params, out_result, out_error);
			return true;
		}

		if (method == "asset_get")
		{
			out_ok = handle_asset_get(params, out_result, out_error);
			return true;
		}

		if (method == "asset_create")
		{
			out_ok = handle_asset_create(params, out_result, out_error);
			return true;
		}

		if (method == "asset_update")
		{
			out_ok = handle_asset_update(params, out_result, out_error);
			return true;
		}

		if (method == "asset_move")
		{
			out_ok = handle_asset_move(params, out_result, out_error);
			return true;
		}

		if (method == "asset_rename")
		{
			out_ok = handle_asset_rename(params, out_result, out_error);
			return true;
		}

		if (method == "asset_delete")
		{
			out_ok = handle_asset_delete(params, out_result, out_error);
			return true;
		}

		if (method == "asset_recook")
		{
			out_ok = handle_asset_recook(params, out_result, out_error);
			return true;
		}

		if (method == "ragdoll_create")
		{
			out_ok = handle_ragdoll_create(params, out_result, out_error);
			return true;
		}

		if (method == "sequencer_get")
		{
			out_ok = handle_sequencer_get(params, out_result, out_error);
			return true;
		}

		if (method == "sequencer_edit")
		{
			out_ok = handle_sequencer_edit(params, out_result, out_error);
			return true;
		}

		return false;
	}

	bool editor_mcp_start_asset_import(const nlohmann::json& params, vector_t<sid_t>& out_existing_guids, u32& out_timeout_ms, string_t& out_error)
	{
		editor_asset_manager_t&	 manager  = editor_asset_manager_t::get();
		editor_asset_importer_t& importer = manager.get_importer();

		if (importer.is_importing())
		{
			out_error = "another asset import is already in progress";
			return false;
		}

		vector_t<string_t> source_paths = {};

		if (params.contains("paths") && params["paths"].is_array())
		{
			for (const nlohmann::json& p : params["paths"])
			{
				if (p.is_string() && !p.get<std::string>().empty())
					source_paths.push_back(p.get<std::string>());
			}
		}
		else if (params.contains("path") && params["path"].is_string() && !params["path"].get<std::string>().empty())
			source_paths.push_back(params["path"].get<std::string>());

		if (source_paths.empty())
		{
			out_error = "asset_import requires 'path' or non-empty 'paths' array of source files on disk";
			return false;
		}

		for (const string_t& src : source_paths)
		{
			if (!file_system_t::exists(src.c_str()))
			{
				out_error = "source file does not exist: " + src;
				return false;
			}
		}

		string_t	folder_err	= {};
		const sid_t folder_guid = resolve_folder_guid(params, true, folder_err);

		if (!folder_err.empty())
		{
			out_error = folder_err;
			return false;
		}

		vector_t<editor_asset_import_option_entry_t> options = {};

		if (params.contains("options") && params["options"].is_object())
		{
			const string_t opt_json = params["options"].dump();

			for (const string_t& src : source_paths)
			{
				const string_t ext = file_system_t::get_file_extension(src);

				const editor_asset_import_descriptor_t* desc = manager.find_import_descriptor_by_extension(ext.c_str());

				if (desc != nullptr)
				{
					bool already_added = false;

					for (const editor_asset_import_option_entry_t& entry : options)
					{
						if (entry.import_descriptor_id == desc->id)
						{
							already_added = true;
							break;
						}
					}

					if (!already_added)
						options.push_back({.options_json = opt_json, .import_descriptor_id = desc->id});
				}
			}
		}

		out_existing_guids.resize(0);
		out_existing_guids.reserve(manager.get_assets().size());

		for (const auto& [guid, asset] : manager.get_assets())
		{
			(void)asset;
			out_existing_guids.push_back(guid);
		}

		out_timeout_ms = std::clamp<u32>(params.value<u32>("timeout_ms", EDITOR_MCP_IMPORT_DEFAULT_TIMEOUT_MS), EDITOR_MCP_IMPORT_MIN_TIMEOUT_MS, EDITOR_MCP_IMPORT_MAX_TIMEOUT_MS);

		if (!importer.enqueue_import(folder_guid, {.data = source_paths.data(), .size = source_paths.size()}, {.data = options.data(), .size = options.size()}))
		{
			out_error = "failed to enqueue asset import (check file extensions are supported)";
			return false;
		}

		return true;
	}

	nlohmann::json editor_mcp_finish_asset_import(const vector_t<sid_t>& existing_guids, bool timed_out)
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		std::unordered_set<sid_t>	  before(existing_guids.begin(), existing_guids.end());

		nlohmann::json imported = nlohmann::json::array();

		for (const auto& [guid, asset] : manager.get_assets())
		{
			if (before.find(guid) == before.end())
				imported.push_back(serialize_asset_summary(asset));
		}

		nlohmann::json result = nlohmann::json::object();
		result["timed_out"]	  = timed_out;
		result["success"]	  = !timed_out;
		result["count"]		  = imported.size();
		result["assets"]	  = imported;
		return result;
	}

	bool editor_mcp_start_project_cook(const nlohmann::json& params, u32& out_timeout_ms, string_t& out_error)
	{
		editor_project_cooker_t& cooker = editor_project_cooker_t::get();

		if (!cooker.is_idle())
		{
			out_error = "a project cook is already in progress";
			return false;
		}

		const editor_plugin_manager_t& plugin = editor_plugin_manager_t::get();

		if (!plugin.is_loaded() || !plugin.is_idle())
		{
			out_error = "C++ game plugin must be loaded and idle before cooking";
			return false;
		}

		editor_world_controller_t& worlds = editor_world_controller_t::get();

		if (worlds.get_play_session().is_playing() || worlds.get_play_session().is_play_requested())
		{
			out_error = "stop play mode before cooking the project";
			return false;
		}

		editor_project_cook_options_t options = editor_settings_t::get().project_cook;

		if (params.contains("main_world_guid") || params.contains("main_world_path"))
		{
			const sid_t mw = resolve_asset_guid(params, "main_world_guid", "main_world_path", "world"_hs, out_error);

			if (mw == NULL_SID)
				return false;

			options.main_world = mw;
		}
		else if (options.main_world == NULL_RESOURCE_HANDLE)
		{
			const sid_t active_world = worlds.get_main_world_asset_guid();

			if (active_world != NULL_SID)
				options.main_world = active_world;
		}

		if (options.main_world == NULL_RESOURCE_HANDLE)
		{
			out_error = "project_cook requires 'main_world_guid' or 'main_world_path' (or an open saved world)";
			return false;
		}

		if (params.contains("worlds") && params["worlds"].is_array())
		{
			options.worlds.resize(0);

			for (const nlohmann::json& w : params["worlds"])
			{
				if (w.is_number_unsigned())
					options.worlds.push_back(w.get<resource_handle_t>());
				else if (w.is_string())
				{
					nlohmann::json lookup = {{"path", w.get<std::string>()}};
					const sid_t	   wg	  = resolve_asset_guid(lookup, "guid", "path", "world"_hs, out_error);

					if (wg == NULL_SID)
						return false;

					options.worlds.push_back(wg);
				}
			}
		}

		bool main_in_worlds = false;

		for (resource_handle_t w : options.worlds)
		{
			if (w == options.main_world)
			{
				main_in_worlds = true;
				break;
			}
		}

		if (!main_in_worlds)
			options.worlds.push_back(options.main_world);

		if (params.contains("extra_resources") && params["extra_resources"].is_array())
		{
			options.extra_resources.resize(0);

			for (const nlohmann::json& r : params["extra_resources"])
			{
				if (r.is_number_unsigned())
					options.extra_resources.push_back(r.get<resource_handle_t>());
			}
		}

		if (params.contains("resolution") && params["resolution"].is_array() && params["resolution"].size() == 2)
		{
			options.resolution.x = params["resolution"][0].get<u16>();
			options.resolution.y = params["resolution"][1].get<u16>();
		}

		if (params.contains("is_borderless") && params["is_borderless"].is_boolean())
			options.is_borderless = params["is_borderless"].get<bool>();

		if (params.contains("is_fullscreen") && params["is_fullscreen"].is_boolean())
			options.is_fullscreen = params["is_fullscreen"].get<bool>();

		if (!worlds.get_main_world_handle().is_null() && worlds.get_main_world_asset_guid() != NULL_SID && worlds.is_main_world_dirty())
		{
			if (!worlds.save_main_world())
			{
				out_error = "failed to save main world before cooking";
				return false;
			}
		}

		out_timeout_ms = std::clamp<u32>(params.value<u32>("timeout_ms", EDITOR_MCP_COOK_DEFAULT_TIMEOUT_MS), EDITOR_MCP_COOK_MIN_TIMEOUT_MS, EDITOR_MCP_COOK_MAX_TIMEOUT_MS);

		cooker.set_suppress_error_modal(true);
		cooker.cook_project(options);

		if (cooker.is_idle())
		{
			cooker.set_suppress_error_modal(false);
			out_error = !cooker.get_last_failure_reason().empty() ? cooker.get_last_failure_reason() : "project_cook did not start";
			return false;
		}

		return true;
	}

	nlohmann::json editor_mcp_finish_project_cook(bool timed_out)
	{
		editor_project_cooker_t& cooker = editor_project_cooker_t::get();
		cooker.set_suppress_error_modal(false);

		const string_t&					failure = cooker.get_last_failure_reason();
		const editor_project_runtime_t& rt		= editor_project_t::get()._runtime;
		const bool						ok		= !timed_out && failure.empty();

		nlohmann::json result		= nlohmann::json::object();
		result["timed_out"]			= timed_out;
		result["success"]			= ok;
		result["output_dir"]		= rt.cook_path;
		result["package_meta_path"] = cooker.get_last_target_path();
		result["executable_path"]	= rt.cook_path + rt.name + ".exe";
		result["failure_reason"]	= failure;
		return result;
	}
}
