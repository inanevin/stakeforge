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

#include "editor/commands/editor_commands_material.hpp"
#include "editor/assets_v2/editor_asset_manager_v2.hpp"
#include "editor/assets_v2/editor_asset_validator_v2.hpp"
#include "editor/editor_command_system.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>

namespace sfg
{
	namespace
	{
		chunk_handle32_t copy_material_ids_to_aux(editor_command_system_t& system, span_t<const sid_t> materials)
		{
			sid_t*				   dst	  = nullptr;
			const chunk_handle32_t handle = system.get_aux_data().allocate<sid_t>(materials.size, dst);
			SFG_MEMCPY(dst, materials.data, sizeof(sid_t) * materials.size);
			return handle;
		}

		chunk_handle32_t copy_json_text_to_aux(editor_command_system_t& system, const nlohmann::json& json)
		{
			const string_t		   text	  = json.dump();
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(text.size(), alignof(char));
			SFG_MEMCPY(system.get_aux_data().get<char>(handle), text.data(), text.size());
			return handle;
		}

		chunk_handle32_t copy_material_jsons_to_aux(editor_command_system_t& system, span_t<const material_def_t> materials)
		{
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(sizeof(chunk_handle32_t) * materials.size, alignof(chunk_handle32_t));
			chunk_handle32_t*	   dst	  = system.get_aux_data().get<chunk_handle32_t>(handle);
			for (size_t i = 0; i < materials.size; ++i)
			{
				nlohmann::json json = materials.data[i];
				json["schema"]		= "sfg.schema.material";
				dst[i]				= copy_json_text_to_aux(system, json);
			}
			return handle;
		}

		void free_jsons(editor_command_system_t& system, chunk_handle32_t jsons_handle, u32 count)
		{
			if (!jsons_handle)
				return;

			chunk_handle32_t* jsons = system.get_aux_data().get<chunk_handle32_t>(jsons_handle);
			for (u32 i = 0; i < count; ++i)
			{
				if (jsons[i])
				{
					system.get_aux_data().free(jsons[i]);
					jsons[i] = {};
				}
			}
		}

		void free_material_edit_payload(editor_command_system_t& system, editor_command_material_edit_payload_t& payload)
		{
			free_jsons(system, payload.previous_jsons, payload.count);
			free_jsons(system, payload.post_jsons, payload.count);
			if (payload.material_ids)
			{
				system.get_aux_data().free(payload.material_ids);
				payload.material_ids = {};
			}
			if (payload.previous_jsons)
			{
				system.get_aux_data().free(payload.previous_jsons);
				payload.previous_jsons = {};
			}
			if (payload.post_jsons)
			{
				system.get_aux_data().free(payload.post_jsons);
				payload.post_jsons = {};
			}
		}

		bool material_defs_equal(span_t<const material_def_t> a, span_t<const material_def_t> b)
		{
			if (a.size != b.size)
				return false;

			for (size_t i = 0; i < a.size; ++i)
			{
				if (nlohmann::json(a.data[i]) != nlohmann::json(b.data[i]))
					return false;
			}
			return true;
		}

		bool refresh_material_from_shader(const material_def_t& src, resource_handle_t shader, material_def_t& out_material)
		{
			out_material		= src;
			out_material.shader = shader;
			return editor_asset_validator_v2_t::validate_material_def(editor_asset_manager_v2_t::get(), out_material);
		}

		bool build_shader_post_materials(span_t<const material_def_t> previous, span_t<const resource_handle_t> post_shaders, vector_t<material_def_t>& out_post)
		{
			out_post.resize(0);
			out_post.reserve(previous.size);
			for (size_t i = 0; i < previous.size; ++i)
			{
				material_def_t material = {};
				if (!refresh_material_from_shader(previous.data[i], post_shaders.data[i], material))
					return false;
				out_post.push_back(material);
			}
			return true;
		}

		bool apply_material_jsons(editor_command_system_t& system, const editor_command_material_edit_payload_t& payload, chunk_handle32_t jsons_handle)
		{
			const sid_t*			material_ids = system.get_aux_data().get<sid_t>(payload.material_ids);
			const chunk_handle32_t* jsons		 = system.get_aux_data().get<chunk_handle32_t>(jsons_handle);

			frame_vector_t<string_t> embedded_sources = {};
			embedded_sources.reserve(payload.count);

			for (u32 i = 0; i < payload.count; ++i)
			{
				const char* json_text = system.get_aux_data().get<char>(jsons[i]);
				embedded_sources.emplace_back(json_text, jsons[i].size);
			}

			return editor_asset_manager_v2_t::get().get_operations().save_embedded_sources({.data = material_ids, .size = payload.count}, {.data = embedded_sources.data(), .size = embedded_sources.size()});
		}

		bool material_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_material_edit_payload_t& payload = system.get_payload_as<editor_command_material_edit_payload_t>(command);
			return apply_material_jsons(system, payload, payload.previous_jsons);
		}

		bool material_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_material_edit_payload_t& payload = system.get_payload_as<editor_command_material_edit_payload_t>(command);
			return apply_material_jsons(system, payload, payload.post_jsons);
		}

		bool material_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_material_edit_payload_t& payload = system.get_payload_as<editor_command_material_edit_payload_t>(command);
			free_material_edit_payload(system, payload);
			return true;
		}

		bool issue_material_command(span_t<const sid_t> materials, span_t<const material_def_t> previous, span_t<const material_def_t> post, const char* debug_name, editor_command_type_e type)
		{
			if (materials.size == 0 || previous.size != materials.size || post.size != materials.size)
				return false;
			if (material_defs_equal(previous, post))
				return true;

			editor_command_system_t& command_system = editor_command_system_t::get();

			editor_command_material_edit_payload_t payload = {};
			payload.material_ids						   = copy_material_ids_to_aux(command_system, materials);
			payload.previous_jsons						   = copy_material_jsons_to_aux(command_system, previous);
			payload.post_jsons							   = copy_material_jsons_to_aux(command_system, post);
			payload.count								   = static_cast<u32>(materials.size);

			const editor_command_issue_desc_t desc{
				.undo		= material_edit_undo,
				.redo		= material_edit_redo,
				.cleanup	= material_edit_cleanup,
				.debug_name = debug_name,
				.type		= type,
				.notify		= false,
			};

			const editor_command_handle_t handle = command_system.issue_command(desc, payload);
			if (handle.is_null())
			{
				SFG_ERR("failed to issue material edit command");
				return false;
			}

			return true;
		}
	}

	bool editor_command_material_edit_t::edit(span_t<const sid_t> materials, span_t<const material_def_t> previous, span_t<const material_def_t> post)
	{
		return issue_material_command(materials, previous, post, "Material Edit", editor_command_type_e::material_edit);
	}

	bool editor_command_shader_edit_t::edit(span_t<const sid_t> materials, span_t<const material_def_t> previous, span_t<const resource_handle_t> post_shaders)
	{
		if (materials.size == 0 || previous.size != materials.size || post_shaders.size != materials.size)
			return false;

		vector_t<material_def_t> post;
		if (!build_shader_post_materials(previous, post_shaders, post))
			return false;
		return issue_material_command(materials, previous, {.data = post.data(), .size = post.size()}, "Shader Edit", editor_command_type_e::shader_edit);
	}
}
