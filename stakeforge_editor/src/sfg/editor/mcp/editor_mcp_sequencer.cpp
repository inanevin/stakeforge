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

#include "editor/mcp/editor_mcp_sequencer.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_sequence.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/ui/widgets/sequencer/editor_widget_sequencer.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_snapshot_timing.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
#define EDITOR_MCP_SEQ_KEY_EPS 0.005f

	namespace
	{
		string_t to_lower_str(const string_t& s)
		{
			string_t out = s;
			string_util::to_lower(out);
			return out;
		}

		void merge_json_objects(nlohmann::json& dst, const nlohmann::json& patch)
		{
			if (!dst.is_object() || !patch.is_object())
			{
				dst = patch;
				return;
			}

			for (auto it = patch.begin(); it != patch.end(); ++it)
			{
				if (it.value().is_object() && dst.contains(it.key()) && dst[it.key()].is_object())
					merge_json_objects(dst[it.key()], it.value());
				else
					dst[it.key()] = it.value();
			}
		}

		editor_world_t* get_main_editor_world(editor_world_handle_t& out_handle)
		{
			out_handle = editor_world_controller_t::get().get_main_world_handle();
			return !out_handle.is_null() ? editor_world_controller_t::get().get_editor_world(out_handle) : nullptr;
		}

		sid_t resolve_asset_by_guid_or_path(const nlohmann::json& params, const char* guid_key, const char* path_key, sid_t required_descriptor, string_t& out_error)
		{
			const editor_asset_manager_t& manager = editor_asset_manager_t::get();

			if (params.contains(guid_key) && !params[guid_key].is_null())
			{
				if (!params[guid_key].is_number_unsigned() && !params[guid_key].is_number_integer())
				{
					out_error = string_t("'") + guid_key + "' must be an unsigned integer asset GUID";
					return NULL_SID;
				}

				const sid_t			  guid	= params[guid_key].get<sid_t>();
				const editor_asset_t* asset = manager.find_asset(guid);

				if (asset == nullptr)
				{
					out_error = "asset GUID not found";
					return NULL_SID;
				}

				if (required_descriptor != NULL_SID && asset->descriptor != required_descriptor)
				{
					out_error = "asset does not match expected type";
					return NULL_SID;
				}

				return guid;
			}

			if (params.contains(path_key) && params[path_key].is_string())
			{
				string_t target = params[path_key].get<std::string>();
				file_system_t::fix_path(target);
				const string_t target_lower = to_lower_str(target);

				for (const auto& [guid, asset] : manager.get_assets())
				{
					if (required_descriptor != NULL_SID && asset.descriptor != required_descriptor)
						continue;

					if (to_lower_str(asset.runtime.relative_path) == target_lower)
						return guid;
				}

				out_error = "asset not found at path: " + target;
				return NULL_SID;
			}

			return NULL_SID;
		}

		sid_t resolve_target_sequence(const nlohmann::json& params, bool allow_active_default, string_t& out_error)
		{
			if (params.contains("guid") || params.contains("path"))
				return resolve_asset_by_guid_or_path(params, "guid", "path", "sequence"_hs, out_error);

			if (allow_active_default)
			{
				if (editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD)))
				{
					const sid_t active = world_panel->get_sequencer().get_active_sequence_guid();

					if (active != NULL_SID)
						return active;
				}
			}

			out_error = "provide sequence 'guid' or 'path', or activate a sequence in the sequencer";
			return NULL_SID;
		}

		entity_id_t resolve_entity_param(world_t& world, const nlohmann::json& params, const char* guid_key, const char* name_key, bool& out_provided, string_t& out_error)
		{
			out_provided = false;

			if (params.contains(guid_key) && !params[guid_key].is_null())
			{
				out_provided = true;

				if (!params[guid_key].is_number_unsigned() && !params[guid_key].is_number_integer())
				{
					out_error = string_t("'") + guid_key + "' must be an integer entity GUID";
					return NULL_ENTITY_ID;
				}

				const entity_guid_t guid = params[guid_key].get<entity_guid_t>();

				if (guid == NULL_ENTITY_GUID)
					return NULL_ENTITY_ID;

				const entity_id_t ent = world.find_by_guid(guid);

				if (ent == NULL_ENTITY_ID || !world.is_alive(ent))
				{
					out_error = "entity GUID not found in main world";
					return NULL_ENTITY_ID;
				}

				return ent;
			}

			if (params.contains(name_key) && params[name_key].is_string())
			{
				out_provided = true;

				const string_t name = params[name_key].get<std::string>();

				if (name.empty())
					return NULL_ENTITY_ID;

				const ecs_component_table_t&	alive_table = world.get_component_table<component_alive_t>();
				const ecs_component_table_ref_t refs[]		= {alive_table.ref()};

				for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
				{
					const char* ent_name = world.get_entity_name(row.id);

					if (ent_name != nullptr && name == ent_name)
						return row.id;
				}

				out_error = "entity not found by name: " + name;
				return NULL_ENTITY_ID;
			}

			return NULL_ENTITY_ID;
		}

		bool load_sequence_def(sid_t seq_guid, sequence_def_t& out_def, nlohmann::json* out_raw_json, string_t& out_error)
		{
			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(seq_guid);

			if (asset == nullptr || asset->descriptor != "sequence"_hs)
			{
				out_error = "sequence asset not found";
				return false;
			}

			out_def = {};

			if (asset->embedded_source.empty())
				return true;

			const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);

			if (parsed.is_discarded() || !parsed.is_object())
			{
				out_error = "sequence asset embedded_source is not valid JSON";
				return false;
			}

			if (out_raw_json != nullptr)
				*out_raw_json = parsed;

			if (!reflection_registry_t::get().type_from_json(type_id_t<sequence_def_t>::value, &out_def, nullptr, parsed))
			{
				out_error = "failed to deserialize sequence_def_t";
				return false;
			}

			return true;
		}

		void normalize_sequence_def(sequence_def_t& def)
		{
			def.duration = math::clamp(def.duration, 0.01f, 3600.0f);
			def.fps		 = math::clamp(def.fps, 1.0f, 240.0f);

			for (sequence_slot_t& slot : def.slots)
			{
				if (slot.slot_id == NULL_SID && slot.name[0] != '\0')
					slot.slot_id = hashing_t::to_sid(static_cast<const char*>(slot.name));
			}

			for (sequence_track_def_t& track : def.tracks)
			{
				if (track.keys.size() > 1)
					std::stable_sort(track.keys.begin(), track.keys.end(), [](const sequence_key_t& a, const sequence_key_t& b) { return a.time < b.time; });
			}

			if (def.camera_cuts.size() > 1)
				std::stable_sort(def.camera_cuts.begin(), def.camera_cuts.end(), [](const sequence_camera_cut_t& a, const sequence_camera_cut_t& b) { return a.time < b.time; });

			for (sequence_event_t& ev : def.events)
			{
				if (ev.event_id == NULL_SID && ev.name[0] != '\0')
					ev.event_id = hashing_t::to_sid(static_cast<const char*>(ev.name));
			}

			if (def.events.size() > 1)
				std::stable_sort(def.events.begin(), def.events.end(), [](const sequence_event_t& a, const sequence_event_t& b) { return a.time < b.time; });
		}

		const char* track_kind_to_str(sequence_track_kind_e kind)
		{
			switch (kind)
			{
			case sequence_track_kind_e::transform_pos:
				return "transform_pos";
			case sequence_track_kind_e::transform_rot:
				return "transform_rot";
			case sequence_track_kind_e::transform_scale:
				return "transform_scale";
			case sequence_track_kind_e::reflected_property:
				return "reflected_property";
			case sequence_track_kind_e::entity_enabled:
				return "entity_enabled";
			case sequence_track_kind_e::audio_trigger:
				return "audio_trigger";
			case sequence_track_kind_e::particle_trigger:
				return "particle_trigger";
			case sequence_track_kind_e::look_at:
				return "look_at";
			case sequence_track_kind_e::animation_clip:
				return "animation_clip";
			default:
				return "unknown";
			}
		}

		bool parse_track_kind(const string_t& str, sequence_track_kind_e& out_kind)
		{
			const string_t lower = to_lower_str(str);

			if (lower == "transform_pos" || lower == "position")
			{
				out_kind = sequence_track_kind_e::transform_pos;
				return true;
			}

			if (lower == "transform_rot" || lower == "rotation")
			{
				out_kind = sequence_track_kind_e::transform_rot;
				return true;
			}

			if (lower == "transform_scale" || lower == "scale")
			{
				out_kind = sequence_track_kind_e::transform_scale;
				return true;
			}

			if (lower == "reflected_property" || lower == "property")
			{
				out_kind = sequence_track_kind_e::reflected_property;
				return true;
			}

			if (lower == "entity_enabled" || lower == "enabled")
			{
				out_kind = sequence_track_kind_e::entity_enabled;
				return true;
			}

			if (lower == "audio_trigger" || lower == "audio")
			{
				out_kind = sequence_track_kind_e::audio_trigger;
				return true;
			}

			if (lower == "particle_trigger" || lower == "particle")
			{
				out_kind = sequence_track_kind_e::particle_trigger;
				return true;
			}

			if (lower == "look_at")
			{
				out_kind = sequence_track_kind_e::look_at;
				return true;
			}

			if (lower == "animation_clip" || lower == "animation")
			{
				out_kind = sequence_track_kind_e::animation_clip;
				return true;
			}

			return false;
		}

		bool parse_ease(const string_t& str, sequence_ease_e& out_ease)
		{
			const string_t lower = to_lower_str(str);

			if (lower == "linear")
			{
				out_ease = sequence_ease_e::linear;
				return true;
			}

			if (lower == "step")
			{
				out_ease = sequence_ease_e::step;
				return true;
			}

			if (lower == "ease_in_quad")
			{
				out_ease = sequence_ease_e::ease_in_quad;
				return true;
			}

			if (lower == "ease_out_quad")
			{
				out_ease = sequence_ease_e::ease_out_quad;
				return true;
			}

			if (lower == "ease_in_out_quad")
			{
				out_ease = sequence_ease_e::ease_in_out_quad;
				return true;
			}

			if (lower == "ease_in_cubic")
			{
				out_ease = sequence_ease_e::ease_in_cubic;
				return true;
			}

			if (lower == "ease_out_cubic")
			{
				out_ease = sequence_ease_e::ease_out_cubic;
				return true;
			}

			if (lower == "ease_in_out_cubic")
			{
				out_ease = sequence_ease_e::ease_in_out_cubic;
				return true;
			}

			if (lower == "ease_in_sine")
			{
				out_ease = sequence_ease_e::ease_in_sine;
				return true;
			}

			if (lower == "ease_out_sine")
			{
				out_ease = sequence_ease_e::ease_out_sine;
				return true;
			}

			if (lower == "ease_in_out_sine")
			{
				out_ease = sequence_ease_e::ease_in_out_sine;
				return true;
			}

			if (lower == "ease_in_expo")
			{
				out_ease = sequence_ease_e::ease_in_expo;
				return true;
			}

			if (lower == "ease_out_expo")
			{
				out_ease = sequence_ease_e::ease_out_expo;
				return true;
			}

			if (lower == "ease_in_out_expo")
			{
				out_ease = sequence_ease_e::ease_in_out_expo;
				return true;
			}

			if (lower == "ease_in_back")
			{
				out_ease = sequence_ease_e::ease_in_back;
				return true;
			}

			if (lower == "ease_out_back")
			{
				out_ease = sequence_ease_e::ease_out_back;
				return true;
			}

			if (lower == "ease_in_out_back")
			{
				out_ease = sequence_ease_e::ease_in_out_back;
				return true;
			}

			if (lower == "ease_out_bounce")
			{
				out_ease = sequence_ease_e::ease_out_bounce;
				return true;
			}

			return false;
		}

		bool parse_event_param_type(const string_t& str, sequence_event_param_type_e& out_type)
		{
			const string_t lower = to_lower_str(str);

			if (lower == "none" || lower.empty())
			{
				out_type = sequence_event_param_type_e::none;
				return true;
			}

			if (lower == "boolean" || lower == "bool")
			{
				out_type = sequence_event_param_type_e::boolean;
				return true;
			}

			if (lower == "f32" || lower == "float")
			{
				out_type = sequence_event_param_type_e::f32;
				return true;
			}

			if (lower == "u32" || lower == "uint")
			{
				out_type = sequence_event_param_type_e::u32;
				return true;
			}

			if (lower == "string" || lower == "str")
			{
				out_type = sequence_event_param_type_e::string;
				return true;
			}

			return false;
		}

		sequence_value_type_e map_reflected_field_to_sequence_type(const reflected_field_t& field)
		{
			switch (field.value_type)
			{
			case reflected_value_type_e::f32:
				return sequence_value_type_e::f32;
			case reflected_value_type_e::boolean:
				return sequence_value_type_e::boolean;
			case reflected_value_type_e::i8:
				return sequence_value_type_e::i8;
			case reflected_value_type_e::u8:
				return sequence_value_type_e::u8;
			case reflected_value_type_e::i16:
				return sequence_value_type_e::i16;
			case reflected_value_type_e::u16:
				return sequence_value_type_e::u16;
			case reflected_value_type_e::i32:
				return sequence_value_type_e::i32;
			case reflected_value_type_e::u32:
				return sequence_value_type_e::u32;
			case reflected_value_type_e::i64:
				return sequence_value_type_e::i64;
			case reflected_value_type_e::u64: {
				if (resource_type_from_reflection_sub_type_id(field.sub_type_id) != resource_type_e::invalid)
					return sequence_value_type_e::resource_handle;

				if (field.sub_type_id == REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID)
					return sequence_value_type_e::invalid;

				return sequence_value_type_e::u64;
			}
			case reflected_value_type_e::object: {
				if (field.sub_type_id == type_id_t<vec2f_t>::value)
					return sequence_value_type_e::vec2f;
				if (field.sub_type_id == type_id_t<vec3f_t>::value)
					return sequence_value_type_e::vec3f;
				if (field.sub_type_id == type_id_t<vec4f_t>::value)
					return sequence_value_type_e::vec4f;
				if (field.sub_type_id == type_id_t<color_t>::value)
					return sequence_value_type_e::color;
				if (field.sub_type_id == type_id_t<quat_t>::value)
					return sequence_value_type_e::quat;
				return sequence_value_type_e::invalid;
			}
			default:
				return sequence_value_type_e::invalid;
			}
		}

		bool resolve_reflected_property_spec(const nlohmann::json& params, sid_t& out_comp_id, sid_t out_path[SEQUENCE_MAX_FIELD_PATH_DEPTH], u8& out_depth, sequence_value_type_e& out_value_type, sid_t& out_res_sub_type, string_t& out_error)
		{
			out_comp_id		 = NULL_SID;
			out_depth		 = 0;
			out_value_type	 = sequence_value_type_e::invalid;
			out_res_sub_type = NULL_SID;
			SFG_MEMSET(out_path, 0, sizeof(sid_t) * SEQUENCE_MAX_FIELD_PATH_DEPTH);

			const reflection_registry_t& registry = reflection_registry_t::get();
			const reflected_type_t*		 comp	  = nullptr;

			if (params.contains("component_type_id") && (params["component_type_id"].is_number_unsigned() || params["component_type_id"].is_number_integer()))
			{
				comp = registry.find_type(params["component_type_id"].get<sid_t>());
			}
			else if (params.contains("component") && params["component"].is_string())
			{
				const string_t target_lower = to_lower_str(params["component"].get<std::string>());

				for (const reflected_type_t& type : registry.get_types())
				{
					if (!type.flags.is_set(reflected_type_flag_component))
						continue;

					const bool match_name = type.name != nullptr && to_lower_str(type.name) == target_lower;
					const bool match_disp = type.display_name != nullptr && to_lower_str(type.display_name) == target_lower;

					if (match_name || match_disp)
					{
						comp = &type;
						break;
					}
				}
			}

			if (comp == nullptr)
			{
				out_error = "reflected_property track requires a valid 'component' name (e.g. 'component_light_t' or 'Light') or 'component_type_id'";
				return false;
			}

			if (!params.contains("field_path") || !params["field_path"].is_string())
			{
				out_error = "reflected_property track requires 'field_path' string (e.g. 'intensity' or 'shadows.bias')";
				return false;
			}

			string_t path_str = params["field_path"].get<std::string>();
			string_util::replace_all(path_str, ">", ".");
			string_util::replace_all(path_str, "/", ".");

			vector_t<string_t> parts = {};
			string_util::split(parts, path_str, ".");

			vector_t<string_t> clean_parts = {};

			for (string_t& p : parts)
			{
				string_util::remove_whitespace(p);

				if (!p.empty())
					clean_parts.push_back(std::move(p));
			}

			if (clean_parts.empty() || clean_parts.size() > SEQUENCE_MAX_FIELD_PATH_DEPTH)
			{
				out_error = "field_path must have 1 to 4 dot-separated segments";
				return false;
			}

			const reflected_type_t*	 current_type = comp;
			const reflected_field_t* leaf_field	  = nullptr;

			for (size_t d = 0; d < clean_parts.size(); ++d)
			{
				const string_t			 seg_lower = to_lower_str(clean_parts[d]);
				const reflected_field_t* matched   = nullptr;

				for (u32 i = current_type->fields.start; i < current_type->fields.end; ++i)
				{
					const reflected_field_t* candidate = registry.get_field(i);

					if (candidate == nullptr)
						continue;

					const bool match_name = candidate->name != nullptr && to_lower_str(candidate->name) == seg_lower;
					const bool match_disp = candidate->display_name != nullptr && to_lower_str(candidate->display_name) == seg_lower;

					if (match_name || match_disp)
					{
						matched = candidate;
						break;
					}
				}

				if (matched == nullptr)
				{
					out_error = "field '" + clean_parts[d] + "' not found on reflected type '" + (current_type->name != nullptr ? current_type->name : "unknown") + "'";
					return false;
				}

				out_path[d] = matched->field_identifier;
				leaf_field	= matched;

				if (d + 1 < clean_parts.size())
				{
					if (matched->value_type != reflected_value_type_e::object)
					{
						out_error = "field '" + clean_parts[d] + "' is not a nested struct";
						return false;
					}

					current_type = registry.find_type(matched->sub_type_id);

					if (current_type == nullptr)
					{
						out_error = "nested reflected type not found for field '" + clean_parts[d] + "'";
						return false;
					}
				}
			}

			const sequence_value_type_e mapped = map_reflected_field_to_sequence_type(*leaf_field);

			if (mapped == sequence_value_type_e::invalid)
			{
				out_error = "reflected field type is not animatable in sequencer";
				return false;
			}

			out_comp_id		 = comp->type_id;
			out_depth		 = static_cast<u8>(clean_parts.size());
			out_value_type	 = mapped;
			out_res_sub_type = mapped == sequence_value_type_e::resource_handle ? leaf_field->sub_type_id : NULL_SID;
			return true;
		}

		u16 find_slot_index(const sequence_def_t& def, const nlohmann::json& params, const char* idx_key, const char* name_key, string_t& out_error)
		{
			if (params.contains(idx_key) && (params[idx_key].is_number_unsigned() || params[idx_key].is_number_integer()))
			{
				const i64 idx = params[idx_key].get<i64>();

				if (idx < 0 || static_cast<size_t>(idx) >= def.slots.size())
				{
					out_error = "slot_index out of range";
					return UINT16_MAX;
				}

				return static_cast<u16>(idx);
			}

			if (params.contains(name_key) && params[name_key].is_string())
			{
				const string_t name_lower = to_lower_str(params[name_key].get<std::string>());

				for (u16 i = 0; i < static_cast<u16>(def.slots.size()); ++i)
				{
					if (to_lower_str(def.slots[i].name) == name_lower)
						return i;
				}

				out_error = "slot not found: " + params[name_key].get<std::string>();
				return UINT16_MAX;
			}

			out_error = string_t("specify '") + idx_key + "' or '" + name_key + "'";
			return UINT16_MAX;
		}

		nlohmann::json serialize_panel_state()
		{
			nlohmann::json panel_state = nlohmann::json::object();

			if (editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD)))
			{
				const editor_widget_sequencer_t& seq		= world_panel->get_sequencer();
				const entity_id_t				 player		= seq.get_active_player_entity();
				entity_guid_t					 player_gid = NULL_ENTITY_GUID;

				if (player != NULL_ENTITY_ID)
				{
					editor_world_handle_t wh = {};
					const editor_world_t* ew = get_main_editor_world(wh);

					if (ew != nullptr && ew->get_world().is_alive(player))
						player_gid = ew->get_world().get_entity_guid(player);
				}

				panel_state["open"]					= world_panel->is_sequencer_open();
				panel_state["active"]				= seq.is_active();
				panel_state["active_sequence_guid"] = seq.get_active_sequence_guid();
				panel_state["active_player_guid"]	= player_gid;
				panel_state["cursor_time"]			= seq.get_cursor_time();
				panel_state["playing"]				= seq.is_playing();
				panel_state["loop"]					= seq.is_loop_enabled();
				panel_state["snap"]					= seq.is_snap_enabled();
				panel_state["auto_key"]				= seq.is_auto_key_enabled();
				panel_state["preview_camera"]		= seq.is_pilot_camera_enabled();
				panel_state["inspector_visible"]	= seq.is_inspector_visible();
			}

			return panel_state;
		}

		nlohmann::json serialize_world_players()
		{
			nlohmann::json		  players = nlohmann::json::array();
			editor_world_handle_t wh	  = {};
			editor_world_t*		  ew	  = get_main_editor_world(wh);

			if (ew == nullptr)
				return players;

			world_t&						world		 = ew->get_world();
			const editor_asset_manager_t&	assets		 = editor_asset_manager_t::get();
			const ecs_component_table_t&	alive_table	 = world.get_component_table<component_alive_t>();
			const ecs_component_table_t&	player_table = world.get_component_table<component_sequence_player_t>();
			const ecs_component_table_ref_t refs[]		 = {alive_table.ref(), player_table.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				const component_sequence_player_t& player = row.get<component_sequence_player_t>(1);
				const editor_asset_t*			   asset  = player.sequence != NULL_RESOURCE_HANDLE ? assets.find_asset(player.sequence) : nullptr;
				const char*						   ename  = world.get_entity_name(row.id);

				sequence_def_t def		  = {};
				string_t	   ignore_err = {};

				if (asset != nullptr)
					load_sequence_def(asset->guid, def, nullptr, ignore_err);

				nlohmann::json bindings_json = nlohmann::json::array();

				for (size_t i = 0; i < player.bindings.size(); ++i)
				{
					const sequence_slot_binding_t& b		 = player.bindings[i];
					string_t					   slot_name = {};

					for (const sequence_slot_t& slot : def.slots)
					{
						const sid_t sid = slot.slot_id != NULL_SID ? slot.slot_id : hashing_t::to_sid(static_cast<const char*>(slot.name));

						if (sid == b.slot_id)
						{
							slot_name = slot.name;
							break;
						}
					}

					const entity_id_t target_ent  = b.target_entity != NULL_ENTITY_GUID ? world.find_by_guid(b.target_entity) : NULL_ENTITY_ID;
					const char*		  target_name = (target_ent != NULL_ENTITY_ID && world.is_alive(target_ent)) ? world.get_entity_name(target_ent) : "";

					bindings_json.push_back({
						{"slot_id", b.slot_id},
						{"slot_name", slot_name},
						{"target_entity_guid", b.target_entity},
						{"target_entity_name", target_name != nullptr ? target_name : ""},
					});
				}

				players.push_back({
					{"entity_guid", world.get_entity_guid(row.id)},
					{"entity_name", ename != nullptr ? ename : ""},
					{"sequence_guid", player.sequence},
					{"sequence_path", asset != nullptr ? asset->runtime.relative_path : ""},
					{"play_on_start", player.play_on_start},
					{"loop", player.loop},
					{"restore_on_stop", player.restore_on_stop},
					{"speed", player.speed},
					{"bindings", bindings_json},
				});
			}

			return players;
		}

		nlohmann::json serialize_resolved_tracks(const sequence_def_t& def)
		{
			const reflection_registry_t& registry = reflection_registry_t::get();
			nlohmann::json				 arr	  = nlohmann::json::array();

			for (u32 i = 0; i < static_cast<u32>(def.tracks.size()); ++i)
			{
				const sequence_track_def_t& track = def.tracks[i];
				nlohmann::json				entry = nlohmann::json::object();
				entry["track_index"]			  = i;
				entry["slot_index"]				  = track.slot_index;
				entry["slot_name"]				  = track.slot_index < def.slots.size() ? def.slots[track.slot_index].name : "";
				entry["kind"]					  = track_kind_to_str(track.kind);
				entry["muted"]					  = track.muted;
				entry["use_spline"]				  = track.use_spline;
				entry["key_count"]				  = track.keys.size();

				if (track.kind == sequence_track_kind_e::reflected_property)
				{
					const reflected_type_t* comp = registry.find_type(track.component_type_id);
					entry["component"]			 = comp != nullptr && comp->name != nullptr ? comp->name : "";

					string_t				field_path_str = {};
					const reflected_type_t* current_type   = comp;

					for (u8 d = 0; d < track.field_path_depth && current_type != nullptr; ++d)
					{
						const reflected_field_t* matched = nullptr;

						for (u32 f = current_type->fields.start; f < current_type->fields.end; ++f)
						{
							const reflected_field_t* cand = registry.get_field(f);

							if (cand != nullptr && cand->field_identifier == track.field_path[d])
							{
								matched = cand;
								break;
							}
						}

						if (matched == nullptr)
							break;

						if (!field_path_str.empty())
							field_path_str += ".";

						field_path_str += matched->name != nullptr ? matched->name : "";
						current_type = (d + 1 < track.field_path_depth && matched->value_type == reflected_value_type_e::object) ? registry.find_type(matched->sub_type_id) : nullptr;
					}

					entry["field_path"] = field_path_str;
				}

				arr.push_back(entry);
			}

			return arr;
		}

		bool read_vec_floats(const nlohmann::json& j, f32* out_vals, u32 expected_count, string_t& out_error)
		{
			if (!j.is_array() || j.size() != expected_count)
			{
				out_error = "expected numeric array of length " + std::to_string(expected_count);
				return false;
			}

			for (u32 i = 0; i < expected_count; ++i)
			{
				if (!j[i].is_number())
				{
					out_error = "vector array elements must be numbers";
					return false;
				}

				out_vals[i] = j[i].get<f32>();
			}

			return true;
		}

		bool parse_key_json(const nlohmann::json& j, const sequence_track_def_t& track, const sequence_def_t& def, sequence_key_t& out_key, string_t& out_error)
		{
			if (!j.is_object() || !j.contains("time") || !j["time"].is_number())
			{
				out_error = "each key must be an object with numeric 'time'";
				return false;
			}

			out_key		 = {};
			out_key.time = math::max(j["time"].get<f32>(), 0.0f);

			const bool default_step = track.value_type == sequence_value_type_e::boolean || track.value_type == sequence_value_type_e::resource_handle || track.kind == sequence_track_kind_e::entity_enabled ||
									  track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger;
			out_key.ease			= default_step ? sequence_ease_e::step : sequence_ease_e::linear;

			if (j.contains("ease") && j["ease"].is_string())
			{
				if (!parse_ease(j["ease"].get<std::string>(), out_key.ease))
				{
					out_error = "unknown easing preset: " + j["ease"].get<std::string>();
					return false;
				}
			}

			switch (track.kind)
			{
			case sequence_track_kind_e::transform_pos:
			case sequence_track_kind_e::transform_scale: {
				f32 v[3] = {};

				if (!j.contains("value") || !read_vec_floats(j["value"], v, 3, out_error))
				{
					out_error = "position/scale key requires 'value': [x, y, z]";
					return false;
				}

				out_key.float_value = vec4f_t(v[0], v[1], v[2], 0.0f);
				return true;
			}
			case sequence_track_kind_e::transform_rot: {
				if (j.contains("euler_deg"))
				{
					f32 e[3] = {};

					if (!read_vec_floats(j["euler_deg"], e, 3, out_error))
					{
						out_error = "rotation key 'euler_deg' must be [pitch, yaw, roll]";
						return false;
					}

					const quat_t q		= quat_t::from_euler(e[0], e[1], e[2]).normalized();
					out_key.float_value = vec4f_t(q.x, q.y, q.z, q.w);
					return true;
				}

				f32 qv[4] = {};

				if (!j.contains("value") || !read_vec_floats(j["value"], qv, 4, out_error))
				{
					out_error = "rotation key requires 'euler_deg': [pitch, yaw, roll] or 'value': [x, y, z, w]";
					return false;
				}

				const quat_t q		= quat_t(qv[0], qv[1], qv[2], qv[3]).normalized();
				out_key.float_value = vec4f_t(q.x, q.y, q.z, q.w);
				return true;
			}
			case sequence_track_kind_e::entity_enabled: {
				if (!j.contains("value") || !j["value"].is_boolean())
				{
					out_error = "entity_enabled key requires boolean 'value'";
					return false;
				}

				out_key.raw_value = j["value"].get<bool>() ? 1u : 0u;
				out_key.ease	  = sequence_ease_e::step;
				return true;
			}
			case sequence_track_kind_e::animation_clip: {
				sid_t anim_guid = NULL_SID;

				if (j.contains("animation_guid") || j.contains("animation_path"))
					anim_guid = resolve_asset_by_guid_or_path(j, "animation_guid", "animation_path", "animation"_hs, out_error);
				else if (j.contains("resource_guid") || j.contains("resource_path"))
					anim_guid = resolve_asset_by_guid_or_path(j, "resource_guid", "resource_path", "animation"_hs, out_error);

				if (!out_error.empty())
					return false;

				const f32  dur		  = math::max(j.value<f32>("duration", 0.0f), 0.0f);
				const f32  speed	  = math::clamp(j.value<f32>("speed", 1.0f), 0.05f, 10.0f);
				const f32  blend_in	  = math::clamp(j.value<f32>("blend_in", 0.15f), 0.0f, 10.0f);
				const f32  blend_out  = math::clamp(j.value<f32>("blend_out", 0.15f), 0.0f, 10.0f);
				const f32  start_trim = math::clamp(j.value<f32>("start_trim", 0.0f), 0.0f, 65.0f);
				const bool loop		  = j.value<bool>("loop", false);
				const bool in_place	  = j.value<bool>("in_place", true);

				out_key.raw_value	= anim_guid;
				out_key.float_value = vec4f_t(dur, speed, blend_in, blend_out);
				out_key.param_ms	= static_cast<u16>(math::round(start_trim * 1000.0f));
				out_key.flags		= static_cast<u8>((loop ? SEQUENCE_ANIM_CLIP_FLAG_LOOP : 0u) | (in_place ? SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE : 0u));
				return true;
			}
			case sequence_track_kind_e::audio_trigger: {
				sid_t audio_guid = NULL_SID;

				if (j.contains("audio_guid") || j.contains("audio_path"))
					audio_guid = resolve_asset_by_guid_or_path(j, "audio_guid", "audio_path", "audio"_hs, out_error);
				else if (j.contains("resource_guid") || j.contains("resource_path"))
					audio_guid = resolve_asset_by_guid_or_path(j, "resource_guid", "resource_path", "audio"_hs, out_error);

				if (!out_error.empty())
					return false;

				const f32 dur	 = math::max(j.value<f32>("duration", 0.0f), 0.0f);
				const f32 volume = math::clamp(j.value<f32>("volume", 1.0f), 0.0f, 4.0f);
				const f32 pitch	 = math::clamp(j.value<f32>("pitch", 1.0f), 0.1f, 4.0f);

				out_key.raw_value	= audio_guid;
				out_key.float_value = vec4f_t(dur, volume, pitch, 0.0f);
				out_key.flags		= static_cast<u8>(sequence_trigger_action_e::play);
				out_key.ease		= sequence_ease_e::step;
				return true;
			}
			case sequence_track_kind_e::particle_trigger: {
				const string_t			  act_str = to_lower_str(j.value<std::string>("particle_action", j.value<std::string>("action", "play")));
				sequence_trigger_action_e action  = sequence_trigger_action_e::play;

				if (act_str == "play")
					action = sequence_trigger_action_e::play;
				else if (act_str == "stop")
					action = sequence_trigger_action_e::stop;
				else if (act_str == "burst")
					action = sequence_trigger_action_e::burst;
				else
				{
					out_error = "unknown particle_action (expected: play, stop, burst)";
					return false;
				}

				out_key.flags = static_cast<u8>(action);
				out_key.ease  = sequence_ease_e::step;

				if (action == sequence_trigger_action_e::burst)
					out_key.raw_value = j.value<u32>("burst_count", 0u);
				else if (action == sequence_trigger_action_e::stop)
					out_key.raw_value = j.value<bool>("immediate", false) ? 1u : 0u;

				return true;
			}
			case sequence_track_kind_e::look_at: {
				u16 target_slot = SEQUENCE_CAMERA_CUT_NONE_SLOT;

				if (!j.value<bool>("release", false))
				{
					if (j.contains("target_slot_index") && (j["target_slot_index"].is_number_integer() || j["target_slot_index"].is_number_unsigned()))
					{
						const i64 idx = j["target_slot_index"].get<i64>();

						if (idx >= 0 && static_cast<size_t>(idx) < def.slots.size())
							target_slot = static_cast<u16>(idx);
						else if (idx >= 0)
						{
							out_error = "look_at target_slot_index out of range";
							return false;
						}
					}
					else if (j.contains("target_slot_name") && j["target_slot_name"].is_string())
					{
						const string_t tname = to_lower_str(j["target_slot_name"].get<std::string>());

						if (!tname.empty() && tname != "release" && tname != "none")
						{
							bool found = false;

							for (u16 i = 0; i < static_cast<u16>(def.slots.size()); ++i)
							{
								if (to_lower_str(def.slots[i].name) == tname)
								{
									target_slot = i;
									found		= true;
									break;
								}
							}

							if (!found)
							{
								out_error = "look_at target_slot_name not found: " + j["target_slot_name"].get<std::string>();
								return false;
							}
						}
					}
				}

				f32 off[3] = {0.0f, 0.0f, 0.0f};

				if (j.contains("offset") && !read_vec_floats(j["offset"], off, 3, out_error))
				{
					out_error = "look_at 'offset' must be [x, y, z]";
					return false;
				}

				const f32 weight	= math::clamp(j.value<f32>("weight", 1.0f), 0.0f, 1.0f);
				out_key.raw_value	= target_slot;
				out_key.float_value = vec4f_t(off[0], off[1], off[2], weight);
				return true;
			}
			case sequence_track_kind_e::reflected_property: {
				switch (track.value_type)
				{
				case sequence_value_type_e::f32: {
					if (!j.contains("value") || !j["value"].is_number())
					{
						out_error = "f32 key requires numeric 'value'";
						return false;
					}

					out_key.float_value = vec4f_t(j["value"].get<f32>(), 0.0f, 0.0f, 0.0f);
					return true;
				}
				case sequence_value_type_e::vec2f: {
					f32 v[2] = {};

					if (!j.contains("value") || !read_vec_floats(j["value"], v, 2, out_error))
						return false;

					out_key.float_value = vec4f_t(v[0], v[1], 0.0f, 0.0f);
					return true;
				}
				case sequence_value_type_e::vec3f: {
					f32 v[3] = {};

					if (!j.contains("value") || !read_vec_floats(j["value"], v, 3, out_error))
						return false;

					out_key.float_value = vec4f_t(v[0], v[1], v[2], 0.0f);
					return true;
				}
				case sequence_value_type_e::vec4f:
				case sequence_value_type_e::color: {
					f32 v[4] = {};

					if (!j.contains("value") || !read_vec_floats(j["value"], v, 4, out_error))
						return false;

					out_key.float_value = vec4f_t(v[0], v[1], v[2], v[3]);
					return true;
				}
				case sequence_value_type_e::quat: {
					if (j.contains("euler_deg"))
					{
						f32 e[3] = {};

						if (!read_vec_floats(j["euler_deg"], e, 3, out_error))
							return false;

						const quat_t q		= quat_t::from_euler(e[0], e[1], e[2]).normalized();
						out_key.float_value = vec4f_t(q.x, q.y, q.z, q.w);
						return true;
					}

					f32 v[4] = {};

					if (!j.contains("value") || !read_vec_floats(j["value"], v, 4, out_error))
						return false;

					const quat_t q		= quat_t(v[0], v[1], v[2], v[3]).normalized();
					out_key.float_value = vec4f_t(q.x, q.y, q.z, q.w);
					return true;
				}
				case sequence_value_type_e::boolean: {
					if (!j.contains("value") || !j["value"].is_boolean())
					{
						out_error = "boolean key requires boolean 'value'";
						return false;
					}

					out_key.raw_value = j["value"].get<bool>() ? 1u : 0u;
					out_key.ease	  = sequence_ease_e::step;
					return true;
				}
				case sequence_value_type_e::i8:
				case sequence_value_type_e::i16:
				case sequence_value_type_e::i32:
				case sequence_value_type_e::i64: {
					if (!j.contains("value") || !j["value"].is_number_integer())
					{
						out_error = "signed integer key requires integer 'value'";
						return false;
					}

					out_key.raw_value = static_cast<u64>(j["value"].get<i64>());
					return true;
				}
				case sequence_value_type_e::u8:
				case sequence_value_type_e::u16:
				case sequence_value_type_e::u32:
				case sequence_value_type_e::u64: {
					if (!j.contains("value") || (!j["value"].is_number_unsigned() && !j["value"].is_number_integer()))
					{
						out_error = "unsigned integer key requires integer 'value'";
						return false;
					}

					out_key.raw_value = j["value"].get<u64>();
					return true;
				}
				case sequence_value_type_e::resource_handle: {
					sid_t res_guid = NULL_SID;

					if (j.contains("resource_guid") || j.contains("resource_path"))
						res_guid = resolve_asset_by_guid_or_path(j, "resource_guid", "resource_path", NULL_SID, out_error);
					else if (j.contains("value") && (j["value"].is_number_unsigned() || j["value"].is_number_integer()))
						res_guid = j["value"].get<sid_t>();

					if (!out_error.empty())
						return false;

					out_key.raw_value = res_guid;
					out_key.ease	  = sequence_ease_e::step;
					return true;
				}
				default:
					out_error = "unsupported reflected_property value_type";
					return false;
				}
			}
			default:
				out_error = "unsupported track kind";
				return false;
			}
		}

		bool handle_sequencer_get(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const nlohmann::json panel_state = serialize_panel_state();
			const sid_t			 active_seq	 = panel_state.value<sid_t>("active_sequence_guid", NULL_SID);
			sid_t				 target_guid = active_seq;

			if (params.contains("guid") || params.contains("path"))
			{
				target_guid = resolve_asset_by_guid_or_path(params, "guid", "path", "sequence"_hs, out_error);

				if (target_guid == NULL_SID)
					return false;
			}

			out_result			  = nlohmann::json::object();
			out_result["panel"]	  = panel_state;
			out_result["players"] = serialize_world_players();

			if (target_guid != NULL_SID)
			{
				const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(target_guid);

				if (asset != nullptr)
				{
					out_result["asset"] = {
						{"guid", asset->guid},
						{"relative_path", asset->runtime.relative_path},
						{"is_engine_asset", asset->runtime.is_engine_asset},
					};

					sequence_def_t def		= {};
					nlohmann::json raw_json = nlohmann::json::object();
					string_t	   load_err = {};

					if (load_sequence_def(target_guid, def, &raw_json, load_err))
					{
						out_result["sequence_def"]	  = raw_json;
						out_result["resolved_tracks"] = serialize_resolved_tracks(def);
					}
				}
			}

			return true;
		}

		bool handle_sequencer_control(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));

			if (world_panel == nullptr)
			{
				out_error = "world panel is not open";
				return false;
			}

			editor_widget_sequencer_t& seq = world_panel->get_sequencer();

			if (params.contains("open_panel") && params["open_panel"].is_boolean())
				world_panel->set_sequencer_open(params["open_panel"].get<bool>());

			editor_world_handle_t wh = {};
			editor_world_t*		  ew = get_main_editor_world(wh);

			if (ew != nullptr && (params.contains("player_entity_guid") || params.contains("player_entity_name")))
			{
				bool			  provided = false;
				const entity_id_t ent	   = resolve_entity_param(ew->get_world(), params, "player_entity_guid", "player_entity_name", provided, out_error);

				if (!out_error.empty())
					return false;

				if (ent == NULL_ENTITY_ID || !seq.select_player_by_entity(ent))
				{
					out_error = "entity does not have a component_sequence_player_t with a sequence assigned";
					return false;
				}
			}
			else if (params.contains("sequence_guid") || params.contains("sequence_path"))
			{
				const sid_t seq_guid = resolve_asset_by_guid_or_path(params, "sequence_guid", "sequence_path", "sequence"_hs, out_error);

				if (seq_guid == NULL_SID)
					return false;

				if (!seq.select_player_by_sequence(seq_guid))
				{
					out_error = "no sequence player entity in the main world references this sequence";
					return false;
				}
			}

			if (params.contains("loop") && params["loop"].is_boolean())
				seq.set_loop(params["loop"].get<bool>());

			if (params.contains("snap") && params["snap"].is_boolean())
				seq.set_snap(params["snap"].get<bool>());

			if (params.contains("auto_key") && params["auto_key"].is_boolean())
				seq.set_auto_key(params["auto_key"].get<bool>());

			if (params.contains("preview_camera") && params["preview_camera"].is_boolean())
				seq.set_preview_camera(params["preview_camera"].get<bool>());

			if (params.contains("inspector_visible") && params["inspector_visible"].is_boolean())
				seq.set_inspector_visible(params["inspector_visible"].get<bool>());

			if (params.contains("cursor_time") && params["cursor_time"].is_number())
				seq.set_cursor_time(params["cursor_time"].get<f32>());

			if (params.contains("playing") && params["playing"].is_boolean())
				seq.set_playing(params["playing"].get<bool>());

			if (params.value<bool>("restore_base_state", false))
				seq.restore_base_state();

			// push an immediate snapshot so a subsequent viewport_capture reflects the updated preview state
			if (ew != nullptr && seq.is_active())
			{
				ew->get_world().update_world_transforms();
				ew->produce_snapshot({});
			}

			out_result			= nlohmann::json::object();
			out_result["panel"] = serialize_panel_state();
			return true;
		}

		bool handle_sequencer_edit(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			if (params.contains("open_panel") && params["open_panel"].is_boolean())
			{
				if (editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD)))
					world_panel->set_sequencer_open(params["open_panel"].get<bool>());
			}

			if (!params.contains("sequence_def"))
			{
				out_result			  = nlohmann::json::object();
				out_result["updated"] = true;
				out_result["panel"]	  = serialize_panel_state();
				return true;
			}

			if (!params["sequence_def"].is_object())
			{
				out_error = "'sequence_def' must be a JSON object";
				return false;
			}

			const sid_t seq_guid = resolve_target_sequence(params, true, out_error);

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

			if (!load_sequence_def(seq_guid, previous, &cur_json, out_error))
				return false;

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

			normalize_sequence_def(post);

			if (!editor_command_sequence_edit_t::edit(seq_guid, previous, post, "MCP Sequence Edit"))
			{
				out_error = "failed to commit sequence edit command";
				return false;
			}

			nlohmann::json saved_json = nlohmann::json::object();
			reflection_registry_t::get().type_to_json(type_id_t<sequence_def_t>::value, &post, nullptr, saved_json);

			out_result					  = nlohmann::json::object();
			out_result["guid"]			  = seq_guid;
			out_result["updated"]		  = true;
			out_result["sequence_def"]	  = saved_json;
			out_result["resolved_tracks"] = serialize_resolved_tracks(post);
			return true;
		}

		bool handle_sequencer_bind_slot(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t seq_guid = resolve_target_sequence(params, true, out_error);

			if (seq_guid == NULL_SID)
				return false;

			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(seq_guid);

			if (asset == nullptr || asset->runtime.is_engine_asset)
			{
				out_error = "sequence asset not found or read-only";
				return false;
			}

			sequence_def_t previous = {};

			if (!load_sequence_def(seq_guid, previous, nullptr, out_error))
				return false;

			sequence_def_t post	  = previous;
			const string_t action = to_lower_str(params.value<std::string>("action", "upsert"));

			if (action == "remove")
			{
				const u16 removed = find_slot_index(post, params, "slot_index", "slot_name", out_error);

				if (removed == UINT16_MAX)
					return false;

				for (size_t i = post.tracks.size(); i > 0; --i)
				{
					sequence_track_def_t& t = post.tracks[i - 1];

					if (t.slot_index == removed)
					{
						post.tracks.erase(post.tracks.begin() + static_cast<ptrdiff_t>(i - 1));
						continue;
					}

					if (t.slot_index > removed)
						--t.slot_index;

					if (t.kind == sequence_track_kind_e::look_at)
					{
						for (sequence_key_t& k : t.keys)
						{
							const u16 target_slot = static_cast<u16>(k.raw_value);

							if (target_slot == removed)
								k.raw_value = SEQUENCE_CAMERA_CUT_NONE_SLOT;
							else if (target_slot != SEQUENCE_CAMERA_CUT_NONE_SLOT && target_slot > removed)
								k.raw_value = static_cast<u64>(target_slot - 1);
						}
					}
				}

				for (size_t i = post.camera_cuts.size(); i > 0; --i)
				{
					sequence_camera_cut_t& cut = post.camera_cuts[i - 1];

					if (cut.slot_index == removed)
						post.camera_cuts.erase(post.camera_cuts.begin() + static_cast<ptrdiff_t>(i - 1));
					else if (cut.slot_index != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut.slot_index > removed)
						--cut.slot_index;
				}

				post.slots.erase(post.slots.begin() + static_cast<ptrdiff_t>(removed));
				normalize_sequence_def(post);

				if (!editor_command_sequence_edit_t::edit(seq_guid, previous, post, "MCP Remove Sequence Slot"))
				{
					out_error = "failed to commit sequence slot removal";
					return false;
				}

				out_result				   = nlohmann::json::object();
				out_result["guid"]		   = seq_guid;
				out_result["removed_slot"] = removed;
				out_result["slot_count"]   = post.slots.size();
				return true;
			}

			if (action != "upsert")
			{
				out_error = "unknown sequencer_bind_slot action (expected: upsert, remove)";
				return false;
			}

			u16 slot_idx = UINT16_MAX;

			if (params.contains("slot_index") && (params["slot_index"].is_number_integer() || params["slot_index"].is_number_unsigned()))
			{
				const i64 idx = params["slot_index"].get<i64>();

				if (idx < 0 || static_cast<size_t>(idx) >= post.slots.size())
				{
					out_error = "slot_index out of range";
					return false;
				}

				slot_idx = static_cast<u16>(idx);
			}
			else if (params.contains("slot_name") && params["slot_name"].is_string())
			{
				const string_t name_lower = to_lower_str(params["slot_name"].get<std::string>());

				for (u16 i = 0; i < static_cast<u16>(post.slots.size()); ++i)
				{
					if (to_lower_str(post.slots[i].name) == name_lower)
					{
						slot_idx = i;
						break;
					}
				}
			}

			editor_world_handle_t wh		  = {};
			editor_world_t*		  ew		  = get_main_editor_world(wh);
			bool				  target_prov = false;
			entity_id_t			  target_ent  = NULL_ENTITY_ID;

			if (ew != nullptr)
			{
				target_ent = resolve_entity_param(ew->get_world(), params, "target_entity_guid", "target_entity_name", target_prov, out_error);

				if (!out_error.empty())
					return false;
			}

			if (slot_idx == UINT16_MAX)
			{
				if (post.slots.size() >= SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
				{
					out_error = "sequence reached maximum slot binding limit";
					return false;
				}

				string_t new_slot_name = params.value<std::string>("slot_name", "");

				if (new_slot_name.empty() && ew != nullptr && target_ent != NULL_ENTITY_ID && ew->get_world().is_alive(target_ent))
				{
					const char* ent_name = ew->get_world().get_entity_name(target_ent);
					new_slot_name		 = (ent_name != nullptr && ent_name[0] != '\0') ? ent_name : "Slot";
				}

				if (new_slot_name.empty())
				{
					out_error = "upsert requires 'slot_name', 'slot_index', or 'target_entity_guid'/'target_entity_name'";
					return false;
				}

				sequence_slot_t slot = {};
				const size_t	len	 = math::min(new_slot_name.size(), static_cast<size_t>(SEQUENCE_SLOT_NAME_CAPACITY - 1));
				SFG_MEMCPY(slot.name, new_slot_name.data(), len);
				slot.name[len]	  = '\0';
				slot.slot_id	  = hashing_t::to_sid(static_cast<const char*>(slot.name));
				slot.bind_to_self = params.value<bool>("bind_to_self", false);

				slot_idx = static_cast<u16>(post.slots.size());
				post.slots.push_back(slot);
			}
			else
			{
				if (params.contains("new_name") && params["new_name"].is_string())
				{
					const string_t rename = params["new_name"].get<std::string>();

					if (!rename.empty())
					{
						SFG_MEMSET(post.slots[slot_idx].name, 0, sizeof(post.slots[slot_idx].name));
						const size_t len = math::min(rename.size(), static_cast<size_t>(SEQUENCE_SLOT_NAME_CAPACITY - 1));
						SFG_MEMCPY(post.slots[slot_idx].name, rename.data(), len);
					}
				}

				if (params.contains("bind_to_self") && params["bind_to_self"].is_boolean())
					post.slots[slot_idx].bind_to_self = params["bind_to_self"].get<bool>();
			}

			normalize_sequence_def(post);

			if (post != previous)
			{
				if (!editor_command_sequence_edit_t::edit(seq_guid, previous, post, "MCP Bind Sequence Slot"))
				{
					out_error = "failed to commit sequence slot edit";
					return false;
				}
			}

			const sid_t	  slot_id	  = post.slots[slot_idx].slot_id;
			entity_guid_t player_guid = NULL_ENTITY_GUID;
			entity_guid_t bound_guid  = NULL_ENTITY_GUID;

			if (target_prov && ew != nullptr && !post.slots[slot_idx].bind_to_self)
			{
				world_t&	world		= ew->get_world();
				bool		player_prov = false;
				entity_id_t player_ent	= resolve_entity_param(world, params, "player_entity_guid", "player_entity_name", player_prov, out_error);

				if (!out_error.empty())
					return false;

				if (!player_prov)
				{
					if (editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD)))
					{
						const entity_id_t active_p = world_panel->get_sequencer().get_active_player_entity();

						if (active_p != NULL_ENTITY_ID && world.is_alive(active_p))
						{
							const component_sequence_player_t* ap = world.get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(active_p);

							if (ap != nullptr && ap->sequence == seq_guid)
								player_ent = active_p;
						}
					}

					if (player_ent == NULL_ENTITY_ID)
					{
						const ecs_component_table_t&	alive_table	 = world.get_component_table<component_alive_t>();
						const ecs_component_table_t&	player_table = world.get_component_table<component_sequence_player_t>();
						const ecs_component_table_ref_t refs[]		 = {alive_table.ref(), player_table.ref()};

						for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
						{
							if (row.get<component_sequence_player_t>(1).sequence == seq_guid)
							{
								player_ent = row.id;
								break;
							}
						}
					}
				}

				if (player_ent == NULL_ENTITY_ID || !world.is_alive(player_ent))
				{
					out_error = "no component_sequence_player_t entity found for this sequence to store slot binding";
					return false;
				}

				component_sequence_player_t* player = world.get_component_table<component_sequence_player_t>().find_as<component_sequence_player_t>(player_ent);

				if (player == nullptr)
				{
					out_error = "specified player entity does not have component_sequence_player_t";
					return false;
				}

				size_t existing = SIZE_MAX;

				for (size_t i = 0; i < player->bindings.size(); ++i)
				{
					if (player->bindings[i].slot_id == slot_id)
					{
						existing = i;
						break;
					}
				}

				if (target_ent == NULL_ENTITY_ID)
				{
					if (existing != SIZE_MAX)
					{
						if (existing + 1 < player->bindings.size())
							player->bindings[existing] = player->bindings.back();

						player->bindings.pop_back();
					}
				}
				else
				{
					bound_guid = world.get_entity_guid(target_ent);

					if (existing != SIZE_MAX)
						player->bindings[existing].target_entity = bound_guid;
					else if (player->bindings.size() < SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
						player->bindings.push_back({.slot_id = slot_id, .target_entity = bound_guid});
				}

				player_guid = world.get_entity_guid(player_ent);
				world.get_sequence_controller().invalidate_bindings();
				editor_world_controller_t::get().mark_world_dirty(wh);

				if (editor_panel_t* inspector = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR))
					static_cast<editor_panel_inspector_t*>(inspector)->refresh_component_reflection(type_id_t<component_sequence_player_t>::value);

				if (editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD)))
					world_panel->get_sequencer().on_player_component_changed();
			}

			out_result						 = nlohmann::json::object();
			out_result["guid"]				 = seq_guid;
			out_result["slot_index"]		 = slot_idx;
			out_result["slot_id"]			 = slot_id;
			out_result["slot_name"]			 = post.slots[slot_idx].name;
			out_result["bind_to_self"]		 = post.slots[slot_idx].bind_to_self;
			out_result["player_entity_guid"] = player_guid;
			out_result["target_entity_guid"] = bound_guid;
			return true;
		}

		bool handle_sequencer_track(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t seq_guid = resolve_target_sequence(params, true, out_error);

			if (seq_guid == NULL_SID)
				return false;

			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(seq_guid);

			if (asset == nullptr || asset->runtime.is_engine_asset)
			{
				out_error = "sequence asset not found or read-only";
				return false;
			}

			sequence_def_t previous = {};

			if (!load_sequence_def(seq_guid, previous, nullptr, out_error))
				return false;

			sequence_def_t post	  = previous;
			const string_t action = to_lower_str(params.value<std::string>("action", "upsert_track"));

			u32 track_idx = UINT32_MAX;

			if (params.contains("track_index") && (params["track_index"].is_number_integer() || params["track_index"].is_number_unsigned()))
			{
				const i64 idx = params["track_index"].get<i64>();

				if (idx < 0 || static_cast<size_t>(idx) >= post.tracks.size())
				{
					out_error = "track_index out of range";
					return false;
				}

				track_idx = static_cast<u32>(idx);
			}
			else
			{
				const u16 slot_idx = find_slot_index(post, params, "slot_index", "slot_name", out_error);

				if (slot_idx == UINT16_MAX)
					return false;

				sequence_track_kind_e kind = sequence_track_kind_e::transform_pos;

				if (!params.contains("kind") || !params["kind"].is_string() || !parse_track_kind(params["kind"].get<std::string>(), kind))
				{
					out_error = "specify 'track_index' or valid 'kind' (transform_pos, transform_rot, transform_scale, entity_enabled, audio_trigger, particle_trigger, look_at, animation_clip, reflected_property)";
					return false;
				}

				sid_t				  comp_id								   = NULL_SID;
				sid_t				  path_sids[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};
				u8					  path_depth							   = 0;
				sequence_value_type_e val_type								   = sequence_value_type_e::invalid;
				sid_t				  res_sub_type							   = NULL_SID;

				if (kind == sequence_track_kind_e::reflected_property)
				{
					if (!resolve_reflected_property_spec(params, comp_id, path_sids, path_depth, val_type, res_sub_type, out_error))
						return false;
				}
				else
				{
					switch (kind)
					{
					case sequence_track_kind_e::transform_pos:
					case sequence_track_kind_e::transform_scale:
						val_type = sequence_value_type_e::vec3f;
						break;
					case sequence_track_kind_e::transform_rot:
						val_type = sequence_value_type_e::quat;
						break;
					case sequence_track_kind_e::entity_enabled:
						val_type = sequence_value_type_e::boolean;
						break;
					case sequence_track_kind_e::audio_trigger:
						val_type	 = sequence_value_type_e::resource_handle;
						res_sub_type = SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO;
						break;
					case sequence_track_kind_e::particle_trigger:
						val_type = sequence_value_type_e::u32;
						break;
					case sequence_track_kind_e::look_at:
						val_type = sequence_value_type_e::u16;
						break;
					case sequence_track_kind_e::animation_clip:
						val_type	 = sequence_value_type_e::resource_handle;
						res_sub_type = SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION;
						break;
					default:
						break;
					}
				}

				for (u32 i = 0; i < static_cast<u32>(post.tracks.size()); ++i)
				{
					const sequence_track_def_t& t = post.tracks[i];

					if (t.slot_index != slot_idx || t.kind != kind)
						continue;

					if (kind != sequence_track_kind_e::reflected_property)
					{
						track_idx = i;
						break;
					}

					if (t.component_type_id == comp_id && t.field_path_depth == path_depth && SFG_MEMCMP(t.field_path, path_sids, sizeof(sid_t) * path_depth) == 0)
					{
						track_idx = i;
						break;
					}
				}

				if (track_idx == UINT32_MAX)
				{
					if (action == "remove_track" || action == "remove_keys" || action == "clear_keys")
					{
						out_error = "matching track not found";
						return false;
					}

					sequence_track_def_t new_track = {};
					new_track.slot_index		   = slot_idx;
					new_track.kind				   = kind;
					new_track.value_type		   = val_type;
					new_track.component_type_id	   = comp_id;
					new_track.resource_sub_type_id = res_sub_type;
					new_track.field_path_depth	   = path_depth;

					if (path_depth > 0)
						SFG_MEMCPY(new_track.field_path, path_sids, sizeof(sid_t) * path_depth);

					track_idx = static_cast<u32>(post.tracks.size());
					post.tracks.push_back(std::move(new_track));
				}
			}

			if (action == "remove_track")
			{
				post.tracks.erase(post.tracks.begin() + static_cast<ptrdiff_t>(track_idx));
				normalize_sequence_def(post);

				if (!editor_command_sequence_edit_t::edit(seq_guid, previous, post, "MCP Remove Sequence Track"))
				{
					out_error = "failed to commit track removal";
					return false;
				}

				out_result				  = nlohmann::json::object();
				out_result["guid"]		  = seq_guid;
				out_result["removed"]	  = track_idx;
				out_result["track_count"] = post.tracks.size();
				return true;
			}

			sequence_track_def_t& track = post.tracks[track_idx];

			if (params.contains("muted") && params["muted"].is_boolean())
				track.muted = params["muted"].get<bool>();

			if (params.contains("use_spline") && params["use_spline"].is_boolean())
				track.use_spline = params["use_spline"].get<bool>();

			if (action == "clear_keys")
			{
				track.keys.resize(0);
			}
			else if (action == "remove_keys")
			{
				if (params.contains("key_indices") && params["key_indices"].is_array())
				{
					vector_t<u32> indices = {};

					for (const nlohmann::json& idx_j : params["key_indices"])
					{
						if (idx_j.is_number_integer() || idx_j.is_number_unsigned())
							indices.push_back(idx_j.get<u32>());
					}

					std::sort(indices.begin(), indices.end(), [](u32 a, u32 b) { return a > b; });

					for (u32 idx : indices)
					{
						if (idx < track.keys.size())
							track.keys.erase(track.keys.begin() + static_cast<ptrdiff_t>(idx));
					}
				}

				if (params.contains("times") && params["times"].is_array())
				{
					for (const nlohmann::json& t_j : params["times"])
					{
						if (!t_j.is_number())
							continue;

						const f32 target_t = t_j.get<f32>();

						for (size_t i = track.keys.size(); i > 0; --i)
						{
							if (math::abs(track.keys[i - 1].time - target_t) <= EDITOR_MCP_SEQ_KEY_EPS)
								track.keys.erase(track.keys.begin() + static_cast<ptrdiff_t>(i - 1));
						}
					}
				}
			}
			else if (action == "upsert_track" || action == "upsert_keys")
			{
				if (params.value<bool>("replace_keys", false))
					track.keys.resize(0);

				if (params.contains("keys"))
				{
					if (!params["keys"].is_array())
					{
						out_error = "'keys' must be a JSON array";
						return false;
					}

					for (const nlohmann::json& key_j : params["keys"])
					{
						sequence_key_t key = {};

						if (!parse_key_json(key_j, track, post, key, out_error))
							return false;

						bool replaced = false;

						for (sequence_key_t& existing : track.keys)
						{
							if (math::abs(existing.time - key.time) <= EDITOR_MCP_SEQ_KEY_EPS)
							{
								existing = key;
								replaced = true;
								break;
							}
						}

						if (!replaced)
							track.keys.push_back(key);
					}
				}
			}
			else
			{
				out_error = "unknown sequencer_track action (expected: upsert_track, remove_track, upsert_keys, remove_keys, clear_keys)";
				return false;
			}

			normalize_sequence_def(post);

			if (!editor_command_sequence_edit_t::edit(seq_guid, previous, post, "MCP Edit Sequence Track"))
			{
				out_error = "failed to commit track edit";
				return false;
			}

			nlohmann::json track_json = nlohmann::json::object();
			reflection_registry_t::get().type_to_json(type_id_t<sequence_track_def_t>::value, &post.tracks[track_idx], nullptr, track_json);

			out_result				  = nlohmann::json::object();
			out_result["guid"]		  = seq_guid;
			out_result["track_index"] = track_idx;
			out_result["track"]		  = track_json;
			return true;
		}

		bool handle_sequencer_markers(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t seq_guid = resolve_target_sequence(params, true, out_error);

			if (seq_guid == NULL_SID)
				return false;

			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(seq_guid);

			if (asset == nullptr || asset->runtime.is_engine_asset)
			{
				out_error = "sequence asset not found or read-only";
				return false;
			}

			sequence_def_t previous = {};

			if (!load_sequence_def(seq_guid, previous, nullptr, out_error))
				return false;

			sequence_def_t post	  = previous;
			const string_t target = to_lower_str(params.value<std::string>("target", ""));
			const string_t action = to_lower_str(params.value<std::string>("action", "upsert"));

			if (target == "camera_cuts")
			{
				if (action == "clear")
				{
					post.camera_cuts.resize(0);
				}
				else if (action == "remove")
				{
					if (params.contains("indices") && params["indices"].is_array())
					{
						vector_t<u32> indices = {};

						for (const nlohmann::json& idx_j : params["indices"])
						{
							if (idx_j.is_number_integer() || idx_j.is_number_unsigned())
								indices.push_back(idx_j.get<u32>());
						}

						std::sort(indices.begin(), indices.end(), [](u32 a, u32 b) { return a > b; });

						for (u32 idx : indices)
						{
							if (idx < post.camera_cuts.size())
								post.camera_cuts.erase(post.camera_cuts.begin() + static_cast<ptrdiff_t>(idx));
						}
					}

					if (params.contains("times") && params["times"].is_array())
					{
						for (const nlohmann::json& t_j : params["times"])
						{
							if (!t_j.is_number())
								continue;

							const f32 target_t = t_j.get<f32>();

							for (size_t i = post.camera_cuts.size(); i > 0; --i)
							{
								if (math::abs(post.camera_cuts[i - 1].time - target_t) <= EDITOR_MCP_SEQ_KEY_EPS)
									post.camera_cuts.erase(post.camera_cuts.begin() + static_cast<ptrdiff_t>(i - 1));
							}
						}
					}
				}
				else if (action == "upsert" || action == "replace")
				{
					if (action == "replace")
						post.camera_cuts.resize(0);

					if (!params.contains("items") || !params["items"].is_array())
					{
						out_error = "camera_cuts upsert/replace requires 'items' array";
						return false;
					}

					for (const nlohmann::json& item : params["items"])
					{
						if (!item.is_object() || !item.contains("time") || !item["time"].is_number())
						{
							out_error = "each camera cut item requires numeric 'time'";
							return false;
						}

						sequence_camera_cut_t cut = {};
						cut.time				  = math::max(item["time"].get<f32>(), 0.0f);
						cut.blend_duration		  = math::clamp(item.value<f32>("blend_duration", 0.0f), 0.0f, 30.0f);

						if (item.contains("blend_ease") && item["blend_ease"].is_string())
						{
							if (!parse_ease(item["blend_ease"].get<std::string>(), cut.blend_ease))
							{
								out_error = "unknown blend_ease preset: " + item["blend_ease"].get<std::string>();
								return false;
							}
						}

						if (item.value<bool>("release", false))
						{
							cut.slot_index = SEQUENCE_CAMERA_CUT_NONE_SLOT;
						}
						else if (item.contains("slot_index") || item.contains("slot_name"))
						{
							if (item.contains("slot_name") && item["slot_name"].is_string())
							{
								const string_t sn = to_lower_str(item["slot_name"].get<std::string>());

								if (sn.empty() || sn == "release" || sn == "none" || sn == "gameplay")
								{
									cut.slot_index = SEQUENCE_CAMERA_CUT_NONE_SLOT;
								}
								else
								{
									cut.slot_index = find_slot_index(post, item, "slot_index", "slot_name", out_error);

									if (cut.slot_index == UINT16_MAX)
										return false;
								}
							}
							else
							{
								cut.slot_index = find_slot_index(post, item, "slot_index", "slot_name", out_error);

								if (cut.slot_index == UINT16_MAX)
									return false;
							}
						}
						else
							cut.slot_index = SEQUENCE_CAMERA_CUT_NONE_SLOT;

						bool replaced = false;

						for (sequence_camera_cut_t& existing : post.camera_cuts)
						{
							if (math::abs(existing.time - cut.time) <= EDITOR_MCP_SEQ_KEY_EPS)
							{
								existing = cut;
								replaced = true;
								break;
							}
						}

						if (!replaced)
							post.camera_cuts.push_back(cut);
					}
				}
				else
				{
					out_error = "unknown sequencer_markers action (expected: upsert, replace, remove, clear)";
					return false;
				}
			}
			else if (target == "events")
			{
				if (action == "clear")
				{
					post.events.resize(0);
				}
				else if (action == "remove")
				{
					if (params.contains("indices") && params["indices"].is_array())
					{
						vector_t<u32> indices = {};

						for (const nlohmann::json& idx_j : params["indices"])
						{
							if (idx_j.is_number_integer() || idx_j.is_number_unsigned())
								indices.push_back(idx_j.get<u32>());
						}

						std::sort(indices.begin(), indices.end(), [](u32 a, u32 b) { return a > b; });

						for (u32 idx : indices)
						{
							if (idx < post.events.size())
								post.events.erase(post.events.begin() + static_cast<ptrdiff_t>(idx));
						}
					}

					if (params.contains("times") && params["times"].is_array())
					{
						for (const nlohmann::json& t_j : params["times"])
						{
							if (!t_j.is_number())
								continue;

							const f32 target_t = t_j.get<f32>();

							for (size_t i = post.events.size(); i > 0; --i)
							{
								if (math::abs(post.events[i - 1].time - target_t) <= EDITOR_MCP_SEQ_KEY_EPS)
									post.events.erase(post.events.begin() + static_cast<ptrdiff_t>(i - 1));
							}
						}
					}

					if (params.contains("names") && params["names"].is_array())
					{
						for (const nlohmann::json& n_j : params["names"])
						{
							if (!n_j.is_string())
								continue;

							const string_t target_n = to_lower_str(n_j.get<std::string>());

							for (size_t i = post.events.size(); i > 0; --i)
							{
								if (to_lower_str(post.events[i - 1].name) == target_n)
									post.events.erase(post.events.begin() + static_cast<ptrdiff_t>(i - 1));
							}
						}
					}
				}
				else if (action == "upsert" || action == "replace")
				{
					if (action == "replace")
						post.events.resize(0);

					if (!params.contains("items") || !params["items"].is_array())
					{
						out_error = "events upsert/replace requires 'items' array";
						return false;
					}

					for (const nlohmann::json& item : params["items"])
					{
						if (!item.is_object() || !item.contains("time") || !item["time"].is_number() || !item.contains("name") || !item["name"].is_string())
						{
							out_error = "each event item requires numeric 'time' and string 'name'";
							return false;
						}

						sequence_event_t ev	 = {};
						ev.time				 = math::max(item["time"].get<f32>(), 0.0f);
						const string_t ename = item["name"].get<std::string>();
						const size_t   len	 = math::min(ename.size(), static_cast<size_t>(SEQUENCE_EVENT_NAME_CAPACITY - 1));
						SFG_MEMCPY(ev.name, ename.data(), len);
						ev.name[len] = '\0';
						ev.event_id	 = hashing_t::to_sid(static_cast<const char*>(ev.name));

						if (item.contains("param_type") && item["param_type"].is_string())
						{
							if (!parse_event_param_type(item["param_type"].get<std::string>(), ev.param_type))
							{
								out_error = "unknown event param_type (expected: none, boolean, f32, u32, string)";
								return false;
							}
						}

						ev.param_bool = item.value<bool>("param_bool", false);
						ev.param_f32  = item.value<f32>("param_f32", 0.0f);
						ev.param_u32  = item.value<u32>("param_u32", 0u);

						if (item.contains("param_string") && item["param_string"].is_string())
						{
							const string_t ps	= item["param_string"].get<std::string>();
							const size_t   plen = math::min(ps.size(), static_cast<size_t>(SEQUENCE_EVENT_PARAM_STRING_CAPACITY - 1));
							SFG_MEMCPY(ev.param_string, ps.data(), plen);
							ev.param_string[plen] = '\0';
						}

						bool replaced = false;

						for (sequence_event_t& existing : post.events)
						{
							if (existing.event_id == ev.event_id && math::abs(existing.time - ev.time) <= EDITOR_MCP_SEQ_KEY_EPS)
							{
								existing = ev;
								replaced = true;
								break;
							}
						}

						if (!replaced)
							post.events.push_back(ev);
					}
				}
				else
				{
					out_error = "unknown sequencer_markers action (expected: upsert, replace, remove, clear)";
					return false;
				}
			}
			else
			{
				out_error = "sequencer_markers requires 'target' ('camera_cuts' or 'events')";
				return false;
			}

			normalize_sequence_def(post);

			if (!editor_command_sequence_edit_t::edit(seq_guid, previous, post, "MCP Edit Sequence Markers"))
			{
				out_error = "failed to commit sequence markers edit";
				return false;
			}

			nlohmann::json saved_json = nlohmann::json::object();
			reflection_registry_t::get().type_to_json(type_id_t<sequence_def_t>::value, &post, nullptr, saved_json);

			out_result				  = nlohmann::json::object();
			out_result["guid"]		  = seq_guid;
			out_result["target"]	  = target;
			out_result["camera_cuts"] = saved_json.value("camera_cuts", nlohmann::json::array());
			out_result["events"]	  = saved_json.value("events", nlohmann::json::array());
			return true;
		}
	}

	bool editor_mcp_dispatch_sequencer_method(const string_t& method, const nlohmann::json& params, bool& out_ok, nlohmann::json& out_result, string_t& out_error)
	{
		if (method == "sequencer_get")
		{
			out_ok = handle_sequencer_get(params, out_result, out_error);
			return true;
		}

		if (method == "sequencer_control")
		{
			out_ok = handle_sequencer_control(params, out_result, out_error);
			return true;
		}

		if (method == "sequencer_edit")
		{
			out_ok = handle_sequencer_edit(params, out_result, out_error);
			return true;
		}

		if (method == "sequencer_bind_slot")
		{
			out_ok = handle_sequencer_bind_slot(params, out_result, out_error);
			return true;
		}

		if (method == "sequencer_track")
		{
			out_ok = handle_sequencer_track(params, out_result, out_error);
			return true;
		}

		if (method == "sequencer_markers")
		{
			out_ok = handle_sequencer_markers(params, out_result, out_error);
			return true;
		}

		return false;
	}
}
