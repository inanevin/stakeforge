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
#include "core/common/size_definitions.hpp"
#include "core/data/string.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Packaging utilities for mutating built executable binaries (e.g., embedding application icons).
	/// </summary>
	class SFG_API executable_util_t final
	{
	public:
		executable_util_t()									   = delete;
		~executable_util_t()								   = delete;
		executable_util_t(const executable_util_t&)			   = delete;
		executable_util_t& operator=(const executable_util_t&) = delete;

		/// <summary>[Engine Internal] Win32 group icon resource identifier written into target executables.</summary>
		static inline constexpr u16 ICON_RESOURCE_ID = 1;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>
		/// [Engine Internal] Resizes <paramref name="image_path"/> into standard multi-resolution icon sizes (16..256 px, aspect-preserving) and embeds them as the executable's icon resource.
		/// </summary>
		/// <param name="executable_path">Path to an existing writable executable binary.</param>
		/// <param name="image_path">Path to the source image file readable by <c>image_util_t</c>.</param>
		/// <param name="diagnostics">Cleared on entry; receives an error description if the operation fails.</param>
		/// <returns><c>true</c> if the executable icon resource was updated; <c>false</c> on failure.</returns>
		static bool set_icon(const char* executable_path, const char* image_path, string_t& diagnostics);
	};
}
