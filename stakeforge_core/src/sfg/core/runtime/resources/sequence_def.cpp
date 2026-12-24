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

#include "core/runtime/resources/sequence_def.hpp"

#include "core/io/assert.hpp"
#include "core/math/easing.hpp"
#include "core/math/math.hpp"
#include "core/reflection/reflection_container_ops.hpp"
#include "core/reflection/reflection_registry.hpp"

namespace sfg
{
#define SEQUENCE_EASE_BACK_C1 1.70158f
#define SEQUENCE_EASE_BACK_C2 (SEQUENCE_EASE_BACK_C1 * 1.525f)
#define SEQUENCE_EASE_BACK_C3 (SEQUENCE_EASE_BACK_C1 + 1.0f)

	sequence_reflection_t g_reflect_sequence = {};

	namespace
	{
		u32 find_sequence_key_segment(const sequence_key_t* keys, u32 key_count, f32 time)
		{
			u32 low	 = 0;
			u32 high = key_count - 1;

			while (low + 1 < high)
			{
				const u32 mid = low + ((high - low) >> 1);

				if (keys[mid].time <= time)
					low = mid;
				else
					high = mid;
			}

			return low;
		}
	}

	f32 evaluate_sequence_ease(sequence_ease_e ease, f32 t)
	{
		const f32 x = math::clamp(t, 0.0f, 1.0f);

		switch (ease)
		{
		case sequence_ease_e::linear:
			return x;
		case sequence_ease_e::step:
			return x >= 1.0f ? 1.0f : 0.0f;
		case sequence_ease_e::ease_in_quad:
			return x * x;
		case sequence_ease_e::ease_out_quad: {
			const f32 inv = 1.0f - x;
			return 1.0f - inv * inv;
		}
		case sequence_ease_e::ease_in_out_quad: {
			if (x < 0.5f)
				return 2.0f * x * x;

			const f32 inv = -2.0f * x + 2.0f;
			return 1.0f - (inv * inv) * 0.5f;
		}
		case sequence_ease_e::ease_in_cubic:
			return x * x * x;
		case sequence_ease_e::ease_out_cubic: {
			const f32 inv = 1.0f - x;
			return 1.0f - inv * inv * inv;
		}
		case sequence_ease_e::ease_in_out_cubic: {
			if (x < 0.5f)
				return 4.0f * x * x * x;

			const f32 inv = -2.0f * x + 2.0f;
			return 1.0f - (inv * inv * inv) * 0.5f;
		}
		case sequence_ease_e::ease_in_sine:
			return 1.0f - math::cos(x * MATH_HALF_PI);
		case sequence_ease_e::ease_out_sine:
			return math::sin(x * MATH_HALF_PI);
		case sequence_ease_e::ease_in_out_sine:
			return -(math::cos(MATH_PI * x) - 1.0f) * 0.5f;
		case sequence_ease_e::ease_in_expo:
			return x <= 0.0f ? 0.0f : math::pow(2.0f, 10.0f * x - 10.0f);
		case sequence_ease_e::ease_out_expo:
			return x >= 1.0f ? 1.0f : 1.0f - math::pow(2.0f, -10.0f * x);
		case sequence_ease_e::ease_in_out_expo: {
			if (x <= 0.0f)
				return 0.0f;

			if (x >= 1.0f)
				return 1.0f;

			if (x < 0.5f)
				return math::pow(2.0f, 20.0f * x - 10.0f) * 0.5f;

			return (2.0f - math::pow(2.0f, -20.0f * x + 10.0f)) * 0.5f;
		}
		case sequence_ease_e::ease_in_back:
			return SEQUENCE_EASE_BACK_C3 * x * x * x - SEQUENCE_EASE_BACK_C1 * x * x;
		case sequence_ease_e::ease_out_back: {
			const f32 inv = x - 1.0f;
			return 1.0f + SEQUENCE_EASE_BACK_C3 * inv * inv * inv + SEQUENCE_EASE_BACK_C1 * inv * inv;
		}
		case sequence_ease_e::ease_in_out_back: {
			if (x < 0.5f)
			{
				const f32 s = 2.0f * x;
				return (s * s * ((SEQUENCE_EASE_BACK_C2 + 1.0f) * s - SEQUENCE_EASE_BACK_C2)) * 0.5f;
			}

			const f32 s = 2.0f * x - 2.0f;
			return (s * s * ((SEQUENCE_EASE_BACK_C2 + 1.0f) * s + SEQUENCE_EASE_BACK_C2) + 2.0f) * 0.5f;
		}
		case sequence_ease_e::ease_out_bounce:
			return easing_t::bounce(0.0f, 1.0f, x);
		default:
			return x;
		}
	}

