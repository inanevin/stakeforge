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

#include "core/runtime/resources/texture_sampler_cook.hpp"

#include "core/runtime/resources/texture_sampler.hpp"
#include "core/common/hashing.hpp"
#include "core/data/ostream.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/io/log.hpp"
#include "core/reflection/reflection_registry.hpp"

namespace sfg
{
	bool texture_sampler_cooker_t::cook_from_desc(const sampler_desc_t& desc, resource_header_t& out_header, ostream_t& stream)
	{
		ostream_t sampler_stream;
		if (!reflection_registry_t::get().type_to_stream(type_id_t<sampler_desc_t>::value, const_cast<sampler_desc_t*>(&desc), nullptr, sampler_stream))
		{
			SFG_ERR("failed to serialize texture sampler description");
			return false;
		}

		out_header = {
			.type	 = resource_type_e::texture_sampler,
			.magic	 = texture_sampler_loader_t::WIRE_MAGIC,
			.version = texture_sampler_loader_t::WIRE_VERSION,
		};

		stream.write_raw(sampler_stream.get_raw(), sampler_stream.get_size());
		return true;
	}
}
