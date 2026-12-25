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

#include "editor/assets/thumbnail/editor_asset_thumbnailer.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/assets/editor_asset_cooker.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_dependencies.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_upgrader.hpp"
#include "editor/editor_work_controller.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/frame_allocator.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/project/project_package_meta.hpp>
#include <sfg/core/runtime/resources/animation.hpp>
#include <sfg/core/runtime/resources/animation_cook.hpp>
#include <sfg/core/runtime/resources/animation_library.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/audio.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/cubemap.hpp>
#include <sfg/core/runtime/resources/curve.hpp>
#include <sfg/core/runtime/resources/data_table.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/material.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/physical_material.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/prefab.hpp>
#include <sfg/core/runtime/resources/ragdoll.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/shader_cook.hpp>
#include <sfg/core/runtime/resources/skeleton.hpp>
#include <sfg/core/runtime/resources/texture.hpp>
#include <sfg/core/runtime/resources/texture_sampler.hpp>
#include <sfg/core/runtime/resources/widget.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>

namespace sfg
{
	namespace
	{
		struct cached_shader_def_t
		{
			shader_data_definition_t definition	 = {};
			u8						 issue_flags = editor_asset_issue_none;
		};

		void normalize_material_def_with_shader_def(const shader_data_definition_t& shader_def, material_def_t& in_out_material)
		{
			material_def_t normalized	 = material_def_from_shader_def(shader_def, in_out_material.shader);
			normalized.blend_mode		 = in_out_material.blend_mode;
			normalized.write_shadows	 = in_out_material.write_shadows;
			normalized.write_reflections = in_out_material.write_reflections;
			normalized.double_sided		 = in_out_material.double_sided;
			normalized.use_alpha_cutoff	 = in_out_material.use_alpha_cutoff;

			for (material_texture_value_t& texture : normalized.textures)
			{
				const auto it = std::find_if(in_out_material.textures.begin(), in_out_material.textures.end(), [&](const material_texture_value_t& value) { return value.name == texture.name; });

				if (it != in_out_material.textures.end())
					texture.texture = it->texture;
			}

			for (material_sampler_value_t& sampler : normalized.samplers)
			{
				const auto it = std::find_if(in_out_material.samplers.begin(), in_out_material.samplers.end(), [&](const material_sampler_value_t& value) { return value.name == sampler.name; });

				if (it != in_out_material.samplers.end())
					sampler.sampler = it->sampler;
			}

			for (material_param_value_t& parameter : normalized.parameters)
			{
				const auto it = std::find_if(in_out_material.parameters.begin(), in_out_material.parameters.end(), [&](const material_param_value_t& value) { return value.name == parameter.name && value.type == parameter.type; });

				if (it != in_out_material.parameters.end())
				{
					for (u8 i = 0; i < 4; ++i)
					{
						if (parameter.type == shader_param_type_e::u32)
							parameter.value_u32[i] = it->value_u32[i];
						else
							parameter.value[i] = it->value[i];
					}
				}
			}

			in_out_material = std::move(normalized);
		}

		bool has_asset_of_type(const editor_asset_manager_t& manager, sid_t guid, sid_t expected_descriptor)
		{
			if (guid == NULL_SID)
				return false;

			const editor_asset_t* asset = manager.find_asset(guid);
			return asset != nullptr && asset->descriptor == expected_descriptor;
		}

		void make_cache_bin_path(const string_t& cache_path, sid_t guid, string_t& out_path)
		{
			char  guid_text[32] = {};
			char* guid_cur		= guid_text;

			if (!char_util::append_u64(guid_cur, guid_text + sizeof(guid_text), guid))
				SFG_ASSERT(false);

			out_path = cache_path;

			if (!out_path.empty() && out_path.back() != '/' && out_path.back() != '\\')
				out_path += '/';

			out_path += guid_text;
			out_path += ".sfg_bin";
		}

		void delete_cached_bin_if_exists(const string_t& cache_path, sid_t guid)
		{
			if (cache_path.empty() || guid == NULL_SID)
				return;

			string_t full_path = {};
			make_cache_bin_path(cache_path, guid, full_path);

			if (file_system_t::exists(full_path.c_str()))
				file_system_t::delete_file(full_path.c_str());
		}

