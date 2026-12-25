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

#include "editor/assets/editor_asset_dependencies.hpp"
#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/blockout/editor_blockout_mesh_builder.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_def.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/resources/shader_data_definition.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/runtime/resources/world_cook_entity_header.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		void append_dependency(sid_t sid, resource_type_e type, vector_t<editor_asset_dependency_t>& out_dependencies)
		{
			if (sid == NULL_SID)
				return;

			out_dependencies.push_back({
				.sid  = sid,
				.type = type,
			});
		}

		void fetch_reflected_dependencies(const reflected_type_t& type, const nlohmann::json& object_json, vector_t<editor_asset_dependency_t>& out_dependencies)
		{
			const reflection_registry_t& registry = reflection_registry_t::get();

			for (u32 field_index = type.fields.start; field_index < type.fields.end; ++field_index)
			{
				const reflected_field_t* field = registry.get_field(field_index);
				SFG_ASSERT(field != nullptr);

				if (field->value_type == reflected_value_type_e::u64)
				{
					const resource_type_e resource_type = resource_type_from_reflection_sub_type_id(field->sub_type_id);

					if (resource_type == resource_type_e::invalid)
						continue;

					append_dependency(object_json.value<sid_t>(field->name, NULL_SID), resource_type, out_dependencies);
					continue;
				}

				if (field->value_type == reflected_value_type_e::object)
				{
					const reflected_type_t* nested_type = registry.find_type(field->sub_type_id);
					SFG_ASSERT(nested_type != nullptr);

					const nlohmann::json nested_json = object_json.value<nlohmann::json>(field->name, nlohmann::json::object());

					fetch_reflected_dependencies(*nested_type, nested_json, out_dependencies);
					continue;
				}

				if (field->value_type != reflected_value_type_e::container)
					continue;

				const reflected_value_type_e element_value_type = field->container_ops.element_value_type;

				if (element_value_type != reflected_value_type_e::u64 && element_value_type != reflected_value_type_e::object)
					continue;

				const nlohmann::json elements_json = object_json.value<nlohmann::json>(field->name, nlohmann::json::array());

				if (!elements_json.is_array())
					continue;

				if (element_value_type == reflected_value_type_e::u64)
				{
					const resource_type_e resource_type = resource_type_from_reflection_sub_type_id(field->container_ops.element_sub_type_id);

					if (resource_type == resource_type_e::invalid)
						continue;

					for (const nlohmann::json& element_json : elements_json)
						append_dependency(element_json.get<sid_t>(), resource_type, out_dependencies);

					continue;
				}

				const reflected_type_t* element_type = registry.find_type(field->container_ops.element_sub_type_id);
				SFG_ASSERT(element_type != nullptr);

				for (const nlohmann::json& element_json : elements_json)
					fetch_reflected_dependencies(*element_type, element_json, out_dependencies);
			}
		}

		struct generated_resources_t
		{
			const char*						   cache_dir = nullptr;
			hash_map_t<sid_t, resource_type_e> types	 = {};
			blockout_build_context_t		   build	 = {};
		};

		template <typename Cooker, typename Def> bool write_generated_resource(const string_t& path, resource_handle_t handle, const char* name, const Def& def)
		{
			resource_header_t header  = {};
			ostream_t		  payload = {};

			if (!Cooker::cook_from_def(def, header, payload, true))
				return false;

			header.set_debug_name(name);
			header.fingerprint	   = handle;
			const ostream_t stream = header.make_stream(payload);
			return serializer_t::save_to_file_atomic(path.c_str(), stream);
		}

		bool collect_brush_outputs(const component_blockout_brush_t& brush, const mat4x3_t& matrix, generated_resources_t& generated)
		{
			using builder						  = editor_blockout_mesh_builder_t;
			const resource_handle_t mesh		  = builder::derive_mesh_guid(builder::hash_brush_recipe(brush, matrix, false));
			const resource_handle_t collision	  = brush.auto_collider ? builder::derive_collision_guid(builder::hash_brush_recipe(brush, matrix, true)) : NULL_RESOURCE_HANDLE;
			const bool				new_mesh	  = generated.types.emplace(mesh, resource_type_e::mesh).second;
			const bool				new_collision = brush.auto_collider && generated.types.emplace(collision, resource_type_e::physics_collision_mesh).second;

			if (generated.cache_dir == nullptr || (!new_mesh && !new_collision))
				return true;

			const string_t mesh_path	   = new_mesh ? string_t(generated.cache_dir) + std::to_string(mesh) + ".sfg_bin" : string_t{};
			const string_t collision_path  = new_collision ? string_t(generated.cache_dir) + std::to_string(collision) + ".sfg_bin" : string_t{};
			const bool	   build_mesh	   = new_mesh && !file_system_t::exists(mesh_path.c_str());
			const bool	   build_collision = new_collision && !file_system_t::exists(collision_path.c_str());

			if (!build_mesh && !build_collision)
				return true;

			blockout_build_context_t& build = generated.build;

			if (!file_system_t::ensure_directory(generated.cache_dir) || !builder::build_defs(brush, matrix, "blockout_mesh", true, build.solid, build_mesh ? &build.mesh : nullptr, build_collision ? &build.collision : nullptr))
				return false;

			if (build_mesh && !write_generated_resource<mesh_cooker_t>(mesh_path, mesh, "blockout_mesh", build.mesh))
				return false;

			return !build_collision || write_generated_resource<physics_collision_mesh_cooker_t>(collision_path, collision, "blockout_collision", build.collision);
		}

		bool fetch_entity_group_dependencies(const nlohmann::json& group, vector_t<editor_asset_dependency_t>& out_dependencies, generated_resources_t& generated)
		{
			const nlohmann::json& entities = group.at("local_entities");

			if (!entities.is_array())
				return false;

			for (const nlohmann::json& entity : entities)
				append_dependency(entity.value<sid_t>("prefab", NULL_SID), resource_type_e::prefab, out_dependencies);

			const auto components = group.find("components");

			if (components == group.end())
				return true;

			if (!components->is_array())
				return false;

			reflection_registry_t&				registry = reflection_registry_t::get();
			hash_map_t<entity_guid_t, mat4x3_t> matrices = {};

			for (const nlohmann::json& component : *components)
			{
				const sid_t				type_id = component.at("type").get<sid_t>();
				const reflected_type_t* type	= registry.find_type(type_id);

				if (type == nullptr)
					continue;

				const nlohmann::json& data = component.at("data");

				if (type_id != type_id_t<component_blockout_brush_t>::value)
				{
					fetch_reflected_dependencies(*type, data, out_dependencies);
					continue;
				}

				component_blockout_brush_t brush = {};

				if (!registry.type_from_json(type_id, &brush, nullptr, data))
					return false;

				mat4x3_t matrix = mat4x3_t::identity;

				if (brush.uv_mode == blockout_uv_mode_e::world_box)
				{
					if (matrices.empty())
					{
						matrices.reserve(entities.size());

						for (const nlohmann::json& entity : entities)
						{
							world_cook_entity_header_t header = {};
							entity.get_to(header);
							const auto	   parent = matrices.find(header.parent_guid);
							const mat4x3_t local  = mat4x3_t::transform(header.local_pos, header.local_rot, header.local_scale);
							matrices.emplace(header.guid, parent == matrices.end() ? local : parent->second * local);
						}
					}

					const auto it = matrices.find(component.at("entity").get<entity_guid_t>());

					if (it == matrices.end())
						return false;

					matrix = it->second;
				}

				if (!collect_brush_outputs(brush, matrix, generated))
					return false;
			}

			return true;
		}

		void append_widget_node_dependencies(const vector_t<widget_node_def_t>& nodes, vector_t<editor_asset_dependency_t>& out_dependencies)
		{
			for (const widget_node_def_t& node : nodes)
			{
				append_dependency(node.text_style.font, resource_type_e::font, out_dependencies);
				append_dependency(node.shader, resource_type_e::shader, out_dependencies);
				append_dependency(node.texture, resource_type_e::texture, out_dependencies);
			}
		}

		bool fetch_dependencies_by_descriptor(sid_t descriptor, const nlohmann::json& embedded_source, vector_t<editor_asset_dependency_t>& out_dependencies, generated_resources_t& generated)
		{
			if (descriptor == "material"_hs)
			{
				if (!embedded_source.is_object())
					return false;

				material_def_t material = {};
				embedded_source.get_to(material);

				out_dependencies.reserve(out_dependencies.size() + material.textures.size() + material.samplers.size() + 1);
				append_dependency(material.shader, resource_type_e::shader, out_dependencies);

				for (const material_texture_value_t& texture : material.textures)
					append_dependency(texture.texture, shader_texture_type_to_resource_type(texture.type), out_dependencies);

				for (const material_sampler_value_t& sampler : material.samplers)
					append_dependency(sampler.sampler, resource_type_e::texture_sampler, out_dependencies);

				return true;
			}

			if (descriptor == "animation_library"_hs)
			{
				animation_library_def_t library = {};

				if (!reflection_registry_t::get().type_from_json(type_id_t<animation_library_def_t>::value, &library, nullptr, embedded_source))
					return false;

				append_dependency(library.skeleton, resource_type_e::skeleton, out_dependencies);

				for (size_t layer_index = 0; layer_index < library.layer_count; ++layer_index)
				{
					const animation_library_layer_def_t& layer = library.layers[layer_index];

					for (const animation_library_state_def_t& state : layer.states)
					{
						for (size_t clip_index = 0; clip_index < state.clip_count; ++clip_index)
							append_dependency(state.clips[clip_index].animation_clip, resource_type_e::animation, out_dependencies);
					}
				}

				return true;
			}

			if (descriptor == "ragdoll"_hs)
			{
				if (!embedded_source.is_object())
					return false;

				ragdoll_def_t ragdoll = {};

				if (!reflection_registry_t::get().type_from_json(type_id_t<ragdoll_def_t>::value, &ragdoll, nullptr, embedded_source))
					return false;

				append_dependency(ragdoll.target_skeleton, resource_type_e::skeleton, out_dependencies);
				append_dependency(ragdoll.physical_material, resource_type_e::physical_material, out_dependencies);
				return true;
			}

			if (descriptor == "data_table"_hs)
			{
				if (!embedded_source.is_object())
					return false;

				data_table_def_t table = {};

				try
				{
					embedded_source.get_to(table);
				}
				catch (const nlohmann::json::exception&)
				{
					return false;
				}

				for (const data_table_entry_def_t& entry : table.entries)
				{
					if (entry.type != data_table_value_type_e::resource || entry.resource_type == resource_type_e::invalid)
						continue;

					append_dependency(entry.resource_handle, entry.resource_type, out_dependencies);
				}

				return true;
			}

			if (descriptor == "widget"_hs)
			{
				if (!embedded_source.is_object())
					return false;

				widget_def_t widget = {};

				try
				{
					embedded_source.get_to(widget);
				}
				catch (const nlohmann::json::exception&)
				{
					return false;
				}

				append_widget_node_dependencies(widget.nodes, out_dependencies);
				return true;
			}

			if (descriptor == "sequence"_hs)
			{
				if (!embedded_source.is_object())
					return false;

				sequence_def_t sequence = {};

				if (!reflection_registry_t::get().type_from_json(type_id_t<sequence_def_t>::value, &sequence, nullptr, embedded_source))
					return false;

				for (const sequence_track_def_t& track : sequence.tracks)
				{
					const resource_type_e resource_type = track.get_resource_type();

					if (resource_type == resource_type_e::invalid)
						continue;

					for (const sequence_key_t& key : track.keys)
						append_dependency(static_cast<sid_t>(key.raw_value), resource_type, out_dependencies);
				}

				return true;
			}

			if (descriptor == "prefab"_hs)
			{
				if (!embedded_source.is_object())
					return false;

				return fetch_entity_group_dependencies(embedded_source, out_dependencies, generated);
			}

			if (descriptor == "world"_hs)
			{
				if (!embedded_source.is_object())
					return false;

				const nlohmann::json& root_entities_json = embedded_source.at("root_entities");

				if (!root_entities_json.is_array())
					return false;

				for (const nlohmann::json& root_entity_json : root_entities_json)
				{
					if (!fetch_entity_group_dependencies(root_entity_json, out_dependencies, generated))
						return false;
				}

				return true;
			}

			return true;
		}
	}

	bool editor_asset_dependencies_t::fetch_dependencies(const editor_asset_t& asset, vector_t<editor_asset_dependency_t>& out_dependencies, const char* cache_dir)
	{
		if (asset.descriptor != "material"_hs && asset.descriptor != "animation_library"_hs && asset.descriptor != "ragdoll"_hs && asset.descriptor != "data_table"_hs && asset.descriptor != "widget"_hs && asset.descriptor != "sequence"_hs &&
			asset.descriptor != "prefab"_hs && asset.descriptor != "world"_hs)
			return true;

		if (asset.embedded_source.empty())
			return false;

		const nlohmann::json embedded_source = nlohmann::json::parse(asset.embedded_source, nullptr, false);

		if (embedded_source.is_discarded())
			return false;

		return fetch_dependencies(asset.descriptor, embedded_source, out_dependencies, cache_dir);
	}

	bool editor_asset_dependencies_t::fetch_dependencies(sid_t descriptor, const nlohmann::json& source, vector_t<editor_asset_dependency_t>& out_dependencies, const char* cache_dir)
	{
		const size_t		  start		= out_dependencies.size();
		generated_resources_t generated = {.cache_dir = cache_dir};

		try
		{
			if (!fetch_dependencies_by_descriptor(descriptor, source, out_dependencies, generated))
			{
				out_dependencies.resize(start);
				return false;
			}
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to read dependencies for descriptor {0}: {1}", descriptor, error.what());
			out_dependencies.resize(start);
			return false;
		}

		if (generated.types.empty())
			return true;

		for (size_t i = start; i < out_dependencies.size(); ++i)
		{
			editor_asset_dependency_t& dependency = out_dependencies[i];
			const auto				   it		  = generated.types.find(dependency.sid);
			dependency.generated				  = it != generated.types.end() && it->second == dependency.type;
		}

		return true;
	}
}
