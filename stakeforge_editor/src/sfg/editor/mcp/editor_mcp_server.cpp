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

#include "editor/mcp/editor_mcp_server.hpp"
#include "editor/mcp/editor_mcp_assets.hpp"
#include "editor/mcp/editor_mcp_blockout.hpp"
#include "editor/mcp/editor_mcp_scene.hpp"
#include "editor/mcp/editor_mcp_sequencer.hpp"
#include "editor/mcp/editor_mcp_widgets.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_play_session.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_project_cooker.hpp"
#include "editor/editor_renderer.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/plugin/editor_plugin_manager.hpp"
#include "editor/ui/panels/log/editor_log_store.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_render_context.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/gfx/backend/backend.hpp>
#include <sfg/core/gfx/common/commands.hpp>
#include <sfg/core/gfx/common/descriptions.hpp>
#include <sfg/core/gfx/common/texture_buffer.hpp>
#include <sfg/core/gfx/util/image_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/platform/time.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_snapshot_timing.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <random>

namespace sfg
{
#define EDITOR_MCP_PROTOCOL_VERSION		1
#define EDITOR_MCP_MAX_FRAME_BYTES		(16u * 1024u * 1024u)
#define EDITOR_MCP_PIPE_BUFFER_BYTES	(64u * 1024u)
#define EDITOR_MCP_MAX_BUILD_LOG_BYTES	(64u * 1024u)
#define EDITOR_MCP_DEFAULT_COMPILE_MS	120000u
#define EDITOR_MCP_DEFAULT_RELOAD_MS	60000u
#define EDITOR_MCP_MIN_ASYNC_TIMEOUT_MS 5000u
#define EDITOR_MCP_MAX_ASYNC_TIMEOUT_MS 600000u
#define EDITOR_MCP_DEFAULT_LOG_LIMIT	100u
#define EDITOR_MCP_DEFAULT_TYPE_LIMIT	200u
#define EDITOR_MCP_MAX_TYPE_LIMIT		2000u
#define EDITOR_MCP_MAX_STEP_COUNT		120u

	namespace
	{
		string_t to_lower_copy(const string_t& input)
		{
			string_t result = input;

			for (char& ch : result)
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

			return result;
		}

		bool contains_case_insensitive(const char* haystack, const string_t& needle_lower)
		{
			if (needle_lower.empty())
				return true;

			if (haystack == nullptr || haystack[0] == '\0')
				return false;

			const string_t hay_lower = to_lower_copy(haystack);
			return hay_lower.find(needle_lower) != string_t::npos;
		}

		string_t generate_random_hex_token()
		{
			std::random_device rd	   = {};
			const u64		   part_a  = (static_cast<u64>(rd()) << 32) | static_cast<u64>(rd());
			const u64		   part_b  = (static_cast<u64>(rd()) << 32) | static_cast<u64>(rd());
			char			   buf[33] = {};
			std::snprintf(buf, sizeof(buf), "%016llx%016llx", static_cast<unsigned long long>(part_a), static_cast<unsigned long long>(part_b));
			return buf;
		}

		string_t build_pipe_name(const string_t& project_file_path)
		{
			string_t canonical = file_system_t::get_absolute_path(project_file_path.c_str());
			file_system_t::fix_path(canonical);
			canonical = to_lower_copy(canonical);

			const sid_t hash	= TO_SID(canonical);
			char		buf[96] = {};
			std::snprintf(buf, sizeof(buf), "\\\\.\\pipe\\stakeforge_editor_%016llx", static_cast<unsigned long long>(hash));
			return buf;
		}

		const char* play_state_to_string(editor_play_state_e state)
		{
			switch (state)
			{
			case editor_play_state_e::not_playing:
				return "not_playing";
			case editor_play_state_e::playing_editor_controlled:
				return "playing_editor_controlled";
			case editor_play_state_e::playing_game_controlled:
				return "playing_game_controlled";
			}

			return "unknown";
		}

		const char* log_level_to_string(log_level_e level)
		{
			switch (level)
			{
			case log_level_e::info:
				return "info";
			case log_level_e::error:
				return "error";
			case log_level_e::trace:
				return "trace";
			case log_level_e::warning:
				return "warning";
			case log_level_e::progress:
				return "progress";
			}

			return "unknown";
		}

		const char* log_source_to_string(log_source_e source)
		{
			switch (source)
			{
			case log_source_e::engine:
				return "engine";
			case log_source_e::game:
				return "game";
			}

			return "unknown";
		}

		const char* value_type_to_string(reflected_value_type_e value_type)
		{
			switch (value_type)
			{
			case reflected_value_type_e::invalid:
				return "invalid";
			case reflected_value_type_e::f32:
				return "f32";
			case reflected_value_type_e::u64:
				return "u64";
			case reflected_value_type_e::i64:
				return "i64";
			case reflected_value_type_e::u32:
				return "u32";
			case reflected_value_type_e::i32:
				return "i32";
			case reflected_value_type_e::u16:
				return "u16";
			case reflected_value_type_e::i16:
				return "i16";
			case reflected_value_type_e::u8:
				return "u8";
			case reflected_value_type_e::i8:
				return "i8";
			case reflected_value_type_e::boolean:
				return "boolean";
			case reflected_value_type_e::string:
				return "string";
			case reflected_value_type_e::object:
				return "object";
			case reflected_value_type_e::container:
				return "container";
			case reflected_value_type_e::char_array:
				return "char_array";
			case reflected_value_type_e::bitmask:
				return "bitmask";
			}

			return "unknown";
		}

		const char* container_storage_to_string(reflected_container_storage_e storage)
		{
			switch (storage)
			{
			case reflected_container_storage_e::dynamic:
				return "dynamic";
			case reflected_container_storage_e::fixed_array:
				return "fixed_array";
			case reflected_container_storage_e::sized_array:
				return "sized_array";
			}

			return "unknown";
		}

		const char* owner_to_string(reflection_owner_e owner)
		{
			switch (owner)
			{
			case reflection_owner_e::engine:
				return "engine";
			case reflection_owner_e::game_plugin:
				return "game_plugin";
			}

			return "unknown";
		}

		const char* stage_state_to_string(plugin_stage_state_e state)
		{
			switch (state)
			{
			case plugin_stage_state_e::failed:
				return "failed";
			case plugin_stage_state_e::retry:
				return "retry";
			case plugin_stage_state_e::unchanged:
				return "unchanged";
			case plugin_stage_state_e::ready:
				return "ready";
			}

			return "unknown";
		}

