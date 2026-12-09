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

#include "editor/assets_v2/editor_asset_manager_v2.hpp"
#include "editor/assets_v2/editor_asset_creator_v2.hpp"
#include "editor/assets_v2/editor_asset_glb_importer_v2.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_upgrader.hpp"
#include "editor/editor_work_controller.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_cook.hpp>
#include <sfg/core/runtime/resources/animation_def.hpp>
#include <sfg/core/runtime/resources/audio_cook.hpp>
#include <sfg/core/runtime/resources/cubemap_cook.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace sfg
{
	namespace
	{
		constexpr vec4f_t make_asset_v2_color(f32 r, f32 g, f32 b)
		{
			return {r / 255.0f, g / 255.0f, b / 255.0f, 1.0f};
		}

		bool extension_list_contains(const char* extensions, string_view_t target_lower)
		{
			if (extensions == nullptr || extensions[0] == '\0' || target_lower.empty())
				return false;

			const char* cursor = extensions;

			while (*cursor != '\0')
			{
				const char* start = cursor;

				while (*cursor != '\0' && *cursor != ';')
					++cursor;

				const char* end = cursor;

				while (start < end && (std::isspace(static_cast<unsigned char>(*start)) || *start == '.'))
					++start;

				while (end > start && std::isspace(static_cast<unsigned char>(*(end - 1))))
					--end;

				const size_t token_len = static_cast<size_t>(end - start);

				if (token_len == target_lower.size())
				{
					bool match = true;

					for (size_t i = 0; i < token_len; ++i)
					{
						if (std::tolower(static_cast<unsigned char>(start[i])) != static_cast<unsigned char>(target_lower[i]))
						{
							match = false;
							break;
						}
					}

					if (match)
						return true;
				}

				if (*cursor == ';')
					++cursor;
			}

			return false;
		}
	}

	editor_asset_manager_v2_t& editor_asset_manager_v2_t::get()
	{
		static editor_asset_manager_v2_t s_instance = {};

		return s_instance;
	}

	void editor_asset_manager_v2_t::init()
	{
		_operations.init(*this);
		_importer.init(*this);
		_table_descriptors.clear();
		_table_descriptors.reserve(18);
		_table_import_descriptors.clear();
		_table_import_descriptors.reserve(8);

		register_descriptor({.color = make_asset_v2_color(64.0f, 177.0f, 255.0f), .asset_type = "audio"_hs, .display_name = "Audio", .extension = "mp3", .file_source = true});
		register_descriptor({.color = make_asset_v2_color(245.0f, 194.0f, 82.0f), .asset_type = "font"_hs, .display_name = "Font", .extension = "ttf", .file_source = true});
		register_descriptor({.color = make_asset_v2_color(158.0f, 120.0f, 255.0f), .asset_type = "mesh"_hs, .display_name = "Mesh", .extension = "sfg_mesh", .file_source = true});
		register_descriptor({.color = make_asset_v2_color(184.0f, 155.0f, 255.0f), .asset_type = "skeleton"_hs, .display_name = "Skeleton", .file_source = false});
		register_descriptor({.color = make_asset_v2_color(255.0f, 129.0f, 80.0f), .asset_type = "animation"_hs, .display_name = "Animation", .extension = "sfg_anim", .file_source = true});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Opaque Material", .id = "opaque"_hs},
					{.title = "Opaque Unlit Material", .id = "opaque_unlit"_hs},
					{.title = "Transparent Material", .id = "transparent"_hs},
					{.title = "Transparent Unlit Material", .id = "transparent_unlit"_hs},
					{.title = "Skybox Material", .id = "skybox"_hs},
					{.title = "Sprite Lit Material", .id = "sprite_lit"_hs},
					{.title = "Sprite Unlit Material", .id = "sprite_unlit"_hs},
					{.title = "Line Material", .id = "line"_hs},
					{.title = "Particle Material", .id = "particle"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(255.0f, 102.0f, 0.0f),
			.asset_type		  = "material"_hs,
			.display_name	  = "Material",
			.file_source	  = false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Lit Shader", .id = "lit"_hs},
					{.title = "Unlit Shader", .id = "unlit"_hs},
					{.title = "UI Shader", .id = "ui"_hs},
					{.title = "UI Text Shader", .id = "ui_text"_hs},
					{.title = "UI Texture Shader", .id = "ui_texture"_hs},
					{.title = "Skybox Shader", .id = "skybox"_hs},
					{.title = "Sprite Lit Shader", .id = "sprite_lit"_hs},
					{.title = "Sprite Unlit Shader", .id = "sprite_unlit"_hs},
					{.title = "Line Shader", .id = "line"_hs},
					{.title = "Particle Shader", .id = "particle"_hs},
					{.title = "Custom Shader", .id = "custom"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(90.0f, 190.0f, 255.0f),
			.asset_type		  = "shader"_hs,
			.display_name	  = "Shader",
			.extension		  = "hlsl",
			.file_source	  = true,
		});
		register_descriptor({.color = make_asset_v2_color(151.0f, 0.0f, 119.0f), .asset_type = "texture"_hs, .display_name = "Texture", .extension = "png;jpg;jpeg", .file_source = true});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Texture Sampler", .id = "texture_sampler"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(180.0f, 0.0f, 119.0f),
			.asset_type		  = "texture_sampler"_hs,
			.display_name	  = "Texture Sampler",
			.file_source	  = false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Physical Material", .id = "physical_material"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(214.0f, 65.0f, 57.0f),
			.asset_type		  = "physical_material"_hs,
			.display_name	  = "Physical Material",
			.file_source	  = false,
		});
		register_descriptor({.color = make_asset_v2_color(107.0f, 210.0f, 132.0f), .asset_type = "prefab"_hs, .display_name = "Prefab", .file_source = false});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Animation Library", .id = "animation_library"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(245.0f, 118.0f, 182.0f),
			.asset_type		  = "animation_library"_hs,
			.display_name	  = "Animation Library",
			.file_source	  = false,
		});
		register_descriptor({.color = make_asset_v2_color(87.0f, 175.0f, 142.0f), .asset_type = "cubemap"_hs, .display_name = "Cubemap", .extension = "hdr", .file_source = true});
		register_descriptor({.color = make_asset_v2_color(214.0f, 96.0f, 57.0f), .asset_type = "physics_collision_mesh"_hs, .display_name = "Collision Mesh", .extension = "sfg_col", .file_source = true});
		register_descriptor({.color = make_asset_v2_color(212.0f, 85.0f, 169.0f), .asset_type = "sprite"_hs, .display_name = "Sprite", .extension = "png", .file_source = true});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Curve", .id = "curve"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(235.0f, 89.0f, 102.0f),
			.asset_type		  = "curve"_hs,
			.display_name	  = "Curve",
			.file_source	  = false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Ragdoll", .id = "ragdoll"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(184.0f, 155.0f, 255.0f),
			.asset_type		  = "ragdoll"_hs,
			.display_name	  = "Ragdoll",
			.file_source	  = false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "World", .id = "world"_hs},
				},
			.on_create_menu	  = editor_asset_creator_v2_t::on_create_menu,
			.create_user_data = this,
			.color			  = make_asset_v2_color(98.0f, 212.0f, 205.0f),
			.asset_type		  = "world"_hs,
			.display_name	  = "World",
			.file_source	  = false,
		});

		register_import_descriptor({
			.id				   = "audio"_hs,
			.target_asset_type = "audio"_hs,
			.options_type_id   = type_id_t<audio_cook_config_t>::value,
			.display_name	   = "Audio",
			.extensions		   = "mp3",
		});
		register_import_descriptor({
			.id				   = "texture"_hs,
			.target_asset_type = "texture"_hs,
			.options_type_id   = type_id_t<texture_cook_config_t>::value,
			.display_name	   = "Texture",
			.extensions		   = "png;jpg;jpeg",
		});
		register_import_descriptor({
			.id				   = "cubemap"_hs,
			.target_asset_type = "cubemap"_hs,
			.options_type_id   = type_id_t<cubemap_cook_config_t>::value,
			.display_name	   = "Cubemap",
			.extensions		   = "hdr",
		});
		register_import_descriptor({
			.id				   = "font"_hs,
			.target_asset_type = "font"_hs,
			.display_name	   = "Font",
			.extensions		   = "ttf",
		});
		register_import_descriptor({
			.validate_options = editor_asset_glb_importer_v2_t::validate_import_options,
			.custom_import	  = editor_asset_glb_importer_v2_t::custom_import,
			.id				  = "glb"_hs,
			.options_type_id  = type_id_t<glb_cook_config_t>::value,
			.display_name	  = "Model",
			.extensions		  = "glb",
		});
	}

	void editor_asset_manager_v2_t::uninit()
	{
		_importer.uninit();
		_operations.uninit();
		_table_descriptors.clear();
		_table_import_descriptors.clear();
		_table_folders.clear();
		_table_sources.clear();
		_table_assets.clear();
	}

	void editor_asset_manager_v2_t::tick()
	{
		_importer.tick();
	}

	void editor_asset_manager_v2_t::upsert_source(sid_t source_guid, const string_t& relative_path, sid_t parent_folder_guid, bool is_engine_asset)
	{
		if (source_guid == NULL_SID)
			return;

		auto [it, inserted]			  = _table_sources.try_emplace(source_guid);
		it->second.relative_path	  = relative_path;
		it->second.parent_folder_guid = parent_folder_guid;
		it->second.is_engine_asset	  = is_engine_asset;

		if (inserted)
			it->second.ref_count = 0;
	}

	void editor_asset_manager_v2_t::register_descriptor(editor_asset_descriptor_v2_t descriptor)
	{
		SFG_ASSERT(descriptor.asset_type != NULL_SID);
		SFG_ASSERT(_table_descriptors.find(descriptor.asset_type) == _table_descriptors.end());

		const sid_t asset_type = descriptor.asset_type;
		_table_descriptors.emplace(asset_type, std::move(descriptor));
	}

	void editor_asset_manager_v2_t::unregister_descriptor(sid_t asset_type)
	{
		SFG_ASSERT(asset_type != NULL_SID);

		_table_descriptors.erase(asset_type);
	}

	void editor_asset_manager_v2_t::register_import_descriptor(editor_asset_import_descriptor_v2_t descriptor)
	{
		SFG_ASSERT(descriptor.id != NULL_SID);
		SFG_ASSERT(descriptor.extensions[0] != '\0');
		SFG_ASSERT(descriptor.custom_import != nullptr || descriptor.target_asset_type != NULL_SID);
		SFG_ASSERT(_table_import_descriptors.find(descriptor.id) == _table_import_descriptors.end());

		const sid_t id = descriptor.id;
		_table_import_descriptors.emplace(id, descriptor);
	}

	void editor_asset_manager_v2_t::unregister_import_descriptor(sid_t id)
	{
		SFG_ASSERT(id != NULL_SID);

		_table_import_descriptors.erase(id);
	}

	const editor_asset_descriptor_v2_t* editor_asset_manager_v2_t::find_descriptor(sid_t asset_type) const
	{
		if (asset_type == NULL_SID)
			return nullptr;

		const auto it = _table_descriptors.find(asset_type);

		return it != _table_descriptors.end() ? &it->second : nullptr;
	}

	const editor_asset_import_descriptor_v2_t* editor_asset_manager_v2_t::find_import_descriptor(sid_t id) const
	{
		if (id == NULL_SID)
			return nullptr;

		const auto it = _table_import_descriptors.find(id);

		return it != _table_import_descriptors.end() ? &it->second : nullptr;
	}

	const editor_asset_import_descriptor_v2_t* editor_asset_manager_v2_t::find_import_descriptor_by_extension(string_view_t extension) const
	{
		if (extension.empty())
			return nullptr;

		string_t ext_lower(extension.data(), extension.size());

		while (!ext_lower.empty() && ext_lower.front() == '.')
			ext_lower.erase(ext_lower.begin());

		if (ext_lower.empty())
			return nullptr;

		string_util::to_lower(ext_lower);

		for (const auto& pair : _table_import_descriptors)
		{
			if (extension_list_contains(pair.second.extensions, ext_lower))
				return &pair.second;
		}

		return nullptr;
	}

	void editor_asset_manager_v2_t::build_import_extensions_filter(string_t& out_filter) const
	{
		out_filter.resize(0);

		frame_vector_t<string_t> unique_extensions = {};

		for (const auto& pair : _table_import_descriptors)
		{
			const char* cursor = pair.second.extensions;

			while (*cursor != '\0')
			{
				const char* start = cursor;

				while (*cursor != '\0' && *cursor != ';')
					++cursor;

				const char* end = cursor;

				while (start < end && (std::isspace(static_cast<unsigned char>(*start)) || *start == '.'))
					++start;

				while (end > start && std::isspace(static_cast<unsigned char>(*(end - 1))))
					--end;

				if (end > start)
				{
					string_t token(start, static_cast<size_t>(end - start));
					string_util::to_lower(token);

					if (std::find(unique_extensions.begin(), unique_extensions.end(), token) == unique_extensions.end())
						unique_extensions.push_back(std::move(token));
				}

				if (*cursor == ';')
					++cursor;
			}
		}

		std::sort(unique_extensions.begin(), unique_extensions.end());

		for (size_t i = 0; i < unique_extensions.size(); ++i)
		{
			if (i != 0)
				out_filter += ';';

			out_filter += unique_extensions[i];
		}
	}

	const editor_asset_v2_t* editor_asset_manager_v2_t::find_asset(sid_t guid) const
	{
		if (guid == NULL_SID)
			return nullptr;

		const auto it = _table_assets.find(guid);

		return it != _table_assets.end() ? &it->second : nullptr;
	}

	const editor_asset_folder_v2_t* editor_asset_manager_v2_t::find_folder(sid_t guid) const
	{
		if (guid == NULL_SID)
			return nullptr;

		const auto it = _table_folders.find(guid);

		return it != _table_folders.end() ? &it->second : nullptr;
	}

	const editor_asset_source_v2_t* editor_asset_manager_v2_t::find_source(sid_t guid) const
	{
		if (guid == NULL_SID)
			return nullptr;

		const auto it = _table_sources.find(guid);

		return it != _table_sources.end() ? &it->second : nullptr;
	}

	bool editor_asset_manager_v2_t::resolve_source_full_path(sid_t source_guid, string_t& out_full_path) const
	{
		out_full_path.resize(0);

		const editor_asset_source_v2_t* source = find_source(source_guid);

		if (source == nullptr || source->relative_path.empty())
			return false;

		const string_t& root_path = source->is_engine_asset ? editor_directories_t::get_editor_assets() : editor_project_t::get()._runtime.assets_path;

		if (root_path.empty())
			return false;

		out_full_path = root_path;
		out_full_path += source->relative_path;
		file_system_t::fix_path(out_full_path);

		if (!file_system_t::exists(out_full_path.c_str()))
		{
			out_full_path.resize(0);
			return false;
		}

		return true;
	}

	bool editor_asset_manager_v2_t::load_mesh_def(sid_t mesh_guid, mesh_def_t& out_def) const
	{
		out_def = {};

		const editor_asset_v2_t* asset = find_asset(mesh_guid);

		if (asset == nullptr || asset->descriptor != "mesh"_hs)
			return false;

		string_t source_path = {};

		if (!resolve_source_full_path(asset->source_guid, source_path))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(source_path.c_str());

		if (stream.empty() || !mesh_cooker::deserialize_raw_blob(stream, out_def))
			return false;

		if (!asset->embedded_source.empty())
		{
			const nlohmann::json embedded = nlohmann::json::parse(asset->embedded_source, nullptr, false);

			if (!embedded.is_discarded() && embedded.is_object() && embedded.contains("preview_materials") && embedded["preview_materials"].is_array())
			{
				for (const nlohmann::json& item : embedded["preview_materials"])
				{
					if (item.is_number_unsigned())
						out_def.preview_materials.push_back(item.get<resource_handle_t>());
				}
			}
		}

		return true;
	}

	bool editor_asset_manager_v2_t::load_animation_def(sid_t animation_guid, animation_def_t& out_def) const
	{
		out_def = {};

		const editor_asset_v2_t* asset = find_asset(animation_guid);

		if (asset == nullptr || asset->descriptor != "animation"_hs)
			return false;

		string_t source_path = {};

		if (!resolve_source_full_path(asset->source_guid, source_path))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(source_path.c_str());

		if (stream.empty() || !animation_cooker::deserialize_raw_blob(stream, out_def))
			return false;

		out_def.event_count = 0;

		if (!asset->embedded_source.empty())
		{
			const nlohmann::json embedded = nlohmann::json::parse(asset->embedded_source, nullptr, false);

			if (!embedded.is_discarded() && embedded.is_object())
			{
				out_def.preview_mesh	 = embedded.value<resource_handle_t>("preview_mesh", out_def.preview_mesh);
				out_def.preview_skeleton = embedded.value<resource_handle_t>("preview_skeleton", out_def.preview_skeleton);

				if (embedded.contains("events") && embedded["events"].is_array())
				{
					for (const nlohmann::json& item : embedded["events"])
					{
						if (out_def.event_count >= MAX_CLIP_EVENTS)
							break;

						animation_event_def_t ev = {};

						if (item.is_object() && reflection_registry_t::get().type_from_json(type_id_t<animation_event_def_t>::value, &ev, nullptr, item))
							out_def.events[out_def.event_count++] = ev;
					}
				}
			}
		}

		return true;
	}

	bool editor_asset_manager_v2_t::insert_asset(editor_asset_v2_t asset)
	{
		if (asset.guid == NULL_SID)
			return false;

		if (_table_assets.find(asset.guid) != _table_assets.end())
			return false;

		const sid_t guid = asset.guid;

		if (is_file_source_asset(asset))
			increment_source_ref(asset.source_guid);

		_table_assets.emplace(guid, std::move(asset));

		return true;
	}

	bool editor_asset_manager_v2_t::remove_asset(sid_t asset_guid)
	{
		if (asset_guid == NULL_SID)
			return false;

		const auto asset_it = _table_assets.find(asset_guid);

		if (asset_it == _table_assets.end())
			return false;

		if (is_file_source_asset(asset_it->second))
			decrement_source_ref(asset_it->second.source_guid);

		_table_assets.erase(asset_it);

		return true;
	}

	void editor_asset_manager_v2_t::ensure_default_assets_exist()
	{
		const string_t& editor_assets = editor_directories_t::get_editor_assets();

		if (editor_assets.empty())
			return;

		string_t manifest_path = editor_assets;
		manifest_path += "project_assets_manifest.sfg_asset";

		if (!file_system_t::exists(manifest_path.c_str()))
		{
			SFG_ERR("default assets manifest not found: {0}", manifest_path);
			return;
		}

		const string_t		 manifest_text = file_system_t::read_file_as_string(manifest_path.c_str());
		const nlohmann::json manifest_doc  = nlohmann::json::parse(manifest_text, nullptr, false);

		if (manifest_doc.is_discarded() || !manifest_doc.contains("assets") || !manifest_doc["assets"].is_array())
		{
			SFG_ERR("failed to parse default assets manifest: {0}", manifest_path);
			return;
		}

		constexpr sid_t ENGINE_FOLDER_GUID			   = "_engine"_hs;
		auto [engine_folder_it, engine_folder_created] = _table_folders.try_emplace(ENGINE_FOLDER_GUID);
		engine_folder_it->second.relative_path		   = "_engine";
		engine_folder_it->second.parent_folder_guid	   = NULL_SID;
		engine_folder_it->second.is_engine_asset	   = true;

		string_t full_template_path = {};

		for (const nlohmann::json& entry : manifest_doc["assets"])
		{
			if (!entry.is_object())
				continue;

			const string_t template_rel = entry.value<string_t>("template", {});

			if (template_rel.empty())
				continue;

			full_template_path = editor_assets;
			full_template_path += template_rel;

			if (!file_system_t::exists(full_template_path.c_str()))
			{
				SFG_ERR("default v2 asset template missing: {0}", full_template_path);
				continue;
			}

			const string_t		 asset_text = file_system_t::read_file_as_string(full_template_path.c_str());
			const nlohmann::json asset_doc	= nlohmann::json::parse(asset_text, nullptr, false);

			if (asset_doc.is_discarded())
			{
				SFG_ERR("failed to parse default v2 asset: {0}", full_template_path);
				continue;
			}

			editor_asset_v2_t asset = {};

			try
			{
				asset_doc.get_to(asset);
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to deserialize default v2 asset {0}: {1}", full_template_path, error.what());
				continue;
			}

			if (asset.guid == NULL_SID)
			{
				SFG_ERR("default v2 asset has invalid guid: {0}", full_template_path);
				continue;
			}

			asset.runtime.relative_path		 = template_rel;
			asset.runtime.parent_folder_guid = ENGINE_FOLDER_GUID;
			asset.runtime.fingerprint		 = 0;
			asset.runtime.is_engine_asset	 = true;

			string_t source_rel = entry.value<string_t>("source", {});

			if (!source_rel.empty())
			{
				const sid_t source_guid		   = TO_SID(source_rel);
				asset.source_guid			   = source_guid;
				auto [source_it, source_added] = _table_sources.try_emplace(source_guid);

				source_it->second.relative_path		 = std::move(source_rel);
				source_it->second.parent_folder_guid = ENGINE_FOLDER_GUID;
				source_it->second.is_engine_asset	 = true;

				if (source_added)
					source_it->second.ref_count = 0;
			}

			if (_table_assets.find(asset.guid) != _table_assets.end())
				remove_asset(asset.guid);

			insert_asset(std::move(asset));
		}
	}

	bool editor_asset_manager_v2_t::ensure_project_assets(editor_work_context_t& work_context)
	{
		work_context.set_progress(0.0f, "Validating project assets");

		if (!editor_upgrader_t::validate_project_assets())
			return false;

		work_context.set_progress(0.15f, "Ensuring default assets");
		ensure_default_assets_exist();

		work_context.set_progress(0.35f, "Scanning project assets");
		_operations.purge_folders();
		_operations.purge_sources();
		_operations.purge_assets();
		_operations.rescan_folders();
		_operations.rescan_sources();
		_operations.rescan_assets();

		// TODO: clean stale cache binaries
		// TODO: ensure cooked binaries (missing / stale fingerprint)
		// TODO: ensure thumbnails
		// TODO: reimport / source change reconciliation flow

		return true;
	}

	bool editor_asset_manager_v2_t::is_file_source_asset(const editor_asset_v2_t& asset) const
	{
		if (asset.source_guid == NULL_SID)
			return false;

		const auto desc_it = _table_descriptors.find(asset.descriptor);

		return desc_it != _table_descriptors.end() && desc_it->second.file_source;
	}

	void editor_asset_manager_v2_t::increment_source_ref(sid_t source_guid)
	{
		if (source_guid == NULL_SID)
			return;

		const auto source_it = _table_sources.find(source_guid);

		if (source_it != _table_sources.end())
			++source_it->second.ref_count;
	}

	void editor_asset_manager_v2_t::decrement_source_ref(sid_t source_guid)
	{
		if (source_guid == NULL_SID)
			return;

		const auto source_it = _table_sources.find(source_guid);

		if (source_it != _table_sources.end() && source_it->second.ref_count > 0)
			--source_it->second.ref_count;
	}
}
