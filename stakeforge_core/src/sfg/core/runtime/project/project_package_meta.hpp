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

#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/runtime/project/project_settings.hpp"

#include "core/data/hash_map.hpp"
#include "core/data/vector.hpp"
#include "core/platform/common_window.hpp"
#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/resource_file_system.hpp"

namespace sfg
{
	class istream_t;
	class ostream_t;

	/// <summary>Identifies a packaged world asset by its resource SID and hashed display name.</summary>
	struct world_meta_t
	{
		sid_t sid		= NULL_SID;
		sid_t name_hash = NULL_SID;
	};

	/// <summary>
	/// Cooked project manifest stored in <c>project_meta.sfg_bin</c>, containing project settings, startup window configuration, world registry, and byte offsets into <c>resources.sfg_bin</c>.
	/// </summary>
	struct SFG_API project_package_meta_t
	{
		static inline constexpr const char* FILE_NAME					 = "project_meta.sfg_bin";
		static inline constexpr const char* RESOURCE_FILE_NAME			 = "resources.sfg_bin";
		static inline constexpr u32			WIRE_MAGIC					 = make_resource_wire_magic('P', 'M', 'E', 'T');
		static inline constexpr u32			WIRE_VERSION				 = 1;
		static inline constexpr u32			RESOURCE_STREAM_WIRE_MAGIC	 = make_resource_wire_magic('R', 'S', 'T', 'R');
		static inline constexpr u32			RESOURCE_STREAM_WIRE_VERSION = 0;

		hash_map_t<sid_t, resource_map_info_t> resource_map		 = {};
		string_t							   project_name		 = {};
		project_settings_t					   project_settings	 = {};
		vector_t<world_meta_t>				   worlds			 = {};
		world_meta_t						   main_world		 = {};
		vec2u16_t							   window_resolution = {1920, 1080};
		window_style_e						   window_style		 = window_style_e::app_window;
		bool								   is_fullscreen	 = false;

		/// <summary>Serializes the package manifest (wire header, reflected settings, window config, resource map, and worlds) to <paramref name="stream"/>.</summary>
		bool serialize(ostream_t& stream) const;

		/// <summary>Deserializes the package manifest from <paramref name="stream"/>, returning false on magic/version mismatch or malformed data.</summary>
		bool deserialize(istream_t& stream);
	};
}