		nlohmann::json type_flags_to_json(bitmask32_t flags)
		{
			nlohmann::json arr = nlohmann::json::array();

			if (flags.is_set(reflected_type_flag_component))
				arr.push_back("component");

			if (flags.is_set(reflected_type_flag_resource))
				arr.push_back("resource");

			if (flags.is_set(reflected_type_flag_no_ui))
				arr.push_back("no_ui");

			if (flags.is_set(reflected_type_flag_no_serialization))
				arr.push_back("no_serialization");

			if (flags.is_set(reflected_type_flag_enum))
				arr.push_back("enum");

			if (flags.is_set(reflected_type_flag_system_component))
				arr.push_back("system_component");

			if (flags.is_set(reflected_type_flag_tag_component))
				arr.push_back("tag_component");

			if (flags.is_set(reflected_type_flag_renderable))
				arr.push_back("renderable");

			return arr;
		}

		nlohmann::json field_flags_to_json(bitmask32_t flags)
		{
			nlohmann::json arr = nlohmann::json::array();

			if (flags.is_set(reflected_field_flag_no_ui))
				arr.push_back("no_ui");

			if (flags.is_set(reflected_field_flag_no_serialization))
				arr.push_back("no_serialization");

			if (flags.is_set(reflected_field_flag_clamped))
				arr.push_back("clamped");

			return arr;
		}

		string_t read_file_tail(const string_t& path, size_t max_bytes, bool& out_truncated)
		{
			out_truncated = false;

			if (!file_system_t::exists(path.c_str()))
				return {};

			const string_t contents = file_system_t::read_file_as_string(path.c_str());

			if (contents.size() <= max_bytes)
				return contents;

			out_truncated = true;
			return contents.substr(contents.size() - max_bytes);
		}

		string_t resolve_sdk_path()
		{
			const string_t assets_path = file_system_t::get_absolute_path("assets/");
			string_t	   sdk_path	   = assets_path + "stakeforge_sdk/";
			file_system_t::fix_path(sdk_path);
			return sdk_path;
		}

		string_t make_ok_response(const nlohmann::json& result)
		{
			const nlohmann::json envelope = {
				{"ok", true},
				{"result", result},
			};

			return envelope.dump();
		}

		string_t make_error_response(const char* message)
		{
			const nlohmann::json envelope = {
				{"ok", false},
				{"error", message != nullptr ? message : "unknown error"},
			};

			return envelope.dump();
		}

		nlohmann::json build_play_status_json()
		{
			const editor_world_controller_t& worlds		= editor_world_controller_t::get();
			const editor_play_session_t&	 session	= worlds.get_play_session();
			nlohmann::json					 play_state = nlohmann::json::object();

			play_state["state"]			  = play_state_to_string(session.get_state());
			play_state["requested_state"] = play_state_to_string(session.get_requested_state());
			play_state["is_playing"]	  = session.is_playing();
			play_state["is_paused"]		  = session.is_paused();
			play_state["edit_mode"]		  = session.is_edit_mode_enabled();
			return play_state;
		}

		nlohmann::json handle_ping()
		{
			const editor_project_t& proj   = editor_project_t::get();
			nlohmann::json			result = nlohmann::json::object();

			result["pong"]		   = true;
			result["pid"]		   = static_cast<u32>(GetCurrentProcessId());
			result["project_name"] = proj._runtime.name;
			result["tick_count"]   = editor_app_t::get().get_tick_count();
			return result;
		}

		nlohmann::json handle_project_info()
		{
			const editor_project_t&			 proj		= editor_project_t::get();
			const editor_world_controller_t& worlds		= editor_world_controller_t::get();
			const editor_plugin_manager_t&	 plugin		= editor_plugin_manager_t::get();
			const reflection_registry_t&	 reflection = reflection_registry_t::get();

			string_t project_dir = file_system_t::get_directory_of_file(proj._runtime.path.c_str());
			project_dir			 = file_system_t::get_absolute_path(project_dir.c_str());
			file_system_t::fix_path(project_dir);

			const sid_t			  world_guid  = worlds.get_main_world_asset_guid();
			const editor_asset_t* world_asset = world_guid != NULL_SID ? editor_asset_manager_t::get().find_asset(world_guid) : nullptr;
			const char*			  world_path  = world_asset != nullptr ? world_asset->runtime.relative_path.c_str() : "";

			nlohmann::json main_world	= nlohmann::json::object();
			main_world["name"]			= worlds.get_main_world_name();
			main_world["asset_guid"]	= world_guid;
			main_world["relative_path"] = world_path;
			main_world["dirty"]			= worlds.is_main_world_dirty();

			nlohmann::json plugin_json = nlohmann::json::object();
			plugin_json["loaded"]	   = plugin.is_loaded();
			plugin_json["idle"]		   = plugin.is_idle();
			plugin_json["state"]	   = plugin.get_state_name();
			plugin_json["has_error"]   = plugin.has_error();
			plugin_json["type_count"]  = reflection.get_game_plugin_types().size();

			nlohmann::json result			   = nlohmann::json::object();
			result["editor_running"]		   = true;
			result["pid"]					   = static_cast<u32>(GetCurrentProcessId());
			result["build_id"]				   = SFG_BUILD;
			result["configuration"]			   = SFG_CONFIGURATION;
			result["project_name"]			   = proj._runtime.name;
			result["project_file"]			   = proj._runtime.path;
			result["project_dir"]			   = project_dir;
			result["assets_path"]			   = proj._runtime.assets_path;
			result["game_assets_path"]		   = proj._runtime.game_assets_path;
			result["intermediate_path"]		   = proj._runtime.intermediate_path;
			result["plugin_source_path"]	   = proj._runtime.plugin_source_path;
			result["plugin_intermediate_path"] = proj._runtime.plugin_intermediate_path;
			result["plugin_library_path"]	   = proj._runtime.plugin_library_path;
			result["cook_path"]				   = proj._runtime.cook_path;
			result["sdk_path"]				   = resolve_sdk_path();
			result["main_world"]			   = main_world;
			result["play_session"]			   = build_play_status_json();
			result["plugin"]				   = plugin_json;
			return result;
		}