	vec4f_t sequence_sample_vec4(const sequence_key_t* keys, u32 key_count, f32 time, bool& out_stepped)
	{
		out_stepped = false;

		if (key_count == 0)
			return vec4f_t::zero;

		SFG_ASSERT(keys != nullptr);

		if (key_count == 1 || time <= keys[0].time)
		{
			out_stepped = keys[0].ease == sequence_ease_e::step;
			return keys[0].float_value;
		}

		if (time >= keys[key_count - 1].time)
		{
			out_stepped = keys[key_count - 1].ease == sequence_ease_e::step;
			return keys[key_count - 1].float_value;
		}

		const u32			  left_index = find_sequence_key_segment(keys, key_count, time);
		const sequence_key_t& left		 = keys[left_index];
		const sequence_key_t& right		 = keys[left_index + 1];

		if (left.ease == sequence_ease_e::step)
		{
			out_stepped = true;
			return left.float_value;
		}

		const f32 duration = math::max(right.time - left.time, MATH_EPS);
		const f32 t		   = math::clamp((time - left.time) / duration, 0.0f, 1.0f);
		const f32 factor   = evaluate_sequence_ease(left.ease, t);
		return left.float_value + (right.float_value - left.float_value) * factor;
	}

	vec4f_t sequence_sample_vec4_spline(const sequence_key_t* keys, u32 key_count, f32 time, bool& out_stepped)
	{
		if (key_count <= 2)
			return sequence_sample_vec4(keys, key_count, time, out_stepped);

		SFG_ASSERT(keys != nullptr);

		if (time <= keys[0].time || time >= keys[key_count - 1].time)
			return sequence_sample_vec4(keys, key_count, time, out_stepped);

		const u32			  left_index = find_sequence_key_segment(keys, key_count, time);
		const sequence_key_t& left		 = keys[left_index];
		const sequence_key_t& right		 = keys[left_index + 1];

		if (left.ease == sequence_ease_e::step)
		{
			out_stepped = true;
			return left.float_value;
		}

		out_stepped = false;

		const vec4f_t p1 = left.float_value;
		const vec4f_t p2 = right.float_value;
		const vec4f_t p0 = (left_index > 0 && keys[left_index - 1].ease != sequence_ease_e::step) ? keys[left_index - 1].float_value : (p1 + (p1 - p2));
		const vec4f_t p3 = (left_index + 2 < key_count && right.ease != sequence_ease_e::step) ? keys[left_index + 2].float_value : (p2 + (p2 - p1));

		// centripetal Catmull-Rom knot intervals (alpha = 0.5) avoid overshoots and cusps on unevenly spaced keyframes
		const auto knot_step = [](const vec4f_t& a, const vec4f_t& b) -> f32 {
			const f32 dx	  = b.x - a.x;
			const f32 dy	  = b.y - a.y;
			const f32 dz	  = b.z - a.z;
			const f32 dist_sq = dx * dx + dy * dy + dz * dz;
			return math::max(math::pow(dist_sq, 0.25f), 0.001f);
		};

		const f32 t0 = 0.0f;
		const f32 t1 = t0 + knot_step(p0, p1);
		const f32 t2 = t1 + knot_step(p1, p2);
		const f32 t3 = t2 + knot_step(p2, p3);

		const f32 duration = math::max(right.time - left.time, MATH_EPS);
		const f32 local_t  = math::clamp((time - left.time) / duration, 0.0f, 1.0f);
		const f32 factor   = evaluate_sequence_ease(left.ease, local_t);
		const f32 u		   = t1 + (t2 - t1) * factor;

		const vec4f_t a1 = p0 * ((t1 - u) / (t1 - t0)) + p1 * ((u - t0) / (t1 - t0));
		const vec4f_t a2 = p1 * ((t2 - u) / (t2 - t1)) + p2 * ((u - t1) / (t2 - t1));
		const vec4f_t a3 = p2 * ((t3 - u) / (t3 - t2)) + p3 * ((u - t2) / (t3 - t2));

		const vec4f_t b1 = a1 * ((t2 - u) / (t2 - t0)) + a2 * ((u - t0) / (t2 - t0));
		const vec4f_t b2 = a2 * ((t3 - u) / (t3 - t1)) + a3 * ((u - t1) / (t3 - t1));

		return b1 * ((t2 - u) / (t2 - t1)) + b2 * ((u - t1) / (t2 - t1));
	}