		bool write_asset_json_to_disk(const string_t& assets_path, const editor_asset_t& asset)
		{
			if (assets_path.empty() || asset.runtime.relative_path.empty() || asset.runtime.is_engine_asset)
				return false;

			string_t full_path = assets_path;
			full_path += asset.runtime.relative_path;

			try
			{
				const nlohmann::json json_data = asset;
				const string_t		 data	   = json_data.dump(4);
				return serializer_t::write_to_file(full_path.c_str(), string_view_t(data.data(), data.size()));
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to serialize validated asset {0}: {1}", full_path, error.what());
				return false;
			}
		}

		const cached_shader_def_t& get_or_parse_shader_def(const editor_asset_manager_t& manager, sid_t shader_guid, hash_map_t<sid_t, cached_shader_def_t>& cache)
		{
			const auto it = cache.find(shader_guid);

			if (it != cache.end())
				return it->second;

			cached_shader_def_t& entry			  = cache.try_emplace(shader_guid).first->second;
			string_t			 shader_full_path = {};

			if (!editor_asset_validator_t::resolve_shader_source_full_path(manager, shader_guid, shader_full_path))
			{
				entry.issue_flags = editor_asset_issue_missing_dependency;
				return entry;
			}

			if (!shader_cooker_t::parse_data_definition_from_file(shader_full_path.c_str(), entry.definition))
			{
				SFG_ERR("shader validation failed: could not parse shader definition from {0}", shader_full_path);
				entry.issue_flags = editor_asset_issue_invalid_data;
				return entry;
			}

			entry.issue_flags = editor_asset_issue_none;
			return entry;
		}
	}