		nlohmann::json serialize_type_summary(const reflected_type_t& type)
		{
			nlohmann::json entry  = nlohmann::json::object();
			entry["name"]		  = type.name != nullptr ? type.name : "";
			entry["display_name"] = type.display_name != nullptr ? type.display_name : "";
			entry["category"]	  = type.category != nullptr ? type.category : "";
			entry["type_id"]	  = type.type_id;
			entry["owner"]		  = owner_to_string(type.owner);
			entry["size"]		  = type.size;
			entry["alignment"]	  = type.alignment;
			entry["field_count"]  = type.fields.end >= type.fields.start ? (type.fields.end - type.fields.start) : 0u;
			entry["flags"]		  = type_flags_to_json(type.flags);
			return entry;
		}

		nlohmann::json handle_reflection_list_types(const nlohmann::json& params)
		{
			const reflection_registry_t& registry		 = reflection_registry_t::get();
			const string_t				 owner_filter	 = to_lower_copy(params.value<std::string>("owner", "all"));
			const string_t				 text_filter	 = to_lower_copy(params.value<std::string>("filter", ""));
			const bool					 components_only = params.value<bool>("components_only", false);
			const bool					 resources_only	 = params.value<bool>("resources_only", false);
			const bool					 enums_only		 = params.value<bool>("enums_only", false);
			const u32					 limit			 = std::clamp<u32>(params.value<u32>("limit", EDITOR_MCP_DEFAULT_TYPE_LIMIT), 1u, EDITOR_MCP_MAX_TYPE_LIMIT);
			const u32					 offset			 = params.value<u32>("offset", 0u);

			const bool include_engine = owner_filter == "all" || owner_filter == "engine";
			const bool include_plugin = owner_filter == "all" || owner_filter == "game_plugin" || owner_filter == "plugin";

			u32			   total_matches = 0;
			nlohmann::json types_json	 = nlohmann::json::array();

			const auto visit_list = [&](const vector_t<reflected_type_t>& list) {
				for (const reflected_type_t& type : list)
				{
					if (components_only && !type.flags.is_set(reflected_type_flag_component))
						continue;

					if (resources_only && !type.flags.is_set(reflected_type_flag_resource))
						continue;

					if (enums_only && !type.flags.is_set(reflected_type_flag_enum))
						continue;

					if (!text_filter.empty())
					{
						const bool matched = contains_case_insensitive(type.name, text_filter) || contains_case_insensitive(type.display_name, text_filter) || contains_case_insensitive(type.category, text_filter);

						if (!matched)
							continue;
					}

					if (total_matches >= offset && types_json.size() < limit)
						types_json.push_back(serialize_type_summary(type));

					++total_matches;
				}
			};

			if (include_engine)
				visit_list(registry.get_types());

			if (include_plugin)
				visit_list(registry.get_game_plugin_types());

			nlohmann::json result = nlohmann::json::object();
			result["total"]		  = total_matches;
			result["offset"]	  = offset;
			result["returned"]	  = types_json.size();
			result["types"]		  = types_json;
			return result;
		}

		bool handle_reflection_get_type(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const reflection_registry_t& registry  = reflection_registry_t::get();
			const reflected_type_t*		 found	   = nullptr;
			const sid_t					 type_id   = params.value<sid_t>("type_id", NULL_SID);
			const string_t				 type_name = params.value<std::string>("name", "");

			if (type_id != NULL_SID)
				found = registry.find_type(type_id);
			else if (!type_name.empty())
			{
				const auto search_list = [&](const vector_t<reflected_type_t>& list) -> const reflected_type_t* {
					for (const reflected_type_t& type : list)
					{
						if (type.name != nullptr && type_name == type.name)
							return &type;
					}

					return nullptr;
				};

				found = search_list(registry.get_game_plugin_types());

				if (found == nullptr)
					found = search_list(registry.get_types());
			}
			else
			{
				out_error = "reflection_get_type requires either 'name' or 'type_id'";
				return false;
			}

			if (found == nullptr)
			{
				out_error = "reflected type not found";
				return false;
			}

			const bool	   is_enum	   = found->flags.is_set(reflected_type_flag_enum);
			nlohmann::json result	   = serialize_type_summary(*found);
			result["tooltip"]		   = found->tooltip != nullptr ? found->tooltip : "";
			nlohmann::json fields_json = nlohmann::json::array();

			for (u32 idx = found->fields.start; idx < found->fields.end; ++idx)
			{
				const reflected_field_t* field = registry.get_field(idx);

				if (field == nullptr)
					continue;

				nlohmann::json f	  = nlohmann::json::object();
				f["name"]			  = field->name != nullptr ? field->name : "";
				f["display_name"]	  = field->display_name != nullptr ? field->display_name : "";
				f["tooltip"]		  = field->tooltip != nullptr ? field->tooltip : "";
				f["value_type"]		  = value_type_to_string(field->value_type);
				f["field_identifier"] = field->field_identifier;
				f["sub_type_id"]	  = field->sub_type_id;
				f["filter_type_id"]	  = field->filter_type_id;
				f["offset"]			  = field->offset;
				f["size"]			  = field->size;
				f["flags"]			  = field_flags_to_json(field->flags);

				if (is_enum)
					f["enum_value"] = field->offset;

				if (field->sub_type_id != NULL_SID)
				{
					const reflected_type_t* sub_type = registry.find_type(field->sub_type_id);

					if (sub_type != nullptr && sub_type->name != nullptr)
						f["sub_type_name"] = sub_type->name;
				}

				if (field->flags.is_set(reflected_field_flag_clamped))
				{
					f["min_clamp"]		   = field->min_clamp;
					f["max_clamp"]		   = field->max_clamp;
					f["clamp_granularity"] = field->clamp_granularity;
				}

				if (field->value_type == reflected_value_type_e::container)
				{
					nlohmann::json container		 = nlohmann::json::object();
					container["element_value_type"]	 = value_type_to_string(field->container_ops.element_value_type);
					container["element_sub_type_id"] = field->container_ops.element_sub_type_id;
					container["element_value_size"]	 = field->container_ops.element_value_size;
					container["storage"]			 = container_storage_to_string(field->container_ops.storage);
					container["capacity"]			 = field->container_ops.capacity;

					if (field->container_ops.element_sub_type_id != NULL_SID)
					{
						const reflected_type_t* elem_type = registry.find_type(field->container_ops.element_sub_type_id);

						if (elem_type != nullptr && elem_type->name != nullptr)
							container["element_sub_type_name"] = elem_type->name;
					}

					f["container"] = container;
				}

				fields_json.push_back(f);
			}

			result["fields"] = fields_json;
			out_result		 = result;
			return true;
		}

