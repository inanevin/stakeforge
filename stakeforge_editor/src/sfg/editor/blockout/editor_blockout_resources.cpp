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

#include "editor/blockout/editor_blockout_resources.hpp"
#include "editor/blockout/editor_blockout_mesh_builder.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/world_cook_entity_header.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	bool editor_blockout_recipe_t::read(const nlohmann::json& component, const nlohmann::json& entities, hash_map_t<entity_guid_t, mat4x3_t>& matrices)
	{
		if (!reflection_registry_t::get().type_from_json(type_id_t<component_blockout_brush_t>::value, &brush, nullptr, component.at("data")))
			return false;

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

		using builder = editor_blockout_mesh_builder_t;
		mesh		  = builder::derive_mesh_guid(builder::hash_brush_recipe(brush, matrix, false));
		collision	  = brush.auto_collider ? builder::derive_collision_guid(builder::hash_brush_recipe(brush, matrix, true)) : NULL_RESOURCE_HANDLE;
		return true;
	}

	namespace
	{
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

		struct blockout_cache_writer_t
		{
			blockout_build_context_t				build	  = {};
			phmap::flat_hash_set<resource_handle_t> seen	  = {};
			const char*								cache_dir = nullptr;

			bool write_missing(const editor_blockout_recipe_t& recipe)
			{
				const bool new_mesh		 = seen.insert(recipe.mesh).second;
				const bool new_collision = recipe.collision != NULL_RESOURCE_HANDLE && seen.insert(recipe.collision).second;

				if (!new_mesh && !new_collision)
					return true;

				const string_t mesh_path	   = new_mesh ? string_t(cache_dir) + std::to_string(recipe.mesh) + ".sfg_bin" : string_t{};
				const string_t collision_path  = new_collision ? string_t(cache_dir) + std::to_string(recipe.collision) + ".sfg_bin" : string_t{};
				const bool	   build_mesh	   = new_mesh && !file_system_t::exists(mesh_path.c_str());
				const bool	   build_collision = new_collision && !file_system_t::exists(collision_path.c_str());

				if (!build_mesh && !build_collision)
					return true;

				if (!file_system_t::ensure_directory(cache_dir))
					return false;

				if (!editor_blockout_mesh_builder_t::build_defs(recipe.brush, recipe.matrix, "blockout_mesh", true, build.solid, build_mesh ? &build.mesh : nullptr, build_collision ? &build.collision : nullptr))
					return false;

				if (build_mesh && !write_generated_resource<mesh_cooker_t>(mesh_path, recipe.mesh, "blockout_mesh", build.mesh))
					return false;

				if (build_collision && !write_generated_resource<physics_collision_mesh_cooker_t>(collision_path, recipe.collision, "blockout_collision", build.collision))
					return false;

				return true;
			}

			bool process_group(const nlohmann::json& group)
			{
				const nlohmann::json& entities = group.at("local_entities");

				if (!entities.is_array())
					return false;

				const auto components = group.find("components");

				if (components == group.end())
					return true;

				if (!components->is_array())
					return false;

				hash_map_t<entity_guid_t, mat4x3_t> matrices = {};

				for (const nlohmann::json& component : *components)
				{
					if (component.at("type").get<sid_t>() != type_id_t<component_blockout_brush_t>::value)
						continue;

					editor_blockout_recipe_t recipe = {};

					if (!recipe.read(component, entities, matrices))
						return false;

					if (!write_missing(recipe))
					{
						SFG_ERR("failed to cache blockout mesh {0} or collision {1}", recipe.mesh, recipe.collision);
						return false;
					}
				}

				return true;
			}
		};
	}

	bool editor_blockout_resources_t::ensure_cached(sid_t descriptor, const nlohmann::json& source, const char* cache_dir)
	{
		if (cache_dir == nullptr || cache_dir[0] == '\0')
			return false;

		blockout_cache_writer_t writer{.cache_dir = cache_dir};

		try
		{
			if (descriptor == "prefab"_hs)
				return writer.process_group(source);

			if (descriptor != "world"_hs)
				return false;

			const nlohmann::json& groups = source.at("root_entities");

			if (!groups.is_array())
				return false;

			for (const nlohmann::json& group : groups)
			{
				if (!writer.process_group(group))
					return false;
			}

			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to read blockout resources for descriptor {0}: {1}", descriptor, error.what());
			return false;
		}
	}
}
