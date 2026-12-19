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

namespace sfg
{
	class ostream_t;
	struct sampler_desc_t;
	struct resource_header_t;

	/// <summary>
	/// Cooks a <see cref="sampler_desc_t"/> into a binary texture sampler resource.
	/// </summary>
	class SFG_API texture_sampler_cooker_t final
	{
	public:
		texture_sampler_cooker_t() = delete;

		/// <summary>Cooks <paramref name="desc"/> into <paramref name="out_header"/> and binary payload <paramref name="stream"/>.</summary>
		static bool cook_from_desc(const sampler_desc_t& desc, resource_header_t& out_header, ostream_t& stream);
	};
}