	quat_t sequence_sample_quat(const sequence_key_t* keys, u32 key_count, f32 time, bool& out_stepped)
	{
		out_stepped = false;

		if (key_count == 0)
			return quat_t::identity;

		SFG_ASSERT(keys != nullptr);

		if (key_count == 1 || time <= keys[0].time)
		{
			out_stepped = keys[0].ease == sequence_ease_e::step;
			return quat_t(keys[0].float_value.x, keys[0].float_value.y, keys[0].float_value.z, keys[0].float_value.w).normalized();
		}

		if (time >= keys[key_count - 1].time)
		{
			out_stepped			= keys[key_count - 1].ease == sequence_ease_e::step;
			const vec4f_t& last = keys[key_count - 1].float_value;
			return quat_t(last.x, last.y, last.z, last.w).normalized();
		}

		const u32			  left_index = find_sequence_key_segment(keys, key_count, time);
		const sequence_key_t& left		 = keys[left_index];
		const sequence_key_t& right		 = keys[left_index + 1];

		const quat_t left_q = quat_t(left.float_value.x, left.float_value.y, left.float_value.z, left.float_value.w).normalized();

		if (left.ease == sequence_ease_e::step)
		{
			out_stepped = true;
			return left_q;
		}

		const quat_t right_q  = quat_t(right.float_value.x, right.float_value.y, right.float_value.z, right.float_value.w).normalized();
		const f32	 duration = math::max(right.time - left.time, MATH_EPS);
		const f32	 t		  = math::clamp((time - left.time) / duration, 0.0f, 1.0f);
		const f32	 factor	  = evaluate_sequence_ease(left.ease, t);
		return quat_t::slerp(left_q, right_q, factor);
	}

	u64 sequence_sample_raw(const sequence_key_t* keys, u32 key_count, sequence_value_type_e value_type, f32 time, bool& out_stepped)
	{
		out_stepped = false;

		if (key_count == 0)
			return 0;

		SFG_ASSERT(keys != nullptr);

		if (key_count == 1 || time <= keys[0].time)
		{
			out_stepped = true;
			return keys[0].raw_value;
		}

		if (time >= keys[key_count - 1].time)
		{
			out_stepped = true;
			return keys[key_count - 1].raw_value;
		}

		const u32			  left_index = find_sequence_key_segment(keys, key_count, time);
		const sequence_key_t& left		 = keys[left_index];
		const sequence_key_t& right		 = keys[left_index + 1];

		const bool discrete_only = value_type == sequence_value_type_e::boolean || value_type == sequence_value_type_e::resource_handle || left.ease == sequence_ease_e::step;

		if (discrete_only)
		{
			out_stepped = true;
			return left.raw_value;
		}

		const f32 duration = math::max(right.time - left.time, MATH_EPS);
		const f32 t		   = math::clamp((time - left.time) / duration, 0.0f, 1.0f);
		const f32 factor   = evaluate_sequence_ease(left.ease, t);

		const bool is_signed = value_type == sequence_value_type_e::i8 || value_type == sequence_value_type_e::i16 || value_type == sequence_value_type_e::i32 || value_type == sequence_value_type_e::i64;

		if (is_signed)
		{
			const i64	 left_s	 = static_cast<i64>(left.raw_value);
			const i64	 right_s = static_cast<i64>(right.raw_value);
			const double blended = static_cast<double>(left_s) + static_cast<double>(right_s - left_s) * static_cast<double>(factor);
			return static_cast<u64>(static_cast<i64>(math::round(blended)));
		}

		const double blended = static_cast<double>(left.raw_value) + (static_cast<double>(right.raw_value) - static_cast<double>(left.raw_value)) * static_cast<double>(factor);
		return blended <= 0.0 ? 0 : static_cast<u64>(math::round(blended));
	}

