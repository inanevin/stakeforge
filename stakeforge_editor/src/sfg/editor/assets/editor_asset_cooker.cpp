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

#include "editor/assets/editor_asset_cooker.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/blockout/editor_blockout_resources.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/gfx/common/descriptions.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_cook.hpp>
#include <sfg/core/runtime/resources/animation_def.hpp>
#include <sfg/core/runtime/resources/animation_library_cook.hpp>
#include <sfg/core/runtime/resources/animation_library_def.hpp>
#include <sfg/core/runtime/resources/audio_cook.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/cubemap_cook.hpp>
#include <sfg/core/runtime/resources/curve_cook.hpp>
#include <sfg/core/runtime/resources/curve_def.hpp>
#include <sfg/core/runtime/resources/data_table_cook.hpp>
#include <sfg/core/runtime/resources/data_table_def.hpp>
#include <sfg/core/runtime/resources/font_cook.hpp>
#include <sfg/core/runtime/resources/material_cook.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/mesh_util.hpp>
#include <sfg/core/runtime/resources/physical_material_cook.hpp>
#include <sfg/core/runtime/resources/physical_material_def.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_def.hpp>
#include <sfg/core/runtime/resources/prefab.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/resources/ragdoll_cook.hpp>
#include <sfg/core/runtime/resources/ragdoll_def.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/shader_cook.hpp>
#include <sfg/core/runtime/resources/skeleton_cook.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/resources/texture_sampler_cook.hpp>
#include <sfg/core/runtime/resources/widget_cook.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/runtime/resources/sequence_cook.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <cmath>

namespace sfg
{
	namespace
	{
		u64 hash_string(u64 seed, const string_t& text)
		{
			return hashing_t::hash_u64(hashing_t::hash_u64_combine(seed, static_cast<u64>(text.size())), text.data(), text.size());
		}

		u64 hash_payload(u64 seed, const nlohmann::json& value)
		{
			using kind_e	  = nlohmann::json::value_t;
			const kind_e kind = value.type();

			switch (kind)
			{
			case kind_e::object: {
				const auto& object = value.get_ref<const nlohmann::json::object_t&>();
				seed			   = hashing_t::hash_u64_combine(seed, kind, static_cast<u64>(object.size()));

				for (const auto& [key, element] : object)
					seed = hash_payload(hash_string(seed, key), element);

				return seed;
			}
			case kind_e::array: {
				const auto& array = value.get_ref<const nlohmann::json::array_t&>();
				seed			  = hashing_t::hash_u64_combine(seed, kind, static_cast<u64>(array.size()));

				for (const nlohmann::json& element : array)
					seed = hash_payload(seed, element);

				return seed;
			}
			case kind_e::string:
				return hash_string(hashing_t::hash_u64_combine(seed, kind), value.get_ref<const string_t&>());
			case kind_e::number_integer: {
				// positive integers parse back as unsigned
				const i64 number = value.get<i64>();
				return hashing_t::hash_u64_combine(seed, number < 0 ? kind : kind_e::number_unsigned, number);
			}
			case kind_e::number_unsigned:
				return hashing_t::hash_u64_combine(seed, kind, value.get<u64>());
			case kind_e::number_float: {
				const double number = value.get<double>();

				if (!std::isfinite(number))
					return hashing_t::hash_u64_combine(seed, kind_e::null);

				return hashing_t::hash_u64_combine(seed, kind, number);
			}
			case kind_e::boolean:
				return hashing_t::hash_u64_combine(seed, kind, value.get<bool>());
			default:
				return hashing_t::hash_u64_combine(seed, kind);
			}
		}

		template <typename T> bool deserialize_optional_reflected_json(const nlohmann::json* json_text, T& out_value, sid_t asset_guid, const char* label)
		{
			if (json_text == nullptr || json_text->is_null())
				return true;

			const nlohmann::json& parsed = *json_text;

			if (parsed.is_discarded() || !parsed.is_object())
			{
				SFG_ERR("failed to parse {0} JSON for asset {1}", label, asset_guid);
				return false;
			}

			try
			{
				if (!reflection_registry_t::get().type_from_json(type_id_t<T>::value, &out_value, nullptr, parsed))
				{
					SFG_ERR("failed to deserialize {0} for asset {1}", label, asset_guid);
					return false;
				}
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("invalid {0} for asset {1}: {2}", label, asset_guid, error.what());
				return false;
			}

			return true;
		}

