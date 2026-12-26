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
#include "editor/blockout/editor_blockout_resources.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/resources/shader_data_definition.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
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

					if (object_json.contains(field->name))
						fetch_reflected_dependencies(*nested_type, object_json.at(field->name), out_dependencies);

					continue;
				}

				if (field->value_type != reflected_value_type_e::container)
					continue;

				const reflected_value_type_e element_value_type = field->container_ops.element_value_type;

				if (element_value_type != reflected_value_type_e::u64 && element_value_type != reflected_value_type_e::object)
					continue;

				if (!object_json.contains(field->name))
					continue;

				const nlohmann::json& elements_json = object_json.at(field->name);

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

		bool fetch_entity_group_dependencies(const nlohmann::json& group, vector_t<editor_asset_dependency_t>& out_dependencies, hash_map_t<sid_t, resource_type_e>& generated)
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

				if (type_id != type_id_t<component_blockout_brush_t>::value)
				{
					fetch_reflected_dependencies(*type, component.at("data"), out_dependencies);
					continue;
				}

				editor_blockout_recipe_t recipe = {};

				if (!recipe.read(component, entities, matrices))
					return false;

				generated.emplace(recipe.mesh, resource_type_e::mesh);

				if (recipe.collision != NULL_RESOURCE_HANDLE)
					generated.emplace(recipe.collision, resource_type_e::physics_collision_mesh);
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

		bool fetch_dependencies_by_descriptor(sid_t descriptor, const nlohmann::json& embedded_source, vector_t<editor_asset_dependency_t>& out_dependencies, hash_map_t<sid_t, resource_type_e>& generated)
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
				if (!embedded_source.is_object())
					return false;

				animation_library_def_t library = {};

				if (!reflection_registry_t::get().type_from_json(type_id_t<animation_library_def_t>::value, &library, nullptr, embedded_source))
					return false;

				if (library.layer_count > MAX_ANIMATION_LIBRARY_LAYERS)
					return false;

				append_dependency(library.skeleton, resource_type_e::skeleton, out_dependencies);

				for (size_t layer_index = 0; layer_index < library.layer_count; ++layer_index)
				{
					const animation_library_layer_def_t& layer = library.layers[layer_index];

					for (const animation_library_state_def_t& state : layer.states)
					{
						if (state.clip_count > MAX_ANIMATION_LIBRARY_STATE_CLIPS)
							return false;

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

	bool editor_asset_dependencies_t::fetch_dependencies(const editor_asset_t& asset, vector_t<editor_asset_dependency_t>& out_dependencies)
	{
		if (!asset.runtime.dependencies_valid)
			return false;

		out_dependencies.insert(out_dependencies.end(), asset.dependencies.begin(), asset.dependencies.end());
		return true;
	}

	bool editor_asset_dependencies_t::fetch_dependencies(sid_t descriptor, const nlohmann::json& source, vector_t<editor_asset_dependency_t>& out_dependencies)
	{
		const size_t					   start	 = out_dependencies.size();
		hash_map_t<sid_t, resource_type_e> generated = {};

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

		if (generated.empty())
			return true;

		for (size_t i = start; i < out_dependencies.size(); ++i)
		{
			editor_asset_dependency_t& dependency = out_dependencies[i];
			const auto				   it		  = generated.find(dependency.sid);
			dependency.generated				  = it != generated.end() && it->second == dependency.type;
		}

		return true;
	}
}