		nlohmann::json handle_logs_read(const nlohmann::json& params)
		{
			editor_log_store_t& store = editor_log_store_t::get();
			store.drain();

			const u64	   since_sequence = params.value<u64>("since_sequence", 0);
			const string_t level_filter	  = to_lower_copy(params.value<std::string>("level", "all"));
			const string_t source_filter  = to_lower_copy(params.value<std::string>("source", "all"));
			const string_t text_filter	  = to_lower_copy(params.value<std::string>("contains", ""));
			const u32	   limit		  = std::clamp<u32>(params.value<u32>("limit", EDITOR_MCP_DEFAULT_LOG_LIMIT), 1u, editor_log_store_t::RECORD_CAPACITY);
			const bool	   clear_after	  = params.value<bool>("clear", false);

			const u32			count		= store.get_record_count();
			frame_vector_t<u32> matched_idx = {};
			matched_idx.reserve(count);

			u64 last_sequence = 0;

			for (u32 i = 0; i < count; ++i)
			{
				const editor_log_record_t& rec = store.get_record(i);

				if (rec.sequence > last_sequence)
					last_sequence = rec.sequence;

				if (rec.sequence <= since_sequence)
					continue;

				const char* level_str  = log_level_to_string(rec.level);
				const char* source_str = log_source_to_string(rec.source);

				if (level_filter != "all" && level_filter != level_str)
					continue;

				if (source_filter != "all" && source_filter != source_str)
					continue;

				if (!text_filter.empty())
				{
					const char*	   raw_text = store.get_text(rec);
					const string_t msg		= raw_text != nullptr ? string_t(raw_text, rec.text_size) : string_t{};

					if (!contains_case_insensitive(msg.c_str(), text_filter))
						continue;
				}

				matched_idx.push_back(i);
			}

			const size_t   start_pos	= matched_idx.size() > limit ? matched_idx.size() - limit : 0;
			nlohmann::json records_json = nlohmann::json::array();

			for (size_t i = start_pos; i < matched_idx.size(); ++i)
			{
				const editor_log_record_t& rec		= store.get_record(matched_idx[i]);
				const char*				   raw_text = store.get_text(rec);
				const string_t			   message	= raw_text != nullptr ? string_t(raw_text, rec.text_size) : string_t{};

				nlohmann::json item	 = nlohmann::json::object();
				item["sequence"]	 = rec.sequence;
				item["timestamp_us"] = rec.timestamp;
				item["level"]		 = log_level_to_string(rec.level);
				item["source"]		 = log_source_to_string(rec.source);
				item["truncated"]	 = rec.truncated;
				item["message"]		 = message;
				records_json.push_back(item);
			}

			nlohmann::json result	  = nlohmann::json::object();
			result["revision"]		  = store.get_revision();
			result["total_in_buffer"] = count;
			result["dropped_count"]	  = store.get_dropped_count();
			result["truncated_count"] = store.get_truncated_count();
			result["last_sequence"]	  = last_sequence;
			result["records"]		  = records_json;

			if (clear_after)
				store.clear();

			return result;
		}

		bool handle_play_control(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_controller_t& worlds  = editor_world_controller_t::get();
			editor_play_session_t&	   session = worlds.get_play_session();
			const string_t			   action  = to_lower_copy(params.value<std::string>("action", "status"));

			if (action == "status")
			{
				out_result = build_play_status_json();
				return true;
			}

			if (worlds.get_main_world_handle().is_null())
			{
				out_error = "no main world is currently loaded";
				return false;
			}

			if (action == "start")
			{
				if (params.contains("edit_mode") && params["edit_mode"].is_boolean())
					session.set_edit_mode(params["edit_mode"].get<bool>());

				session.request_play(true);
				session.apply_requests();
				out_result = build_play_status_json();
				return true;
			}

			if (action == "stop")
			{
				session.request_play(false);
				session.apply_requests();
				out_result = build_play_status_json();
				return true;
			}

			if (action == "set_edit_mode")
			{
				if (!params.contains("edit_mode") || !params["edit_mode"].is_boolean())
				{
					out_error = "set_edit_mode requires boolean parameter 'edit_mode'";
					return false;
				}

				session.set_edit_mode(params["edit_mode"].get<bool>());

				if (session.is_playing())
					session.apply_requests();

				out_result = build_play_status_json();
				return true;
			}

			if (action == "pause")
			{
				if (!session.is_playing())
				{
					out_error = "cannot pause because play session is not active";
					return false;
				}

				session.request_pause(true);
				session.apply_requests();
				out_result = build_play_status_json();
				return true;
			}

			if (action == "resume")
			{
				if (!session.is_playing())
				{
					out_error = "cannot resume because play session is not active";
					return false;
				}

				session.request_pause(false);
				session.apply_requests();
				out_result = build_play_status_json();
				return true;
			}

			if (action == "step")
			{
				if (!session.is_playing())
				{
					out_error = "cannot step because play session is not active";
					return false;
				}

				if (!session.is_paused())
				{
					session.request_pause(true);
					session.apply_requests();
				}

				const u32				  steps		 = std::clamp<u32>(params.value<u32>("steps", 1u), 1u, EDITOR_MCP_MAX_STEP_COUNT);
				const project_settings_t& settings	 = engine_runtime_t::get().get_project_settings();
				const f32				  default_dt = settings.world_tick_rate > 0 ? (1.0f / static_cast<f32>(settings.world_tick_rate)) : (1.0f / 60.0f);
				const f32				  dt_seconds = std::clamp<f32>(params.value<f32>("dt_seconds", default_dt), 0.0001f, 0.25f);

				for (u32 i = 0; i < steps; ++i)
				{
					session.request_step();
					session.step(dt_seconds);
				}

				editor_world_t* editor_world = worlds.get_editor_world(worlds.get_main_world_handle());

				if (editor_world != nullptr)
				{
					editor_world->get_world().update();
					editor_world->produce_snapshot({});
				}

				out_result				 = build_play_status_json();
				out_result["steps_run"]	 = steps;
				out_result["dt_seconds"] = dt_seconds;
				return true;
			}

			out_error = "unknown play_control action (expected: status, start, stop, pause, resume, step, set_edit_mode)";
			return false;
		}

