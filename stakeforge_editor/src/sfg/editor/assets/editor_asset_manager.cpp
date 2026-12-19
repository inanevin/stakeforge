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
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_cooker.hpp"
#include "editor/assets/editor_asset_creator.hpp"
#include "editor/assets/editor_glb_importer.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_file_watch_controller.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_work_controller.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation.hpp>
#include <sfg/core/runtime/resources/animation_cook.hpp>
#include <sfg/core/runtime/resources/animation_def.hpp>
#include <sfg/core/runtime/resources/animation_library.hpp>
#include <sfg/core/runtime/resources/audio.hpp>
#include <sfg/core/runtime/resources/audio_cook.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/cubemap.hpp>
#include <sfg/core/runtime/resources/cubemap_cook.hpp>
#include <sfg/core/runtime/resources/curve.hpp>
#include <sfg/core/runtime/resources/data_table.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/widget.hpp>
#include <sfg/core/runtime/resources/material.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/physical_material.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/prefab.hpp>
#include <sfg/core/runtime/resources/ragdoll.hpp>
#include <sfg/core/runtime/resources/sequence.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/shader_cook.hpp>
#include <sfg/core/runtime/resources/skeleton.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/resources/texture.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/resources/texture_sampler.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace sfg
{
	namespace
	{
		constexpr vec4f_t make_asset_color(f32 r, f32 g, f32 b)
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

		u64 compute_assets_root_seed(const string_t& assets_path)
		{
			if (assets_path.empty())
				return 0;

			string_t normalized = file_system_t::get_absolute_path(assets_path.c_str());
			file_system_t::fix_path_end_slash(normalized);
			string_util::to_lower(normalized);
			return hashing_t::hash_u64(normalized.c_str(), normalized.size());
		}

		sid_t hash_relative_path_with_seed(u64 root_seed, const string_t& relative_path)
		{
			char		 buf[2048] = {};
			const size_t len	   = relative_path.size() < sizeof(buf) - 1 ? relative_path.size() : sizeof(buf) - 1;

			for (size_t i = 0; i < len; ++i)
			{
				const char c = relative_path[i];
				buf[i]		 = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}

			return hashing_t::hash_u64(root_seed, buf, len);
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

		void delete_cached_asset_files(const string_t& cache_path, sid_t asset_guid, sid_t thumbnail_guid)
		{
			if (cache_path.empty())
				return;

			string_t full_path = {};

			if (asset_guid != NULL_SID)
			{
				make_cache_bin_path(cache_path, asset_guid, full_path);

				if (file_system_t::exists(full_path.c_str()))
					file_system_t::delete_file(full_path.c_str());
			}

			if (thumbnail_guid != NULL_SID && thumbnail_guid != asset_guid)
			{
				make_cache_bin_path(cache_path, thumbnail_guid, full_path);

				if (file_system_t::exists(full_path.c_str()))
					file_system_t::delete_file(full_path.c_str());
			}
		}
	}

	editor_asset_manager_t& editor_asset_manager_t::get()
	{
		static editor_asset_manager_t s_instance = {};

		return s_instance;
	}

	void editor_asset_manager_t::init()
	{
		_operations.init(*this);
		_importer.init(*this);
		_table_descriptors.clear();
		_table_descriptors.reserve(17);
		_table_import_descriptors.clear();
		_table_import_descriptors.reserve(8);
		_assets_path_hash_seed = 0;

		register_descriptor({
			.cook_fn				= editor_asset_cooker_t::cook_audio,
			.color					= make_asset_color(64.0f, 177.0f, 255.0f),
			.asset_type				= "audio"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/audio.png"_hs,
			.wire_version			= audio_loader_t::WIRE_VERSION,
			.display_name			= "Audio",
			.extension				= "mp3",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= true,
		});
		register_descriptor({
			.cook_fn		= editor_asset_cooker_t::cook_font,
			.thumbnail_fn	= editor_asset_thumbnailer_t::generate_font_thumbnail,
			.color			= make_asset_color(245.0f, 194.0f, 82.0f),
			.asset_type		= "font"_hs,
			.wire_version	= font_loader_t::WIRE_VERSION,
			.display_name	= "Font",
			.extension		= "ttf",
			.thumbnail_mode = editor_asset_thumbnail_mode_e::cpu_generated,
			.file_source	= true,
		});
		register_descriptor({
			.cook_fn		  = editor_asset_cooker_t::cook_mesh,
			.color			  = make_asset_color(158.0f, 120.0f, 255.0f),
			.asset_type		  = "mesh"_hs,
			.wire_version	  = mesh_loader_t::WIRE_VERSION,
			.raw_blob_version = mesh_cooker_t::RAW_BLOB_WIRE_VERSION,
			.display_name	  = "Mesh",
			.extension		  = "sfg_mesh",
			.thumbnail_mode	  = editor_asset_thumbnail_mode_e::gpu_rendered,
			.file_source	  = true,
		});
		register_descriptor({
			.cook_fn				= editor_asset_cooker_t::cook_skeleton,
			.color					= make_asset_color(184.0f, 155.0f, 255.0f),
			.asset_type				= "skeleton"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/skeleton.png"_hs,
			.wire_version			= skeleton_loader_t::WIRE_VERSION,
			.display_name			= "Skeleton",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.cook_fn				= editor_asset_cooker_t::cook_animation,
			.color					= make_asset_color(255.0f, 129.0f, 80.0f),
			.asset_type				= "animation"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/animation_clip.png"_hs,
			.wire_version			= animation_loader_t::WIRE_VERSION,
			.raw_blob_version		= animation_cooker_t::RAW_BLOB_WIRE_VERSION,
			.display_name			= "Animation",
			.extension				= "sfg_anim",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= true,
		});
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
					{.title = "Decal Material", .id = "decal"_hs},
					{.title = "Particle Material", .id = "particle"_hs},
				},
			.on_create_menu	  = editor_asset_creator_t::on_create_menu,
			.create_user_data = this,
			.cook_fn		  = editor_asset_cooker_t::cook_material,
			.color			  = make_asset_color(255.0f, 102.0f, 0.0f),
			.asset_type		  = "material"_hs,
			.wire_version	  = material_loader_t::WIRE_VERSION,
			.display_name	  = "Material",
			.thumbnail_mode	  = editor_asset_thumbnail_mode_e::gpu_rendered,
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
					{.title = "Decal Shader", .id = "decal"_hs},
					{.title = "Particle Shader", .id = "particle"_hs},
					{.title = "Custom Shader", .id = "custom"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_shader,
			.fingerprint_extra_fn	= editor_asset_cooker_t::shader_fingerprint_extra,
			.color					= make_asset_color(90.0f, 190.0f, 255.0f),
			.asset_type				= "shader"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/shader.png"_hs,
			.wire_version			= shader_loader_t::WIRE_VERSION,
			.display_name			= "Shader",
			.extension				= "hlsl",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= true,
		});
		register_descriptor({
			.cook_fn		= editor_asset_cooker_t::cook_texture,
			.thumbnail_fn	= editor_asset_thumbnailer_t::generate_texture_thumbnail,
			.color			= make_asset_color(151.0f, 0.0f, 119.0f),
			.asset_type		= "texture"_hs,
			.wire_version	= texture_loader_t::WIRE_VERSION,
			.display_name	= "Texture",
			.extension		= "png;jpg;jpeg",
			.thumbnail_mode = editor_asset_thumbnail_mode_e::cpu_generated,
			.file_source	= true,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Texture Sampler", .id = "texture_sampler"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_texture_sampler,
			.color					= make_asset_color(180.0f, 0.0f, 119.0f),
			.asset_type				= "texture_sampler"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/texture_sampler.png"_hs,
			.wire_version			= texture_sampler_loader_t::WIRE_VERSION,
			.display_name			= "Texture Sampler",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Physical Material", .id = "physical_material"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_physical_material,
			.color					= make_asset_color(214.0f, 65.0f, 57.0f),
			.asset_type				= "physical_material"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/physical_material.png"_hs,
			.wire_version			= physical_material_loader_t::WIRE_VERSION,
			.display_name			= "Physical Material",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.cook_fn		= editor_asset_cooker_t::cook_prefab,
			.color			= make_asset_color(107.0f, 210.0f, 132.0f),
			.asset_type		= "prefab"_hs,
			.wire_version	= prefab_loader_t::WIRE_VERSION,
			.display_name	= "Prefab",
			.thumbnail_mode = editor_asset_thumbnail_mode_e::gpu_rendered,
			.file_source	= false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Animation Library", .id = "animation_library"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_animation_library,
			.color					= make_asset_color(245.0f, 118.0f, 182.0f),
			.asset_type				= "animation_library"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/animation_library.png"_hs,
			.wire_version			= animation_library_loader_t::WIRE_VERSION,
			.display_name			= "Animation Library",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.cook_fn				= editor_asset_cooker_t::cook_cubemap,
			.color					= make_asset_color(87.0f, 175.0f, 142.0f),
			.asset_type				= "cubemap"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/world.png"_hs,
			.wire_version			= cubemap_loader_t::WIRE_VERSION,
			.display_name			= "Cubemap",
			.extension				= "hdr",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= true,
		});
		register_descriptor({
			.cook_fn		  = editor_asset_cooker_t::cook_physics_collision_mesh,
			.color			  = make_asset_color(214.0f, 96.0f, 57.0f),
			.asset_type		  = "physics_collision_mesh"_hs,
			.wire_version	  = physics_collision_mesh_loader_t::WIRE_VERSION,
			.raw_blob_version = physics_collision_mesh_cooker_t::RAW_BLOB_WIRE_VERSION,
			.display_name	  = "Collision Mesh",
			.extension		  = "sfg_col",
			.thumbnail_mode	  = editor_asset_thumbnail_mode_e::gpu_rendered,
			.file_source	  = true,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Curve", .id = "curve"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_curve,
			.color					= make_asset_color(235.0f, 89.0f, 102.0f),
			.asset_type				= "curve"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/curve.png"_hs,
			.wire_version			= curve_loader_t::WIRE_VERSION,
			.display_name			= "Curve",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Ragdoll", .id = "ragdoll"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_ragdoll,
			.color					= make_asset_color(184.0f, 155.0f, 255.0f),
			.asset_type				= "ragdoll"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/ragdoll.png"_hs,
			.wire_version			= ragdoll_loader_t::WIRE_VERSION,
			.display_name			= "Ragdoll",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Data Table", .id = "data_table"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_data_table,
			.color					= make_asset_color(110.0f, 178.0f, 240.0f),
			.asset_type				= "data_table"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/texture_sampler.png"_hs,
			.wire_version			= data_table_loader_t::WIRE_VERSION,
			.display_name			= "Data Table",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Widget", .id = "widget"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_widget,
			.color					= make_asset_color(205.0f, 68.0f, 168.0f),
			.asset_type				= "widget"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/animation_library.png"_hs,
			.wire_version			= widget_loader_t::WIRE_VERSION,
			.display_name			= "Widget",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "Sequence", .id = "sequence"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.cook_fn				= editor_asset_cooker_t::cook_sequence,
			.color					= make_asset_color(74.0f, 204.0f, 148.0f),
			.asset_type				= "sequence"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/animation_clip.png"_hs,
			.wire_version			= sequence_loader_t::WIRE_VERSION,
			.display_name			= "Sequence",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});
		register_descriptor({
			.create_menu_items =
				{
					{.title = "World", .id = "world"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= this,
			.color					= make_asset_color(98.0f, 212.0f, 205.0f),
			.asset_type				= "world"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/world.png"_hs,
			.display_name			= "World",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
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
			.validate_options = editor_glb_importer_t::validate_import_options,
			.custom_import	  = editor_glb_importer_t::custom_import,
			.id				  = "glb"_hs,
			.options_type_id  = type_id_t<glb_cook_config_t>::value,
			.display_name	  = "Model",
			.extensions		  = "glb",
		});
	}

	void editor_asset_manager_t::uninit()
	{
		_importer.uninit();
		_operations.uninit();
		_table_descriptors.clear();
		_table_import_descriptors.clear();
		_table_folders.clear();
		_table_sources.clear();
		_table_assets.clear();
		_assets_path_hash_seed = 0;
	}

	void editor_asset_manager_t::tick()
	{
		_importer.tick();
	}

	void editor_asset_manager_t::cook_pending_custom_shaders()
	{
		const string_t& cache_path = editor_project_t::get()._runtime.cache_path;

		if (cache_path.empty())
			return;

		frame_vector_t<sid_t> pending_guids = {};
		string_t			  bin_path		= {};

		for (const auto& pair : _table_assets)
		{
			const editor_asset_t& asset = pair.second;

			if (asset.runtime.is_engine_asset || asset.descriptor != "shader"_hs || asset.cook_options.empty())
				continue;

			const nlohmann::json cook_doc = nlohmann::json::parse(asset.cook_options, nullptr, false);

			if (cook_doc.is_discarded() || !cook_doc.is_object())
				continue;

			shader_cook_config_t config = {};

			if (!reflection_registry_t::get().type_from_json(type_id_t<shader_cook_config_t>::value, &config, nullptr, cook_doc))
				continue;

			if (config.type != shader_type_e::custom_shader)
				continue;

			make_cache_bin_path(cache_path, asset.guid, bin_path);
			bool needs_cook = !file_system_t::exists(bin_path.c_str());

			if (!needs_cook)
			{
				istream_t stream = serializer_t::load_from_file_slice(bin_path.c_str(), 0, sizeof(resource_header_t) + sizeof(shader_cooked_header_t));

				if (stream.get_size() < sizeof(resource_header_t) + sizeof(shader_cooked_header_t))
				{
					needs_cook = true;
				}
				else
				{
					resource_header_t header = {};
					header.deserialize(stream);

					if (header.type != resource_type_e::shader || header.magic != shader_loader_t::WIRE_MAGIC || header.version != shader_loader_t::WIRE_VERSION)
					{
						needs_cook = true;
					}
					else
					{
						shader_cooked_header_t shader_header = {};
						stream >> shader_header.custom_fallback;
						needs_cook = shader_header.custom_fallback != 0;
					}
				}
			}

			if (needs_cook)
				pending_guids.push_back(asset.guid);
		}

		if (!pending_guids.empty())
			_importer.enqueue_cook({.data = pending_guids.data(), .size = pending_guids.size()});
	}

	void editor_asset_manager_t::upsert_source(sid_t source_guid, const string_t& relative_path, sid_t parent_folder_guid, bool is_engine_asset)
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

	void editor_asset_manager_t::register_descriptor(editor_asset_descriptor_t descriptor)
	{
		SFG_ASSERT(descriptor.asset_type != NULL_SID);
		SFG_ASSERT(_table_descriptors.find(descriptor.asset_type) == _table_descriptors.end());

		const sid_t asset_type = descriptor.asset_type;
		_table_descriptors.emplace(asset_type, std::move(descriptor));
	}

	void editor_asset_manager_t::unregister_descriptor(sid_t asset_type)
	{
		SFG_ASSERT(asset_type != NULL_SID);

		_table_descriptors.erase(asset_type);
	}

	void editor_asset_manager_t::register_import_descriptor(editor_asset_import_descriptor_t descriptor)
	{
		SFG_ASSERT(descriptor.id != NULL_SID);
		SFG_ASSERT(descriptor.extensions[0] != '\0');
		SFG_ASSERT(descriptor.custom_import != nullptr || descriptor.target_asset_type != NULL_SID);
		SFG_ASSERT(_table_import_descriptors.find(descriptor.id) == _table_import_descriptors.end());

		const sid_t id = descriptor.id;
		_table_import_descriptors.emplace(id, descriptor);
	}

	void editor_asset_manager_t::unregister_import_descriptor(sid_t id)
	{
		SFG_ASSERT(id != NULL_SID);

		_table_import_descriptors.erase(id);
	}

	const editor_asset_descriptor_t* editor_asset_manager_t::find_descriptor(sid_t asset_type) const
	{
		if (asset_type == NULL_SID)
			return nullptr;

		const auto it = _table_descriptors.find(asset_type);

		return it != _table_descriptors.end() ? &it->second : nullptr;
	}

	const editor_asset_import_descriptor_t* editor_asset_manager_t::find_import_descriptor(sid_t id) const
	{
		if (id == NULL_SID)
			return nullptr;

		const auto it = _table_import_descriptors.find(id);

		return it != _table_import_descriptors.end() ? &it->second : nullptr;
	}

	const editor_asset_import_descriptor_t* editor_asset_manager_t::find_import_descriptor_by_extension(string_view_t extension) const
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

	void editor_asset_manager_t::build_import_extensions_filter(string_t& out_filter) const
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

	const editor_asset_t* editor_asset_manager_t::find_asset(sid_t guid) const
	{
		if (guid == NULL_SID)
			return nullptr;

		const auto it = _table_assets.find(guid);

		return it != _table_assets.end() ? &it->second : nullptr;
	}

	const editor_asset_folder_t* editor_asset_manager_t::find_folder(sid_t guid) const
	{
		if (guid == NULL_SID)
			return nullptr;

		const auto it = _table_folders.find(guid);

		return it != _table_folders.end() ? &it->second : nullptr;
	}

	const editor_asset_source_t* editor_asset_manager_t::find_source(sid_t guid) const
	{
		if (guid == NULL_SID)
			return nullptr;

		const auto it = _table_sources.find(guid);

		return it != _table_sources.end() ? &it->second : nullptr;
	}

	sid_t editor_asset_manager_t::resolve_thumbnail_guid(const editor_asset_t& asset) const
	{
		const editor_asset_descriptor_t* descriptor = find_descriptor(asset.descriptor);

		if (descriptor == nullptr)
			return NULL_SID;

		if (descriptor->thumbnail_mode == editor_asset_thumbnail_mode_e::builtin)
			return descriptor->builtin_thumbnail_guid;

		return asset.thumbnail_guid;
	}

	bool editor_asset_manager_t::is_builtin_thumbnail(sid_t thumbnail_guid) const
	{
		if (thumbnail_guid == NULL_SID)
			return false;

		for (const auto& pair : _table_descriptors)
		{
			if (pair.second.thumbnail_mode == editor_asset_thumbnail_mode_e::builtin && pair.second.builtin_thumbnail_guid == thumbnail_guid)
				return true;
		}

		return false;
	}

	bool editor_asset_manager_t::resolve_source_full_path(sid_t source_guid, string_t& out_full_path) const
	{
		out_full_path.resize(0);

		const editor_asset_source_t* source = find_source(source_guid);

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

	bool editor_asset_manager_t::load_mesh_def(sid_t mesh_guid, mesh_def_t& out_def) const
	{
		out_def = {};

		const editor_asset_t* asset = find_asset(mesh_guid);

		if (asset == nullptr || asset->descriptor != "mesh"_hs)
			return false;

		string_t source_path = {};

		if (!resolve_source_full_path(asset->source_guid, source_path))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(source_path.c_str());

		if (stream.empty() || !mesh_cooker_t::deserialize_raw_blob(stream, out_def))
			return false;

		if (!asset->editor_metadata.empty())
		{
			const nlohmann::json metadata = nlohmann::json::parse(asset->editor_metadata, nullptr, false);

			if (!metadata.is_discarded() && metadata.is_object() && metadata.contains("preview_materials") && metadata["preview_materials"].is_array())
			{
				for (const nlohmann::json& item : metadata["preview_materials"])
				{
					if (item.is_number_unsigned())
						out_def.preview_materials.push_back(item.get<resource_handle_t>());
				}
			}
		}

		return true;
	}

	sid_t editor_asset_manager_t::resolve_mesh_preview_skeleton(sid_t mesh_guid) const
	{
		const editor_asset_t* mesh_asset = find_asset(mesh_guid);

		if (mesh_asset == nullptr || mesh_asset->descriptor != "mesh"_hs)
			return NULL_SID;

		if (!mesh_asset->editor_metadata.empty())
		{
			const nlohmann::json metadata = nlohmann::json::parse(mesh_asset->editor_metadata, nullptr, false);

			if (!metadata.is_discarded() && metadata.is_object())
			{
				const sid_t preview_skeleton = metadata.value<sid_t>("preview_skeleton", NULL_SID);

				if (preview_skeleton != NULL_SID)
				{
					const editor_asset_t* skeleton_asset = find_asset(preview_skeleton);

					if (skeleton_asset != nullptr && skeleton_asset->descriptor == "skeleton"_hs)
						return preview_skeleton;
				}
			}
		}

		sid_t matched = NULL_SID;

		for (const auto& pair : _table_assets)
		{
			const editor_asset_t& asset = pair.second;

			if (asset.descriptor != "skeleton"_hs || asset.editor_metadata.empty())
				continue;

			const nlohmann::json metadata = nlohmann::json::parse(asset.editor_metadata, nullptr, false);

			if (metadata.is_discarded() || !metadata.is_object())
				continue;

			if (metadata.value<sid_t>("preview_mesh", NULL_SID) != mesh_guid)
				continue;

			if (matched != NULL_SID)
				return NULL_SID;

			matched = asset.guid;
		}

		return matched;
	}

	bool editor_asset_manager_t::load_animation_def(sid_t animation_guid, animation_def_t& out_def) const
	{
		out_def = {};

		const editor_asset_t* asset = find_asset(animation_guid);

		if (asset == nullptr || asset->descriptor != "animation"_hs)
			return false;

		string_t source_path = {};

		if (!resolve_source_full_path(asset->source_guid, source_path))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(source_path.c_str());

		if (stream.empty() || !animation_cooker_t::deserialize_raw_blob(stream, out_def))
			return false;

		out_def.event_count = 0;

		if (!asset->embedded_source.empty())
		{
			const nlohmann::json embedded = nlohmann::json::parse(asset->embedded_source, nullptr, false);

			if (!embedded.is_discarded() && embedded.is_object() && embedded.contains("events") && embedded["events"].is_array())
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

		if (!asset->editor_metadata.empty())
		{
			const nlohmann::json metadata = nlohmann::json::parse(asset->editor_metadata, nullptr, false);

			if (!metadata.is_discarded() && metadata.is_object())
			{
				out_def.preview_mesh	 = metadata.value<resource_handle_t>("preview_mesh", out_def.preview_mesh);
				out_def.preview_skeleton = metadata.value<resource_handle_t>("preview_skeleton", out_def.preview_skeleton);
			}
		}

		return true;
	}

	bool editor_asset_manager_t::load_skeleton_def(sid_t skeleton_guid, skeleton_def_t& out_def) const
	{
		out_def = {};

		const editor_asset_t* asset = find_asset(skeleton_guid);

		if (asset == nullptr || asset->descriptor != "skeleton"_hs || asset->embedded_source.empty())
			return false;

		const nlohmann::json embedded = nlohmann::json::parse(asset->embedded_source, nullptr, false);

		if (embedded.is_discarded() || !embedded.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<skeleton_def_t>::value, &out_def, nullptr, embedded))
		{
			out_def = {};
			return false;
		}

		if (!asset->editor_metadata.empty())
		{
			const nlohmann::json metadata = nlohmann::json::parse(asset->editor_metadata, nullptr, false);

			if (!metadata.is_discarded() && metadata.is_object())
			{
				out_def.preview_mesh	  = metadata.value<resource_handle_t>("preview_mesh", out_def.preview_mesh);
				out_def.preview_animation = metadata.value<resource_handle_t>("preview_animation", out_def.preview_animation);
			}
		}

		return true;
	}

	bool editor_asset_manager_t::insert_asset(editor_asset_t asset)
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

	bool editor_asset_manager_t::remove_asset(sid_t asset_guid)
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

	void editor_asset_manager_t::set_asset_fingerprint(sid_t asset_guid, u64 fingerprint)
	{
		const auto asset_it = _table_assets.find(asset_guid);

		if (asset_it != _table_assets.end())
			asset_it->second.runtime.fingerprint = fingerprint;
	}

	void editor_asset_manager_t::set_asset_pending_fingerprint(sid_t asset_guid, u64 fingerprint)
	{
		const auto asset_it = _table_assets.find(asset_guid);

		if (asset_it != _table_assets.end())
			asset_it->second.runtime.pending_fingerprint = fingerprint;
	}

	void editor_asset_manager_t::on_asset_cook_finished(sid_t asset_guid, u64 fingerprint, bool success)
	{
		const auto asset_it = _table_assets.find(asset_guid);

		if (asset_it == _table_assets.end())
			return;

		if (success)
		{
			asset_it->second.runtime.fingerprint = fingerprint;
			asset_it->second.runtime.issue_flags &= ~editor_asset_issue_cook_failed;
		}
		else
			asset_it->second.runtime.issue_flags |= editor_asset_issue_cook_failed;

		if (asset_it->second.runtime.pending_fingerprint == fingerprint)
			asset_it->second.runtime.pending_fingerprint = 0;
	}

	void editor_asset_manager_t::ensure_default_assets_exist()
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
				SFG_ERR("default asset template missing: {0}", full_template_path);
				continue;
			}

			const string_t		 asset_text = file_system_t::read_file_as_string(full_template_path.c_str());
			const nlohmann::json asset_doc	= nlohmann::json::parse(asset_text, nullptr, false);

			if (asset_doc.is_discarded())
			{
				SFG_ERR("failed to parse default asset: {0}", full_template_path);
				continue;
			}

			editor_asset_t asset = {};

			try
			{
				asset_doc.get_to(asset);
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to deserialize default asset {0}: {1}", full_template_path, error.what());
				continue;
			}

			if (asset.guid == NULL_SID)
			{
				SFG_ERR("default asset has invalid guid: {0}", full_template_path);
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

	bool editor_asset_manager_t::ensure_project_assets(editor_work_context_t& work_context)
	{
		work_context.set_progress(0.0f, "Ensuring default assets");
		ensure_default_assets_exist();

		work_context.set_progress(0.10f, "Scanning project assets");
		_operations.purge_folders();
		_operations.purge_sources();
		_operations.purge_assets();
		_operations.rescan_folders();
		_operations.rescan_sources();
		_operations.rescan_assets();
		_assets_path_hash_seed = compute_assets_root_seed(editor_project_t::get()._runtime.assets_path);

		work_context.set_progress(0.25f, "Upgrading project assets");

		if (!editor_asset_validator_t::upgrade_project_assets(*this))
			return false;

		work_context.set_progress(0.35f, "Validating project assets");
		editor_asset_validator_t::validate_project_assets(*this);

		work_context.set_progress(0.42f, "Cleaning orphan cache files");
		editor_asset_validator_t::prune_orphan_cache_files(*this);

		work_context.set_progress(0.45f, "Checking cached assets");
		editor_asset_validator_t::cook_stale_project_assets(*this, work_context);

		work_context.set_progress(0.95f, "Project assets ready");

		return true;
	}

	void editor_asset_manager_t::process_file_changes(span_t<const editor_file_change_t> changes)
	{
		if (changes.size == 0)
			return;

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return;

		if (_assets_path_hash_seed == 0)
			_assets_path_hash_seed = compute_assets_root_seed(assets_path);

		const string_t&		  cache_path	= editor_project_t::get()._runtime.cache_path;
		frame_vector_t<sid_t> guids_to_cook = {};
		frame_vector_t<sid_t> deleted_guids = {};
		bool				  needs_rescan	= false;
		bool				  full_overflow = false;

		const auto push_unique = [](frame_vector_t<sid_t>& list, sid_t guid) {
			for (const sid_t existing : list)
			{
				if (existing == guid)
					return;
			}

			list.push_back(guid);
		};

		const auto check_and_queue_if_stale = [&](const editor_asset_t& asset) {
			const editor_asset_descriptor_t* descriptor = find_descriptor(asset.descriptor);

			if (descriptor == nullptr || descriptor->cook_fn == nullptr)
				return;

			string_t source_full_path = {};

			if (descriptor->file_source && !resolve_source_full_path(asset.source_guid, source_full_path))
				return;

			const u64 expected_fp = editor_asset_cooker_t::compute_cook_fingerprint(*descriptor, source_full_path.c_str(), asset.embedded_source, asset.cook_options);

			if (expected_fp != asset.runtime.fingerprint && expected_fp != asset.runtime.pending_fingerprint)
				push_unique(guids_to_cook, asset.guid);
		};

		for (size_t i = 0; i < changes.size; ++i)
		{
			const editor_file_change_t& change = changes.data[i];

			if (change.root != editor_file_watch_root_e::assets)
				continue;

			if (change.path_id == NULL_SID)
			{
				full_overflow = true;
				needs_rescan  = true;
				continue;
			}

			editor_asset_t* matched_asset = nullptr;

			for (auto& pair : _table_assets)
			{
				if (pair.second.runtime.is_engine_asset || pair.second.runtime.relative_path.empty())
					continue;

				if (hash_relative_path_with_seed(_assets_path_hash_seed, pair.second.runtime.relative_path) == change.path_id)
				{
					matched_asset = &pair.second;
					break;
				}
			}

			if (matched_asset != nullptr)
			{
				string_t full_path = assets_path;
				full_path += matched_asset->runtime.relative_path;

				if (!file_system_t::exists(full_path.c_str()))
				{
					const sid_t deleted_guid = matched_asset->guid;
					const sid_t thumb_guid	 = matched_asset->thumbnail_guid;
					remove_asset(deleted_guid);
					delete_cached_asset_files(cache_path, deleted_guid, thumb_guid);
					push_unique(deleted_guids, deleted_guid);
					continue;
				}

				const string_t		 json_text = file_system_t::read_file_as_string(full_path.c_str());
				const nlohmann::json doc	   = nlohmann::json::parse(json_text, nullptr, false);

				if (doc.is_discarded())
					continue;

				editor_asset_t reloaded = {};

				try
				{
					doc.get_to(reloaded);
				}
				catch (const nlohmann::json::exception&)
				{
					continue;
				}

				if (reloaded.guid != matched_asset->guid)
					continue;

				const bool	was_file_source = is_file_source_asset(*matched_asset);
				const sid_t old_source		= matched_asset->source_guid;

				matched_asset->embedded_source = std::move(reloaded.embedded_source);
				matched_asset->cook_options	   = std::move(reloaded.cook_options);
				matched_asset->editor_metadata = std::move(reloaded.editor_metadata);
				matched_asset->thumbnail_guid  = reloaded.thumbnail_guid;
				matched_asset->source_guid	   = reloaded.source_guid;
				matched_asset->descriptor	   = reloaded.descriptor;

				const bool is_file_source_now = is_file_source_asset(*matched_asset);

				if (was_file_source != is_file_source_now || old_source != matched_asset->source_guid)
				{
					if (was_file_source)
						decrement_source_ref(old_source);

					if (is_file_source_now)
						increment_source_ref(matched_asset->source_guid);
				}

				check_and_queue_if_stale(*matched_asset);
				continue;
			}

			sid_t matched_source_guid = NULL_SID;

			for (const auto& pair : _table_sources)
			{
				if (pair.second.is_engine_asset || pair.second.relative_path.empty())
					continue;

				if (hash_relative_path_with_seed(_assets_path_hash_seed, pair.second.relative_path) == change.path_id)
				{
					matched_source_guid = pair.first;
					break;
				}
			}

			if (matched_source_guid != NULL_SID)
			{
				for (const auto& pair : _table_assets)
				{
					if (pair.second.source_guid == matched_source_guid)
						check_and_queue_if_stale(pair.second);
				}

				continue;
			}

			const editor_asset_folder_t* matched_folder = nullptr;

			for (const auto& pair : _table_folders)
			{
				if (pair.second.is_engine_asset || pair.second.relative_path.empty())
					continue;

				if (hash_relative_path_with_seed(_assets_path_hash_seed, pair.second.relative_path) == change.path_id)
				{
					matched_folder = &pair.second;
					break;
				}
			}

			if (matched_folder != nullptr)
			{
				string_t folder_full = assets_path;
				folder_full += matched_folder->relative_path;

				if (!file_system_t::exists(folder_full.c_str()))
					needs_rescan = true;

				continue;
			}

			needs_rescan = true;
		}

		if (needs_rescan && !_importer.is_importing())
		{
			frame_vector_t<sid_t> purged_guids = {};
			frame_vector_t<sid_t> added_guids  = {};

			_operations.purge_folders();
			_operations.purge_sources();
			_operations.purge_assets(&purged_guids);
			_operations.rescan_folders();
			_operations.rescan_sources();
			_operations.rescan_assets(NULL_SID, true, &added_guids);

			for (const sid_t guid : purged_guids)
				push_unique(deleted_guids, guid);

			for (const sid_t guid : added_guids)
			{
				const auto it = _table_assets.find(guid);

				if (it == _table_assets.end())
					continue;

				if (const editor_asset_descriptor_t* desc = find_descriptor(it->second.descriptor); desc != nullptr && desc->cook_fn != nullptr)
					it->second.runtime.fingerprint = editor_asset_validator_t::read_cached_fingerprint(cache_path, guid, desc->wire_version);

				check_and_queue_if_stale(it->second);
			}

			for (const auto& pair : _table_assets)
			{
				if (pair.second.runtime.is_engine_asset)
					continue;

				if (full_overflow || pair.second.descriptor == "shader"_hs)
					check_and_queue_if_stale(pair.second);
			}

			if (!added_guids.empty())
				_operations.notify_assets_action(editor_asset_action_e::created, {.data = added_guids.data(), .size = added_guids.size()});
		}

		if (!deleted_guids.empty())
			_operations.notify_assets_action(editor_asset_action_e::deleted, {.data = deleted_guids.data(), .size = deleted_guids.size()});

		if (!guids_to_cook.empty())
			_importer.enqueue_cook({.data = guids_to_cook.data(), .size = guids_to_cook.size()});
	}

	bool editor_asset_manager_t::is_file_source_asset(const editor_asset_t& asset) const
	{
		if (asset.source_guid == NULL_SID)
			return false;

		const auto desc_it = _table_descriptors.find(asset.descriptor);

		return desc_it != _table_descriptors.end() && desc_it->second.file_source;
	}

	void editor_asset_manager_t::increment_source_ref(sid_t source_guid)
	{
		if (source_guid == NULL_SID)
			return;

		const auto source_it = _table_sources.find(source_guid);

		if (source_it != _table_sources.end())
			++source_it->second.ref_count;
	}

	void editor_asset_manager_t::decrement_source_ref(sid_t source_guid)
	{
		if (source_guid == NULL_SID)
			return;

		const auto source_it = _table_sources.find(source_guid);

		if (source_it != _table_sources.end() && source_it->second.ref_count > 0)
			--source_it->second.ref_count;
	}
}
