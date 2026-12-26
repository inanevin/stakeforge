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

#include "core/runtime/resources/resource_manifest.hpp"
#include "core/io/file_system.hpp"
#include "core/io/log.hpp"

namespace sfg
{
	static void from_json(const nlohmann::json& j, resource_manifest_entry_t& entry)
	{
		const u64 type	  = j.at("type").get_ref<const nlohmann::json::number_unsigned_t&>();
		entry.type		  = type < RESOURCE_TYPE_MAX ? static_cast<resource_type_e>(type) : resource_type_e::invalid;
		entry.name		  = j.value<string_t>("name", "");
		entry.path		  = j.value<string_t>("path", "");
		entry.editor_only = j.value<bool>("editor_only", false);
		entry.config	  = j.value<nlohmann::json>("config", nlohmann::json::object());
	}

	bool resource_manifest_t::load_from_file(const char* path)
	{
		if (!file_system_t::exists(path))
		{
			SFG_ERR("resource manifest does not exist at {0}", path);
			return false;
		}

		const string_t		 json_text = file_system_t::read_file_as_string(path);
		const nlohmann::json doc	   = nlohmann::json::parse(json_text, nullptr, false);

		if (doc.is_discarded())
		{
			SFG_ERR("failed to parse resource manifest at {0}", path);
			return false;
		}

		vector_t<resource_manifest_entry_t> loaded_resources = {};

		try
		{
			loaded_resources = doc.value<vector_t<resource_manifest_entry_t>>("resources", {});

			for (const resource_manifest_entry_t& entry : loaded_resources)
			{
				if (entry.path.empty() || entry.type == resource_type_e::invalid)
				{
					SFG_ERR("invalid resource manifest path or type at {0}", path);
					return false;
				}
			}
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to deserialize resource manifest {0}: {1}", path, error.what());
			return false;
		}

		resources = std::move(loaded_resources);

		return true;
	}
}