		bool handle_viewport_capture(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_app_t&				app		  = editor_app_t::get();
			editor_world_controller_t&	worlds	  = app.get_world_controller();
			const editor_world_handle_t world_hdl = worlds.get_main_world_handle();

			if (world_hdl.is_null())
			{
				out_error = "no main world is currently loaded";
				return false;
			}

			// stop render thread so we can safely read back the last rendered world texture
			app.stop_render();

			editor_world_t* editor_world = worlds.get_editor_world(world_hdl);

			if (editor_world == nullptr)
			{
				out_error = "main editor world is unavailable";
				return false;
			}

			const editor_world_render_context_t& render_ctx	 = editor_world->get_render_context();
			const vec2u16_t						 size		 = render_ctx.get_size();
			const u8							 frame_index = app.get_renderer().get_last_rendered_frame_index();
			const gfx_handle_t					 src_texture = render_ctx.get_world_texture(frame_index);

			if (size.x == 0 || size.y == 0 || src_texture.is_null())
			{
				out_error = "viewport render target is not initialized";
				return false;
			}

			gfx_backend_t& backend	 = gfx_backend_t::get();
			const u32	   bpp		 = 4;
			const u32	   row_bytes = static_cast<u32>(size.x) * bpp;
			const u32	   row_pitch = gfx_backend_t::align_texture_size_pitch(row_bytes);
			const u32	   buf_size	 = row_pitch * static_cast<u32>(size.y);

			resource_desc_t readback_desc = {};
			readback_desc.size			  = buf_size;
			readback_desc.flags			  = resource_flags_e::rf_readback;
			readback_desc.set_name("editor_mcp_viewport_readback");

			const gfx_handle_t readback = backend.create_resource(readback_desc);

			if (readback.is_null())
			{
				out_error = "failed to create GPU readback buffer";
				return false;
			}

			const gfx_handle_t cmd = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "editor_mcp_viewport_capture",
			});

			const gfx_handle_t sem = backend.create_semaphore();

			if (cmd.is_null() || sem.is_null())
			{
				if (!cmd.is_null())
					backend.destroy_command_buffer(cmd);

				if (!sem.is_null())
					backend.destroy_semaphore(sem);

				backend.destroy_resource(readback);
				out_error = "failed to create GPU capture command buffer or semaphore";
				return false;
			}

			// copy world texture into readback buffer and restore its tracked state
			const gfx_handle_t queue_gfx	 = backend.get_queue_gfx();
			const u32		   tracked_state = backend.get_texture_state(src_texture);
			backend.reset_command_buffer(cmd);

			const barrier_t to_copy = {
				.from_states = tracked_state,
				.to_states	 = resource_state_copy_source,
				.texture	 = src_texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			};

			backend.cmd_barrier(cmd, {.barriers = &to_copy, .barrier_count = 1});

			backend.cmd_copy_texture_to_buffer(cmd,
											   {
												   .dest_buffer = readback,
												   .src_texture = src_texture,
												   .size		= vec2u_t(size.x, size.y),
												   .bpp			= static_cast<u8>(bpp),
											   });

			const barrier_t to_prev = {
				.from_states = resource_state_copy_source,
				.to_states	 = tracked_state,
				.texture	 = src_texture,
				.flags		 = barrier_flags_e::baf_is_texture,
			};

			backend.cmd_barrier(cmd, {.barriers = &to_prev, .barrier_count = 1});
			backend.close_command_buffer(cmd);
			backend.submit_commands(queue_gfx, &cmd, 1);

			u64 sem_value = 1;
			backend.queue_signal(queue_gfx, &sem, &sem_value, 1);
			backend.wait_semaphore(sem, sem_value);

			u8* mapped = nullptr;
			backend.map_resource(readback, mapped);

			vector_t<u8> pixels = {};
			pixels.resize(static_cast<size_t>(row_bytes) * static_cast<size_t>(size.y));

			for (u32 y = 0; y < size.y; ++y)
			{
				const u8* src_row = mapped + static_cast<size_t>(row_pitch) * y;
				u8*		  dst_row = pixels.data() + static_cast<size_t>(row_bytes) * y;
				SFG_MEMCPY(dst_row, src_row, row_bytes);
			}

			backend.unmap_resource(readback);
			backend.destroy_semaphore(sem);
			backend.destroy_command_buffer(cmd);
			backend.destroy_resource(readback);

			// encode PNG and save to disk
			texture_buffer_t tex_buf = {};
			tex_buf.pixels			 = pixels.data();
			tex_buf.data_size		 = static_cast<u32>(pixels.size());
			tex_buf.row_pitch		 = row_bytes;
			tex_buf.size			 = size;
			tex_buf.bpp				 = static_cast<u8>(bpp);

			ostream_t  png_stream = {};
			const bool encoded	  = image_util_t::write_png(tex_buf, 4, png_stream);

			if (!encoded || png_stream.get_size() == 0)
			{
				out_error = "failed to encode viewport capture as PNG";
				return false;
			}

			const editor_project_t& proj		 = editor_project_t::get();
			const string_t			captures_dir = proj._runtime.intermediate_path + "Agent/captures/";
			string_t				output_path	 = params.value<std::string>("output_path", "");

			if (output_path.empty())
			{
				char filename[64] = {};
				std::snprintf(filename, sizeof(filename), "viewport_%lld.png", static_cast<long long>(time_t::get_cpu_microseconds()));
				output_path = captures_dir + filename;
			}
			else
			{
				file_system_t::fix_path(output_path);
				const bool is_abs = output_path.size() >= 2 && (output_path[1] == ':' || output_path[0] == '/');

				if (!is_abs)
					output_path = captures_dir + output_path;
			}

			string_t abs_output = file_system_t::get_absolute_path(output_path.c_str());
			file_system_t::fix_path(abs_output);

			const string_t parent_dir = file_system_t::get_directory_of_file(abs_output.c_str());

			if (!parent_dir.empty() && !file_system_t::exists(parent_dir.c_str()))
				file_system_t::create_directory(parent_dir.c_str());

			if (!serializer_t::save_to_file_atomic(abs_output.c_str(), png_stream))
			{
				out_error = "failed to write viewport capture PNG to disk";
				return false;
			}

