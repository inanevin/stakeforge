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

#if defined(USE_SELECTION) || defined(WRITE_ID)
#include "stock_renderer/object/passes/pass_editor.hlsl"
#elif defined(USE_ZPREPASS)
#include "stock_renderer/object/passes/pass_zprepass.hlsl"
#elif defined(USE_GBUFFER)
#include "stock_renderer/object/passes/pass_gbuffer.hlsl"
#else
#include "stock_renderer/object/passes/pass_forward_lit.hlsl"
#endif
