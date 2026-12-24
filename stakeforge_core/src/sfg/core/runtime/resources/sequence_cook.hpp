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
#include "core/data/span.hpp"

namespace sfg
{
	class ostream_t;
	struct sequence_def_t;
	struct resource_header_t;

	/// <summary>
	/// Bakes an authored <see cref="sequence_def_t"/> into a flat sorted binary resource payload loadable by <see cref="sequence_loader_t"/>.
	/// </summary>
	class SFG_API sequence_cooker_t final
	{
	public:
		sequence_cooker_t() = delete;

		/// <summary>Cooks <paramref name="def"/> into <paramref name="out_header"/> and binary payload <paramref name="stream"/>.</summary>
		static bool cook_from_def(const sequence_def_t& def, resource_header_t& out_header, ostream_t& stream, span_t<const u8> solo = {});
	};
}
