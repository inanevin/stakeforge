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

#include "core/runtime/resources/font_cook.hpp"
#include <cstddef>
#include "core/reflection/reflection_registry.hpp"
#include "core/data/ostream.hpp"
#include "core/io/file_system.hpp"
#include "core/io/log.hpp"
#include "core/memory/memory.hpp"
#include "core/serialization/compression.hpp"

namespace sfg
{
	font_cook_config_reflection_t g_reflect_font_cook_config = {};

	bool font_cooker_t::cook_from_file(const font_cook_config_t& cfg, const char* full_path, resource_header_t& out_header, ostream_t& stream)
	{
		vector_t<u8> ttf_data = {};
		const bool	 read_ok  = file_system_t::read_file(full_path, ttf_data);

		if (!read_ok || ttf_data.empty())
		{
			SFG_ERR("failed to read font file {0}", full_path);
			return false;
		}

		out_header = {
			.type	 = resource_type_e::font,
			.magic	 = font_loader_t::WIRE_MAGIC,
			.version = font_loader_t::WIRE_VERSION,
		};

		ostream_t payload = {};
		payload << static_cast<u32>(ttf_data.size());
		payload.write_raw(ttf_data.data(), ttf_data.size());

		stream = compressor_t::compress(payload);

		if (stream.get_size() == 0)
		{
			SFG_ERR("failed to compress font payload: {0}", full_path);
			return false;
		}

		return true;
	}

}

namespace sfg
{
	font_cook_config_reflection_t::font_cook_config_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name = "font_cook_config_t",
			.fields =
				{
					{.name = "reserved", .display_name = "Reserved", .offset = offsetof(font_cook_config_t, reserved), .size = sizeof(u32), .flags = reflected_field_flag_no_ui, .type = reflected_value_type_e::u32},
				},
			.type_id   = type_id_t<font_cook_config_t>::value,
			.size	   = sizeof(font_cook_config_t),
			.alignment = alignof(font_cook_config_t),
		});
	}
}
