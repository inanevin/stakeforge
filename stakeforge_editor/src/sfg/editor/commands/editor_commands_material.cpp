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
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/editor_command_system.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>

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

		void write_materials(span_t<const material_def_t> materials, ostream_t& stream)
		{
			for (size_t i = 0; i < materials.size; ++i)
			{
				const material_def_t& material = materials.data[i];
				stream << material;

				// The runtime stream omits editor names and parameter ranges.
				for (const material_texture_value_t& texture : material.textures)
					stream << texture.name;

				for (const material_sampler_value_t& sampler : material.samplers)
					stream << sampler.name;

				for (const material_param_value_t& parameter : material.parameters)
				{
					stream << parameter.name;
					stream.write_raw(reinterpret_cast<const u8*>(parameter.min_value), sizeof(parameter.min_value));
					stream.write_raw(reinterpret_cast<const u8*>(parameter.max_value), sizeof(parameter.max_value));
				}
			}
		}

		chunk_handle32_t copy_materials_to_aux(editor_command_system_t& system, const ostream_t& stream)
		{
			const chunk_handle32_t handle = system.get_aux_data().allocate_bytes(stream.get_size(), alignof(u8));
			SFG_MEMCPY(system.get_aux_data().get<u8>(handle), stream.get_raw(), stream.get_size());
			return handle;
		}

		bool refresh_material_from_shader(const material_def_t& src, resource_handle_t shader, material_def_t& out_material)
		{
			out_material		= src;
			out_material.shader = shader;
			return editor_asset_validator_t::validate_material_def(editor_asset_manager_t::get(), out_material);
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

				out_post.push_back(std::move(material));
			}

			return true;
		}

		bool save_materials(const sid_t* ids, span_t<const material_def_t> materials)
		{
			frame_vector_t<editor_asset_update_t> updates = {};
			updates.reserve(materials.size);

			for (size_t i = 0; i < materials.size; ++i)
				updates.push_back({.guid = ids[i], .source = &materials.data[i]});

			return editor_asset_manager_t::get().get_operations().save_assets({.data = updates.data(), .size = updates.size()});
		}

		bool apply_materials(editor_command_system_t& system, const editor_command_material_edit_payload_t& payload, chunk_handle32_t handle)
		{
			const sid_t*			 ids = system.get_aux_data().get<sid_t>(payload.material_ids);
			istream_t				 stream(system.get_aux_data().get<u8>(handle), handle.size);
			vector_t<material_def_t> materials = {};
			materials.resize(payload.count);

			for (u32 i = 0; i < payload.count; ++i)
			{
				material_def_t& material = materials[i];
				stream >> material;

				for (material_texture_value_t& texture : material.textures)
					stream >> texture.name;

				for (material_sampler_value_t& sampler : material.samplers)
					stream >> sampler.name;

				for (material_param_value_t& parameter : material.parameters)
				{
					stream >> parameter.name;
					stream.read_to_raw(reinterpret_cast<u8*>(parameter.min_value), sizeof(parameter.min_value));
					stream.read_to_raw(reinterpret_cast<u8*>(parameter.max_value), sizeof(parameter.max_value));
				}
			}

			return save_materials(ids, {.data = materials.data(), .size = materials.size()});
		}

		bool material_edit_undo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_material_edit_payload_t& payload = system.get_payload_as<editor_command_material_edit_payload_t>(command);
			return apply_materials(system, payload, payload.previous_materials);
		}

		bool material_edit_redo(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_material_edit_payload_t& payload = system.get_payload_as<editor_command_material_edit_payload_t>(command);
			return apply_materials(system, payload, payload.post_materials);
		}

		bool material_edit_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			editor_command_material_edit_payload_t& payload = system.get_payload_as<editor_command_material_edit_payload_t>(command);
			system.get_aux_data().free(payload.material_ids);
			system.get_aux_data().free(payload.previous_materials);
			system.get_aux_data().free(payload.post_materials);
			payload = {};
			return true;
		}

		bool issue_material_command(span_t<const sid_t> materials, span_t<const material_def_t> previous, span_t<const material_def_t> post, const char* debug_name, editor_command_type_e type)
		{
			if (materials.size == 0 || previous.size != materials.size || post.size != materials.size)
				return false;

			ostream_t previous_stream = {};
			ostream_t post_stream	  = {};
			write_materials(previous, previous_stream);
			write_materials(post, post_stream);

			if (previous_stream.get_size() == post_stream.get_size() && SFG_MEMCMP(previous_stream.get_raw(), post_stream.get_raw(), post_stream.get_size()) == 0)
				return true;

			if (!save_materials(materials.data, post))
				return false;

			editor_command_system_t& command_system = editor_command_system_t::get();

			editor_command_material_edit_payload_t payload = {};
			payload.material_ids						   = copy_material_ids_to_aux(command_system, materials);
			payload.previous_materials					   = copy_materials_to_aux(command_system, previous_stream);
			payload.post_materials						   = copy_materials_to_aux(command_system, post_stream);
			payload.count								   = static_cast<u32>(materials.size);

			const editor_command_issue_desc_t desc{
				.undo		= material_edit_undo,
				.redo		= material_edit_redo,
				.cleanup	= material_edit_cleanup,
				.debug_name = debug_name,
				.type		= type,
				.run_redo	= false,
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

		vector_t<material_def_t> post = {};

		if (!build_shader_post_materials(previous, post_shaders, post))
			return false;

		return issue_material_command(materials, previous, {.data = post.data(), .size = post.size()}, "Shader Edit", editor_command_type_e::shader_edit);
	}
}
