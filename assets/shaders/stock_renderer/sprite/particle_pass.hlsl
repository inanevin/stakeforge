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

#include "stock_renderer/sprite/passes/particle_vertex.hlsl"
#include "stock_renderer/lighting/fog.hlsl"

float4 sfg_eval_particle_pixel(sfg_particle_vs_output IN, out sfg_gpu_scene scene)
{
	scene = sfg_get_cbv<sfg_gpu_scene>(SFG_SCENE_CBV);
	StructuredBuffer<sfg_gpu_material> materials = sfg_get_ssbo<sfg_gpu_material>(scene.materials_buffer);
	sfg_gpu_material mat = materials[IN.material_index];
	material_data mat_data = sfg_get_cbv_non_uniform<material_data>(mat.parameter_buffer_index);

	sfg_particle_input particle_in;
	particle_in.uv = IN.uv;
	particle_in.world_pos = IN.world_pos;
	particle_in.color = IN.color;
	particle_in.texture_index = IN.texture_index;
	particle_in.is_linear_sample = IN.is_linear_sample;

	float4 color = sfg_eval_particle(particle_in, mat, mat_data);
	clip(color.a - 0.001);

#ifdef PARTICLE_PREMULTIPLIED_ALPHA
	color.rgb *= color.a;
#endif

	return color;
}

#ifdef USE_SELECTION

float4 PSMain(sfg_particle_vs_output IN) : SV_TARGET
{
	sfg_gpu_scene scene;
	sfg_eval_particle_pixel(IN, scene);
	return float4(1.0, 1.0, 1.0, 1.0);
}

#elif defined(WRITE_ID)

uint PSMain(sfg_particle_vs_output IN) : SV_TARGET
{
	sfg_gpu_scene scene;
	sfg_eval_particle_pixel(IN, scene);
	return IN.entity_id;
}

#else

float4 PSMain(sfg_particle_vs_output IN) : SV_TARGET
{
	sfg_gpu_scene scene;
	float4 color = sfg_eval_particle_pixel(IN, scene);

	StructuredBuffer<sfg_gpu_view> views = sfg_get_ssbo<sfg_gpu_view>(scene.views_buffer);
	sfg_gpu_view view_data = views[SFG_VIEW_INDEX];

	if ((view_data.flags & SFG_VIEW_FLAG_SAMPLE_FOG) != 0)
		color.rgb = sfg_apply_fog(color.rgb, IN.world_pos, view_data.camera_pos.xyz, scene.fog);

	return color;
}

#endif