		template <typename T> bool deserialize_required_reflected_json(const nlohmann::json* json_text, T& out_value, sid_t asset_guid, const char* label)
		{
			if (json_text == nullptr || json_text->is_null())
			{
				SFG_ERR("missing {0} for asset {1}", label, asset_guid);
				return false;
			}

			return deserialize_optional_reflected_json(json_text, out_value, asset_guid, label);
		}
	}

	u64 editor_asset_cooker_t::payload_fingerprint(u32 wire_version, u32 raw_blob_version, const nlohmann::json& embedded_source, const nlohmann::json& cook_options)
	{
		const u64 seed	  = hashing_t::hash_u64(&wire_version, sizeof(wire_version));
		const u64 version = hashing_t::hash_u64_combine(seed, raw_blob_version);
		return hash_payload(hash_payload(version, cook_options), embedded_source);
	}

	u64 editor_asset_cooker_t::compute_cook_fingerprint(const editor_asset_descriptor_t& descriptor, const char* source_full_path, const editor_asset_t& asset)
	{
		const nlohmann::json options = descriptor.fingerprint_extra_fn != nullptr ? editor_asset_io_t::read_options(asset) : nlohmann::json{};
		return compute_cook_fingerprint(descriptor, source_full_path, asset.runtime.payload_fingerprint, options);
	}

	u64 editor_asset_cooker_t::compute_cook_fingerprint(const editor_asset_descriptor_t& descriptor, const char* source_full_path, u64 payload, const nlohmann::json& options)
	{
		u64 fingerprint = payload;

		if (descriptor.file_source && source_full_path != nullptr && source_full_path[0] != '\0')
		{
			const u64 modified_ticks = file_system_t::get_last_modified_ticks(source_full_path);
			const u64 file_size		 = static_cast<u64>(file_system_t::get_file_size(source_full_path));
			fingerprint				 = hashing_t::hash_u64_combine(fingerprint, modified_ticks, file_size);
		}

		if (descriptor.fingerprint_extra_fn != nullptr)
		{
			const u64 extra = descriptor.fingerprint_extra_fn(source_full_path, options, descriptor.cook_user_data);
			fingerprint		= hashing_t::hash_u64_combine(fingerprint, extra);
		}

		return fingerprint;
	}

	u64 editor_asset_cooker_t::shader_fingerprint_extra(const char* source_full_path, const nlohmann::json& cook_options, void*)
	{
		if (source_full_path == nullptr || source_full_path[0] == '\0')
			return 0;

		shader_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(&cook_options, config, NULL_SID, "shader cook options"))
			return 0;

