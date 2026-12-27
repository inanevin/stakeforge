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

#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/thumbnail/editor_asset_thumbnailer.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/editor_asset_cooker.hpp"
#include "editor/assets/editor_asset_creator.hpp"
#include "editor/assets/editor_glb_importer.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/gfx/common/descriptions.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation.hpp>
#include <sfg/core/runtime/resources/animation_cook.hpp>
#include <sfg/core/runtime/resources/animation_def.hpp>
#include <sfg/core/runtime/resources/animation_library.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/audio.hpp>
#include <sfg/core/runtime/resources/audio_cook.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/cubemap.hpp>
#include <sfg/core/runtime/resources/cubemap_cook.hpp>
#include <sfg/core/runtime/resources/curve.hpp>
#include <sfg/core/runtime/resources/curve_def.hpp>
#include <sfg/core/runtime/resources/data_table.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/font_cook.hpp>
#include <sfg/core/runtime/resources/widget.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/runtime/resources/material.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/physical_material.hpp>
#include <sfg/core/runtime/resources/physical_material_def.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/prefab.hpp>
#include <sfg/core/runtime/resources/ragdoll.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/sequence.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/shader_cook.hpp>
#include <sfg/core/runtime/resources/skeleton.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/resources/texture.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/resources/texture_sampler.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		const nlohmann::json& section(const nlohmann::json& doc, const char* key)
		{
			static const nlohmann::json missing = nullptr;
			return doc.contains(key) ? doc.at(key) : missing;
		}

		bool decode(const editor_asset_codec_t& codec, const nlohmann::json& value, sid_t type, void* out, sid_t guid)
		{
			if (codec.type_id != type || codec.deserialize == nullptr || !value.is_object())
				return false;

			try
			{
				return codec.deserialize(value, out);
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to decode asset {0}: {1}", guid, error.what());
				return false;
			}
		}

		bool load_definition(const editor_asset_t& asset, void* out, sid_t type, bool required)
		{
			const editor_asset_descriptor_t* descriptor = editor_asset_manager_t::get().find_descriptor(asset.descriptor);
			nlohmann::json					 doc		= {};

			if (descriptor == nullptr || !editor_asset_io_t::read(asset, doc))
				return false;

			const nlohmann::json& source   = section(doc, "embedded_source");
			const nlohmann::json& metadata = section(doc, "editor_metadata");

			if ((required || !source.is_null()) && !decode(descriptor->source_codec, source, type, out, asset.guid))
				return false;

			return metadata.is_null() || decode(descriptor->metadata_codec, metadata, type, out, asset.guid);
		}

		bool encode(const editor_asset_value_t& value, const editor_asset_codec_t& codec, nlohmann::json& doc, const char* key, bool& changed)
		{
			if (value.data == nullptr && value.document == nullptr)
				return true;

			nlohmann::json next = nullptr;

			if (value.document != nullptr)
				next = std::move(*value.document);
			else if (value.type == NULL_SID)
			{
				if (value.size != 0)
				{
					const string_view_t text(static_cast<const char*>(value.data), value.size);
					next = nlohmann::json::parse(text, nullptr, false);

					if (next.is_discarded())
						return false;
				}
			}
			else
			{
				if (value.type != codec.type_id || codec.serialize == nullptr)
					return false;

				if (!codec.serialize(value.data, next))
					return false;

				if (codec.schema != nullptr)
					next["schema"] = codec.schema;
			}

			if (next.is_discarded())
				return false;

			if (next.is_null() && string_view_t(key) == "cook_options")
				next = nlohmann::json::object();

			if (section(doc, key) != next)
			{
				doc[key] = std::move(next);
				changed	 = true;
			}

			return true;
		}

		bool apply_update(const editor_asset_descriptor_t& descriptor, const editor_asset_update_t& update, nlohmann::json& doc, bool& payload_changed, bool& metadata_changed)
		{
			try
			{
				if (!encode(update.source, descriptor.source_codec, doc, "embedded_source", payload_changed))
					return false;

				if (!encode(update.options, descriptor.options_codec, doc, "cook_options", payload_changed))
					return false;

				if (update.patch_payload != nullptr && !update.patch_payload(doc["embedded_source"], doc["cook_options"], payload_changed, update.user_data))
					return false;

				if (descriptor.patch_metadata != nullptr && update.metadata.data != nullptr && update.metadata.type != NULL_SID && update.metadata.type != descriptor.metadata_codec.type_id)
					return descriptor.patch_metadata(update.metadata, doc["editor_metadata"], metadata_changed);

				return encode(update.metadata, descriptor.metadata_codec, doc, "editor_metadata", metadata_changed);
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to encode asset {0}: {1}", update.guid, error.what());
				return false;
			}
		}

		void set_identity(const editor_asset_t& asset, nlohmann::json& doc)
		{
			doc["guid"]			  = asset.guid;
			doc["descriptor"]	  = asset.descriptor;
			doc["source_guid"]	  = asset.source_guid;
			doc["thumbnail_guid"] = asset.thumbnail_guid;
		}

		bool build_index(const nlohmann::json& doc, const string_t& path, editor_asset_t& asset)
		{
			try
			{
				asset.guid			 = doc.value<sid_t>("guid", NULL_SID);
				asset.thumbnail_guid = doc.value<sid_t>("thumbnail_guid", NULL_SID);
				asset.source_guid	 = doc.value<sid_t>("source_guid", NULL_SID);
				asset.descriptor	 = doc.value<sid_t>("descriptor", NULL_SID);

				if (asset.guid == NULL_SID || asset.descriptor == NULL_SID)
					return false;

				const editor_asset_descriptor_t* descriptor = editor_asset_manager_t::get().find_descriptor(asset.descriptor);
				const nlohmann::json&			 source		= section(doc, "embedded_source");
				asset.runtime.has_source					= !source.is_null();
				asset.runtime.has_options					= !section(doc, "cook_options").is_null();
				asset.runtime.has_metadata					= !section(doc, "editor_metadata").is_null();
				asset.runtime.dependencies_valid			= editor_asset_dependencies_t::fetch_dependencies(asset.descriptor, source, asset.dependencies);

				if (!asset.runtime.dependencies_valid)
					asset.runtime.issue_flags |= editor_asset_issue_invalid_data;

				if (descriptor != nullptr && descriptor->cook_fn != nullptr)
					asset.runtime.payload_fingerprint = editor_asset_io_t::payload_fingerprint(descriptor->wire_version, descriptor->raw_blob_version, doc);

				return true;
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to index asset {0}: {1}", path, error.what());
				return false;
			}
		}

		bool write_document(const string_t& path, const nlohmann::json& doc, u64* hash = nullptr)
		{
			try
			{
				const string_t text = doc.dump();

				if (!serializer_t::write_to_file_atomic(path.c_str(), text))
					return false;

				if (hash != nullptr)
					*hash = hashing_t::hash_u64(text.data(), text.size());

				return true;
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to write asset {0}: {1}", path, error.what());
				return false;
			}
		}

		bool commit(editor_asset_t& asset, const string_t& path, const nlohmann::json& doc)
		{
			editor_asset_t next = {};

			if (!build_index(doc, path, next) || !next.runtime.dependencies_valid || !write_document(path, doc, &next.runtime.file_hash))
				return false;

			next.runtime.relative_path		 = std::move(asset.runtime.relative_path);
			next.runtime.parent_folder_guid	 = asset.runtime.parent_folder_guid;
			next.runtime.fingerprint		 = asset.runtime.fingerprint;
			next.runtime.pending_fingerprint = asset.runtime.pending_fingerprint;
			next.runtime.issue_flags		 = asset.runtime.issue_flags & ~editor_asset_issue_invalid_data;
			asset							 = std::move(next);
			return true;
		}

		nlohmann::json new_document(const editor_asset_t& asset)
		{
			nlohmann::json doc = nlohmann::json::object();
			set_identity(asset, doc);
			doc["embedded_source"] = nullptr;
			doc["cook_options"]	   = nlohmann::json::object();
			doc["editor_metadata"] = nullptr;
			return doc;
		}

		template <typename T> editor_asset_codec_t json_codec(const char* schema = nullptr)
		{
			return {
				.type_id = type_id_t<T>::value,
				.serialize =
					[](const void* data, nlohmann::json& doc) {
						to_json(doc, *static_cast<const T*>(data));
						return true;
					},
				.deserialize =
					[](const nlohmann::json& doc, void* data) {
						*static_cast<T*>(data) = doc.get<T>();
						return true;
					},
				.schema = schema,
			};
		}

		template <typename T> editor_asset_codec_t reflected_codec(const char* schema = nullptr)
		{
			return {
				.type_id   = type_id_t<T>::value,
				.serialize = [](const void* data, nlohmann::json& doc) { return reflection_registry_t::get().type_to_json(type_id_t<T>::value, const_cast<void*>(data), nullptr, doc); },
				.deserialize =
					[](const nlohmann::json& doc, void* data) {
						T value = {};

						if (!reflection_registry_t::get().type_from_json(type_id_t<T>::value, &value, nullptr, doc))
							return false;

						*static_cast<T*>(data) = std::move(value);
						return true;
					},
				.schema = schema,
			};
		}

		editor_asset_codec_t skeleton_source_codec()
		{
			editor_asset_codec_t codec = reflected_codec<skeleton_def_t>("sfg.schema.skeleton");

			codec.serialize = [](const void* data, nlohmann::json& doc) {
				if (!reflection_registry_t::get().type_to_json(type_id_t<skeleton_def_t>::value, const_cast<void*>(data), nullptr, doc))
					return false;

				doc.erase("preview_mesh");
				doc.erase("preview_animation");
				return true;
			};

			return codec;
		}

		bool serialize_animation_events(const void* data, nlohmann::json& doc)
		{
			const animation_def_t& animation = *static_cast<const animation_def_t*>(data);
			nlohmann::json&		   events	 = doc["events"];
			events							 = nlohmann::json::array();
			events.get_ref<nlohmann::json::array_t&>().reserve(animation.event_count);

			for (size_t i = 0; i < animation.event_count; ++i)
			{
				nlohmann::json& event = events.emplace_back();

				if (!reflection_registry_t::get().type_to_json(type_id_t<animation_event_def_t>::value, const_cast<animation_event_def_t*>(&animation.events[i]), nullptr, event))
					return false;
			}

			return true;
		}

		bool deserialize_animation_events(const nlohmann::json& doc, void* data)
		{
			if (!doc.contains("events"))
			{
				static_cast<animation_def_t*>(data)->event_count = 0;
				return true;
			}

			const nlohmann::json& events = doc.at("events");

			if (!events.is_array() || events.size() > MAX_CLIP_EVENTS)
				return false;

			animation_event_def_t values[MAX_CLIP_EVENTS] = {};
			size_t				  count					  = 0;

			for (const nlohmann::json& event : events)
			{
				if (!event.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<animation_event_def_t>::value, &values[count], nullptr, event))
					return false;

				++count;
			}

			animation_def_t& animation = *static_cast<animation_def_t*>(data);
			std::move(values, values + count, animation.events);
			animation.event_count = count;
			return true;
		}

		constexpr vec4f_t make_asset_color(f32 r, f32 g, f32 b)
		{
			return {r / 255.0f, g / 255.0f, b / 255.0f, 1.0f};
		}

	}

	string_t editor_asset_io_t::file_path(const editor_asset_t& asset)
	{
		const string_t& root = asset.runtime.is_engine_asset ? editor_directories_t::get_editor_assets() : editor_project_t::get()._runtime.assets_path;
		return root + asset.runtime.relative_path;
	}

	bool editor_asset_io_t::read_file(const string_t& path, nlohmann::json& out, u64* hash, u64 skip_hash)
	{
		vector_t<u8> bytes = {};

		if (!file_system_t::read_file(path.c_str(), bytes) || bytes.empty())
			return false;

		const u64 current = hash != nullptr || skip_hash != 0 ? hashing_t::hash_u64(bytes.data(), bytes.size()) : 0;

		if (skip_hash != 0 && current == skip_hash)
			return false;

		nlohmann::json doc = nlohmann::json::parse(bytes, nullptr, false);

		if (doc.is_discarded() || !doc.is_object())
		{
			SFG_ERR("failed to parse asset {0}", path);
			return false;
		}

		out = std::move(doc);

		if (hash != nullptr)
			*hash = current;

		return true;
	}

	u64 editor_asset_io_t::payload_fingerprint(u32 wire_version, u32 raw_blob_version, const nlohmann::json& doc)
	{
		const nlohmann::json& source  = section(doc, "embedded_source");
		const nlohmann::json& options = section(doc, "cook_options");
		return editor_asset_cooker_t::payload_fingerprint(wire_version, raw_blob_version, source, options);
	}

	bool editor_asset_io_t::read_ids(const string_t& path, sid_t& guid, sid_t& thumbnail_guid)
	{
		nlohmann::json doc = {};

		if (!read_file(path, doc))
			return false;

		try
		{
			const sid_t id = doc.value<sid_t>("guid", NULL_SID);
			thumbnail_guid = doc.value<sid_t>("thumbnail_guid", NULL_SID);
			guid		   = id;
			return true;
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to read asset IDs from {0}: {1}", path, error.what());
			return false;
		}
	}

	bool editor_asset_io_t::read_index(const string_t& path, editor_asset_t& out, u64 skip_hash)
	{
		nlohmann::json doc	 = {};
		editor_asset_t asset = {};

		if (!read_file(path, doc, &asset.runtime.file_hash, skip_hash) || !build_index(doc, path, asset))
			return false;

		out = std::move(asset);
		return true;
	}

	bool editor_asset_io_t::read(const editor_asset_t& asset, nlohmann::json& out)
	{
		nlohmann::json doc = {};

		if (!read_file(file_path(asset), doc) || section(doc, "guid") != asset.guid || section(doc, "descriptor") != asset.descriptor)
			return false;

		out = std::move(doc);
		return true;
	}

	nlohmann::json editor_asset_io_t::read_source(const editor_asset_t& asset)
	{
		nlohmann::json doc = {};

		if (!read(asset, doc))
			return nlohmann::json(nlohmann::json::value_t::discarded);

		return std::move(doc["embedded_source"]);
	}

	nlohmann::json editor_asset_io_t::read_options(const editor_asset_t& asset)
	{
		nlohmann::json doc = {};

		if (!read(asset, doc))
			return nlohmann::json(nlohmann::json::value_t::discarded);

		return std::move(doc["cook_options"]);
	}

	nlohmann::json editor_asset_io_t::read_metadata(const editor_asset_t& asset)
	{
		nlohmann::json doc = {};

		if (!read(asset, doc))
			return nlohmann::json(nlohmann::json::value_t::discarded);

		return std::move(doc["editor_metadata"]);
	}

	bool editor_asset_io_t::load_value(sid_t guid, part_e part, sid_t type, void* out)
	{
		const editor_asset_manager_t& manager = editor_asset_manager_t::get();
		const editor_asset_t*		  asset	  = manager.find_asset(guid);

		if (asset == nullptr)
			return false;

		const editor_asset_descriptor_t* descriptor = manager.find_descriptor(asset->descriptor);

		if (descriptor == nullptr)
			return false;

		switch (part)
		{
		case part_e::source:
			return decode(descriptor->source_codec, read_source(*asset), type, out, guid);
		case part_e::cook_options:
			return decode(descriptor->options_codec, read_options(*asset), type, out, guid);
		case part_e::editor_metadata:
			return decode(descriptor->metadata_codec, read_metadata(*asset), type, out, guid);
		}

		return false;
	}

	bool editor_asset_io_t::create(editor_asset_t& asset, const editor_asset_update_t& update)
	{
		const editor_asset_descriptor_t* descriptor = editor_asset_manager_t::get().find_descriptor(asset.descriptor);
		nlohmann::json					 doc		= new_document(asset);
		bool							 changed	= false;
		return descriptor != nullptr && apply_update(*descriptor, update, doc, changed, changed) && commit(asset, file_path(asset), doc);
	}

	bool editor_asset_io_t::write_import(const string_t& path, const editor_asset_t& asset, const editor_asset_update_t& update)
	{
		const editor_asset_descriptor_t descriptor = {};
		nlohmann::json					doc		   = new_document(asset);
		bool							changed	   = false;
		return apply_update(descriptor, update, doc, changed, changed) && write_document(path, doc);
	}

	bool editor_asset_io_t::rewrite_ids(editor_asset_t& asset, const string_t& path)
	{
		nlohmann::json doc = {};

		if (!read_file(path, doc) || section(doc, "descriptor") != asset.descriptor)
			return false;

		set_identity(asset, doc);
		return commit(asset, path, doc);
	}

	bool editor_asset_io_t::save(editor_asset_t& asset, const editor_asset_update_t& update, bool& needs_cook, bool& metadata_changed)
	{
		const editor_asset_descriptor_t* descriptor = editor_asset_manager_t::get().find_descriptor(asset.descriptor);
		nlohmann::json					 doc		= {};
		const string_t					 path		= file_path(asset);
		u64								 hash		= 0;
		needs_cook									= false;
		metadata_changed							= false;

		if (asset.guid != update.guid || asset.runtime.is_engine_asset || descriptor == nullptr || !read_file(path, doc, &hash))
			return false;

		if (section(doc, "guid") != asset.guid || section(doc, "descriptor") != asset.descriptor)
			return false;

		if (hash != asset.runtime.file_hash && (doc.contains("source_guid") ? doc.at("source_guid") != asset.source_guid : asset.source_guid != NULL_SID))
			return false;

		bool payload_changed = false;

		if (!apply_update(*descriptor, update, doc, payload_changed, metadata_changed))
			return false;

		if (!payload_changed && hash == asset.runtime.file_hash)
		{
			if (!metadata_changed)
				return true;

			if (!write_document(path, doc, &asset.runtime.file_hash))
				return false;

			asset.runtime.has_metadata = !section(doc, "editor_metadata").is_null();
			return true;
		}

		const u64 previous = asset.runtime.payload_fingerprint;

		if (!commit(asset, path, doc))
			return false;

		needs_cook = previous != asset.runtime.payload_fingerprint;
		return true;
	}

	void editor_asset_io_t::register_descriptors(editor_asset_manager_t& manager)
	{
		manager.register_descriptor({
			.cook_fn				= editor_asset_cooker_t::cook_audio,
			.color					= make_asset_color(64.0f, 177.0f, 255.0f),
			.asset_type				= "audio"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/audio.png"_hs,
			.wire_version			= audio_loader_t::WIRE_VERSION,
			.display_name			= "Audio",
			.extension				= "mp3",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= true,
			.options_codec			= reflected_codec<audio_cook_config_t>(),
		});

		manager.register_descriptor({
			.cook_fn		= editor_asset_cooker_t::cook_font,
			.thumbnail_fn	= editor_asset_thumbnailer_t::generate_font_thumbnail,
			.color			= make_asset_color(245.0f, 194.0f, 82.0f),
			.asset_type		= "font"_hs,
			.wire_version	= font_loader_t::WIRE_VERSION,
			.display_name	= "Font",
			.extension		= "ttf",
			.thumbnail_mode = editor_asset_thumbnail_mode_e::cpu_generated,
			.file_source	= true,
			.options_codec	= reflected_codec<font_cook_config_t>(),
		});

		manager.register_descriptor({
			.cook_fn		  = editor_asset_cooker_t::cook_mesh,
			.color			  = make_asset_color(158.0f, 120.0f, 255.0f),
			.asset_type		  = "mesh"_hs,
			.wire_version	  = mesh_loader_t::WIRE_VERSION,
			.raw_blob_version = mesh_cooker_t::RAW_BLOB_WIRE_VERSION,
			.display_name	  = "Mesh",
			.extension		  = "sfg_mesh",
			.thumbnail_mode	  = editor_asset_thumbnail_mode_e::gpu_rendered,
			.file_source	  = true,
			.options_codec	  = reflected_codec<mesh_cook_config_t>(),
			.metadata_codec	  = {
				.type_id = type_id_t<editor_mesh_preview_t>::value,
				.serialize =
					[](const void* data, nlohmann::json& doc) {
						const editor_mesh_preview_t& preview = *static_cast<const editor_mesh_preview_t*>(data);
						doc["preview_materials"]			 = preview.materials;

						if (preview.skeleton != NULL_SID)
							doc["preview_skeleton"] = preview.skeleton;

						return true;
					},
				.deserialize =
					[](const nlohmann::json& doc, void* data) {
						*static_cast<editor_mesh_preview_t*>(data) = {
							.materials = doc.value<vector_t<sid_t>>("preview_materials", {}),
							.skeleton  = doc.value<sid_t>("preview_skeleton", NULL_SID),
						};

						return true;
					},
			},
			.patch_metadata =
				[](const editor_asset_value_t& edit, nlohmann::json& metadata, bool& changed) {
					if (edit.type != type_id_t<editor_mesh_preview_skeleton_t>::value || (!metadata.is_null() && !metadata.is_object()))
						return false;

					const sid_t skeleton = static_cast<const editor_mesh_preview_skeleton_t*>(edit.data)->skeleton;

					if (skeleton == NULL_SID)
						changed = !metadata.is_null() && metadata.erase("preview_skeleton") != 0;
					else if (section(metadata, "preview_skeleton") != skeleton)
					{
						metadata["preview_skeleton"] = skeleton;
						changed						 = true;
					}

					return true;
				},
		});

		manager.register_descriptor({
			.cook_fn				= editor_asset_cooker_t::cook_skeleton,
			.color					= make_asset_color(184.0f, 155.0f, 255.0f),
			.asset_type				= "skeleton"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/skeleton.png"_hs,
			.wire_version			= skeleton_loader_t::WIRE_VERSION,
			.display_name			= "Skeleton",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= skeleton_source_codec(),
			.metadata_codec			= {
				.type_id = type_id_t<skeleton_def_t>::value,
				.serialize =
					[](const void* data, nlohmann::json& doc) {
						const skeleton_def_t& skeleton = *static_cast<const skeleton_def_t*>(data);
						doc["preview_mesh"]			   = skeleton.preview_mesh;
						doc["preview_animation"]	   = skeleton.preview_animation;
						return true;
					},
				.deserialize =
					[](const nlohmann::json& doc, void* data) {
						skeleton_def_t&			skeleton = *static_cast<skeleton_def_t*>(data);
						const resource_handle_t mesh	 = doc.value<resource_handle_t>("preview_mesh", skeleton.preview_mesh);
						skeleton.preview_animation		 = doc.value<resource_handle_t>("preview_animation", skeleton.preview_animation);
						skeleton.preview_mesh			 = mesh;
						return true;
					},
			},
		});

		manager.register_descriptor({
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
			.source_codec			= {type_id_t<animation_def_t>::value, serialize_animation_events, deserialize_animation_events},
			.options_codec			= reflected_codec<animation_cook_config_t>(),
			.metadata_codec			= {
				.type_id = type_id_t<animation_def_t>::value,
				.serialize =
					[](const void* data, nlohmann::json& doc) {
						doc["preview_skeleton"] = static_cast<const animation_def_t*>(data)->preview_skeleton;
						return true;
					},
				.deserialize =
					[](const nlohmann::json& doc, void* data) {
						animation_def_t& animation = *static_cast<animation_def_t*>(data);
						animation.preview_skeleton = doc.value<resource_handle_t>("preview_skeleton", animation.preview_skeleton);
						return true;
					},
			},
		});

		manager.register_descriptor({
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
					{.title = "Particle Lit Material", .id = "particle_lit"_hs},
				},
			.on_create_menu	  = editor_asset_creator_t::on_create_menu,
			.create_user_data = &manager,
			.cook_fn		  = editor_asset_cooker_t::cook_material,
			.color			  = make_asset_color(255.0f, 102.0f, 0.0f),
			.asset_type		  = "material"_hs,
			.wire_version	  = material_loader_t::WIRE_VERSION,
			.display_name	  = "Material",
			.thumbnail_mode	  = editor_asset_thumbnail_mode_e::gpu_rendered,
			.file_source	  = false,
			.source_codec	  = json_codec<material_def_t>("sfg.schema.material"),
		});

		manager.register_descriptor({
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
					{.title = "Particle Lit Shader", .id = "particle_lit"_hs},
					{.title = "Custom Shader", .id = "custom"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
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
			.options_codec			= reflected_codec<shader_cook_config_t>("sfg.schema.shader"),
		});

		manager.register_descriptor({
			.cook_fn		= editor_asset_cooker_t::cook_texture,
			.thumbnail_fn	= editor_asset_thumbnailer_t::generate_texture_thumbnail,
			.color			= make_asset_color(151.0f, 0.0f, 119.0f),
			.asset_type		= "texture"_hs,
			.wire_version	= texture_loader_t::WIRE_VERSION,
			.display_name	= "Texture",
			.extension		= "png;jpg;jpeg",
			.thumbnail_mode = editor_asset_thumbnail_mode_e::cpu_generated,
			.file_source	= true,
			.options_codec	= reflected_codec<texture_cook_config_t>(),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Texture Sampler", .id = "texture_sampler"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_texture_sampler,
			.color					= make_asset_color(180.0f, 0.0f, 119.0f),
			.asset_type				= "texture_sampler"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/texture_sampler.png"_hs,
			.wire_version			= texture_sampler_loader_t::WIRE_VERSION,
			.display_name			= "Texture Sampler",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= reflected_codec<sampler_desc_t>("sfg.schema.texture_sampler"),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Physical Material", .id = "physical_material"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_physical_material,
			.color					= make_asset_color(214.0f, 65.0f, 57.0f),
			.asset_type				= "physical_material"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/physical_material.png"_hs,
			.wire_version			= physical_material_loader_t::WIRE_VERSION,
			.display_name			= "Physical Material",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= reflected_codec<physical_material_def_t>("sfg.schema.physical_material"),
		});

		manager.register_descriptor({
			.cook_fn		= editor_asset_cooker_t::cook_prefab,
			.color			= make_asset_color(107.0f, 210.0f, 132.0f),
			.asset_type		= "prefab"_hs,
			.wire_version	= prefab_loader_t::WIRE_VERSION,
			.display_name	= "Prefab",
			.thumbnail_mode = editor_asset_thumbnail_mode_e::gpu_rendered,
			.file_source	= false,
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Animation Library", .id = "animation_library"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_animation_library,
			.color					= make_asset_color(245.0f, 118.0f, 182.0f),
			.asset_type				= "animation_library"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/animation_library.png"_hs,
			.wire_version			= animation_library_loader_t::WIRE_VERSION,
			.display_name			= "Animation Library",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= reflected_codec<animation_library_def_t>("sfg.schema.animation_library"),
		});

		manager.register_descriptor({
			.cook_fn		= editor_asset_cooker_t::cook_cubemap,
			.thumbnail_fn	= editor_asset_thumbnailer_t::generate_texture_thumbnail,
			.color			= make_asset_color(87.0f, 175.0f, 142.0f),
			.asset_type		= "cubemap"_hs,
			.wire_version	= cubemap_loader_t::WIRE_VERSION,
			.display_name	= "Cubemap",
			.extension		= "hdr",
			.thumbnail_mode = editor_asset_thumbnail_mode_e::cpu_generated,
			.file_source	= true,
			.options_codec	= reflected_codec<cubemap_cook_config_t>(),
		});

		manager.register_descriptor({
			.cook_fn		  = editor_asset_cooker_t::cook_physics_collision_mesh,
			.color			  = make_asset_color(214.0f, 96.0f, 57.0f),
			.asset_type		  = "physics_collision_mesh"_hs,
			.wire_version	  = physics_collision_mesh_loader_t::WIRE_VERSION,
			.raw_blob_version = physics_collision_mesh_cooker_t::RAW_BLOB_WIRE_VERSION,
			.display_name	  = "Collision Mesh",
			.extension		  = "sfg_col",
			.thumbnail_mode	  = editor_asset_thumbnail_mode_e::gpu_rendered,
			.file_source	  = true,
			.options_codec	  = reflected_codec<physics_collision_mesh_cook_config_t>(),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Curve", .id = "curve"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_curve,
			.color					= make_asset_color(235.0f, 89.0f, 102.0f),
			.asset_type				= "curve"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/curve.png"_hs,
			.wire_version			= curve_loader_t::WIRE_VERSION,
			.display_name			= "Curve",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= reflected_codec<curve_def_t>("sfg.schema.curve"),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Ragdoll", .id = "ragdoll"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_ragdoll,
			.color					= make_asset_color(184.0f, 155.0f, 255.0f),
			.asset_type				= "ragdoll"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/ragdoll.png"_hs,
			.wire_version			= ragdoll_loader_t::WIRE_VERSION,
			.display_name			= "Ragdoll",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= reflected_codec<ragdoll_def_t>("sfg.schema.ragdoll"),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Data Table", .id = "data_table"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_data_table,
			.color					= make_asset_color(110.0f, 178.0f, 240.0f),
			.asset_type				= "data_table"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/texture_sampler.png"_hs,
			.wire_version			= data_table_loader_t::WIRE_VERSION,
			.display_name			= "Data Table",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= json_codec<data_table_def_t>(),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Widget", .id = "widget"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_widget,
			.color					= make_asset_color(205.0f, 68.0f, 168.0f),
			.asset_type				= "widget"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/animation_library.png"_hs,
			.wire_version			= widget_loader_t::WIRE_VERSION,
			.display_name			= "Widget",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= json_codec<widget_def_t>(),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "Sequence", .id = "sequence"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.cook_fn				= editor_asset_cooker_t::cook_sequence,
			.color					= make_asset_color(74.0f, 204.0f, 148.0f),
			.asset_type				= "sequence"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/animation_clip.png"_hs,
			.wire_version			= sequence_loader_t::WIRE_VERSION,
			.display_name			= "Sequence",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
			.source_codec			= reflected_codec<sequence_def_t>("sfg.schema.sequence"),
		});

		manager.register_descriptor({
			.create_menu_items =
				{
					{.title = "World", .id = "world"_hs},
				},
			.on_create_menu			= editor_asset_creator_t::on_create_menu,
			.create_user_data		= &manager,
			.color					= make_asset_color(98.0f, 212.0f, 205.0f),
			.asset_type				= "world"_hs,
			.builtin_thumbnail_guid = "editor/resources/textures/thumbnails/world.png"_hs,
			.display_name			= "World",
			.thumbnail_mode			= editor_asset_thumbnail_mode_e::builtin,
			.file_source			= false,
		});

		manager.register_import_descriptor({
			.id				   = "audio"_hs,
			.target_asset_type = "audio"_hs,
			.options_type_id   = type_id_t<audio_cook_config_t>::value,
			.display_name	   = "Audio",
			.extensions		   = "mp3",
		});

		manager.register_import_descriptor({
			.id				   = "texture"_hs,
			.target_asset_type = "texture"_hs,
			.options_type_id   = type_id_t<texture_cook_config_t>::value,
			.display_name	   = "Texture",
			.extensions		   = "png;jpg;jpeg",
		});

		manager.register_import_descriptor({
			.id				   = "cubemap"_hs,
			.target_asset_type = "cubemap"_hs,
			.options_type_id   = type_id_t<cubemap_cook_config_t>::value,
			.display_name	   = "Cubemap",
			.extensions		   = "hdr",
		});

		manager.register_import_descriptor({
			.id				   = "font"_hs,
			.target_asset_type = "font"_hs,
			.display_name	   = "Font",
			.extensions		   = "ttf",
		});

		manager.register_import_descriptor({
			.validate_options = editor_glb_importer_t::validate_import_options,
			.custom_import	  = editor_glb_importer_t::custom_import,
			.id				  = "glb"_hs,
			.options_type_id  = type_id_t<glb_cook_config_t>::value,
			.display_name	  = "Model",
			.extensions		  = "glb",
		});
	}

	bool editor_asset_io_t::load_mesh_def(sid_t mesh_guid, mesh_def_t& out_def)
	{
		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(mesh_guid);

		if (asset == nullptr || asset->descriptor != "mesh"_hs)
			return false;

		string_t source_path = {};

		if (!editor_asset_manager_t::get().resolve_source_full_path(asset->source_guid, source_path))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(source_path.c_str());

		mesh_def_t mesh = {};

		if (stream.empty() || !mesh_cooker_t::deserialize_raw_blob(stream, mesh))
			return false;

		if (asset->runtime.has_metadata)
		{
			editor_mesh_preview_t preview = {};

			if (!load_editor_metadata(mesh_guid, preview))
				return false;

			mesh.preview_materials = std::move(preview.materials);
		}

		out_def = std::move(mesh);
		return true;
	}

	sid_t editor_asset_io_t::resolve_mesh_preview_skeleton(sid_t mesh_guid, const editor_mesh_preview_t* preview)
	{
		const editor_asset_manager_t& manager	 = editor_asset_manager_t::get();
		const editor_asset_t*		  mesh_asset = manager.find_asset(mesh_guid);

		if (mesh_asset == nullptr || mesh_asset->descriptor != "mesh"_hs)
			return NULL_SID;

		editor_mesh_preview_t loaded = {};

		if (preview == nullptr && mesh_asset->runtime.has_metadata)
		{
			if (!load_editor_metadata(mesh_guid, loaded))
				return NULL_SID;

			preview = &loaded;
		}

		if (preview != nullptr && preview->skeleton != NULL_SID)
		{
			const editor_asset_t* skeleton = manager.find_asset(preview->skeleton);

			if (skeleton != nullptr && skeleton->descriptor == "skeleton"_hs)
				return preview->skeleton;
		}

		sid_t matched = NULL_SID;

		for (const auto& pair : manager.get_assets())
		{
			const editor_asset_t& asset = pair.second;

			if (asset.descriptor != "skeleton"_hs || !asset.runtime.has_metadata)
				continue;

			const nlohmann::json metadata = read_metadata(asset);

			if (!metadata.is_object() || section(metadata, "preview_mesh") != mesh_guid)
				continue;

			if (matched != NULL_SID)
				return NULL_SID;

			matched = asset.guid;
		}

		return matched;
	}

	bool editor_asset_io_t::load_animation_def(sid_t animation_guid, animation_def_t& out_def)
	{
		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(animation_guid);

		if (asset == nullptr || asset->descriptor != "animation"_hs)
			return false;

		string_t source_path = {};

		if (!editor_asset_manager_t::get().resolve_source_full_path(asset->source_guid, source_path))
			return false;

		istream_t		stream	  = serializer_t::load_from_file_compressed(source_path.c_str());
		animation_def_t animation = {};

		if (stream.empty() || !animation_cooker_t::deserialize_raw_blob(stream, animation))
			return false;

		animation.event_count = 0;

		if (!load_definition(*asset, &animation, type_id_t<animation_def_t>::value, false))
			return false;

		out_def = std::move(animation);
		return true;
	}

	bool editor_asset_io_t::load_skeleton_def(sid_t skeleton_guid, skeleton_def_t& out_def)
	{
		const editor_asset_t* asset	   = editor_asset_manager_t::get().find_asset(skeleton_guid);
		skeleton_def_t		  skeleton = {};

		if (asset == nullptr || !load_definition(*asset, &skeleton, type_id_t<skeleton_def_t>::value, true))
			return false;

		out_def = std::move(skeleton);
		return true;
	}

}
