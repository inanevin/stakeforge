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

#include "stock_renderer/sprite/passes/sprite_vertex.hlsl"
#include "stock_renderer/lighting/forward_lighting.hlsl"

float4 PSMain(sfg_v2_sprite_vs_output IN) : SV_TARGET
{
	sfg_v2_gpu_scene scene;
	sfg_v2_sprite_surface surface = sfg_v2_eval_sprite_pixel(IN, scene);

	StructuredBuffer<sfg_v2_gpu_view> views = sfg_get_ssbo<sfg_v2_gpu_view>(scene.views_buffer);
	sfg_v2_gpu_view view_data = views[SFG_V2_VIEW_INDEX];
	sfg_v2_gpu_view main_view_data = views[scene.main_view_index];

	float3 final_color = sfg_v2_evaluate_forward_lit(
		scene,
		view_data,
		main_view_data,
		IN.pos.xy,
		IN.world_pos,
		IN.world_normal,
		surface.color.rgb,
		1.0,
		1.0,
		0.0,
		float3(0.0, 0.0, 0.0));

	return float4(final_color, surface.color.a);
}