	void sequence_sample_look_at(const sequence_key_t* keys, u32 key_count, f32 time, u16& out_target_slot, vec3f_t& out_offset, f32& out_weight, bool& out_stepped)
	{
		out_target_slot = SEQUENCE_CAMERA_CUT_NONE_SLOT;
		out_offset		= vec3f_t::zero;
		out_weight		= 0.0f;
		out_stepped		= false;

		if (key_count == 0)
			return;

		SFG_ASSERT(keys != nullptr);

		if (time < keys[0].time)
			return;

		if (key_count == 1 || time >= keys[key_count - 1].time)
		{
			const sequence_key_t& last = keys[key_count - 1];
			out_target_slot			   = static_cast<u16>(last.raw_value);
			out_offset				   = {last.float_value.x, last.float_value.y, last.float_value.z};
			out_weight				   = out_target_slot == SEQUENCE_CAMERA_CUT_NONE_SLOT ? 0.0f : math::clamp(last.float_value.w, 0.0f, 1.0f);
			out_stepped				   = last.ease == sequence_ease_e::step;
			return;
		}

		const u32			  left_index = find_sequence_key_segment(keys, key_count, time);
		const sequence_key_t& left		 = keys[left_index];
		const sequence_key_t& right		 = keys[left_index + 1];

		out_target_slot = static_cast<u16>(left.raw_value);

		if (out_target_slot == SEQUENCE_CAMERA_CUT_NONE_SLOT)
		{
			out_stepped = true;
			return;
		}

		const u16 right_slot = static_cast<u16>(right.raw_value);

		if (left.ease == sequence_ease_e::step || right_slot != out_target_slot)
		{
			out_offset	= {left.float_value.x, left.float_value.y, left.float_value.z};
			out_weight	= math::clamp(left.float_value.w, 0.0f, 1.0f);
			out_stepped = left.ease == sequence_ease_e::step;
			return;
		}

		const f32	  duration = math::max(right.time - left.time, MATH_EPS);
		const f32	  t		   = math::clamp((time - left.time) / duration, 0.0f, 1.0f);
		const f32	  factor   = evaluate_sequence_ease(left.ease, t);
		const vec4f_t blended  = left.float_value + (right.float_value - left.float_value) * factor;

		out_offset = {blended.x, blended.y, blended.z};
		out_weight = math::clamp(blended.w, 0.0f, 1.0f);
	}

	u16 sequence_sample_camera_cut(const sequence_camera_cut_t* cuts, u32 cut_count, f32 time)
	{
		return sequence_sample_camera_cut_blend(cuts, cut_count, time).to_slot;
	}

	sequence_camera_cut_sample_t sequence_sample_camera_cut_blend(const sequence_camera_cut_t* cuts, u32 cut_count, f32 time)
	{
		sequence_camera_cut_sample_t result = {};

		if (cut_count == 0)
			return result;

		SFG_ASSERT(cuts != nullptr);

		if (time < cuts[0].time)
			return result;

		u32 low	 = 0;
		u32 high = cut_count - 1;

		while (low < high)
		{
			const u32 mid = low + ((high - low + 1) >> 1);

			if (cuts[mid].time <= time)
				low = mid;
			else
				high = mid - 1;
		}

		const sequence_camera_cut_t& active_cut = cuts[low];
		result.to_slot							= active_cut.slot_index;
		result.from_slot						= low > 0 ? cuts[low - 1].slot_index : SEQUENCE_CAMERA_CUT_NONE_SLOT;

		if (active_cut.blend_duration > MATH_EPS && result.from_slot != result.to_slot)
		{
			const f32 elapsed = time - active_cut.time;

			if (elapsed < active_cut.blend_duration)
			{
				const f32 t		   = math::clamp(elapsed / active_cut.blend_duration, 0.0f, 1.0f);
				result.blend_alpha = evaluate_sequence_ease(active_cut.blend_ease, t);
				result.is_blending = true;
				return result;
			}
		}

		result.from_slot   = result.to_slot;
		result.blend_alpha = 1.0f;
		result.is_blending = false;
		return result;
	}

