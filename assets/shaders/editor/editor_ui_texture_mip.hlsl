#include "canvas/ui.hlsl"

SamplerState samp_nearest : static_sampler_nearest;

float4 PSMain(VSOutput IN) : SV_TARGET
{
	Texture2D source_texture = sfg_get_texture_non_uniform<Texture2D>(IN.constants.x);
	uint mip_level			 = IN.constants.y;
	uint channel_mask		 = IN.constants.z;
	float4 sample_color		 = source_texture.SampleLevel(samp_nearest, IN.uv, mip_level);

	if (channel_mask == 1u)
		return float4(sample_color.rrr, 1.0f);
	if (channel_mask == 2u)
		return float4(sample_color.ggg, 1.0f);
	if (channel_mask == 4u)
		return float4(sample_color.bbb, 1.0f);
	if (channel_mask == 8u)
		return float4(sample_color.aaa, 1.0f);

	float3 rgb = float3(
		(channel_mask & 1u) != 0u ? sample_color.r : 0.0f,
		(channel_mask & 2u) != 0u ? sample_color.g : 0.0f,
		(channel_mask & 4u) != 0u ? sample_color.b : 0.0f);
	float alpha = (channel_mask & 8u) != 0u ? sample_color.a : 1.0f;

	return float4(rgb, alpha);
}
