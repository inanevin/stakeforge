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

#ifdef SFG_PLATFORM_WINDOWS
#include "core/gfx/backend/dx12/dx12_backend_config.hpp"
#endif

namespace sfg
{
#ifdef SFG_PLATFORM_WINDOWS
	/// <summary>[Engine Internal] Platform alias resolving to the active graphics backend initialization configuration (<see cref="dx12_backend_config_t"/> on Windows).</summary>
	typedef dx12_backend_config_t gfx_backend_config_t;
#endif
}