	sequence_reflection_t::sequence_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name = "sequence_ease_e",
			.fields =
				{
					{
						.name		  = "linear",
						.display_name = "Linear",
					},
					{
						.name		  = "step",
						.display_name = "Step",
					},
					{
						.name		  = "ease_in_quad",
						.display_name = "Ease In Quad",
					},
					{
						.name		  = "ease_out_quad",
						.display_name = "Ease Out Quad",
					},
					{
						.name		  = "ease_in_out_quad",
						.display_name = "Ease In Out Quad",
					},
					{
						.name		  = "ease_in_cubic",
						.display_name = "Ease In Cubic",
					},
					{
						.name		  = "ease_out_cubic",
						.display_name = "Ease Out Cubic",
					},
					{
						.name		  = "ease_in_out_cubic",
						.display_name = "Ease In Out Cubic",
					},
					{
						.name		  = "ease_in_sine",
						.display_name = "Ease In Sine",
					},
					{
						.name		  = "ease_out_sine",
						.display_name = "Ease Out Sine",
					},
					{
						.name		  = "ease_in_out_sine",
						.display_name = "Ease In Out Sine",
					},
					{
						.name		  = "ease_in_expo",
						.display_name = "Ease In Expo",
					},
					{
						.name		  = "ease_out_expo",
						.display_name = "Ease Out Expo",
					},
					{
						.name		  = "ease_in_out_expo",
						.display_name = "Ease In Out Expo",
					},
					{
						.name		  = "ease_in_back",
						.display_name = "Ease In Back",
					},
					{
						.name		  = "ease_out_back",
						.display_name = "Ease Out Back",
					},
					{
						.name		  = "ease_in_out_back",
						.display_name = "Ease In Out Back",
					},
					{
						.name		  = "ease_out_bounce",
						.display_name = "Ease Out Bounce",
					},
				},
			.type_id   = type_id_t<sequence_ease_e>::value,
			.size	   = sizeof(sequence_ease_e),
			.alignment = alignof(sequence_ease_e),
			.flags	   = reflected_type_flag_enum,
		});

		registry.register_type({
			.name = "sequence_value_type_e",
			.fields =
				{
					{
						.name		  = "invalid",
						.display_name = "Invalid",
					},
					{
						.name		  = "f32",
						.display_name = "Float",
					},
					{
						.name		  = "vec2f",
						.display_name = "Vec2",
					},
					{
						.name		  = "vec3f",
						.display_name = "Vec3",
					},
					{
						.name		  = "vec4f",
						.display_name = "Vec4",
					},
					{
						.name		  = "color",
						.display_name = "Color",
					},
					{
						.name		  = "quat",
						.display_name = "Quaternion",
					},
					{
						.name		  = "boolean",
						.display_name = "Bool",
					},
					{
						.name		  = "i8",
						.display_name = "Int8",
					},
					{
						.name		  = "u8",
						.display_name = "UInt8",
					},
					{
						.name		  = "i16",
						.display_name = "Int16",
					},
					{
						.name		  = "u16",
						.display_name = "UInt16",
					},
					{
						.name		  = "i32",
						.display_name = "Int32",
					},
					{
						.name		  = "u32",
						.display_name = "UInt32",
					},
					{
						.name		  = "i64",
						.display_name = "Int64",
					},
					{
						.name		  = "u64",
						.display_name = "UInt64",
					},
					{
						.name		  = "resource_handle",
						.display_name = "Resource Handle",
					},
				},
			.type_id   = type_id_t<sequence_value_type_e>::value,
			.size	   = sizeof(sequence_value_type_e),
			.alignment = alignof(sequence_value_type_e),
			.flags	   = reflected_type_flag_enum,
		});

		registry.register_type({
			.name = "sequence_track_kind_e",
			.fields =
				{
					{
						.name		  = "transform_pos",
						.display_name = "Transform Position",
					},
					{
						.name		  = "transform_rot",
						.display_name = "Transform Rotation",
					},
					{
						.name		  = "transform_scale",
						.display_name = "Transform Scale",
					},
					{
						.name		  = "reflected_property",
						.display_name = "Reflected Property",
					},
					{
						.name		  = "entity_enabled",
						.display_name = "Entity Enabled",
					},
					{
						.name		  = "audio_trigger",
						.display_name = "Audio Trigger",
					},
					{
						.name		  = "particle_trigger",
						.display_name = "Particle Trigger",
					},
					{
						.name		  = "look_at",
						.display_name = "Look-At Target",
					},
					{
						.name		  = "animation_clip",
						.display_name = "Animation Clip",
					},
				},
			.type_id   = type_id_t<sequence_track_kind_e>::value,
			.size	   = sizeof(sequence_track_kind_e),
			.alignment = alignof(sequence_track_kind_e),
			.flags	   = reflected_type_flag_enum,
		});

		registry.register_type({
			.name = "sequence_trigger_action_e",
			.fields =
				{
					{
						.name		  = "stop",
						.display_name = "Stop",
					},
					{
						.name		  = "play",
						.display_name = "Play",
					},
					{
						.name		  = "burst",
						.display_name = "Burst",
					},
				},
			.type_id   = type_id_t<sequence_trigger_action_e>::value,
			.size	   = sizeof(sequence_trigger_action_e),
			.alignment = alignof(sequence_trigger_action_e),
			.flags	   = reflected_type_flag_enum,
		});

		registry.register_type({
			.name			 = "sequence_key_t",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<sequence_key_t*>(ptr), sequence_key_t{}); },
			.fields =
				{
					{
						.name		  = "time",
						.display_name = "Time",
						.offset		  = offsetof(sequence_key_t, time),
						.size		  = sizeof(f32),
						.type		  = reflected_value_type_e::f32,
					},
					{
						.name		  = "ease",
						.display_name = "Ease",
						.sub_type_id  = type_id_t<sequence_ease_e>::value,
						.offset		  = offsetof(sequence_key_t, ease),
						.size		  = sizeof(sequence_ease_e),
						.type		  = reflected_value_type_e::u8,
					},
					{
						.name		  = "float_value",
						.display_name = "Float Value",
						.sub_type_id  = type_id_t<vec4f_t>::value,
						.offset		  = offsetof(sequence_key_t, float_value),
						.size		  = sizeof(vec4f_t),
						.type		  = reflected_value_type_e::object,
					},
					{
						.name		  = "raw_value",
						.display_name = "Raw Value",
						.offset		  = offsetof(sequence_key_t, raw_value),
						.size		  = sizeof(u64),
						.type		  = reflected_value_type_e::u64,
					},
					{
						.name		  = "flags",
						.display_name = "Flags",
						.offset		  = offsetof(sequence_key_t, flags),
						.size		  = sizeof(u8),
						.type		  = reflected_value_type_e::u8,
					},
					{
						.name		  = "param_ms",
						.display_name = "Param (ms)",
						.offset		  = offsetof(sequence_key_t, param_ms),
						.size		  = sizeof(u16),
						.type		  = reflected_value_type_e::u16,
					},
				},
			.type_id   = type_id_t<sequence_key_t>::value,
			.size	   = sizeof(sequence_key_t),
			.alignment = alignof(sequence_key_t),
		});

		registry.register_type({
			.name			 = "sequence_slot_t",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<sequence_slot_t*>(ptr), sequence_slot_t{}); },
			.fields =
				{
					{
						.name		  = "slot_id",
						.display_name = "Slot ID",
						.offset		  = offsetof(sequence_slot_t, slot_id),
						.size		  = sizeof(sid_t),
						.type		  = reflected_value_type_e::u64,
					},
					{
						.name		  = "name",
						.display_name = "Name",
						.offset		  = offsetof(sequence_slot_t, name),
						.size		  = sizeof(sequence_slot_t::name),
						.type		  = reflected_value_type_e::char_array,
					},
					{
						.name		  = "bind_to_self",
						.display_name = "Bind To Self",
						.offset		  = offsetof(sequence_slot_t, bind_to_self),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
				},
			.type_id   = type_id_t<sequence_slot_t>::value,
			.size	   = sizeof(sequence_slot_t),
			.alignment = alignof(sequence_slot_t),
		});

		registry.register_type({
			.name			 = "sequence_track_def_t",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<sequence_track_def_t*>(ptr), sequence_track_def_t{}); },
			.fields =
				{
					{
						.container_ops = reflection_container_ops_t::vector_ops<sequence_key_t>(reflected_value_type_e::object, type_id_t<sequence_key_t>::value),
						.name		   = "keys",
						.display_name  = "Keys",
						.offset		   = offsetof(sequence_track_def_t, keys),
						.size		   = sizeof(vector_t<sequence_key_t>),
						.type		   = reflected_value_type_e::container,
					},
					{
						.container_ops = reflection_container_ops_t::array_ops<sid_t, SEQUENCE_MAX_FIELD_PATH_DEPTH>(reflected_value_type_e::u64),
						.name		   = "field_path",
						.display_name  = "Field Path",
						.offset		   = offsetof(sequence_track_def_t, field_path),
						.size		   = sizeof(sequence_track_def_t::field_path),
						.type		   = reflected_value_type_e::container,
					},
					{
						.name		  = "component_type_id",
						.display_name = "Component Type ID",
						.offset		  = offsetof(sequence_track_def_t, component_type_id),
						.size		  = sizeof(sid_t),
						.type		  = reflected_value_type_e::u64,
					},
					{
						.name		  = "resource_sub_type_id",
						.display_name = "Resource Subtype ID",
						.offset		  = offsetof(sequence_track_def_t, resource_sub_type_id),
						.size		  = sizeof(sid_t),
						.type		  = reflected_value_type_e::u64,
					},
					{
						.name		  = "slot_index",
						.display_name = "Slot Index",
						.offset		  = offsetof(sequence_track_def_t, slot_index),
						.size		  = sizeof(u16),
						.type		  = reflected_value_type_e::u16,
					},
					{
						.name		  = "field_path_depth",
						.display_name = "Field Path Depth",
						.offset		  = offsetof(sequence_track_def_t, field_path_depth),
						.size		  = sizeof(u8),
						.type		  = reflected_value_type_e::u8,
					},
					{
						.name		  = "kind",
						.display_name = "Kind",
						.sub_type_id  = type_id_t<sequence_track_kind_e>::value,
						.offset		  = offsetof(sequence_track_def_t, kind),
						.size		  = sizeof(sequence_track_kind_e),
						.type		  = reflected_value_type_e::u8,
					},
					{
						.name		  = "value_type",
						.display_name = "Value Type",
						.sub_type_id  = type_id_t<sequence_value_type_e>::value,
						.offset		  = offsetof(sequence_track_def_t, value_type),
						.size		  = sizeof(sequence_value_type_e),
						.type		  = reflected_value_type_e::u8,
					},
					{
						.name		  = "muted",
						.display_name = "Muted",
						.offset		  = offsetof(sequence_track_def_t, muted),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "use_spline",
						.display_name = "Use Spline",
						.offset		  = offsetof(sequence_track_def_t, use_spline),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
				},
			.type_id   = type_id_t<sequence_track_def_t>::value,
			.size	   = sizeof(sequence_track_def_t),
			.alignment = alignof(sequence_track_def_t),
		});

		registry.register_type({
			.name			 = "sequence_camera_cut_t",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<sequence_camera_cut_t*>(ptr), sequence_camera_cut_t{}); },
			.fields =
				{
					{
						.name		  = "time",
						.display_name = "Time",
						.offset		  = offsetof(sequence_camera_cut_t, time),
						.size		  = sizeof(f32),
						.type		  = reflected_value_type_e::f32,
					},
					{
						.name		  = "blend_duration",
						.display_name = "Blend Duration",
						.offset		  = offsetof(sequence_camera_cut_t, blend_duration),
						.size		  = sizeof(f32),
						.type		  = reflected_value_type_e::f32,
					},
					{
						.name		  = "slot_index",
						.display_name = "Slot Index",
						.offset		  = offsetof(sequence_camera_cut_t, slot_index),
						.size		  = sizeof(u16),
						.type		  = reflected_value_type_e::u16,
					},
					{
						.name		  = "blend_ease",
						.display_name = "Blend Ease",
						.sub_type_id  = type_id_t<sequence_ease_e>::value,
						.offset		  = offsetof(sequence_camera_cut_t, blend_ease),
						.size		  = sizeof(sequence_ease_e),
						.type		  = reflected_value_type_e::u8,
					},
				},
			.type_id   = type_id_t<sequence_camera_cut_t>::value,
			.size	   = sizeof(sequence_camera_cut_t),
			.alignment = alignof(sequence_camera_cut_t),
		});

		registry.register_type({
			.name = "sequence_event_param_type_e",
			.fields =
				{
					{
						.name		  = "none",
						.display_name = "None",
					},
					{
						.name		  = "boolean",
						.display_name = "Bool",
					},
					{
						.name		  = "f32",
						.display_name = "Float",
					},
					{
						.name		  = "u32",
						.display_name = "UInt",
					},
					{
						.name		  = "string",
						.display_name = "String",
					},
				},
			.type_id   = type_id_t<sequence_event_param_type_e>::value,
			.size	   = sizeof(sequence_event_param_type_e),
			.alignment = alignof(sequence_event_param_type_e),
			.flags	   = reflected_type_flag_enum,
		});

		registry.register_type({
			.name			 = "sequence_event_t",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<sequence_event_t*>(ptr), sequence_event_t{}); },
			.fields =
				{
					{
						.name		  = "event_id",
						.display_name = "Event ID",
						.offset		  = offsetof(sequence_event_t, event_id),
						.size		  = sizeof(sid_t),
						.type		  = reflected_value_type_e::u64,
					},
					{
						.name		  = "name",
						.display_name = "Name",
						.offset		  = offsetof(sequence_event_t, name),
						.size		  = sizeof(sequence_event_t::name),
						.type		  = reflected_value_type_e::char_array,
					},
					{
						.name		  = "time",
						.display_name = "Time",
						.offset		  = offsetof(sequence_event_t, time),
						.size		  = sizeof(f32),
						.type		  = reflected_value_type_e::f32,
					},
					{
						.name		  = "param_type",
						.display_name = "Param Type",
						.sub_type_id  = type_id_t<sequence_event_param_type_e>::value,
						.offset		  = offsetof(sequence_event_t, param_type),
						.size		  = sizeof(sequence_event_param_type_e),
						.type		  = reflected_value_type_e::u8,
					},
					{
						.name		  = "param_bool",
						.display_name = "Param Bool",
						.offset		  = offsetof(sequence_event_t, param_bool),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "param_f32",
						.display_name = "Param Float",
						.offset		  = offsetof(sequence_event_t, param_f32),
						.size		  = sizeof(f32),
						.type		  = reflected_value_type_e::f32,
					},
					{
						.name		  = "param_u32",
						.display_name = "Param UInt",
						.offset		  = offsetof(sequence_event_t, param_u32),
						.size		  = sizeof(u32),
						.type		  = reflected_value_type_e::u32,
					},
					{
						.name		  = "param_string",
						.display_name = "Param String",
						.offset		  = offsetof(sequence_event_t, param_string),
						.size		  = sizeof(sequence_event_t::param_string),
						.type		  = reflected_value_type_e::char_array,
					},
				},
			.type_id   = type_id_t<sequence_event_t>::value,
			.size	   = sizeof(sequence_event_t),
			.alignment = alignof(sequence_event_t),
		});

		registry.register_type({
			.name			 = "sequence_def_t",
			.display_name	 = "Sequence",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<sequence_def_t*>(ptr), sequence_def_t{}); },
			.fields =
				{
					{
						.container_ops = reflection_container_ops_t::vector_ops<sequence_slot_t>(reflected_value_type_e::object, type_id_t<sequence_slot_t>::value),
						.name		   = "slots",
						.display_name  = "Slots",
						.offset		   = offsetof(sequence_def_t, slots),
						.size		   = sizeof(vector_t<sequence_slot_t>),
						.flags		   = reflected_field_flag_no_ui,
						.type		   = reflected_value_type_e::container,
					},
					{
						.container_ops = reflection_container_ops_t::vector_ops<sequence_track_def_t>(reflected_value_type_e::object, type_id_t<sequence_track_def_t>::value),
						.name		   = "tracks",
						.display_name  = "Tracks",
						.offset		   = offsetof(sequence_def_t, tracks),
						.size		   = sizeof(vector_t<sequence_track_def_t>),
						.flags		   = reflected_field_flag_no_ui,
						.type		   = reflected_value_type_e::container,
					},
					{
						.container_ops = reflection_container_ops_t::vector_ops<sequence_camera_cut_t>(reflected_value_type_e::object, type_id_t<sequence_camera_cut_t>::value),
						.name		   = "camera_cuts",
						.display_name  = "Camera Cuts",
						.offset		   = offsetof(sequence_def_t, camera_cuts),
						.size		   = sizeof(vector_t<sequence_camera_cut_t>),
						.flags		   = reflected_field_flag_no_ui,
						.type		   = reflected_value_type_e::container,
					},
					{
						.container_ops = reflection_container_ops_t::vector_ops<sequence_event_t>(reflected_value_type_e::object, type_id_t<sequence_event_t>::value),
						.name		   = "events",
						.display_name  = "Events",
						.offset		   = offsetof(sequence_def_t, events),
						.size		   = sizeof(vector_t<sequence_event_t>),
						.flags		   = reflected_field_flag_no_ui,
						.type		   = reflected_value_type_e::container,
					},
					{
						.name			   = "duration",
						.display_name	   = "Duration",
						.tooltip		   = "Total sequence playback length in seconds.",
						.offset			   = offsetof(sequence_def_t, duration),
						.size			   = sizeof(f32),
						.flags			   = reflected_field_flag_clamped,
						.min_clamp		   = 0.01f,
						.max_clamp		   = 3600.0f,
						.clamp_granularity = 0.05f,
						.type			   = reflected_value_type_e::f32,
					},
					{
						.name			   = "fps",
						.display_name	   = "FPS",
						.tooltip		   = "Timeline display and snapping framerate.",
						.offset			   = offsetof(sequence_def_t, fps),
						.size			   = sizeof(f32),
						.flags			   = reflected_field_flag_clamped,
						.min_clamp		   = 1.0f,
						.max_clamp		   = 240.0f,
						.clamp_granularity = 1.0f,
						.type			   = reflected_value_type_e::f32,
					},
				},
			.type_id   = type_id_t<sequence_def_t>::value,
			.size	   = sizeof(sequence_def_t),
			.alignment = alignof(sequence_def_t),
		});
	}
}
