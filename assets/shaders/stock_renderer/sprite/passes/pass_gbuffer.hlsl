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
#ifdef SFG_GI_FEEDBACK
#include "stock_renderer/motion.hlsl"
#endif

struct ps_output
{
	float4 rt0 : SV_Target0;
	float4 rt1 : SV_Target1;
	float4 rt2 : SV_Target2;
	float4 rt3 : SV_Target3;
#ifdef SFG_GI_FEEDBACK
	float2 motion : SV_Target4;
#endif
};

ps_output PSMain(sfg_v2_sprite_vs_output IN)
{
	sfg_v2_gpu_scene scene;
	sfg_v2_sprite_surface surface = sfg_v2_eval_sprite_pixel(IN, scene);

	if (surface.color.a < surface.alpha_cutoff)
		discard;

	ps_output OUT;
	OUT.rt0 = float4(surface.color.rgb, 1.0);
	OUT.rt1 = float4(oct_encode(IN.world_normal), 0.0, 0.0);
	OUT.rt2 = float4(1.0, 1.0, 0.0, 0.0);
	OUT.rt3 = float4(0.0, 0.0, 0.0, 1.0);
#ifdef SFG_GI_FEEDBACK
	OUT.motion = sfg_v2_get_motion_vector(IN.current_clip, IN.previous_clip);
#endif
	return OUT;
}
