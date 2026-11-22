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

#ifndef SFG_CUBEMAP_HLSL
#define SFG_CUBEMAP_HLSL

float3 cubemap_direction(uint face, float2 uv)
{
    const float2 p = uv * 2.0 - 1.0;

    if (face == 0)
        return normalize(float3(1.0, -p.y, -p.x));
    if (face == 1)
        return normalize(float3(-1.0, -p.y, p.x));
    if (face == 2)
        return normalize(float3(p.x, 1.0, p.y));
    if (face == 3)
        return normalize(float3(p.x, -1.0, -p.y));
    if (face == 4)
        return normalize(float3(p.x, -p.y, 1.0));

    return normalize(float3(-p.x, -p.y, -1.0));
}

#endif