			out_result			 = nlohmann::json::object();
			out_result["path"]	 = abs_output;
			out_result["width"]	 = size.x;
			out_result["height"] = size.y;
			out_result["bytes"]	 = png_stream.get_size();
			return true;
		}
	}

	bool editor_mcp_server_t::init()
	{
		if (_running.load(std::memory_order_acquire))
			return true;

		const editor_project_t& proj = editor_project_t::get();

		if (proj._runtime.intermediate_path.empty() || proj._runtime.path.empty())
			return false;

		_pipe_name		= build_pipe_name(proj._runtime.path);
		_discovery_path = proj._runtime.intermediate_path + "editor_mcp.json";
		_token			= generate_random_hex_token();
		_stopping.store(false, std::memory_order_release);
		_request_count.store(0, std::memory_order_release);
		_last_request_us.store(0, std::memory_order_release);
		_async_operation   = async_operation_e::none;
		_async_deadline_us = 0;
		_async_seen_busy   = false;
		_import_before_guids.resize(0);
		_pending = {};

		HANDLE stop_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);

		if (stop_event == nullptr)
		{
			SFG_ERR("failed to create MCP stop event");
			return false;
		}

		_stop_event = stop_event;

		if (!write_discovery_file())
		{
			CloseHandle(stop_event);
			_stop_event = nullptr;
			return false;
		}

		_running.store(true, std::memory_order_release);
		_thread = std::thread(&editor_mcp_server_t::server_thread_main, this);
		SFG_INFO("MCP server listening on {0}", _pipe_name.c_str());
		return true;
	}

	void editor_mcp_server_t::uninit()
	{
		if (!_running.load(std::memory_order_acquire) && _stop_event == nullptr)
			return;

		_stopping.store(true, std::memory_order_release);

		if (_stop_event != nullptr)
			SetEvent(static_cast<HANDLE>(_stop_event));

		{
			LOCK_GUARD(_mutex);

			if (_pending.active && !_pending.completed)
			{
				_pending.response_json = make_error_response("editor is shutting down");
				_pending.completed	   = true;
			}
		}

		_reply_cv.notify_all();

		if (_thread.joinable())
			_thread.join();

		remove_discovery_file();

		if (_stop_event != nullptr)
		{
			CloseHandle(static_cast<HANDLE>(_stop_event));
			_stop_event = nullptr;
		}

		_running.store(false, std::memory_order_release);
		_request_count.store(0, std::memory_order_release);
		_last_request_us.store(0, std::memory_order_release);
		_async_operation   = async_operation_e::none;
		_async_deadline_us = 0;
		_async_seen_busy   = false;
		_import_before_guids.resize(0);
		_pending = {};
		_pipe_name.resize(0);
		_discovery_path.resize(0);
		_token.resize(0);
	}

	void editor_mcp_server_t::tick()
	{
		if (!_running.load(std::memory_order_acquire))
			return;

		if (_async_operation != async_operation_e::none)
		{
			poll_async_operation();
			return;
		}

		string_t request_json = {};
		bool	 has_request  = false;

		{
			LOCK_GUARD(_mutex);

			if (_pending.active && !_pending.completed)
			{
				request_json = _pending.request_json;
				has_request	 = true;
			}
		}

		if (has_request)
			dispatch_request(request_json);
	}

	bool editor_mcp_server_t::write_discovery_file()
	{
		const editor_project_t& proj		= editor_project_t::get();
		string_t				project_dir = file_system_t::get_directory_of_file(proj._runtime.path.c_str());
		project_dir							= file_system_t::get_absolute_path(project_dir.c_str());
		file_system_t::fix_path(project_dir);

		if (!file_system_t::exists(proj._runtime.intermediate_path.c_str()))
			file_system_t::create_directory(proj._runtime.intermediate_path.c_str());

		nlohmann::json doc		= nlohmann::json::object();
		doc["protocol_version"] = EDITOR_MCP_PROTOCOL_VERSION;
		doc["pid"]				= static_cast<u32>(GetCurrentProcessId());
		doc["pipe"]				= _pipe_name;
		doc["token"]			= _token;
		doc["project_path"]		= project_dir;
		doc["project_name"]		= proj._runtime.name;
		doc["sdk_path"]			= resolve_sdk_path();
		doc["build_id"]			= SFG_BUILD;
		doc["configuration"]	= SFG_CONFIGURATION;

		const string_t contents = doc.dump(4);

		if (!serializer_t::write_to_file(_discovery_path.c_str(), contents))
		{
			SFG_ERR("failed to write MCP discovery file at {0}", _discovery_path.c_str());
			return false;
		}

		return true;
	}

	void editor_mcp_server_t::remove_discovery_file()
	{
		if (!_discovery_path.empty() && file_system_t::exists(_discovery_path.c_str()))
			file_system_t::delete_file(_discovery_path.c_str());
	}

	void editor_mcp_server_t::server_thread_main()
	{
		while (!_stopping.load(std::memory_order_acquire))
		{
			const HANDLE pipe = CreateNamedPipeA(_pipe_name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, PIPE_UNLIMITED_INSTANCES, EDITOR_MCP_PIPE_BUFFER_BYTES, EDITOR_MCP_PIPE_BUFFER_BYTES, 0, nullptr);

			if (pipe == INVALID_HANDLE_VALUE)
			{
				Sleep(50);
				continue;
			}

			HANDLE io_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);

			if (io_event == nullptr)
			{
				CloseHandle(pipe);
				Sleep(50);
				continue;
			}

			OVERLAPPED overlapped = {};
			overlapped.hEvent	  = io_event;

			bool	   connected  = false;
			const BOOL connect_ok = ConnectNamedPipe(pipe, &overlapped);

			if (connect_ok != FALSE)
				connected = true;
			else
			{
				const DWORD err = GetLastError();

				if (err == ERROR_PIPE_CONNECTED)
					connected = true;
				else if (err == ERROR_IO_PENDING)
				{
					u32 dummy_bytes = 0;
					connected		= wait_overlapped(pipe, &overlapped, dummy_bytes);
				}
			}

			CloseHandle(io_event);

			if (connected && !_stopping.load(std::memory_order_acquire))
			{
				handle_pipe_client(pipe);
				FlushFileBuffers(pipe);
				DisconnectNamedPipe(pipe);
			}

			CloseHandle(pipe);
		}
	}

	bool editor_mcp_server_t::handle_pipe_client(void* pipe_handle)
	{
		while (!_stopping.load(std::memory_order_acquire))
		{
			string_t request_json = {};

			if (!read_frame(pipe_handle, request_json))
				return false;

			string_t response_json = {};

			{
				std::unique_lock<mutex_t> lock(_mutex);
				_pending.request_json = std::move(request_json);
				_pending.response_json.resize(0);
				_pending.active	   = true;
				_pending.completed = false;

				_reply_cv.wait(lock, [this]() { return _pending.completed || _stopping.load(std::memory_order_acquire); });

				response_json	   = std::move(_pending.response_json);
				_pending.active	   = false;
				_pending.completed = false;
			}

			if (_stopping.load(std::memory_order_acquire))
				return false;

			if (!write_frame(pipe_handle, response_json))
				return false;
		}

		return true;
	}

	bool editor_mcp_server_t::wait_overlapped(void* pipe_handle, void* overlapped_ptr, u32& out_bytes)
	{
		OVERLAPPED*	 overlapped = static_cast<OVERLAPPED*>(overlapped_ptr);
		const HANDLE handles[2] = {static_cast<HANDLE>(_stop_event), overlapped->hEvent};
		const DWORD	 wait_res	= WaitForMultipleObjects(2, handles, FALSE, INFINITE);

		if (wait_res != WAIT_OBJECT_0 + 1)
		{
			CancelIoEx(static_cast<HANDLE>(pipe_handle), overlapped);
			DWORD ignored = 0;
			GetOverlappedResult(static_cast<HANDLE>(pipe_handle), overlapped, &ignored, TRUE);
			return false;
		}

		DWORD transferred = 0;

		if (GetOverlappedResult(static_cast<HANDLE>(pipe_handle), overlapped, &transferred, FALSE) == FALSE)
			return false;

		out_bytes = static_cast<u32>(transferred);
		return true;
	}

	bool editor_mcp_server_t::read_frame(void* pipe_handle, string_t& out_payload)
	{
		const auto read_exact = [this, pipe_handle](void* dest, u32 total_bytes) -> bool {
			u8* dst		  = static_cast<u8*>(dest);
			u32 remaining = total_bytes;

			while (remaining > 0)
			{
				HANDLE io_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);

				if (io_event == nullptr)
					return false;

				OVERLAPPED overlapped = {};
				overlapped.hEvent	  = io_event;

				DWORD	   bytes_read = 0;
				const BOOL ok		  = ReadFile(static_cast<HANDLE>(pipe_handle), dst, remaining, &bytes_read, &overlapped);
				bool	   succeeded  = false;

				if (ok != FALSE)
					succeeded = true;
				else if (GetLastError() == ERROR_IO_PENDING)
				{
					u32 waited_bytes = 0;
					succeeded		 = wait_overlapped(pipe_handle, &overlapped, waited_bytes);
					bytes_read		 = waited_bytes;
				}

				CloseHandle(io_event);

				if (!succeeded || bytes_read == 0)
					return false;

				dst += bytes_read;
				remaining -= bytes_read;
			}

			return true;
		};

		u32 payload_size = 0;

		if (!read_exact(&payload_size, sizeof(u32)))
			return false;

		if (payload_size == 0 || payload_size > EDITOR_MCP_MAX_FRAME_BYTES)
			return false;

		out_payload.resize(payload_size);
		return read_exact(out_payload.data(), payload_size);
	}

	bool editor_mcp_server_t::write_frame(void* pipe_handle, const string_t& payload)
	{
		if (payload.size() > EDITOR_MCP_MAX_FRAME_BYTES)
			return false;

		const auto write_exact = [this, pipe_handle](const void* src_ptr, u32 total_bytes) -> bool {
			const u8* src		= static_cast<const u8*>(src_ptr);
			u32		  remaining = total_bytes;

			while (remaining > 0)
			{
				HANDLE io_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);

				if (io_event == nullptr)
					return false;

				OVERLAPPED overlapped = {};
				overlapped.hEvent	  = io_event;

				DWORD	   bytes_written = 0;
				const BOOL ok			 = WriteFile(static_cast<HANDLE>(pipe_handle), src, remaining, &bytes_written, &overlapped);
				bool	   succeeded	 = false;

				if (ok != FALSE)
					succeeded = true;
				else if (GetLastError() == ERROR_IO_PENDING)
				{
					u32 waited_bytes = 0;
					succeeded		 = wait_overlapped(pipe_handle, &overlapped, waited_bytes);
					bytes_written	 = waited_bytes;
				}

				CloseHandle(io_event);

				if (!succeeded || bytes_written == 0)
					return false;

				src += bytes_written;
				remaining -= bytes_written;
			}

			return true;
		};

		const u32 payload_size = static_cast<u32>(payload.size());

		if (!write_exact(&payload_size, sizeof(u32)))
			return false;

		return write_exact(payload.data(), payload_size);
	}

	void editor_mcp_server_t::complete_request(const string_t& response_json)
	{
		{
			LOCK_GUARD(_mutex);
			_pending.response_json = response_json;
			_pending.completed	   = true;
		}

		_reply_cv.notify_one();
	}

	void editor_mcp_server_t::dispatch_request(const string_t& request_json)
	{
		const nlohmann::json req = nlohmann::json::parse(request_json, nullptr, false);

		if (req.is_discarded() || !req.is_object())
		{
			complete_request(make_error_response("invalid JSON request"));
			return;
		}

		const string_t token = req.value<std::string>("token", "");

		if (token != _token)
		{
			complete_request(make_error_response("unauthorized MCP token"));
			return;
		}

		_request_count.fetch_add(1, std::memory_order_acq_rel);
		_last_request_us.store(time_t::get_cpu_microseconds(), std::memory_order_release);

		const string_t		 method = req.value<std::string>("method", "");
		const nlohmann::json params = req.contains("params") && req["params"].is_object() ? req["params"] : nlohmann::json::object();

		if (method == "ping")
		{
			complete_request(make_ok_response(handle_ping()));
			return;
		}

		if (method == "project_info")
		{
			complete_request(make_ok_response(handle_project_info()));
			return;
		}

		if (method == "reflection_list_types")
		{
			complete_request(make_ok_response(handle_reflection_list_types(params)));
			return;
		}

		if (method == "reflection_get_type")
		{
			nlohmann::json result = nlohmann::json::object();
			string_t	   error  = {};

			if (handle_reflection_get_type(params, result, error))
				complete_request(make_ok_response(result));
			else
				complete_request(make_error_response(error.c_str()));

			return;
		}

		if (method == "logs_read")
		{
			complete_request(make_ok_response(handle_logs_read(params)));
			return;
		}

		if (method == "play_control")
		{
			nlohmann::json result = nlohmann::json::object();
			string_t	   error  = {};

			if (handle_play_control(params, result, error))
				complete_request(make_ok_response(result));
			else
				complete_request(make_error_response(error.c_str()));

			return;
		}

		if (method == "viewport_capture")
		{
			nlohmann::json result = nlohmann::json::object();
			string_t	   error  = {};

			if (handle_viewport_capture(params, result, error))
				complete_request(make_ok_response(result));
			else
				complete_request(make_error_response(error.c_str()));

			return;
		}

		if (method == "plugin_compile" || method == "plugin_reload")
		{
			editor_plugin_manager_t& plugin = editor_plugin_manager_t::get();

			if (!plugin.is_operation_allowed())
			{
				const editor_play_session_t& session = editor_world_controller_t::get().get_play_session();

				if (session.is_playing() || session.is_play_requested())
					complete_request(make_error_response("plugin operation blocked while play mode is active; stop play mode first"));
				else
					complete_request(make_error_response("plugin operation blocked (editor modal active or another plugin operation is already in progress)"));

				return;
			}

			const bool is_compile	   = method == "plugin_compile";
			const u32  default_timeout = is_compile ? EDITOR_MCP_DEFAULT_COMPILE_MS : EDITOR_MCP_DEFAULT_RELOAD_MS;
			const u32  timeout_ms	   = std::clamp<u32>(params.value<u32>("timeout_ms", default_timeout), EDITOR_MCP_MIN_ASYNC_TIMEOUT_MS, EDITOR_MCP_MAX_ASYNC_TIMEOUT_MS);

			_async_operation   = is_compile ? async_operation_e::plugin_compile : async_operation_e::plugin_reload;
			_async_deadline_us = time_t::get_cpu_microseconds() + static_cast<i64>(timeout_ms) * 1000ll;
			_async_seen_busy   = false;

			if (is_compile)
				plugin.compile_project();
			else
				plugin.reload_project();

			return;
		}

		if (method == "asset_import")
		{
			u32		 timeout_ms = 0;
			string_t error		= {};

			if (!editor_mcp_start_asset_import(params, _import_before_guids, timeout_ms, error))
			{
				complete_request(make_error_response(error.c_str()));
				return;
			}

			_async_operation   = async_operation_e::asset_import;
			_async_deadline_us = time_t::get_cpu_microseconds() + static_cast<i64>(timeout_ms) * 1000ll;
			_async_seen_busy   = false;
			return;
		}

		if (method == "project_cook")
		{
			u32		 timeout_ms = 0;
			string_t error		= {};

			if (!editor_mcp_start_project_cook(params, timeout_ms, error))
			{
				complete_request(make_error_response(error.c_str()));
				return;
			}

			_async_operation   = async_operation_e::project_cook;
			_async_deadline_us = time_t::get_cpu_microseconds() + static_cast<i64>(timeout_ms) * 1000ll;
			_async_seen_busy   = false;
			return;
		}

		{
			bool		   ok	  = false;
			nlohmann::json result = nlohmann::json::object();
			string_t	   error  = {};

			if (editor_mcp_dispatch_scene_method(method, params, ok, result, error) || editor_mcp_dispatch_asset_method(method, params, ok, result, error) || editor_mcp_dispatch_blockout_method(method, params, ok, result, error) ||
				editor_mcp_dispatch_widget_method(method, params, ok, result, error) || editor_mcp_dispatch_sequencer_method(method, params, ok, result, error))
			{
				if (ok)
					complete_request(make_ok_response(result));
				else
					complete_request(make_error_response(error.c_str()));

				return;
			}
		}

		complete_request(make_error_response("unknown MCP method"));
	}

	void editor_mcp_server_t::poll_async_operation()
	{
		const bool timed_out = time_t::get_cpu_microseconds() >= _async_deadline_us;

		if (_async_operation == async_operation_e::asset_import)
		{
			editor_asset_importer_t& importer = editor_asset_manager_t::get().get_importer();
			const bool				 is_busy  = importer.is_importing() || importer.is_busy();

			if (is_busy)
				_async_seen_busy = true;

			if (is_busy && !timed_out)
				return;

			const nlohmann::json result = editor_mcp_finish_asset_import(_import_before_guids, timed_out);
			_import_before_guids.resize(0);
			_async_operation   = async_operation_e::none;
			_async_deadline_us = 0;
			_async_seen_busy   = false;
			complete_request(make_ok_response(result));
			return;
		}

		if (_async_operation == async_operation_e::project_cook)
		{
			const bool is_busy = !editor_project_cooker_t::get().is_idle();

			if (is_busy)
				_async_seen_busy = true;

			if (is_busy && !timed_out)
				return;

			const nlohmann::json result = editor_mcp_finish_project_cook(timed_out);
			_async_operation			= async_operation_e::none;
			_async_deadline_us			= 0;
			_async_seen_busy			= false;
			complete_request(make_ok_response(result));
			return;
		}

		editor_plugin_manager_t& plugin	 = editor_plugin_manager_t::get();
		const bool				 is_busy = !plugin.is_idle() || plugin.is_reload_pending();

		if (is_busy)
			_async_seen_busy = true;

		if (is_busy && !timed_out)
			return;

		// consume any pending plugin error so headless agent compile-fix loops do not get blocked behind an error modal
		const bool				had_error = plugin.consume_pending_error();
		const async_operation_e op		  = _async_operation;
		_async_operation				  = async_operation_e::none;
		_async_deadline_us				  = 0;
		_async_seen_busy				  = false;

		const plugin_compile_result_t& compile_res = plugin.get_last_compile_result();
		const plugin_stage_result_t&   stage_res   = plugin.get_last_stage_result();

		nlohmann::json result		= nlohmann::json::object();
		result["timed_out"]			= timed_out;
		result["loaded"]			= plugin.is_loaded();
		result["state"]				= plugin.get_state_name();
		result["has_error"]			= had_error;
		result["diagnostics"]		= plugin.get_diagnostics();
		result["stage_state"]		= stage_state_to_string(stage_res.state);
		result["stage_diagnostics"] = stage_res.diagnostics;
		result["plugin_type_count"] = reflection_registry_t::get().get_game_plugin_types().size();

		if (op == async_operation_e::plugin_compile)
		{
			const string_t build_log_path = editor_project_t::get()._runtime.plugin_intermediate_path + "build.log";
			bool		   log_truncated  = false;
			const string_t build_log	  = read_file_tail(build_log_path, EDITOR_MCP_MAX_BUILD_LOG_BYTES, log_truncated);

			result["success"]			  = !timed_out && compile_res.success && !had_error;
			result["exit_code"]			  = compile_res.exit_code;
			result["compile_diagnostics"] = compile_res.diagnostics;
			result["build_log_path"]	  = build_log_path;
			result["build_log_truncated"] = log_truncated;
			result["build_log"]			  = build_log;
		}
		else
			result["success"] = !timed_out && !had_error && plugin.is_loaded();

		complete_request(make_ok_response(result));
	}
}