	bool editor_asset_validator_t::upgrade_project_assets(editor_asset_manager_t& manager)
	{
		const string_t& path = editor_project_t::get()._runtime.path;

		if (path.empty() || !file_system_t::exists(path.c_str()))
		{
			SFG_ERR("project file missing during asset upgrade check: {0}", path);
			return false;
		}

		const string_t contents = file_system_t::read_file_as_string(path.c_str());
		nlohmann::json json		= nlohmann::json::parse(contents, nullptr, false);

		if (json.is_discarded() || !json.is_object())
		{
			SFG_ERR("failed to parse project versions {0}", path);
			return false;
		}

		bool versions_changed = false;

		const auto check_version = [&](const char* key, u32 current_version, u32& out_project_version) -> bool {
			const bool missing	= !json.contains(key);
			out_project_version = missing ? 0 : json.value<u32>(key, 0);

			if (missing || out_project_version != current_version)
			{
				versions_changed = true;
				return true;
			}

			return false;
		};

		try
		{
			u32 project_version = 0;

			if (check_version("asset_wire_version", editor_asset_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("audio_wire_version", audio_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("font_wire_version", font_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("mesh_wire_version", mesh_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("skeleton_wire_version", skeleton_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("animation_wire_version", animation_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("material_wire_version", material_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("shader_wire_version", shader_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("texture_wire_version", texture_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("texture_sampler_wire_version", texture_sampler_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("physical_material_wire_version", physical_material_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("prefab_wire_version", prefab_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("cubemap_wire_version", cubemap_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("physics_collision_mesh_wire_version", physics_collision_mesh_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("curve_wire_version", curve_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("ragdoll_wire_version", ragdoll_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("animation_library_wire_version", animation_library_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("data_table_wire_version", data_table_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("widget_wire_version", widget_loader_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("world_wire_version", world_cooker_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("mesh_raw_blob_wire_version", mesh_cooker_t::RAW_BLOB_WIRE_VERSION, project_version))
			{
			}

			if (check_version("animation_raw_blob_wire_version", animation_cooker_t::RAW_BLOB_WIRE_VERSION, project_version))
			{
			}

			if (check_version("physics_collision_mesh_raw_blob_wire_version", physics_collision_mesh_cooker_t::RAW_BLOB_WIRE_VERSION, project_version))
			{
			}

			if (check_version("project_package_wire_version", project_package_meta_t::WIRE_VERSION, project_version))
			{
			}

			if (check_version("resource_stream_wire_version", project_package_meta_t::RESOURCE_STREAM_WIRE_VERSION, project_version))
			{
			}

			if (versions_changed)
			{
				editor_upgrader_t::write_project_wire_versions(json);
				const string_t updated_contents = json.dump(4);

				if (!serializer_t::write_to_file(path.c_str(), updated_contents))
				{
					SFG_ERR("failed to save updated project wire versions to {0}", path);
					return false;
				}
			}
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize project versions {0}: {1}", path, error.what());
			return false;
		}

		return true;
	}

	u32 editor_asset_validator_t::validate_project_assets(editor_asset_manager_t& manager)
	{
		const string_t&						   assets_path	= editor_project_t::get()._runtime.assets_path;
		const string_t&						   cache_path	= editor_project_t::get()._runtime.cache_path;
		hash_map_t<sid_t, cached_shader_def_t> shader_cache = {};
		u32									   broken_count = 0;

		for (auto& pair : manager._table_assets)
		{
			editor_asset_t&					 asset		= pair.second;
			const editor_asset_descriptor_t* descriptor = manager.find_descriptor(asset.descriptor);

			asset.runtime.issue_flags = editor_asset_issue_none;

			if (descriptor == nullptr)
			{
				asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
				SFG_ERR("asset validation failed ({0}): unknown descriptor {1}", asset.runtime.relative_path.c_str(), asset.descriptor);
			}
			else if (descriptor->file_source)
			{
				string_t source_full_path = {};

				if (!manager.resolve_source_full_path(asset.source_guid, source_full_path))
				{
					asset.runtime.issue_flags |= editor_asset_issue_missing_source;
					SFG_ERR("asset validation failed ({0}): source file missing", asset.runtime.relative_path.c_str());
				}
			}

			if (asset.descriptor == "material"_hs)
			{
				const nlohmann::json parsed = asset.embedded_source.empty() ? nlohmann::json() : nlohmann::json::parse(asset.embedded_source, nullptr, false);

				if (asset.embedded_source.empty() || parsed.is_discarded() || !parsed.is_object())
				{
					asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
					SFG_ERR("material validation failed ({0}): invalid embedded JSON", asset.runtime.relative_path.c_str());
				}
				else
				{
					material_def_t material	   = {};
					bool		   parsed_good = true;

					try
					{
						parsed.get_to(material);
					}
					catch (const nlohmann::json::exception& error)
					{
						parsed_good = false;
						asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
						SFG_ERR("material validation failed ({0}): {1}", asset.runtime.relative_path.c_str(), error.what());
					}

					if (parsed_good)
					{
						const cached_shader_def_t& shader_entry = get_or_parse_shader_def(manager, material.shader, shader_cache);

						if (shader_entry.issue_flags != editor_asset_issue_none)
						{
							asset.runtime.issue_flags |= shader_entry.issue_flags;
							SFG_ERR("material validation failed ({0}): shader {1} is missing or invalid", asset.runtime.relative_path.c_str(), material.shader);
						}
						else
						{
							normalize_material_def_with_shader_def(shader_entry.definition, material);

							if (!asset.runtime.is_engine_asset)
							{
								nlohmann::json normalized_json = material;
								normalized_json["schema"]	   = "sfg.schema.material";
								const string_t normalized_dump = normalized_json.dump();

								if (normalized_dump != asset.embedded_source)
								{
									const string_t previous_embedded = asset.embedded_source;
									asset.embedded_source			 = normalized_dump;

									if (!write_asset_json_to_disk(assets_path, asset))
										asset.embedded_source = previous_embedded;
								}
							}

							for (const material_texture_value_t& tex : material.textures)
							{
								if (tex.texture == NULL_SID)
									continue;

								const sid_t expected_desc = shader_texture_type_to_resource_type(tex.type) == resource_type_e::cubemap ? "cubemap"_hs : "texture"_hs;

								if (!has_asset_of_type(manager, tex.texture, expected_desc))
								{
									asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
									SFG_ERR("material validation failed ({0}): missing texture dependency '{1}' ({2})", asset.runtime.relative_path.c_str(), tex.name.c_str(), tex.texture);
								}
							}

							for (const material_sampler_value_t& sampler : material.samplers)
							{
								if (sampler.sampler == NULL_SID)
									continue;

								if (!has_asset_of_type(manager, sampler.sampler, "texture_sampler"_hs))
								{
									asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
									SFG_ERR("material validation failed ({0}): missing sampler dependency '{1}' ({2})", asset.runtime.relative_path.c_str(), sampler.name.c_str(), sampler.sampler);
								}
							}
						}
					}
				}
			}
			else if (asset.descriptor == "ragdoll"_hs)
			{
				const nlohmann::json parsed = asset.embedded_source.empty() ? nlohmann::json() : nlohmann::json::parse(asset.embedded_source, nullptr, false);
				ragdoll_def_t		 def	= {};

				if (asset.embedded_source.empty() || parsed.is_discarded() || !parsed.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<ragdoll_def_t>::value, &def, nullptr, parsed))
				{
					asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
					SFG_ERR("ragdoll validation failed ({0}): invalid embedded JSON", asset.runtime.relative_path.c_str());
				}
				else
				{
					if (!has_asset_of_type(manager, def.target_skeleton, "skeleton"_hs))
					{
						asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
						SFG_ERR("ragdoll validation failed ({0}): missing target skeleton {1}", asset.runtime.relative_path.c_str(), def.target_skeleton);
					}

					if (def.physical_material != NULL_RESOURCE_HANDLE && !has_asset_of_type(manager, def.physical_material, "physical_material"_hs))
					{
						asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
						SFG_ERR("ragdoll validation failed ({0}): missing physical material {1}", asset.runtime.relative_path.c_str(), def.physical_material);
					}
				}
			}
			else if (asset.descriptor == "animation_library"_hs)
			{
				const nlohmann::json	parsed = asset.embedded_source.empty() ? nlohmann::json() : nlohmann::json::parse(asset.embedded_source, nullptr, false);
				animation_library_def_t def	   = {};

				if (asset.embedded_source.empty() || parsed.is_discarded() || !parsed.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<animation_library_def_t>::value, &def, nullptr, parsed))
				{
					asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
					SFG_ERR("animation library validation failed ({0}): invalid embedded JSON", asset.runtime.relative_path.c_str());
				}
				else
				{
					if (def.skeleton != NULL_RESOURCE_HANDLE && !has_asset_of_type(manager, def.skeleton, "skeleton"_hs))
					{
						asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
						SFG_ERR("animation library validation failed ({0}): missing skeleton {1}", asset.runtime.relative_path.c_str(), def.skeleton);
					}

					const size_t layer_count = def.layer_count < MAX_ANIMATION_LIBRARY_LAYERS ? def.layer_count : MAX_ANIMATION_LIBRARY_LAYERS;

					for (size_t layer_idx = 0; layer_idx < layer_count; ++layer_idx)
					{
						const animation_library_layer_def_t& layer = def.layers[layer_idx];

						for (const animation_library_state_def_t& state : layer.states)
						{
							const size_t clip_count = state.clip_count < MAX_ANIMATION_LIBRARY_STATE_CLIPS ? state.clip_count : MAX_ANIMATION_LIBRARY_STATE_CLIPS;

							for (size_t clip_idx = 0; clip_idx < clip_count; ++clip_idx)
							{
								const resource_handle_t clip_guid = state.clips[clip_idx].animation_clip;

								if (clip_guid != NULL_RESOURCE_HANDLE && !has_asset_of_type(manager, clip_guid, "animation"_hs))
								{
									asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
									SFG_ERR("animation library validation failed ({0}): missing animation clip {1}", asset.runtime.relative_path.c_str(), clip_guid);
								}
							}
						}
					}
				}
			}
			else if (asset.descriptor == "sequence"_hs)
			{
				const nlohmann::json parsed = asset.embedded_source.empty() ? nlohmann::json() : nlohmann::json::parse(asset.embedded_source, nullptr, false);
				sequence_def_t		 def	= {};

				if (asset.embedded_source.empty() || parsed.is_discarded() || !parsed.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<sequence_def_t>::value, &def, nullptr, parsed))
				{
					asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
					SFG_ERR("sequence validation failed ({0}): invalid embedded JSON", asset.runtime.relative_path.c_str());
				}
				else
				{
					for (const sequence_track_def_t& track : def.tracks)
					{
						const resource_type_e resource_type = track.get_resource_type();

						if (resource_type == resource_type_e::invalid)
							continue;

						const sid_t target_descriptor = editor_asset_descriptor_from_resource_type(resource_type);

						for (const sequence_key_t& key : track.keys)
						{
							const resource_handle_t handle = static_cast<resource_handle_t>(key.raw_value);

							if (handle == NULL_RESOURCE_HANDLE)
								continue;

							if (handle == asset.guid)
							{
								asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
								SFG_ERR("sequence validation failed ({0}): track references itself", asset.runtime.relative_path.c_str());
								continue;
							}

							if (target_descriptor == NULL_SID || !has_asset_of_type(manager, handle, target_descriptor))
							{
								asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
								SFG_ERR("sequence validation failed ({0}): missing referenced resource {1}", asset.runtime.relative_path.c_str(), handle);
							}
						}
					}
				}
			}
			else if (asset.descriptor == "data_table"_hs)
			{
				const nlohmann::json parsed = asset.embedded_source.empty() ? nlohmann::json() : nlohmann::json::parse(asset.embedded_source, nullptr, false);

				if (asset.embedded_source.empty() || parsed.is_discarded() || !parsed.is_object())
				{
					asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
					SFG_ERR("data table validation failed ({0}): invalid embedded JSON", asset.runtime.relative_path.c_str());
				}
				else
				{
					data_table_def_t def	   = {};
					bool			 parsed_ok = true;

					try
					{
						parsed.get_to(def);
					}
					catch (const nlohmann::json::exception& error)
					{
						parsed_ok = false;
						asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
						SFG_ERR("data table validation failed ({0}): {1}", asset.runtime.relative_path.c_str(), error.what());
					}

					if (parsed_ok)
					{
						for (size_t i = 0; i < def.entries.size(); ++i)
						{
							const data_table_entry_def_t& entry = def.entries[i];

							if (entry.type == data_table_value_type_e::invalid || entry.key.empty())
							{
								asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
								SFG_ERR("data table validation failed ({0}): entry {1} has invalid type or empty key", asset.runtime.relative_path.c_str(), i);
								continue;
							}

							const sid_t key_hash = hashing_t::to_sid(entry.key);

							for (size_t j = 0; j < i; ++j)
							{
								if (hashing_t::to_sid(def.entries[j].key) == key_hash)
								{
									asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
									SFG_ERR("data table validation failed ({0}): duplicate key '{1}'", asset.runtime.relative_path.c_str(), entry.key.c_str());
									break;
								}
							}

							if (entry.type != data_table_value_type_e::resource || entry.resource_handle == NULL_RESOURCE_HANDLE)
								continue;

							if (entry.resource_handle == asset.guid)
							{
								asset.runtime.issue_flags |= editor_asset_issue_invalid_data;
								SFG_ERR("data table validation failed ({0}): entry '{1}' references itself", asset.runtime.relative_path.c_str(), entry.key.c_str());
								continue;
							}

							const sid_t target_descriptor = editor_asset_descriptor_from_resource_type(entry.resource_type);

							if (target_descriptor == NULL_SID || !has_asset_of_type(manager, entry.resource_handle, target_descriptor))
							{
								asset.runtime.issue_flags |= editor_asset_issue_missing_dependency;
								SFG_ERR("data table validation failed ({0}): missing resource dependency '{1}' ({2})", asset.runtime.relative_path.c_str(), entry.key.c_str(), entry.resource_handle);
							}
						}
					}
				}
			}

			if (asset.runtime.is_broken())
			{
				++broken_count;
				asset.runtime.fingerprint = 0;
				delete_cached_bin_if_exists(cache_path, asset.guid);

				if (descriptor != nullptr && descriptor->thumbnail_mode != editor_asset_thumbnail_mode_e::builtin)
					delete_cached_bin_if_exists(cache_path, asset.thumbnail_guid);
			}
		}

		if (broken_count != 0)
			SFG_WARN("startup asset validation found {0} broken asset(s)", broken_count);

		return broken_count;
	}

	u32 editor_asset_validator_t::prune_orphan_cache_files(const editor_asset_manager_t& manager)
	{
		const string_t& cache_path = editor_project_t::get()._runtime.cache_path;

		if (cache_path.empty() || !file_system_t::exists(cache_path.c_str()) || !file_system_t::is_directory(cache_path.c_str()))
			return 0;

		hash_map_t<sid_t, u8> valid_guids = {};
		valid_guids.reserve(manager._table_assets.size() * 2);

		vector_t<editor_asset_dependency_t> dependencies = {};

		for (const auto& pair : manager._table_assets)
		{
			const editor_asset_t& asset = pair.second;

			if (asset.guid != NULL_SID)
				valid_guids.emplace(asset.guid, 1);

			const editor_asset_descriptor_t* descriptor = manager.find_descriptor(asset.descriptor);

			if (asset.thumbnail_guid != NULL_SID && descriptor != nullptr && descriptor->thumbnail_mode != editor_asset_thumbnail_mode_e::builtin)
				valid_guids.emplace(asset.thumbnail_guid, 1);

			if (asset.descriptor != "world"_hs && asset.descriptor != "prefab"_hs)
				continue;

			dependencies.resize(0);

			if (!editor_asset_dependencies_t::fetch_dependencies(asset, dependencies))
				return 0;

			for (const editor_asset_dependency_t& dependency : dependencies)
			{
				if (dependency.generated)
					valid_guids.emplace(dependency.sid, 1);
			}
		}

		std::error_code						ec = {};
		std::filesystem::directory_iterator it(cache_path.c_str(), std::filesystem::directory_options::skip_permission_denied, ec);

		if (ec)
		{
			SFG_ERR("failed to scan cache directory {0}: {1}", cache_path, ec.message());
			return 0;
		}

		const std::filesystem::directory_iterator end		   = {};
		u32										  pruned_count = 0;

		for (; !ec && it != end; it.increment(ec))
		{
			std::error_code entry_ec = {};

			if (!it->is_regular_file(entry_ec) || entry_ec)
				continue;

			const std::filesystem::path entry_path = it->path();
			string_t					ext		   = entry_path.extension().string();
			string_util::to_lower(ext);

			bool should_delete = false;

			if (ext == ".tmp")
				should_delete = true;
			else if (ext == ".sfg_bin")
			{
				const string_t stem		   = entry_path.stem().string();
				u64			   parsed_guid = NULL_SID;
				const auto	   res		   = std::from_chars(stem.data(), stem.data() + stem.size(), parsed_guid);
				const bool	   valid_parse = res.ec == std::errc{} && res.ptr == stem.data() + stem.size() && parsed_guid != NULL_SID;

				if (!valid_parse || valid_guids.find(parsed_guid) == valid_guids.end())
					should_delete = true;
			}

			if (!should_delete)
				continue;

			string_t full_path = entry_path.string();
			file_system_t::fix_path(full_path);

			if (file_system_t::delete_file(full_path.c_str()))
				++pruned_count;
			else
				SFG_ERR("failed to delete orphan cache file {0}", full_path);
		}

		if (pruned_count != 0)
			SFG_INFO("pruned {0} orphan cache file(s) from {1}", pruned_count, cache_path);

		return pruned_count;
	}

	u64 editor_asset_validator_t::read_cached_fingerprint(const string_t& cache_path, sid_t guid, u32 expected_wire_version)
	{
		if (cache_path.empty() || guid == NULL_SID)
			return 0;

		string_t full_path = {};
		make_cache_bin_path(cache_path, guid, full_path);

		if (!file_system_t::exists(full_path.c_str()))
			return 0;

		istream_t stream = serializer_t::load_from_file_slice(full_path.c_str(), 0, sizeof(resource_header_t));

		if (stream.get_size() < sizeof(resource_header_t))
			return 0;

		resource_header_t header = {};
		header.deserialize(stream);

		if (header.type == resource_type_e::invalid || header.version != expected_wire_version)
			return 0;

		return header.fingerprint;
	}

	u32 editor_asset_validator_t::cook_stale_project_assets(editor_asset_manager_t& manager, editor_work_context_t& work_context)
	{
		const string_t& cache_path = editor_project_t::get()._runtime.cache_path;

		struct startup_cook_entry_t
		{
			string_t source_full_path	 = {};
			sid_t	 asset_guid			 = NULL_SID;
			u64		 fingerprint		 = 0;
			bool	 needs_cook			 = false;
			bool	 needs_cpu_thumbnail = false;
		};

		vector_t<startup_cook_entry_t> stale_assets = {};

		for (auto& pair : manager._table_assets)
		{
			editor_asset_t&					 asset		= pair.second;
			const editor_asset_descriptor_t* descriptor = manager.find_descriptor(asset.descriptor);

			asset.runtime.pending_fingerprint = 0;

			if (asset.runtime.is_broken() || descriptor == nullptr || descriptor->cook_fn == nullptr)
				continue;

			asset.runtime.fingerprint = read_cached_fingerprint(cache_path, asset.guid, descriptor->wire_version);

			string_t source_full_path = {};

			if (descriptor->file_source && !manager.resolve_source_full_path(asset.source_guid, source_full_path))
			{
				asset.runtime.issue_flags |= editor_asset_issue_missing_source;
				SFG_ERR("cannot cook asset {0} during startup: source file missing", asset.runtime.relative_path.c_str());
				continue;
			}

			const u64  expected_fp = editor_asset_cooker_t::compute_cook_fingerprint(*descriptor, source_full_path.c_str(), asset.embedded_source, asset.cook_options);
			const bool needs_cook  = asset.runtime.fingerprint != expected_fp;
			bool	   needs_thumb = false;

			if (descriptor->thumbnail_mode == editor_asset_thumbnail_mode_e::cpu_generated && descriptor->thumbnail_fn != nullptr && asset.thumbnail_guid != NULL_SID)
			{
				if (needs_cook)
					needs_thumb = true;
				else
					needs_thumb = read_cached_fingerprint(cache_path, asset.thumbnail_guid, texture_loader_t::WIRE_VERSION) != editor_asset_thumbnailer_t::make_thumbnail_fingerprint(expected_fp);
			}

			if (needs_cook || needs_thumb)
			{
				stale_assets.push_back({
					.source_full_path	 = std::move(source_full_path),
					.asset_guid			 = asset.guid,
					.fingerprint		 = expected_fp,
					.needs_cook			 = needs_cook,
					.needs_cpu_thumbnail = needs_thumb,
				});
			}
		}

		if (stale_assets.empty() || cache_path.empty())
			return 0;

		const u32 total_to_cook = static_cast<u32>(stale_assets.size());
		u32		  cooked_count	= 0;
		string_t  asset_cache	= {};

		for (u32 i = 0; i < total_to_cook; ++i)
		{
			const startup_cook_entry_t& entry	 = stale_assets[i];
			const auto					asset_it = manager._table_assets.find(entry.asset_guid);

			if (asset_it == manager._table_assets.end())
				continue;

			editor_asset_t&					 asset		= asset_it->second;
			const editor_asset_descriptor_t* descriptor = manager.find_descriptor(asset.descriptor);

			if (descriptor == nullptr || descriptor->cook_fn == nullptr)
				continue;

			const string_t asset_name  = !asset.runtime.relative_path.empty() ? file_system_t::get_filename_from_path(asset.runtime.relative_path) : string_t("asset");
			char		   status[128] = {};
			std::snprintf(status, sizeof(status), "%s %s (%u / %u)", entry.needs_cook ? "Cooking" : "Generating thumbnail", asset_name.c_str(), i + 1, total_to_cook);

			const f32 progress = 0.50f + 0.45f * (static_cast<f32>(i) / static_cast<f32>(total_to_cook));
			work_context.set_progress(progress, status);

			const editor_asset_cook_context_t ctx = {
				.asset_name		  = asset_name.c_str(),
				.source_full_path = entry.source_full_path.c_str(),
				.embedded_source  = &asset.embedded_source,
				.cook_options	  = &asset.cook_options,
				.user_data		  = descriptor->cook_user_data,
				.asset_guid		  = asset.guid,
			};

			bool cook_ok = true;

			if (entry.needs_cook)
			{
				make_cache_bin_path(cache_path, asset.guid, asset_cache);

				if (editor_asset_cooker_t::cook_to_cache(descriptor->cook_fn, ctx, entry.fingerprint, cache_path.c_str(), asset_cache.c_str()))
				{
					asset.runtime.fingerprint = entry.fingerprint;
					asset.runtime.issue_flags &= ~editor_asset_issue_cook_failed;
					++cooked_count;
				}
				else
				{
					cook_ok					  = false;
					asset.runtime.fingerprint = 0;
					asset.runtime.issue_flags |= editor_asset_issue_cook_failed;
					delete_cached_bin_if_exists(cache_path, asset.guid);

					if (descriptor->thumbnail_mode != editor_asset_thumbnail_mode_e::builtin)
						delete_cached_bin_if_exists(cache_path, asset.thumbnail_guid);

					SFG_ERR("failed to cook asset during startup: {0}", asset.runtime.relative_path.c_str());
				}
			}

			if (cook_ok && entry.needs_cpu_thumbnail && descriptor->thumbnail_fn != nullptr && asset.thumbnail_guid != NULL_SID)
				editor_asset_thumbnailer_t::generate_and_save_cpu_thumbnail(descriptor->thumbnail_fn, ctx, asset.thumbnail_guid, entry.fingerprint, cache_path.c_str());

			frame_allocator_tls_t::reset();
		}

		return cooked_count;
	}

	bool editor_asset_validator_t::resolve_shader_source_full_path(const editor_asset_manager_t& manager, sid_t shader_guid, string_t& out_full_path)
	{
		out_full_path.resize(0);

		if (shader_guid == NULL_SID)
			return false;

		const editor_asset_t* shader_asset = manager.find_asset(shader_guid);

		if (shader_asset == nullptr || shader_asset->descriptor != "shader"_hs)
		{
			SFG_ERR("material validation failed: shader asset {0} not found", shader_guid);
			return false;
		}

		const editor_asset_source_t* shader_source = manager.find_source(shader_asset->source_guid);

		if (shader_source == nullptr || shader_source->relative_path.empty())
		{
			SFG_ERR("material validation failed: shader source {0} not found for shader {1}", shader_asset->source_guid, shader_guid);
			return false;
		}

		const string_t& root_path = shader_source->is_engine_asset ? editor_directories_t::get_editor_assets() : editor_project_t::get()._runtime.assets_path;

		if (root_path.empty())
			return false;

		out_full_path = root_path;
		out_full_path += shader_source->relative_path;
		file_system_t::fix_path(out_full_path);

		if (!file_system_t::exists(out_full_path.c_str()))
		{
			SFG_ERR("material validation failed: shader source file missing at {0}", out_full_path);
			out_full_path.resize(0);
			return false;
		}

		return true;
	}

	bool editor_asset_validator_t::validate_material_def_with_shader_path(const char* shader_source_full_path, material_def_t& in_out_material)
	{
		if (in_out_material.shader == NULL_RESOURCE_HANDLE || shader_source_full_path == nullptr || shader_source_full_path[0] == '\0')
			return false;

		shader_data_definition_t shader_def = {};

		if (!shader_cooker_t::parse_data_definition_from_file(shader_source_full_path, shader_def))
		{
			SFG_ERR("material validation failed: could not parse shader definition from {0}", shader_source_full_path);
			return false;
		}

		normalize_material_def_with_shader_def(shader_def, in_out_material);
		return true;
	}

	bool editor_asset_validator_t::validate_material_def(const editor_asset_manager_t& manager, material_def_t& in_out_material)
	{
		string_t shader_source_full_path = {};

		if (!resolve_shader_source_full_path(manager, in_out_material.shader, shader_source_full_path))
			return false;

		return validate_material_def_with_shader_path(shader_source_full_path.c_str(), in_out_material);
	}

	bool editor_asset_validator_t::validate_material_embedded_source(const editor_asset_manager_t& manager, string_t& in_out_embedded_source)
	{
		if (in_out_embedded_source.empty())
			return false;

		const nlohmann::json parsed = nlohmann::json::parse(in_out_embedded_source, nullptr, false);

		if (parsed.is_discarded() || !parsed.is_object())
			return false;

		material_def_t material = {};

		try
		{
			parsed.get_to(material);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("material validation failed: invalid material JSON: {0}", error.what());
			return false;
		}

		if (!validate_material_def(manager, material))
			return false;

		nlohmann::json normalized_json = material;
		normalized_json["schema"]	   = "sfg.schema.material";
		in_out_embedded_source		   = normalized_json.dump();
		return true;
	}
}