		return shader_cooker_t::collect_source_tick(config, source_full_path);
	}

	bool editor_asset_cooker_t::cook_to_cache(editor_asset_cook_fn cook_fn, const editor_asset_cook_context_t& context, u64 fingerprint, const char* cache_dir, const char* cache_path)
	{
		if (cook_fn == nullptr || cache_dir == nullptr || cache_dir[0] == '\0' || cache_path == nullptr || cache_path[0] == '\0')
			return false;

		resource_header_t			header		 = {};
		ostream_t					payload		 = {};
		editor_asset_cook_context_t cook_context = context;
		cook_context.cache_dir					 = cache_dir;

		if (!cook_fn(cook_context, header, payload))
			return false;

		if (context.asset_name != nullptr)
			header.set_debug_name(context.asset_name);

		header.fingerprint = fingerprint;

		if (!file_system_t::ensure_directory(cache_dir))
		{
			SFG_ERR("failed to create asset cache directory {0}", cache_dir);
			return false;
		}

		const ostream_t stream = header.make_stream(payload);

		if (!serializer_t::save_to_file_atomic(cache_path, stream))
		{
			SFG_ERR("failed to save cooked asset {0}", cache_path);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_audio(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		audio_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(context.cook_options, config, context.asset_guid, "audio cook options"))
			return false;

		if (!audio_cooker_t::cook_from_file(config, context.source_full_path, out_header, out_payload))
		{
			SFG_ERR("failed to cook audio asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_font(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		if (!font_cooker_t::cook_from_file({}, context.source_full_path, out_header, out_payload))
		{
			SFG_ERR("failed to cook font asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_mesh(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		mesh_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(context.cook_options, config, context.asset_guid, "mesh cook options"))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(context.source_full_path);

		if (stream.empty())
		{
			SFG_ERR("failed to read mesh raw blob for asset {0}: {1}", context.asset_guid, context.source_full_path);
			return false;
		}

		mesh_def_t def = {};

		if (!mesh_cooker_t::deserialize_raw_blob(stream, def))
		{
			SFG_ERR("failed to deserialize mesh raw blob for asset {0}: {1}", context.asset_guid, context.source_full_path);
			return false;
		}

		if (context.asset_name != nullptr)
			def.name = context.asset_name;

		if (config.optimize_mesh)
		{
			for (primitive_static_def_t& primitive : def.static_primitives)
				mesh_util_t::optimize(primitive);

			for (primitive_skinned_def_t& primitive : def.skinned_primitives)
				mesh_util_t::optimize(primitive);
		}

		if (!mesh_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook mesh asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_skeleton(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		skeleton_def_t def = {};

		if (!deserialize_required_reflected_json(context.embedded_source, def, context.asset_guid, "skeleton definition"))
			return false;

		if (!skeleton_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook skeleton asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_animation(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		animation_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(context.cook_options, config, context.asset_guid, "animation cook options"))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(context.source_full_path);

		if (stream.empty())
		{
			SFG_ERR("failed to read animation raw blob for asset {0}: {1}", context.asset_guid, context.source_full_path);
			return false;
		}

		animation_def_t def = {};

		if (!animation_cooker_t::deserialize_raw_blob(stream, def))
		{
			SFG_ERR("failed to deserialize animation raw blob for asset {0}: {1}", context.asset_guid, context.source_full_path);
			return false;
		}

		if (context.asset_name != nullptr && context.asset_name[0] != '\0')
		{
			def.name	  = context.asset_name;
			def.name_hash = hashing_t::to_sid(def.name);
		}

		def.event_count = 0;

		if (context.embedded_source != nullptr && !context.embedded_source->is_null())
		{
			const nlohmann::json& embedded = *context.embedded_source;

			if (embedded.is_discarded() || !embedded.is_object())
			{
				SFG_ERR("failed to parse animation embedded source for asset {0}", context.asset_guid);
				return false;
			}

			if (embedded.contains("events") && embedded["events"].is_array())
			{
				for (const nlohmann::json& item : embedded["events"])
				{
					if (def.event_count >= MAX_CLIP_EVENTS)
						break;

					animation_event_def_t ev = {};

					if (item.is_object() && reflection_registry_t::get().type_from_json(type_id_t<animation_event_def_t>::value, &ev, nullptr, item))
						def.events[def.event_count++] = ev;
				}
			}
		}

		if (!animation_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook animation asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_material(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.embedded_source == nullptr || context.embedded_source->is_null())
		{
			SFG_ERR("missing material embedded source for asset {0}", context.asset_guid);
			return false;
		}

		const nlohmann::json& embedded = *context.embedded_source;

		if (embedded.is_discarded() || !embedded.is_object())
		{
			SFG_ERR("failed to parse material embedded source for asset {0}", context.asset_guid);
			return false;
		}

		material_def_t def = {};

		try
		{
			embedded.get_to(def);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("invalid material definition for asset {0}: {1}", context.asset_guid, error.what());
			return false;
		}

		if (!material_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook material asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_shader(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		shader_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(context.cook_options, config, context.asset_guid, "shader cook options"))
			return false;

		shader_data_definition_t definition = {};

		if (!shader_cooker_t::cook_from_file(config, context.source_full_path, out_header, out_payload, definition))
		{
			SFG_ERR("failed to cook shader asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_texture(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		texture_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(context.cook_options, config, context.asset_guid, "texture cook options"))
			return false;

		if (!texture_cooker_t::cook_from_file(config, context.source_full_path, out_header, out_payload))
		{
			SFG_ERR("failed to cook texture asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_texture_sampler(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		sampler_desc_t desc = {};

		if (!deserialize_required_reflected_json(context.embedded_source, desc, context.asset_guid, "texture sampler description"))
			return false;

		if (!texture_sampler_cooker_t::cook_from_desc(desc, out_header, out_payload))
		{
			SFG_ERR("failed to cook texture sampler asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_physical_material(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		physical_material_def_t def = {};

		if (!deserialize_required_reflected_json(context.embedded_source, def, context.asset_guid, "physical material definition"))
			return false;

		if (!physical_material_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook physical material asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_prefab(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.embedded_source == nullptr || context.embedded_source->is_null())
		{
			SFG_ERR("prefab has no embedded source: {0}", context.asset_guid);
			return false;
		}

		const nlohmann::json& source = *context.embedded_source;

		if (!source.is_object() || !source.contains("local_entities") || !source.at("local_entities").is_array())
			return false;

		if (context.cache_dir != nullptr && !editor_blockout_resources_t::ensure_cached("prefab"_hs, source, context.cache_dir))
		{
			SFG_ERR("failed to prepare prefab blockout resources for {0}", context.asset_guid);
			return false;
		}

		out_header = {
			.type	 = resource_type_e::prefab,
			.magic	 = prefab_loader_t::WIRE_MAGIC,
			.version = prefab_loader_t::WIRE_VERSION,
		};

		return world_cooker_t::prefab_json_to_stream(source, out_payload);
	}

	bool editor_asset_cooker_t::cook_animation_library(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		animation_library_def_t def = {};

		if (!deserialize_required_reflected_json(context.embedded_source, def, context.asset_guid, "animation library definition"))
			return false;

		if (!animation_library_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook animation library asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_cubemap(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		cubemap_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(context.cook_options, config, context.asset_guid, "cubemap cook options"))
			return false;

		if (!cubemap_cooker_t::cook_from_file(config, context.source_full_path, out_header, out_payload))
		{
			SFG_ERR("failed to cook cubemap asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_physics_collision_mesh(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.source_full_path == nullptr || context.source_full_path[0] == '\0')
			return false;

		physics_collision_mesh_cook_config_t config = {};

		if (!deserialize_optional_reflected_json(context.cook_options, config, context.asset_guid, "collision mesh cook options"))
			return false;

		istream_t stream = serializer_t::load_from_file_compressed(context.source_full_path);

		if (stream.empty())
		{
			SFG_ERR("failed to read collision mesh raw blob for asset {0}: {1}", context.asset_guid, context.source_full_path);
			return false;
		}

		physics_collision_mesh_def_t def = {};

		if (!physics_collision_mesh_cooker_t::deserialize_raw_blob(stream, def))
		{
			SFG_ERR("failed to deserialize collision mesh raw blob for asset {0}: {1}", context.asset_guid, context.source_full_path);
			return false;
		}

		if (!physics_collision_mesh_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook physics collision mesh asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_curve(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		curve_def_t def = {};

		if (!deserialize_required_reflected_json(context.embedded_source, def, context.asset_guid, "curve definition"))
			return false;

		if (!curve_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook curve asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_ragdoll(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		ragdoll_def_t def = {};

		if (!deserialize_required_reflected_json(context.embedded_source, def, context.asset_guid, "ragdoll definition"))
			return false;

		if (!ragdoll_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook ragdoll asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_data_table(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.embedded_source == nullptr || context.embedded_source->is_null())
		{
			SFG_ERR("data table asset {0} has no embedded source", context.asset_guid);
			return false;
		}

		const nlohmann::json& parsed = *context.embedded_source;

		if (parsed.is_discarded() || !parsed.is_object())
		{
			SFG_ERR("invalid data table JSON for asset {0}", context.asset_guid);
			return false;
		}

		data_table_def_t def = {};

		try
		{
			parsed.get_to(def);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize data table asset {0}: {1}", context.asset_guid, error.what());
			return false;
		}

		for (const data_table_entry_def_t& entry : def.entries)
		{
			if (entry.type == data_table_value_type_e::resource && entry.resource_handle == context.asset_guid)
			{
				SFG_ERR("data table asset {0} cannot reference itself in entry '{1}'", context.asset_guid, entry.key.c_str());
				return false;
			}
		}

		if (!data_table_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook data table asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_widget(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		if (context.embedded_source == nullptr || context.embedded_source->is_null())
		{
			SFG_ERR("widget asset {0} has no embedded source", context.asset_guid);
			return false;
		}

		const nlohmann::json& parsed = *context.embedded_source;

		if (parsed.is_discarded() || !parsed.is_object())
		{
			SFG_ERR("invalid widget JSON for asset {0}", context.asset_guid);
			return false;
		}

		widget_def_t def = {};

		try
		{
			parsed.get_to(def);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize widget asset {0}: {1}", context.asset_guid, error.what());
			return false;
		}

		if (!widget_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook widget asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}

	bool editor_asset_cooker_t::cook_sequence(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload)
	{
		sequence_def_t def = {};

		if (!deserialize_required_reflected_json(context.embedded_source, def, context.asset_guid, "sequence definition"))
			return false;

		for (const sequence_track_def_t& track : def.tracks)
		{
			if (track.get_resource_type() == resource_type_e::invalid)
				continue;

			for (const sequence_key_t& key : track.keys)
			{
				if (key.raw_value == context.asset_guid)
				{
					SFG_ERR("sequence asset {0} cannot reference itself", context.asset_guid);
					return false;
				}
			}
		}

		if (!sequence_cooker_t::cook_from_def(def, out_header, out_payload))
		{
			SFG_ERR("failed to cook sequence asset {0}", context.asset_guid);
			return false;
		}

		return true;
	}
}
