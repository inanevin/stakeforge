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

#include "editor/ui/widgets/sequencer/editor_widget_sequencer.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
#define SEQUENCER_KEY_MATCH_EPS		 0.005f
#define SEQUENCER_ADD_TRACK_CMD_BASE 1000
#define SEQUENCER_ADD_TRANSFORM_ALL	 999
#define SEQUENCER_SLOT_BIND_SELECTED 997
#define SEQUENCER_SLOT_CLEAR_BINDING 998

	namespace
	{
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

		bool resolve_track_field_offset(sid_t component_type_id, const sid_t* field_path, u8 field_path_depth, size_t& out_offset)
		{
			out_offset = 0;

			if (component_type_id == NULL_SID || field_path_depth == 0 || field_path_depth > SEQUENCE_MAX_FIELD_PATH_DEPTH)
				return false;

			const reflection_registry_t& registry	  = reflection_registry_t::get();
			const reflected_type_t*		 current_type = registry.find_type(component_type_id);

			if (current_type == nullptr)
				return false;

			size_t total_offset = 0;

			for (u8 depth = 0; depth < field_path_depth; ++depth)
			{
				const reflected_field_t* matched = nullptr;

				for (u32 i = current_type->fields.start; i < current_type->fields.end; ++i)
				{
					const reflected_field_t* candidate = registry.get_field(i);

					if (candidate != nullptr && candidate->field_identifier == field_path[depth])
					{
						matched = candidate;
						break;
					}
				}

				if (matched == nullptr)
					return false;

				total_offset += matched->offset;

				if (depth + 1 < field_path_depth)
				{
					if (matched->value_type != reflected_value_type_e::object)
						return false;

					current_type = registry.find_type(matched->sub_type_id);

					if (current_type == nullptr)
						return false;
				}
			}

			out_offset = total_offset;
			return true;
		}

		string_t build_track_display_name(const sequence_track_def_t& track)
		{
			switch (track.kind)
			{
			case sequence_track_kind_e::transform_pos:
				return track.use_spline ? "Transform > Position (Spline)" : "Transform > Position";
			case sequence_track_kind_e::transform_rot:
				return "Transform > Rotation";
			case sequence_track_kind_e::transform_scale:
				return "Transform > Scale";
			case sequence_track_kind_e::entity_enabled:
				return "Entity > Enabled";
			case sequence_track_kind_e::audio_trigger:
				return "Audio > Trigger";
			case sequence_track_kind_e::particle_trigger:
				return "Particle > Trigger";
			case sequence_track_kind_e::look_at:
				return "Transform > Look-At";
			case sequence_track_kind_e::animation_clip:
				return "Animation > Clips";
			case sequence_track_kind_e::reflected_property: {
				const reflection_registry_t& registry = reflection_registry_t::get();
				const reflected_type_t*		 type	  = registry.find_type(track.component_type_id);

				if (type == nullptr)
					return "Property";

				string_t				label		 = type->display_name != nullptr ? type->display_name : type->name;
				const reflected_type_t* current_type = type;

				for (u8 depth = 0; depth < track.field_path_depth && current_type != nullptr; ++depth)
				{
					const reflected_field_t* matched = nullptr;

					for (u32 i = current_type->fields.start; i < current_type->fields.end; ++i)
					{
						const reflected_field_t* f = registry.get_field(i);

						if (f != nullptr && f->field_identifier == track.field_path[depth])
						{
							matched = f;
							break;
						}
					}

					if (matched == nullptr)
						break;

					label += " > ";
					label += matched->display_name != nullptr ? matched->display_name : matched->name;

					if (depth + 1 < track.field_path_depth && matched->value_type == reflected_value_type_e::object)
						current_type = registry.find_type(matched->sub_type_id);
					else
						current_type = nullptr;
				}

				return label;
			}
			default:
				return "Track";
			}
		}

		void collect_component_fields_recursive(const reflected_type_t&			 type,
												sid_t							 component_type_id,
												const char*						 prefix,
												const sid_t*					 parent_path,
												u8								 depth,
												vector_t<sid_t>&				 out_comp_ids,
												vector_t<sid_t>&				 out_res_subtypes,
												vector_t<string_t>&				 out_labels,
												vector_t<u8>&					 out_depths,
												vector_t<sequence_value_type_e>& out_types,
												vector_t<sid_t>&				 out_flat_paths)
		{
			if (depth >= SEQUENCE_MAX_FIELD_PATH_DEPTH)
				return;

			const reflection_registry_t& registry = reflection_registry_t::get();

			for (u32 i = type.fields.start; i < type.fields.end; ++i)
			{
				const reflected_field_t* field = registry.get_field(i);

				if (field == nullptr || field->flags.is_set(reflected_field_flag_no_ui))
					continue;

				sid_t path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};

				for (u8 d = 0; d < depth; ++d)
					path[d] = parent_path[d];

				path[depth] = field->field_identifier;

				const char* field_label = field->display_name != nullptr ? field->display_name : field->name;
				string_t	full_label	= prefix != nullptr && prefix[0] != '\0' ? (string_t(prefix) + " > " + field_label) : string_t(field_label);

				const sequence_value_type_e mapped = map_reflected_field_to_sequence_type(*field);

				if (mapped != sequence_value_type_e::invalid)
				{
					out_comp_ids.push_back(component_type_id);
					out_res_subtypes.push_back(mapped == sequence_value_type_e::resource_handle ? field->sub_type_id : NULL_SID);
					out_labels.push_back(std::move(full_label));
					out_depths.push_back(static_cast<u8>(depth + 1));
					out_types.push_back(mapped);

					for (u8 d = 0; d < SEQUENCE_MAX_FIELD_PATH_DEPTH; ++d)
						out_flat_paths.push_back(path[d]);

					continue;
				}

				if (field->value_type == reflected_value_type_e::object && depth + 1 < SEQUENCE_MAX_FIELD_PATH_DEPTH)
				{
					const reflected_type_t* nested = registry.find_type(field->sub_type_id);

					if (nested != nullptr)
						collect_component_fields_recursive(*nested, component_type_id, full_label.c_str(), path, static_cast<u8>(depth + 1), out_comp_ids, out_res_subtypes, out_labels, out_depths, out_types, out_flat_paths);
				}
			}
		}
	}

	u16 editor_widget_sequencer_t::ensure_slot_for_entity(entity_id_t entity, bool& out_modified_sequence)
	{
		world_t* world = get_world();

		if (world == nullptr || entity == NULL_ENTITY_ID || !world->is_alive(entity) || _active_player_entity == NULL_ENTITY_ID || !world->is_alive(_active_player_entity))
			return UINT16_MAX;

		// check if an existing slot already resolves to this entity
		for (u16 i = 0; i < static_cast<u16>(_sequence.slots.size()); ++i)
		{
			if (resolve_slot_entity(i) == entity)
				return i;
		}

		if (_sequence.slots.size() >= SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
			return UINT16_MAX;

		const char* raw_name = world->get_entity_name(entity);
		const char* base	 = (raw_name != nullptr && raw_name[0] != '\0') ? raw_name : "Entity";
		string_t	slot_str = base;
		sid_t		slot_id	 = hashing_t::to_sid(slot_str.c_str());
		u32			suffix	 = 1;

		while (true)
		{
			bool collision = false;

			for (const sequence_slot_t& existing : _sequence.slots)
			{
				if (existing.slot_id == slot_id)
				{
					collision = true;
					break;
				}
			}

			if (!collision)
				break;

			char buf[SEQUENCE_SLOT_NAME_CAPACITY] = {};
			std::snprintf(buf, sizeof(buf), "%s_%u", base, suffix++);
			slot_str = buf;
			slot_id	 = hashing_t::to_sid(slot_str.c_str());
		}

		sequence_slot_t slot = {};
		slot.slot_id		 = slot_id;
		slot.bind_to_self	 = entity == _active_player_entity;

		const size_t copy_len = math::min(slot_str.size(), static_cast<size_t>(SEQUENCE_SLOT_NAME_CAPACITY - 1));
		SFG_MEMCPY(slot.name, slot_str.data(), copy_len);
		slot.name[copy_len] = '\0';

		const u16 slot_index = static_cast<u16>(_sequence.slots.size());
		_sequence.slots.push_back(slot);
		_slot_expanded.push_back(1);
		out_modified_sequence = true;

		if (!slot.bind_to_self)
		{
			component_sequence_player_t* player = world->get_component_table<component_sequence_player_t>().find_as<component_sequence_player_t>(_active_player_entity);

			if (player != nullptr)
			{
				const entity_guid_t target_guid = world->get_entity_guid(entity);
				bool				updated		= false;

				for (size_t i = 0; i < player->bindings.size(); ++i)
				{
					if (player->bindings[i].slot_id == slot_id)
					{
						player->bindings[i].target_entity = target_guid;
						updated							  = true;
						break;
					}
				}

				if (!updated && player->bindings.size() < SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
					player->bindings.push_back({.slot_id = slot_id, .target_entity = target_guid});

				world->get_sequence_controller().invalidate_bindings();
				editor_world_controller_t::get().mark_world_dirty(_edit_world);

				if (editor_panel_t* inspector = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR))
					static_cast<editor_panel_inspector_t*>(inspector)->refresh_component_reflection(type_id_t<component_sequence_player_t>::value);
			}
		}

		return slot_index;
	}

	void editor_widget_sequencer_t::bind_slot_to_entity(u16 slot_index, entity_id_t entity)
	{
		world_t* world = get_world();

		if (world == nullptr || slot_index >= _sequence.slots.size() || _active_player_entity == NULL_ENTITY_ID || !world->is_alive(_active_player_entity))
			return;

		component_sequence_player_t* player = world->get_component_table<component_sequence_player_t>().find_as<component_sequence_player_t>(_active_player_entity);

		if (player == nullptr)
			return;

		const sequence_slot_t& slot	   = _sequence.slots[slot_index];
		const sid_t			   slot_id = slot.slot_id != NULL_SID ? slot.slot_id : hashing_t::to_sid(static_cast<const char*>(slot.name));

		restore_base_state();

		size_t existing = SIZE_MAX;

		for (size_t i = 0; i < player->bindings.size(); ++i)
		{
			if (player->bindings[i].slot_id == slot_id)
			{
				existing = i;
				break;
			}
		}

		if (entity == NULL_ENTITY_ID || !world->is_alive(entity))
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
			const entity_guid_t target_guid = world->get_entity_guid(entity);

			if (existing != SIZE_MAX)
				player->bindings[existing].target_entity = target_guid;
			else if (player->bindings.size() < SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
				player->bindings.push_back({.slot_id = slot_id, .target_entity = target_guid});
		}

		world->get_sequence_controller().invalidate_bindings();
		editor_world_controller_t::get().mark_world_dirty(_edit_world);

		if (editor_panel_t* inspector = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_INSPECTOR))
			static_cast<editor_panel_inspector_t*>(inspector)->refresh_component_reflection(type_id_t<component_sequence_player_t>::value);

		++_visual_revision;

		if (_active)
		{
			capture_base_state_for_sequence();
			apply_preview_state();
		}

		rebuild_rows();
	}

	entity_id_t editor_widget_sequencer_t::resolve_slot_entity(u16 slot_index) const
	{
		world_t* world = get_world();

		if (world == nullptr || slot_index >= _sequence.slots.size() || _active_player_entity == NULL_ENTITY_ID || !world->is_alive(_active_player_entity))
			return NULL_ENTITY_ID;

		const sequence_slot_t& slot = _sequence.slots[slot_index];

		if (slot.bind_to_self)
			return _active_player_entity;

		const component_sequence_player_t* player = world->get_component_table<component_sequence_player_t>().find_as_const<component_sequence_player_t>(_active_player_entity);

		if (player == nullptr)
			return NULL_ENTITY_ID;

		const sid_t slot_id = slot.slot_id != NULL_SID ? slot.slot_id : (slot.name[0] != '\0' ? hashing_t::to_sid(static_cast<const char*>(slot.name)) : NULL_SID);

		for (size_t i = 0; i < player->bindings.size(); ++i)
		{
			if (player->bindings[i].slot_id == slot_id && player->bindings[i].target_entity != NULL_ENTITY_GUID)
				return world->find_by_guid(player->bindings[i].target_entity);
		}

		return NULL_ENTITY_ID;
	}

	u32 editor_widget_sequencer_t::find_track(u16 slot_index, sequence_track_kind_e kind, sid_t component_type_id, const sid_t* field_path, u8 field_path_depth) const
	{
		for (u32 i = 0; i < static_cast<u32>(_sequence.tracks.size()); ++i)
		{
			const sequence_track_def_t& track = _sequence.tracks[i];

			if (track.slot_index != slot_index || track.kind != kind)
				continue;

			if (kind != sequence_track_kind_e::reflected_property)
				return i;

			if (track.component_type_id != component_type_id || track.field_path_depth != field_path_depth)
				continue;

			bool match = true;

			for (u8 d = 0; d < field_path_depth; ++d)
			{
				if (track.field_path[d] != field_path[d])
				{
					match = false;
					break;
				}
			}

			if (match)
				return i;
		}

		return UINT32_MAX;
	}

	bool editor_widget_sequencer_t::read_live_key_for_track(const sequence_track_def_t& track, entity_id_t target_entity, sequence_key_t& out_key) const
	{
		world_t* world = get_world();

		if (world == nullptr || target_entity == NULL_ENTITY_ID || !world->is_alive(target_entity))
			return false;

		switch (track.kind)
		{
		case sequence_track_kind_e::transform_pos: {
			const vec3f_t pos	= world->get_entity_pos_local(target_entity);
			out_key.float_value = vec4f_t(pos.x, pos.y, pos.z, 0.0f);
			return true;
		}
		case sequence_track_kind_e::transform_rot: {
			const quat_t rot	= world->get_entity_rot_local(target_entity);
			out_key.float_value = vec4f_t(rot.x, rot.y, rot.z, rot.w);
			return true;
		}
		case sequence_track_kind_e::transform_scale: {
			const vec3f_t scale = world->get_entity_scale_local(target_entity);
			out_key.float_value = vec4f_t(scale.x, scale.y, scale.z, 0.0f);
			return true;
		}
		case sequence_track_kind_e::entity_enabled: {
			out_key.raw_value = world->is_entity_enabled(target_entity) ? 1 : 0;
			out_key.ease	  = sequence_ease_e::step;
			return true;
		}
		case sequence_track_kind_e::audio_trigger: {
			const component_audio_source_t* audio = world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(target_entity);
			out_key.raw_value					  = audio != nullptr ? audio->audio : NULL_RESOURCE_HANDLE;
			out_key.float_value					  = vec4f_t(0.0f, audio != nullptr ? audio->volume : 1.0f, audio != nullptr ? audio->pitch : 1.0f, 0.0f);
			out_key.flags						  = static_cast<u8>(sequence_trigger_action_e::play);
			out_key.ease						  = sequence_ease_e::step;
			out_key.float_value.x				  = resolve_audio_clip_duration(track, out_key);
			return true;
		}
		case sequence_track_kind_e::particle_trigger: {
			out_key.raw_value = 0;
			out_key.flags	  = static_cast<u8>(sequence_trigger_action_e::play);
			out_key.ease	  = sequence_ease_e::step;
			return true;
		}
		case sequence_track_kind_e::look_at: {
			out_key.raw_value	= track.keys.empty() ? static_cast<u64>(SEQUENCE_CAMERA_CUT_NONE_SLOT) : track.keys.back().raw_value;
			out_key.float_value = track.keys.empty() ? vec4f_t(0.0f, 0.0f, 0.0f, 1.0f) : track.keys.back().float_value;
			out_key.ease		= sequence_ease_e::linear;
			return true;
		}
		case sequence_track_kind_e::animation_clip: {
			const component_animation_player_t* anim_player = world->get_component_table<component_animation_player_t>().find_as_const<component_animation_player_t>(target_entity);
			out_key.raw_value								= anim_player != nullptr ? anim_player->animation : NULL_RESOURCE_HANDLE;
			out_key.float_value								= vec4f_t(0.0f, 1.0f, 0.15f, 0.15f);
			out_key.param_ms								= 0;
			out_key.flags									= SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE;
			out_key.ease									= sequence_ease_e::linear;
			out_key.float_value.x							= resolve_anim_clip_duration(out_key);
			return true;
		}
		case sequence_track_kind_e::reflected_property: {
			ecs_component_table_t* table = world->find_component_table(track.component_type_id);

			if (table == nullptr || !table->has(target_entity))
				return false;

			size_t offset = 0;

			if (!resolve_track_field_offset(track.component_type_id, track.field_path, track.field_path_depth, offset))
				return false;

			const u8* ptr = static_cast<const u8*>(table->get(target_entity)) + offset;

			switch (track.value_type)
			{
			case sequence_value_type_e::f32: {
				f32 v = 0.0f;
				SFG_MEMCPY(&v, ptr, sizeof(f32));
				out_key.float_value = vec4f_t(v, 0.0f, 0.0f, 0.0f);
				return true;
			}
			case sequence_value_type_e::vec2f: {
				vec2f_t v = vec2f_t::zero;
				SFG_MEMCPY(&v, ptr, sizeof(vec2f_t));
				out_key.float_value = vec4f_t(v.x, v.y, 0.0f, 0.0f);
				return true;
			}
			case sequence_value_type_e::vec3f: {
				vec3f_t v = vec3f_t::zero;
				SFG_MEMCPY(&v, ptr, sizeof(vec3f_t));
				out_key.float_value = vec4f_t(v.x, v.y, v.z, 0.0f);
				return true;
			}
			case sequence_value_type_e::vec4f: {
				SFG_MEMCPY(&out_key.float_value, ptr, sizeof(vec4f_t));
				return true;
			}
			case sequence_value_type_e::color: {
				color_t c = color_t::white;
				SFG_MEMCPY(&c, ptr, sizeof(color_t));
				out_key.float_value = c.to_vector();
				return true;
			}
			case sequence_value_type_e::quat: {
				quat_t q = quat_t::identity;
				SFG_MEMCPY(&q, ptr, sizeof(quat_t));
				out_key.float_value = vec4f_t(q.x, q.y, q.z, q.w);
				return true;
			}
			case sequence_value_type_e::boolean: {
				bool b = false;
				SFG_MEMCPY(&b, ptr, sizeof(bool));
				out_key.raw_value = b ? 1 : 0;
				out_key.ease	  = sequence_ease_e::step;
				return true;
			}
			case sequence_value_type_e::i8: {
				i8 v = 0;
				SFG_MEMCPY(&v, ptr, sizeof(i8));
				out_key.raw_value = static_cast<u64>(static_cast<i64>(v));
				return true;
			}
			case sequence_value_type_e::u8: {
				u8 v = 0;
				SFG_MEMCPY(&v, ptr, sizeof(u8));
				out_key.raw_value = static_cast<u64>(v);
				return true;
			}
			case sequence_value_type_e::i16: {
				i16 v = 0;
				SFG_MEMCPY(&v, ptr, sizeof(i16));
				out_key.raw_value = static_cast<u64>(static_cast<i64>(v));
				return true;
			}
			case sequence_value_type_e::u16: {
				u16 v = 0;
				SFG_MEMCPY(&v, ptr, sizeof(u16));
				out_key.raw_value = static_cast<u64>(v);
				return true;
			}
			case sequence_value_type_e::i32: {
				i32 v = 0;
				SFG_MEMCPY(&v, ptr, sizeof(i32));
				out_key.raw_value = static_cast<u64>(static_cast<i64>(v));
				return true;
			}
			case sequence_value_type_e::u32: {
				u32 v = 0;
				SFG_MEMCPY(&v, ptr, sizeof(u32));
				out_key.raw_value = static_cast<u64>(v);
				return true;
			}
			case sequence_value_type_e::i64: {
				i64 v = 0;
				SFG_MEMCPY(&v, ptr, sizeof(i64));
				out_key.raw_value = static_cast<u64>(v);
				return true;
			}
			case sequence_value_type_e::u64:
			case sequence_value_type_e::resource_handle: {
				SFG_MEMCPY(&out_key.raw_value, ptr, sizeof(u64));

				if (track.value_type == sequence_value_type_e::resource_handle)
					out_key.ease = sequence_ease_e::step;

				return true;
			}
			default:
				return false;
			}
		}
		default:
			return false;
		}
	}

	void editor_widget_sequencer_t::upsert_key_on_track(u32 track_index, const sequence_key_t& key)
	{
		if (track_index >= _sequence.tracks.size())
			return;

		vector_t<sequence_key_t>& keys = _sequence.tracks[track_index].keys;

		for (sequence_key_t& existing : keys)
		{
			if (math::abs(existing.time - key.time) <= SEQUENCER_KEY_MATCH_EPS)
			{
				const sequence_ease_e prev_ease = existing.ease;
				existing						= key;
				existing.ease					= prev_ease;
				return;
			}
		}

		keys.push_back(key);
		std::stable_sort(keys.begin(), keys.end(), [](const sequence_key_t& left, const sequence_key_t& right) { return left.time < right.time; });
	}

	void editor_widget_sequencer_t::clear_rows()
	{
		if (_ui != nullptr)
		{
			editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui);

			for (const row_t& row : _rows)
			{
				if (tc != nullptr)
				{
					if (row.solo_btn != NULL_WIDGET)
						tc->clear_tooltip(row.solo_btn);

					if (row.mute_btn != NULL_WIDGET)
						tc->clear_tooltip(row.mute_btn);
				}

				if (row.left_root != NULL_WIDGET)
					_ui->deallocate_widget(row.left_root);

				if (row.right_root != NULL_WIDGET)
					_ui->deallocate_widget(row.right_root);
			}
		}

		_rows.resize(0);
	}

	bool editor_widget_sequencer_t::has_any_solo_track() const
	{
		for (u8 s : _track_solo)
		{
			if (s != 0)
				return true;
		}

		return false;
	}

	bool editor_widget_sequencer_t::is_track_solo(u32 track_index) const
	{
		return track_index < _track_solo.size() && _track_solo[track_index] != 0;
	}

	bool editor_widget_sequencer_t::is_track_suppressed(u32 track_index) const
	{
		if (track_index >= _sequence.tracks.size())
			return true;

		if (has_any_solo_track())
			return !is_track_solo(track_index);

		return _sequence.tracks[track_index].muted;
	}

	void editor_widget_sequencer_t::rebuild_rows()
	{
		clear_rows();

		if (_ui == nullptr)
			return;

		const bool has_sequence = _active_sequence_guid != NULL_SID;
		_ui->get_tree().set_visible(_empty_label, !has_sequence);

		if (!has_sequence)
			return;

		if (_slot_expanded.size() < _sequence.slots.size())
			_slot_expanded.resize(_sequence.slots.size(), 1);

		if (_track_solo.size() != _sequence.tracks.size())
			_track_solo.resize(_sequence.tracks.size(), 0);

		const bool	 has_filter	 = !_search_filter.empty();
		const char*	 filter_str	 = _search_filter.c_str();
		const size_t filter_size = _search_filter.size();

		// reserve full size upfront so row_t pointers stored in paint/input user_data remain stable
		const size_t max_rows = 2 + _sequence.slots.size() + _sequence.tracks.size();
		_rows.reserve(max_rows);

		bool alt = false;

		// sequence-level Camera Cuts row
		bool show_camera_cuts = !has_filter || string_util::contains_case_insensitive("Camera Cuts", 11, filter_str, filter_size);

		if (!show_camera_cuts)
		{
			for (const sequence_camera_cut_t& cut : _sequence.camera_cuts)
			{
				const char* cam_name = cut.slot_index < _sequence.slots.size() ? _sequence.slots[cut.slot_index].name : "Gameplay Cam";

				if (string_util::contains_case_insensitive(cam_name, std::strlen(cam_name), filter_str, filter_size))
				{
					show_camera_cuts = true;
					break;
				}
			}
		}

		if (show_camera_cuts)
		{
			_rows.push_back({
				.owner	   = this,
				.row_index = static_cast<u32>(_rows.size()),
				.kind	   = row_kind_e::camera_cuts,
				.is_alt	   = alt,
			});
			alt = !alt;
		}

		// sequence-level Events row
		bool show_events = !has_filter || string_util::contains_case_insensitive("Events", 6, filter_str, filter_size);

		if (!show_events)
		{
			for (const sequence_event_t& ev : _sequence.events)
			{
				if (string_util::contains_case_insensitive(ev.name, std::strlen(ev.name), filter_str, filter_size))
				{
					show_events = true;
					break;
				}
			}
		}

		if (show_events)
		{
			_rows.push_back({
				.owner	   = this,
				.row_index = static_cast<u32>(_rows.size()),
				.kind	   = row_kind_e::events,
				.is_alt	   = alt,
			});
			alt = !alt;
		}

		for (u16 slot_idx = 0; slot_idx < static_cast<u16>(_sequence.slots.size()); ++slot_idx)
		{
			const char* slot_name	   = _sequence.slots[slot_idx].name[0] != '\0' ? _sequence.slots[slot_idx].name : "Slot";
			const bool	slot_matches   = !has_filter || string_util::contains_case_insensitive(slot_name, std::strlen(slot_name), filter_str, filter_size);
			bool		any_track_hits = false;

			if (has_filter && !slot_matches)
			{
				for (u32 track_idx = 0; track_idx < static_cast<u32>(_sequence.tracks.size()); ++track_idx)
				{
					if (_sequence.tracks[track_idx].slot_index != slot_idx)
						continue;

					const string_t trk_name = build_track_display_name(_sequence.tracks[track_idx]);

					if (string_util::contains_case_insensitive(trk_name.c_str(), trk_name.size(), filter_str, filter_size))
					{
						any_track_hits = true;
						break;
					}
				}

				if (!any_track_hits)
					continue;
			}

			_rows.push_back({
				.owner		= this,
				.row_index	= static_cast<u32>(_rows.size()),
				.slot_index = slot_idx,
				.kind		= row_kind_e::slot_header,
				.is_alt		= false,
			});

			if (!has_filter && _slot_expanded[slot_idx] == 0)
				continue;

			for (u32 track_idx = 0; track_idx < static_cast<u32>(_sequence.tracks.size()); ++track_idx)
			{
				if (_sequence.tracks[track_idx].slot_index != slot_idx)
					continue;

				if (has_filter && !slot_matches)
				{
					const string_t trk_name = build_track_display_name(_sequence.tracks[track_idx]);

					if (!string_util::contains_case_insensitive(trk_name.c_str(), trk_name.size(), filter_str, filter_size))
						continue;
				}

				_rows.push_back({
					.owner		 = this,
					.row_index	 = static_cast<u32>(_rows.size()),
					.track_index = track_idx,
					.slot_index	 = slot_idx,
					.kind		 = row_kind_e::track,
					.is_alt		 = alt,
				});
				alt = !alt;
			}
		}

		for (row_t& row : _rows)
			create_row_widgets(row);

		update_timeline_content_width();
	}

	void editor_widget_sequencer_t::create_row_widgets(row_t& row)
	{
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		// left row widget
		row.left_root = _ui->allocate_widget();
		tree.attach(_left_body, row.left_root);
		tree.draw_order(row.left_root) = tree.draw_order(_left_body) + 1;

		ui::layout_in_t& l_in = tree.in(row.left_root);
		l_in.flags |= ui::wf_input | ui::wf_focusable;
		l_in.size_mode_x   = ui::axis_mode_e::parent_relative;
		l_in.size_mode_y   = ui::axis_mode_e::fixed;
		l_in.size_value	   = {1.0f, theme.item_height};
		l_in.flow		   = ui::flow_e::row;
		l_in.child_spacing = theme.item_spacing * 0.5f;
		l_in.child_margins = {0.0f, theme.margin_horizontal, 0.0f, row.kind == row_kind_e::track ? theme.margin_horizontal + theme.indent_horizontal * 2.0f : theme.margin_horizontal};

		if (row.kind == row_kind_e::slot_header)
		{
			paint.set_rect(row.left_root,
						   {
							   .fill_color_a	  = theme.color_fold_header_a,
							   .fill_color_b	  = theme.color_fold_header_a,
							   .outline_color	  = theme.color_divider_dark,
							   .outline_thickness = theme.outline_thickness,
						   });
			paint.set_hover_color(row.left_root, theme.color_fold_header_hover);
			paint.set_press_color(row.left_root, theme.color_panel);
		}
		else
		{
			editor_misc_widgets_t::set_tree_row_background(*_ui, row.left_root, row.is_alt ? editor_tree_row_style_e::odd : editor_tree_row_style_e::even);
		}

		_ui->get_input().set_listener(row.left_root,
									  {
										  .on_click	 = on_row_left_click,
										  .on_key	 = on_row_key,
										  .on_wheel	 = on_left_row_wheel,
										  .user_data = &row,
									  });

		// fold chevron on slot headers
		if (row.kind == row_kind_e::slot_header)
		{
			row.fold_icon = _ui->allocate_widget();
			tree.attach(row.left_root, row.fold_icon);
			tree.draw_order(row.fold_icon) = tree.draw_order(row.left_root) + 1;

			ui::layout_in_t& f_in = tree.in(row.fold_icon);
			f_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			f_in.pos_value.y	  = 0.5f;
			f_in.anchor_y		  = ui::anchor_e::center;
			f_in.size_mode_x	  = ui::axis_mode_e::fixed;
			f_in.size_mode_y	  = ui::axis_mode_e::fixed;
			f_in.size_value		  = {theme.item_height, theme.item_height};

			const ui::widget_id_t fold_icon_text = _ui->allocate_widget();
			tree.attach(row.fold_icon, fold_icon_text);
			tree.draw_order(fold_icon_text) = tree.draw_order(row.left_root) + 1;

			ui::layout_in_t& ft_in = tree.in(fold_icon_text);
			ft_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
			ft_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
			ft_in.pos_value		   = {0.5f, 0.5f};
			ft_in.anchor_x		   = ui::anchor_e::center;
			ft_in.anchor_y		   = ui::anchor_e::center;
			ft_in.size_mode_x	   = ui::axis_mode_e::fixed;
			ft_in.size_mode_y	   = ui::axis_mode_e::fixed;

			editor_misc_widgets_t::set_tree_fold_icon(*_ui, fold_icon_text, true, _slot_expanded[row.slot_index] != 0, theme.color_fold_icon);
		}

		// label
		const ui::widget_id_t label = _ui->allocate_widget();
		tree.attach(row.left_root, label);
		tree.draw_order(label) = tree.draw_order(row.left_root) + 1;

		ui::layout_in_t& lbl_in = tree.in(label);
		lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		lbl_in.pos_value.y		= 0.5f;
		lbl_in.anchor_y			= ui::anchor_e::center;
		lbl_in.size_mode_x		= ui::axis_mode_e::fill;
		lbl_in.size_mode_y		= ui::axis_mode_e::fixed;

		string_t row_text	= {};
		vec4f_t	 text_color = theme.color_text0;

		if (row.kind == row_kind_e::camera_cuts)
		{
			row_text   = "Camera Cuts";
			text_color = theme.color_accent1_light;
		}
		else if (row.kind == row_kind_e::events)
		{
			row_text   = "Events";
			text_color = theme.color_accent2;
		}
		else if (row.kind == row_kind_e::slot_header)
		{
			const sequence_slot_t& slot		 = _sequence.slots[row.slot_index];
			const entity_id_t	   bound_ent = resolve_slot_entity(row.slot_index);
			row_text						 = slot.name[0] != '\0' ? slot.name : "Slot";

			if (bound_ent == NULL_ENTITY_ID)
			{
				row_text += " [Unbound]";
				text_color = theme.color_accent_warn;
			}
		}
		else
		{
			const sequence_track_def_t& track = _sequence.tracks[row.track_index];
			row_text						  = build_track_display_name(track);
			text_color						  = is_track_solo(row.track_index) ? theme.color_highlight : theme.color_text_label;

			if (is_track_suppressed(row.track_index))
				text_color.w *= 0.45f;
		}

		_ui->set_widget_text(label, row_text.c_str());
		paint.set_text(label,
					   _ui->widget_text(label),
					   _ui->widget_text_len(label),
					   {
						   .font		= theme.font_default,
						   .color		= text_color,
						   .point_size	= theme.text_default_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		// right-aligned inline action buttons (mute, + track / + cut / + event, and remove x)
		const ui::widget_id_t actions = _ui->allocate_widget();
		tree.attach(row.left_root, actions);
		tree.draw_order(actions) = tree.draw_order(row.left_root) + 1;

		ui::layout_in_t& actions_in = tree.in(actions);
		actions_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
		actions_in.pos_value.x		= 1.0f;
		actions_in.anchor_x			= ui::anchor_e::end;
		actions_in.size_mode_x		= ui::axis_mode_e::sum_children;
		actions_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		actions_in.size_value		= {0.0f, 1.0f};
		actions_in.flow				= ui::flow_e::row;
		actions_in.child_spacing	= theme.item_spacing * 0.5f;

		if (row.kind == row_kind_e::track)
		{
			const bool	  solo		= is_track_solo(row.track_index);
			const char*	  solo_icon = solo ? ICON_FILLED_CIRCLE : ICON_EMPTY_CIRCLE;
			const vec4f_t solo_col	= solo ? theme.color_highlight : theme.color_text2;
			row.solo_btn			= editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, solo_icon, theme.checkbox_size, solo_col, theme.color_text0, theme.color_highlight, theme.color_text2);
			_ui->get_input().set_listener(row.solo_btn, {.on_click = on_row_solo_click, .user_data = &row});

			const bool	  muted		= _sequence.tracks[row.track_index].muted;
			const char*	  mute_icon = muted ? ICON_EYE_CROSS : ICON_EYE;
			const vec4f_t mute_col	= muted ? theme.color_accent_warn : theme.color_text2;
			row.mute_btn			= editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, mute_icon, theme.checkbox_size, mute_col, theme.color_text0, theme.color_accent_warn, theme.color_text2);
			_ui->get_input().set_listener(row.mute_btn, {.on_click = on_row_mute_click, .user_data = &row});

			if (editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui))
			{
				tc->set_tooltip(row.solo_btn, {.text = "Isolate Track (Preview)"});
				tc->set_tooltip(row.mute_btn, {.text = "Mute Track"});
			}
		}
		else
		{
			row.action_btn = editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, ICON_PLUS, theme.checkbox_size, theme.color_text1, theme.color_text0, theme.color_accent0_light, theme.color_text2);
			_ui->get_input().set_listener(row.action_btn, {.on_click = on_row_action_click, .user_data = &row});
		}

		if (row.kind == row_kind_e::slot_header || row.kind == row_kind_e::track)
		{
			row.remove_btn = editor_icon_widgets_t::add_naked_icon_button(*_ui, actions, ICON_CROSS, theme.checkbox_size, theme.color_text2, theme.color_accent_err_light, theme.color_accent_err, theme.color_text2);
			_ui->get_input().set_listener(row.remove_btn, {.on_click = on_row_remove_click, .user_data = &row});
		}

		// right dopesheet lane widget
		row.right_root = _ui->allocate_widget();
		tree.attach(_right_content, row.right_root);
		tree.draw_order(row.right_root) = tree.draw_order(_right_body) + 1;

		ui::layout_in_t& r_in = tree.in(row.right_root);
		r_in.flags |= ui::wf_input | ui::wf_focusable;
		r_in.size_mode_x = ui::axis_mode_e::parent_relative;
		r_in.size_mode_y = ui::axis_mode_e::fixed;
		r_in.size_value	 = {1.0f, theme.item_height};

		paint.set_custom(row.right_root, draw_row_lane, &row);
		_ui->get_input().set_listener(row.right_root,
									  {
										  .on_press		   = on_lane_press,
										  .on_release	   = on_lane_release,
										  .on_double_click = on_lane_double_click,
										  .on_hover_exit   = on_lane_hover_exit,
										  .on_hover_move   = on_lane_hover_move,
										  .on_drag		   = on_lane_drag,
										  .on_key		   = on_row_key,
										  .on_wheel		   = on_row_wheel,
										  .user_data	   = &row,
									  });
	}

	void editor_widget_sequencer_t::open_add_track_menu(u16 slot_index, const vec2f_t& pos)
	{
		if (slot_index >= _sequence.slots.size())
			return;

		close_context_menu();

		_menu_kind		 = context_menu_kind_e::add_track;
		_menu_slot_index = slot_index;
		_menu_add_track_options.resize(0);
		_menu_root_rows.resize(0);
		_menu_child_rows.resize(0);

		const auto push_option = [&](const char* label, sequence_track_kind_e kind, sequence_value_type_e value_type, sid_t comp_id, sid_t res_sub, const sid_t* path, u8 depth) -> u16 {
			const u16		   cmd = static_cast<u16>(SEQUENCER_ADD_TRACK_CMD_BASE + _menu_add_track_options.size());
			add_track_option_t opt{
				.label				  = label,
				.component_type_id	  = comp_id,
				.resource_sub_type_id = res_sub,
				.field_path_depth	  = depth,
				.kind				  = kind,
				.value_type			  = value_type,
			};

			if (path != nullptr && depth > 0)
				SFG_MEMCPY(opt.field_path, path, sizeof(sid_t) * depth);

			_menu_add_track_options.push_back(std::move(opt));
			return cmd;
		};

		// built-in transform, enabled, animation, and trigger options
		const u16 cmd_pos	   = push_option("Position", sequence_track_kind_e::transform_pos, sequence_value_type_e::vec3f, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_rot	   = push_option("Rotation", sequence_track_kind_e::transform_rot, sequence_value_type_e::quat, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_scale	   = push_option("Scale", sequence_track_kind_e::transform_scale, sequence_value_type_e::vec3f, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_look_at  = push_option("Look-At Target", sequence_track_kind_e::look_at, sequence_value_type_e::u16, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_enabled  = push_option("Enabled", sequence_track_kind_e::entity_enabled, sequence_value_type_e::boolean, NULL_SID, NULL_SID, nullptr, 0);
		const u16 cmd_anim	   = push_option("Animation Clips", sequence_track_kind_e::animation_clip, sequence_value_type_e::resource_handle, NULL_SID, SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION, nullptr, 0);
		const u16 cmd_audio	   = push_option("Audio Trigger", sequence_track_kind_e::audio_trigger, sequence_value_type_e::resource_handle, NULL_SID, SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO, nullptr, 0);
		const u16 cmd_particle = push_option("Particle Trigger", sequence_track_kind_e::particle_trigger, sequence_value_type_e::u32, NULL_SID, NULL_SID, nullptr, 0);

		// collect reflected components & animatable fields on bound entity
		struct comp_submenu_span_t
		{
			const char* title		= nullptr;
			u32			child_start = 0;
			u16			child_count = 0;
		};

		vector_t<comp_submenu_span_t> comp_submenus		 = {};
		vector_t<u32>				  child_option_index = {};
		world_t*					  world				 = get_world();
		const entity_id_t			  entity			 = resolve_slot_entity(slot_index);

		if (world != nullptr && entity != NULL_ENTITY_ID && world->is_alive(entity))
		{
			const reflection_registry_t& registry = reflection_registry_t::get();

			for (const ecs_component_table_t& table : world->get_component_tables())
			{
				if (!table.has(entity))
					continue;

				const reflected_type_t* type = registry.find_type(table.get_type_id());

				if (type == nullptr || !type->flags.is_set(reflected_type_flag_component) || type->flags.is_set(reflected_type_flag_no_ui))
					continue;

				vector_t<sid_t>					comp_ids   = {};
				vector_t<sid_t>					res_subs   = {};
				vector_t<string_t>				labels	   = {};
				vector_t<u8>					depths	   = {};
				vector_t<sequence_value_type_e> val_types  = {};
				vector_t<sid_t>					flat_paths = {};

				collect_component_fields_recursive(*type, type->type_id, "", nullptr, 0, comp_ids, res_subs, labels, depths, val_types, flat_paths);

				if (labels.empty())
					continue;

				const u32 start_idx = static_cast<u32>(_menu_child_rows.size());

				for (size_t f = 0; f < labels.size(); ++f)
				{
					const u32 opt_idx = static_cast<u32>(_menu_add_track_options.size());
					const u16 cmd	  = push_option(labels[f].c_str(), sequence_track_kind_e::reflected_property, val_types[f], comp_ids[f], res_subs[f], &flat_paths[f * SEQUENCE_MAX_FIELD_PATH_DEPTH], depths[f]);
					_menu_child_rows.push_back({
						.text	 = nullptr,
						.command = cmd,
					});
					child_option_index.push_back(opt_idx);
				}

				comp_submenus.push_back({
					.title		 = type->display_name != nullptr ? type->display_name : type->name,
					.child_start = start_idx,
					.child_count = static_cast<u16>(labels.size()),
				});
			}
		}

		// resolve .c_str() text pointers only after _menu_add_track_options is done growing so SSO pointers never dangle
		for (size_t i = 0; i < child_option_index.size(); ++i)
			_menu_child_rows[i].text = _menu_add_track_options[child_option_index[i]].label.c_str();

		// add Transform submenu children
		const u32 transform_child_start = static_cast<u32>(_menu_child_rows.size());
		_menu_child_rows.push_back({.text = "All (Pos + Rot + Scale)", .command = SEQUENCER_ADD_TRANSFORM_ALL});
		_menu_child_rows.push_back({.text = "Position", .command = cmd_pos});
		_menu_child_rows.push_back({.text = "Rotation", .command = cmd_rot});
		_menu_child_rows.push_back({.text = "Scale", .command = cmd_scale});
		_menu_child_rows.push_back({.text = "Look-At Target", .command = cmd_look_at});

		// fix up child pointers now that _menu_child_rows will no longer reallocate
		_menu_root_rows.push_back({
			.text		 = "Transform",
			.children	 = _menu_child_rows.data() + transform_child_start,
			.child_count = 5,
		});
		_menu_root_rows.push_back({.text = "Entity > Enabled", .command = cmd_enabled});
		_menu_root_rows.push_back({.text = "Animation > Clips", .command = cmd_anim});
		_menu_root_rows.push_back({.text = "Audio > Trigger", .command = cmd_audio});
		_menu_root_rows.push_back({.text = "Particle > Trigger", .command = cmd_particle});

		if (!comp_submenus.empty())
		{
			_menu_root_rows.push_back({.text = "Components", .kind = editor_action_menu_row_kind_e::title});

			for (const comp_submenu_span_t& sub : comp_submenus)
			{
				_menu_root_rows.push_back({
					.text		 = sub.title,
					.children	 = _menu_child_rows.data() + sub.child_start,
					.child_count = sub.child_count,
				});
			}
		}

		_menu_root_rows.push_back({.text = "Slot Binding", .kind = editor_action_menu_row_kind_e::title});
		_menu_root_rows.push_back({.text = "Bind To Selected Entity", .command = SEQUENCER_SLOT_BIND_SELECTED});
		_menu_root_rows.push_back({.text = "Clear Binding", .command = SEQUENCER_SLOT_CLEAR_BINDING});

		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_context_menu_open = true;
		menu->request_action_menu({
			.style			   = make_default_action_menu_style(editor_theme_t::get()),
			.rows			   = _menu_root_rows.data(),
			.command_fn		   = on_context_menu_command,
			.command_user_data = this,
			.closed_fn		   = on_context_menu_closed,
			.closed_user_data  = this,
			.pos			   = pos,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::on_row_left_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (btn == ui::mouse_button_e::left && row.kind == row_kind_e::slot_header && row.slot_index < self._slot_expanded.size())
		{
			self._slot_expanded[row.slot_index] = self._slot_expanded[row.slot_index] == 0 ? 1 : 0;
			self.rebuild_rows();
			return;
		}

		if (btn == ui::mouse_button_e::right && row.kind == row_kind_e::slot_header)
			self.open_add_track_menu(row.slot_index, pos);
	}

	void editor_widget_sequencer_t::on_row_solo_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (row.kind != row_kind_e::track || row.track_index >= self._sequence.tracks.size())
			return;

		if (self._track_solo.size() != self._sequence.tracks.size())
			self._track_solo.resize(self._sequence.tracks.size(), 0);

		self._track_solo[row.track_index] = self._track_solo[row.track_index] == 0 ? 1 : 0;
		self.stop_all_preview_audio();
		self.restore_base_state();
		self.rebuild_rows();
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_row_mute_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (row.kind != row_kind_e::track || row.track_index >= self._sequence.tracks.size())
			return;

		const sequence_def_t previous				 = self._sequence;
		self._sequence.tracks[row.track_index].muted = !self._sequence.tracks[row.track_index].muted;
		self.commit_sequence_edit(previous, "Toggle Track Mute");
		self.restore_base_state();
		self.rebuild_rows();
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_row_action_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (row.kind == row_kind_e::slot_header)
		{
			self.open_add_track_menu(row.slot_index, pos);
			return;
		}

		if (row.kind == row_kind_e::camera_cuts)
		{
			self.open_camera_cut_context_menu(UINT32_MAX, self.snap_time(self._cursor_time), pos);
			return;
		}

		if (row.kind == row_kind_e::events)
		{
			const sequence_def_t previous							= self._sequence;
			sequence_event_t	 ev									= {};
			char				 name[SEQUENCE_EVENT_NAME_CAPACITY] = {};
			std::snprintf(name, sizeof(name), "Event_%zu", self._sequence.events.size() + 1);
			const size_t len = std::strlen(name);
			SFG_MEMCPY(ev.name, name, len + 1);
			ev.event_id = hashing_t::to_sid(static_cast<const char*>(ev.name));
			ev.time		= self.snap_time(self._cursor_time);

			self._sequence.events.push_back(ev);
			std::stable_sort(self._sequence.events.begin(), self._sequence.events.end(), [](const sequence_event_t& a, const sequence_event_t& b) { return a.time < b.time; });

			self.clear_selection();

			for (u32 i = 0; i < static_cast<u32>(self._sequence.events.size()); ++i)
			{
				if (self._sequence.events[i].event_id == ev.event_id && math::abs(self._sequence.events[i].time - ev.time) <= 0.0005f)
					self._selected_events.push_back(i);
			}

			self.commit_sequence_edit(previous, "Add Sequence Event");
			self.refresh_inspector();
			return;
		}
	}

	void editor_widget_sequencer_t::on_row_remove_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;
		const sequence_def_t	   prev = self._sequence;

		if (row.kind == row_kind_e::track && row.track_index < self._sequence.tracks.size())
		{
			self._sequence.tracks.erase(self._sequence.tracks.begin() + static_cast<ptrdiff_t>(row.track_index));

			if (row.track_index < self._track_solo.size())
				self._track_solo.erase(self._track_solo.begin() + static_cast<ptrdiff_t>(row.track_index));

			self.clear_selection();
			self.commit_sequence_edit(prev, "Remove Track");
			self.rebuild_rows();
			self.apply_preview_state();
			self.refresh_inspector();
			return;
		}

		if (row.kind == row_kind_e::slot_header && row.slot_index < self._sequence.slots.size())
		{
			const u16 removed = row.slot_index;

			// erase tracks belonging to this slot and shift higher slot indices down
			for (size_t i = self._sequence.tracks.size(); i > 0; --i)
			{
				sequence_track_def_t& t = self._sequence.tracks[i - 1];

				if (t.slot_index == removed)
				{
					self._sequence.tracks.erase(self._sequence.tracks.begin() + static_cast<ptrdiff_t>(i - 1));

					if (i - 1 < self._track_solo.size())
						self._track_solo.erase(self._track_solo.begin() + static_cast<ptrdiff_t>(i - 1));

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

			for (size_t i = self._sequence.camera_cuts.size(); i > 0; --i)
			{
				sequence_camera_cut_t& cut = self._sequence.camera_cuts[i - 1];

				if (cut.slot_index == removed)
					self._sequence.camera_cuts.erase(self._sequence.camera_cuts.begin() + static_cast<ptrdiff_t>(i - 1));
				else if (cut.slot_index != SEQUENCE_CAMERA_CUT_NONE_SLOT && cut.slot_index > removed)
					--cut.slot_index;
			}

			self._sequence.slots.erase(self._sequence.slots.begin() + static_cast<ptrdiff_t>(removed));
			self._slot_expanded.erase(self._slot_expanded.begin() + static_cast<ptrdiff_t>(removed));
			self.clear_selection();
			self.commit_sequence_edit(prev, "Remove Sequence Slot");
			self.rebuild_rows();
			self.apply_preview_state();
			self.refresh_inspector();
		}
	}

	bool editor_widget_sequencer_t::on_payload_drop(const editor_payload_t& payload, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (!self._active || self._active_sequence_guid == NULL_SID || payload.type != editor_payload_type_e::entity || payload.user_ptr == nullptr)
			return false;

		const ui::layout_out_t& body_out = self._ui->get_tree().out(self._body);
		const vec2f_t			mouse	 = {static_cast<f32>(payload.pos.x), static_cast<f32>(payload.pos.y)};

		if (mouse.x < body_out.pos.x || mouse.x > body_out.pos.x + body_out.size.x || mouse.y < body_out.pos.y || mouse.y > body_out.pos.y + body_out.size.y)
			return false;

		const editor_entity_payload_t& entity_payload = *static_cast<const editor_entity_payload_t*>(payload.user_ptr);

		if (entity_payload.world != self._edit_world || entity_payload.entity == NULL_ENTITY_ID)
			return false;

		const sequence_def_t previous = self._sequence;
		bool				 modified = false;
		self.ensure_slot_for_entity(entity_payload.entity, modified);

		if (modified)
		{
			self.commit_sequence_edit(previous, "Add Dropped Entity To Sequence");
			self.rebuild_rows();
		}

		return true;
	}
}
