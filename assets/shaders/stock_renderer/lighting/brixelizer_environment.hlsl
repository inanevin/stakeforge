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

#include "stock_renderer/definitions/definitions.hlsl"
#include "cubemap.hlsl"

struct sfg_v2_brixelizer_env_params
{
	float4 row0;
	float4 row1;
	float4 row2;
	uint source_texture;
	uint destination_texture;
	float mip_level;
	uint pad;
};

[numthreads(8, 8, 1)]
void CSMain(uint3 thread_id : SV_DispatchThreadID)
{
	const sfg_v2_brixelizer_env_params params = sfg_get_cbv<sfg_v2_brixelizer_env_params>(SFG_V2_PASS0);
	TextureCube<float4> source = sfg_get_texture<TextureCube<float4> >(params.source_texture);
	RWTexture2DArray<float4> destination = sfg_get_texture<RWTexture2DArray<float4> >(params.destination_texture);

	uint width = 0;
	uint height = 0;
	uint slices = 0;
	destination.GetDimensions(width, height, slices);
	const uint size = width;

	if (any(thread_id.xy >= size) || thread_id.z >= 6)
		return;

	const float3 direction = cubemap_direction(thread_id.z, (float2(thread_id.xy) + 0.5) / float(size));
	const float3 source_direction = float3(dot(params.row0.xyz, direction), dot(params.row1.xyz, direction), dot(params.row2.xyz, direction));

	destination[thread_id] = float4(source.SampleLevel(sfg_v2_smp_linear, source_direction, params.mip_level).rgb, 1.0);
}
