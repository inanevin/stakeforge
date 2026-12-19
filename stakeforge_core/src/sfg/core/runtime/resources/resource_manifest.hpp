// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/common/type_id.hpp"

#include "core/runtime/resources/common_resources.hpp"
#include "core/data/string.hpp"
#include "core/data/vector.hpp"
#include "core/vendor/nhlohmann/json.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Single asset declaration entry parsed from a JSON resource manifest.
	/// </summary>
	struct resource_manifest_entry_t
	{
		string_t		name;
		string_t		path;
		nlohmann::json	config;
		resource_type_e type		= resource_type_e::invalid;
		bool			editor_only = false;
	};

	/// <summary>
	/// [Engine Internal] Collection of <see cref="resource_manifest_entry_t"/> declarations loaded from a manifest file.
	/// </summary>
	struct SFG_API resource_manifest_t
	{
		vector_t<resource_manifest_entry_t> resources;

		/// <summary>[Engine Internal] Parses resource manifest entries from the JSON file at <paramref name="path"/>.</summary>
		/// <returns><c>true</c> if the manifest was opened and parsed successfully.</returns>
		bool load_from_file(const char* path);
	};

	SFG_DEFINE_TYPE_ID(resource_manifest_entry_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="resource_manifest_entry_t"/>.</summary>
	struct resource_manifest_entry_reflection_t
	{
		resource_manifest_entry_reflection_t();
	};

}
