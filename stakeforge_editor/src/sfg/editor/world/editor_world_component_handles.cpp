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

#include "editor/world/editor_world_component_handles.hpp"
#include "editor/blockout/editor_blockout_mesh_builder.hpp"
#include "editor/commands/editor_command_component_edit.hpp"
#include "editor/editor_settings.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/world/editor_world_edit_context.hpp"

#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/runtime/world/world_screen.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_view.hpp>

#include <cmath>

namespace sfg
{
#define EDITOR_COMPONENT_HANDLE_HIT_RADIUS_PX	10.0f
#define EDITOR_COMPONENT_HANDLE_IDLE_SIZE_PX	5.0f
#define EDITOR_COMPONENT_HANDLE_HOVER_SIZE_PX	6.5f
#define EDITOR_COMPONENT_HANDLE_ACTIVE_SIZE_PX	7.5f
#define EDITOR_COMPONENT_HANDLE_PARALLEL_EPS	0.01f
#define EDITOR_COMPONENT_HANDLE_MIN_SCALE		0.001f
#define EDITOR_COMPONENT_HANDLE_MIN_EXTENT		0.01f
#define EDITOR_COMPONENT_HANDLE_MIN_CONE_DEG	1.0f
#define EDITOR_COMPONENT_HANDLE_MAX_CONE_DEG	89.0f
#define EDITOR_COMPONENT_HANDLE_PHYSICS_MIN_BOX 0.05f

	namespace
	{
		u32 make_handle_id(u8 kind, u8 axis_index, i8 sign, u8 sub_index = 0)
		{
			return (static_cast<u32>(kind) << 16u) | (static_cast<u32>(sub_index) << 8u) | (static_cast<u32>(axis_index) << 2u) | (sign >= 0 ? 1u : 0u);
		}

		f32 get_vec3_component(const vec3f_t& value, u8 axis)
		{
			if (axis == 0)
				return value.x;

			if (axis == 1)
				return value.y;

			return value.z;
		}

		void set_vec3_component(vec3f_t& value, u8 axis, f32 scalar)
		{
			if (axis == 0)
				value.x = scalar;
			else if (axis == 1)
				value.y = scalar;
			else
				value.z = scalar;
		}

		vec3f_t get_quat_axis(const quat_t& rotation, u8 axis)
		{
			if (axis == 0)
				return rotation.get_right();

			if (axis == 1)
				return rotation.get_up();

			return rotation.get_forward();
		}

		vec3f_t get_unit_axis(u8 axis)
		{
			if (axis == 0)
				return vec3f_t::right;

			if (axis == 1)
				return vec3f_t::up;

			return vec3f_t::forward;
		}

		f32 snap_scalar(f32 value, f32 step)
		{
			if (step <= MATH_EPS)
				return value;

			return math::round(value / step) * step;
		}

		bool calculate_axis_parameter(const world_ray_t& ray, const vec3f_t& pivot, const vec3f_t& axis, f32& out_parameter)
		{
			const f32 parallel = vec3f_t::dot(axis, ray.direction);
			const f32 denom	   = 1.0f - parallel * parallel;

			if (denom <= EDITOR_COMPONENT_HANDLE_PARALLEL_EPS)
				return false;

			const vec3f_t offset = ray.origin - pivot;
			out_parameter		 = (vec3f_t::dot(axis, offset) - parallel * vec3f_t::dot(ray.direction, offset)) / denom;
			return true;
		}

		bool calculate_plane_point(const world_ray_t& ray, const vec3f_t& pivot, const vec3f_t& normal, vec3f_t& out_point)
		{
			const f32 denom = vec3f_t::dot(ray.direction, normal);

			if (math::abs(denom) <= EDITOR_COMPONENT_HANDLE_PARALLEL_EPS)
				return false;

			const f32 distance = vec3f_t::dot(pivot - ray.origin, normal) / denom;
			out_point		   = ray.origin + ray.direction * distance;
			return true;
		}

		bool is_snapping_active(const editor_world_edit_context_t& context)
		{
			const bool ctrl_pressed		= process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
			const bool snapping_default = context.get_transform_snapping() == editor_transform_snapping_e::default_;
			return ctrl_pressed ? !snapping_default : snapping_default;
		}

		void format_scalar_readout(char* out_buf, size_t buf_size, const char* label, f32 value, const char* suffix = "")
		{
			char* cur = out_buf;
			char* end = out_buf + buf_size;

			char_util::append(cur, end, label);
			char_util::append(cur, end, ": ");
			char_util::append_double(cur, end, value, 2);

			if (suffix[0] != '\0')
				char_util::append(cur, end, suffix);
		}

		void format_vec3_readout(char* out_buf, size_t buf_size, u8 point_index, const vec3f_t& value)
		{
			char* cur = out_buf;
			char* end = out_buf + buf_size;

			char_util::append(cur, end, "Point ");
			char_util::append_u64(cur, end, point_index);
			char_util::append(cur, end, ": (");
			char_util::append_double(cur, end, value.x, 2);
			char_util::append(cur, end, ", ");
			char_util::append_double(cur, end, value.y, 2);
			char_util::append(cur, end, ", ");
			char_util::append_double(cur, end, value.z, 2);
			char_util::append(cur, end, ")");
		}

		void draw_diamond_marker(world_debug_draw_t& debug_draw, const vec3f_t& center, const vec3f_t& cam_right, const vec3f_t& cam_up, f32 world_radius, const color_t& color, f32 thickness_px, bool highlight_inner)
		{
			const vec3f_t right_vec	 = cam_right * world_radius;
			const vec3f_t up_vec	 = cam_up * world_radius;
			const vec3f_t corners[4] = {
				center + up_vec,
				center + right_vec,
				center - up_vec,
				center - right_vec,
			};

			debug_draw.draw_polyline({.data = corners, .size = std::size(corners)}, color, thickness_px, debug_draw_depth_e::always_visible, true);

			if (highlight_inner)
			{
				const f32	  inner_scale = 0.55f;
				const vec3f_t inner[4]	  = {
					center + up_vec * inner_scale,
					center + right_vec * inner_scale,
					center - up_vec * inner_scale,
					center - right_vec * inner_scale,
				};

				debug_draw.draw_polyline({.data = inner, .size = std::size(inner)}, color_t::white, thickness_px, debug_draw_depth_e::always_visible, true);
			}
		}

		void resolve_compound_shape_frame(const world_t& world, entity_id_t entity, const component_system_transform_t& transform, const component_compound_shape_t& compound_shape, vec3f_t& out_position, quat_t& out_rotation, vec3f_t& out_scale)
		{
			const ecs_component_table_t& hierarchy_table = world.get_component_table(type_id_t<component_hierarchy_t>::value);
			const component_hierarchy_t& hierarchy		 = hierarchy_table.get_as_const<component_hierarchy_t>(entity);

			if (hierarchy.parent != NULL_ENTITY_ID)
			{
				const ecs_component_table_t& physical_table = world.get_component_table(type_id_t<component_physical_t>::value);
				const component_physical_t*	 parent_phys	= physical_table.find_as_const<component_physical_t>(hierarchy.parent);

				if (parent_phys != nullptr && parent_phys->shape == physics_shape_type_e::compound)
				{
					const ecs_component_table_t&		system_transform_table = world.get_component_table(type_id_t<component_system_transform_t>::value);
					const ecs_component_table_t&		transform_table		   = world.get_component_table(type_id_t<component_transform_t>::value);
					const component_system_transform_t& parent_transform	   = system_transform_table.get_as_const<component_system_transform_t>(hierarchy.parent);
					const component_transform_t&		child_transform		   = transform_table.get_as_const<component_transform_t>(entity);
					const quat_t						body_rotation		   = parent_transform.abs_rot * parent_phys->local_rotation;
					const vec3f_t						body_position		   = parent_transform.abs_pos + parent_transform.abs_rot * (parent_phys->local_position * parent_transform.abs_scale);
					const vec3f_t						child_position		   = (child_transform.pos + child_transform.rot * (compound_shape.local_position * child_transform.scale)) * parent_transform.abs_scale;

					out_rotation = body_rotation * child_transform.rot * compound_shape.local_rotation;
					out_position = body_position + body_rotation * child_position;
					out_scale	 = parent_transform.abs_scale * child_transform.scale;
					return;
				}
			}

			out_rotation = transform.abs_rot * compound_shape.local_rotation;
			out_position = transform.abs_pos + transform.abs_rot * (compound_shape.local_position * transform.abs_scale);
			out_scale	 = transform.abs_scale;
		}
	}

	void editor_world_component_handles_t::init(world_t& world, const editor_world_edit_context_t& context)
	{
		_world	 = &world;
		_context = &context;
	}

	void editor_world_component_handles_t::uninit()
	{
		cancel_action();
		clear_hover();
		_world	 = nullptr;
		_context = nullptr;
	}

	entity_id_t editor_world_component_handles_t::resolve_target_entity() const
	{
		if (_world == nullptr || _context == nullptr)
			return NULL_ENTITY_ID;

		if (_context->get_edit_type() != editor_world_edit_type_e::full_control || _context->is_game_view_enabled())
			return NULL_ENTITY_ID;

		const span_t<const entity_id_t> selected = _context->get_selected_entities();

		if (selected.size != 1)
			return NULL_ENTITY_ID;

		const entity_id_t entity = selected.data[0];

		if (entity == NULL_ENTITY_ID || !_world->is_alive(entity) || !_context->is_entity_mutation_allowed(*_world, entity))
			return NULL_ENTITY_ID;

		return entity;
	}

	u32 editor_world_component_handles_t::collect_handles(entity_id_t entity, handle_desc_t* out_handles, u32 max_handles) const
	{
		if (entity == NULL_ENTITY_ID || max_handles == 0)
			return 0;

		const world_t&						world	  = *_world;
		const component_system_transform_t& transform = world.get_component_table(type_id_t<component_system_transform_t>::value).get_as_const<component_system_transform_t>(entity);
		const vec3f_t						abs_scale = vec3f_t::abs(transform.abs_scale);
		const f32							max_scale = math::max(math::max(abs_scale.x, abs_scale.y), math::max(abs_scale.z, EDITOR_COMPONENT_HANDLE_MIN_SCALE));
		const f32							xz_scale  = math::max(math::max(abs_scale.x, abs_scale.z), EDITOR_COMPONENT_HANDLE_MIN_SCALE);
		u32									count	  = 0;

		auto push = [&](const handle_desc_t& desc) {
			if (count < max_handles)
				out_handles[count++] = desc;
		};

		const component_decal_renderer_t* decal = world.get_component_table<component_decal_renderer_t>().find_as_const<component_decal_renderer_t>(entity);

		if (decal != nullptr)
		{
			for (u8 axis = 0; axis < 3; ++axis)
			{
				const vec3f_t axis_dir	  = get_quat_axis(transform.abs_rot, axis);
				const f32	  scale_comp  = math::max(get_vec3_component(abs_scale, axis), EDITOR_COMPONENT_HANDLE_MIN_SCALE);
				const f32	  half_extent = math::max(get_vec3_component(decal->half_extents, axis), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					const vec3f_t dir = axis_dir * static_cast<f32>(sign);

					push({
						.position		= transform.abs_pos + dir * (half_extent * scale_comp),
						.drag_axis		= dir,
						.ref_origin		= transform.abs_pos,
						.component_type = type_id_t<component_decal_renderer_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::decal_half_extent), axis, sign),
						.value_scale	= scale_comp,
						.current_value	= half_extent,
						.axis_index		= axis,
						.sign			= sign,
						.kind			= handle_kind_e::decal_half_extent,
						.supports_alt	= true,
					});
				}
			}
		}

		const component_reflection_probe_t* probe = world.get_component_table(type_id_t<component_reflection_probe_t>::value).find_as_const<component_reflection_probe_t>(entity);

		if (probe != nullptr && !probe->is_global)
		{
			for (u8 axis = 0; axis < 3; ++axis)
			{
				const vec3f_t axis_dir	 = get_quat_axis(transform.abs_rot, axis);
				const f32	  scale_comp = math::max(get_vec3_component(abs_scale, axis), EDITOR_COMPONENT_HANDLE_MIN_SCALE);
				const f32	  extent	 = math::max(get_vec3_component(probe->extents, axis), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					const vec3f_t dir = axis_dir * static_cast<f32>(sign);

					push({
						.position		= transform.abs_pos + dir * (extent * scale_comp),
						.drag_axis		= dir,
						.ref_origin		= transform.abs_pos,
						.component_type = type_id_t<component_reflection_probe_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::reflection_probe_extent), axis, sign),
						.value_scale	= scale_comp,
						.current_value	= extent,
						.axis_index		= axis,
						.sign			= sign,
						.kind			= handle_kind_e::reflection_probe_extent,
						.supports_alt	= true,
					});
				}
			}
		}

		auto emit_physics_shape_handles = [&](sid_t				   comp_type,
											  physics_shape_type_e shape,
											  const vec3f_t&	   half_extent,
											  f32				   radius,
											  f32				   half_height,
											  const vec3f_t&	   shape_pos,
											  const quat_t&		   shape_rot,
											  const vec3f_t&	   shape_scale,
											  handle_kind_e		   box_kind,
											  handle_kind_e		   sphere_kind,
											  handle_kind_e		   capsule_rad_kind,
											  handle_kind_e		   capsule_hh_kind,
											  handle_kind_e		   cyl_rad_kind,
											  handle_kind_e		   cyl_hh_kind) {
			const vec3f_t abs_s = vec3f_t::abs(shape_scale);
			const f32	  max_s = math::max(math::max(abs_s.x, abs_s.y), math::max(abs_s.z, EDITOR_COMPONENT_HANDLE_MIN_SCALE));
			const f32	  xz_s	= math::max(math::max(abs_s.x, abs_s.z), EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			const f32	  y_s	= math::max(abs_s.y, EDITOR_COMPONENT_HANDLE_MIN_SCALE);

			switch (shape)
			{
			case physics_shape_type_e::box: {
				for (u8 axis = 0; axis < 3; ++axis)
				{
					const vec3f_t axis_dir	 = get_quat_axis(shape_rot, axis);
					const f32	  scale_comp = math::max(get_vec3_component(abs_s, axis), EDITOR_COMPONENT_HANDLE_MIN_SCALE);
					const f32	  val		 = math::max(get_vec3_component(half_extent, axis), EDITOR_COMPONENT_HANDLE_PHYSICS_MIN_BOX);

					for (i8 sign = -1; sign <= 1; sign += 2)
					{
						const vec3f_t dir = axis_dir * static_cast<f32>(sign);

						push({
							.position		= shape_pos + dir * math::max(val * scale_comp, EDITOR_COMPONENT_HANDLE_PHYSICS_MIN_BOX),
							.drag_axis		= dir,
							.ref_origin		= shape_pos,
							.component_type = comp_type,
							.id				= make_handle_id(static_cast<u8>(box_kind), axis, sign),
							.value_scale	= scale_comp,
							.current_value	= val,
							.axis_index		= axis,
							.sign			= sign,
							.kind			= box_kind,
							.supports_alt	= true,
							.is_collider	= true,
						});
					}
				}
				break;
			}
			case physics_shape_type_e::sphere: {
				const f32 val			= math::max(radius, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const f32 scaled_radius = val * max_s;
				const u8  axes[2]		= {0, 2};

				for (u8 axis : axes)
				{
					const vec3f_t axis_dir = get_quat_axis(shape_rot, axis);

					for (i8 sign = -1; sign <= 1; sign += 2)
					{
						const vec3f_t dir = axis_dir * static_cast<f32>(sign);

						push({
							.position		= shape_pos + dir * scaled_radius,
							.drag_axis		= dir,
							.ref_origin		= shape_pos,
							.component_type = comp_type,
							.id				= make_handle_id(static_cast<u8>(sphere_kind), axis, sign),
							.value_scale	= max_s,
							.current_value	= val,
							.axis_index		= axis,
							.sign			= sign,
							.kind			= sphere_kind,
							.is_collider	= true,
						});
					}
				}
				break;
			}
			case physics_shape_type_e::capsule:
			case physics_shape_type_e::cylinder: {
				const bool			is_capsule = shape == physics_shape_type_e::capsule;
				const handle_kind_e rad_kind   = is_capsule ? capsule_rad_kind : cyl_rad_kind;
				const handle_kind_e hh_kind	   = is_capsule ? capsule_hh_kind : cyl_hh_kind;
				const f32			rad_val	   = math::max(radius, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const f32			hh_val	   = math::max(half_height, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const f32			scaled_rad = rad_val * xz_s;
				const f32			scaled_hh  = hh_val * y_s;
				const f32			pole_dist  = is_capsule ? (scaled_hh + scaled_rad) : scaled_hh;
				const vec3f_t		up_dir	   = shape_rot.get_up();

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					const vec3f_t dir = up_dir * static_cast<f32>(sign);

					push({
						.position		= shape_pos + dir * pole_dist,
						.drag_axis		= dir,
						.ref_origin		= shape_pos,
						.component_type = comp_type,
						.id				= make_handle_id(static_cast<u8>(hh_kind), 1, sign),
						.value_scale	= y_s,
						.current_value	= hh_val,
						.axis_index		= 1,
						.sign			= sign,
						.kind			= hh_kind,
						.supports_alt	= true,
						.is_collider	= true,
					});
				}

				const u8 radial_axes[2] = {0, 2};

				for (u8 axis : radial_axes)
				{
					const vec3f_t axis_dir = get_quat_axis(shape_rot, axis);

					for (i8 sign = -1; sign <= 1; sign += 2)
					{
						const vec3f_t dir = axis_dir * static_cast<f32>(sign);

						push({
							.position		= shape_pos + dir * scaled_rad,
							.drag_axis		= dir,
							.ref_origin		= shape_pos,
							.component_type = comp_type,
							.id				= make_handle_id(static_cast<u8>(rad_kind), axis, sign),
							.value_scale	= xz_s,
							.current_value	= rad_val,
							.axis_index		= axis,
							.sign			= sign,
							.kind			= rad_kind,
							.is_collider	= true,
						});
					}
				}
				break;
			}
			default:
				break;
			}
		};

		const component_physical_t* physical = world.get_component_table(type_id_t<component_physical_t>::value).find_as_const<component_physical_t>(entity);

		if (physical != nullptr)
		{
			const quat_t  body_rot = transform.abs_rot * physical->local_rotation;
			const vec3f_t body_pos = transform.abs_pos + transform.abs_rot * (physical->local_position * transform.abs_scale);

			emit_physics_shape_handles(type_id_t<component_physical_t>::value,
									   physical->shape,
									   physical->half_extent,
									   physical->radius,
									   physical->half_height,
									   body_pos,
									   body_rot,
									   transform.abs_scale,
									   handle_kind_e::physical_box_extent,
									   handle_kind_e::physical_sphere_radius,
									   handle_kind_e::physical_capsule_radius,
									   handle_kind_e::physical_capsule_half_height,
									   handle_kind_e::physical_cylinder_radius,
									   handle_kind_e::physical_cylinder_half_height);
		}

		const component_compound_shape_t* compound = world.get_component_table(type_id_t<component_compound_shape_t>::value).find_as_const<component_compound_shape_t>(entity);

		if (compound != nullptr)
		{
			vec3f_t shape_pos	= vec3f_t::zero;
			quat_t	shape_rot	= quat_t::identity;
			vec3f_t shape_scale = vec3f_t::one;

			resolve_compound_shape_frame(world, entity, transform, *compound, shape_pos, shape_rot, shape_scale);

			emit_physics_shape_handles(type_id_t<component_compound_shape_t>::value,
									   compound->shape,
									   compound->half_extent,
									   compound->radius,
									   compound->half_height,
									   shape_pos,
									   shape_rot,
									   shape_scale,
									   handle_kind_e::compound_box_extent,
									   handle_kind_e::compound_sphere_radius,
									   handle_kind_e::compound_capsule_radius,
									   handle_kind_e::compound_capsule_half_height,
									   handle_kind_e::compound_cylinder_radius,
									   handle_kind_e::compound_cylinder_half_height);
		}

		const component_character_mover_t* mover = world.get_component_table(type_id_t<component_character_mover_t>::value).find_as_const<component_character_mover_t>(entity);

		if (mover != nullptr)
		{
			const vec3f_t shape_pos = transform.abs_pos + transform.abs_rot * mover->shape_offset;
			const f32	  rad		= math::max(mover->radius, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
			const f32	  hh		= math::max(mover->half_height, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
			const vec3f_t up_dir	= transform.abs_rot.get_up();

			for (i8 sign = -1; sign <= 1; sign += 2)
			{
				const vec3f_t dir = up_dir * static_cast<f32>(sign);

				push({
					.position		= shape_pos + dir * (hh + rad),
					.drag_axis		= dir,
					.ref_origin		= shape_pos,
					.component_type = type_id_t<component_character_mover_t>::value,
					.id				= make_handle_id(static_cast<u8>(handle_kind_e::character_mover_half_height), 1, sign),
					.value_scale	= 1.0f,
					.current_value	= hh,
					.axis_index		= 1,
					.sign			= sign,
					.kind			= handle_kind_e::character_mover_half_height,
					.supports_alt	= true,
					.is_collider	= true,
				});
			}

			const u8 radial_axes[2] = {0, 2};

			for (u8 axis : radial_axes)
			{
				const vec3f_t axis_dir = get_quat_axis(transform.abs_rot, axis);

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					const vec3f_t dir = axis_dir * static_cast<f32>(sign);

					push({
						.position		= shape_pos + dir * rad,
						.drag_axis		= dir,
						.ref_origin		= shape_pos,
						.component_type = type_id_t<component_character_mover_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::character_mover_radius), axis, sign),
						.value_scale	= 1.0f,
						.current_value	= rad,
						.axis_index		= axis,
						.sign			= sign,
						.kind			= handle_kind_e::character_mover_radius,
						.is_collider	= true,
					});
				}
			}
		}

		const component_light_t* light = world.get_component_table(type_id_t<component_light_t>::value).find_as_const<component_light_t>(entity);

		if (light != nullptr)
		{
			switch (light->type)
			{
			case light_type_e::point: {
				const f32 range		  = math::max(light->range, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const u8  cardinal[2] = {0, 2};

				for (u8 axis : cardinal)
				{
					const vec3f_t axis_dir = get_unit_axis(axis);

					for (i8 sign = -1; sign <= 1; sign += 2)
					{
						const vec3f_t dir = axis_dir * static_cast<f32>(sign);

						push({
							.position		= transform.abs_pos + dir * range,
							.drag_axis		= dir,
							.ref_origin		= transform.abs_pos,
							.component_type = type_id_t<component_light_t>::value,
							.id				= make_handle_id(static_cast<u8>(handle_kind_e::light_point_range), axis, sign),
							.value_scale	= 1.0f,
							.current_value	= range,
							.axis_index		= axis,
							.sign			= sign,
							.kind			= handle_kind_e::light_point_range,
						});
					}
				}
				break;
			}
			case light_type_e::spot: {
				const f32	  range		 = math::max(light->range, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const f32	  cone_deg	 = math::clamp(light->outer_cone_degrees, EDITOR_COMPONENT_HANDLE_MIN_CONE_DEG, EDITOR_COMPONENT_HANDLE_MAX_CONE_DEG);
				const vec3f_t forward	 = transform.abs_rot.get_forward();
				const vec3f_t right		 = transform.abs_rot.get_right();
				const vec3f_t tip		 = transform.abs_pos + forward * range;
				const f32	  rim_radius = range * math::tan(cone_deg * DEG_2_RAD);

				push({
					.position		= tip,
					.drag_axis		= forward,
					.ref_origin		= transform.abs_pos,
					.component_type = type_id_t<component_light_t>::value,
					.id				= make_handle_id(static_cast<u8>(handle_kind_e::light_spot_range), 2, 1),
					.value_scale	= 1.0f,
					.current_value	= range,
					.axis_index		= 2,
					.sign			= 1,
					.kind			= handle_kind_e::light_spot_range,
				});

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					const vec3f_t dir = right * static_cast<f32>(sign);

					push({
						.position		= tip + dir * rim_radius,
						.drag_axis		= dir,
						.ref_origin		= tip,
						.ref_axis		= forward,
						.component_type = type_id_t<component_light_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::light_spot_cone), 0, sign),
						.value_scale	= range,
						.current_value	= cone_deg,
						.axis_index		= 0,
						.sign			= sign,
						.kind			= handle_kind_e::light_spot_cone,
					});
				}
				break;
			}
			case light_type_e::area: {
				const vec3f_t right	 = transform.abs_rot.get_right();
				const vec3f_t up	 = transform.abs_rot.get_up();
				const f32	  size_x = math::max(light->area_size.x, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const f32	  size_y = math::max(light->area_size.y, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					const vec3f_t dir_x = right * static_cast<f32>(sign);
					const vec3f_t dir_y = up * static_cast<f32>(sign);

					push({
						.position		= transform.abs_pos + dir_x * (size_x * 0.5f),
						.drag_axis		= dir_x,
						.ref_origin		= transform.abs_pos,
						.component_type = type_id_t<component_light_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::light_area_size), 0, sign),
						.value_scale	= 0.5f,
						.current_value	= size_x,
						.axis_index		= 0,
						.sign			= sign,
						.kind			= handle_kind_e::light_area_size,
					});

					push({
						.position		= transform.abs_pos + dir_y * (size_y * 0.5f),
						.drag_axis		= dir_y,
						.ref_origin		= transform.abs_pos,
						.component_type = type_id_t<component_light_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::light_area_size), 1, sign),
						.value_scale	= 0.5f,
						.current_value	= size_y,
						.axis_index		= 1,
						.sign			= sign,
						.kind			= handle_kind_e::light_area_size,
					});
				}
				break;
			}
			default:
				break;
			}
		}

		const component_audio_source_t* audio = world.get_component_table(type_id_t<component_audio_source_t>::value).find_as_const<component_audio_source_t>(entity);

		if (audio != nullptr && audio->spatialized != 0)
		{
			const f32 min_dist = math::max(audio->min_distance, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
			const f32 max_dist = math::max(audio->max_distance, min_dist);

			for (i8 sign = -1; sign <= 1; sign += 2)
			{
				const vec3f_t dir_x = vec3f_t::right * static_cast<f32>(sign);
				const vec3f_t dir_z = vec3f_t::forward * static_cast<f32>(sign);

				push({
					.position		= transform.abs_pos + dir_x * min_dist,
					.drag_axis		= dir_x,
					.ref_origin		= transform.abs_pos,
					.component_type = type_id_t<component_audio_source_t>::value,
					.id				= make_handle_id(static_cast<u8>(handle_kind_e::audio_min_distance), 0, sign),
					.value_scale	= 1.0f,
					.current_value	= min_dist,
					.axis_index		= 0,
					.sign			= sign,
					.kind			= handle_kind_e::audio_min_distance,
				});

				push({
					.position		= transform.abs_pos + dir_z * max_dist,
					.drag_axis		= dir_z,
					.ref_origin		= transform.abs_pos,
					.component_type = type_id_t<component_audio_source_t>::value,
					.id				= make_handle_id(static_cast<u8>(handle_kind_e::audio_max_distance), 2, sign),
					.value_scale	= 1.0f,
					.current_value	= max_dist,
					.axis_index		= 2,
					.sign			= sign,
					.kind			= handle_kind_e::audio_max_distance,
				});
			}
		}

		const component_particle_emitter_t* emitter = world.get_component_table(type_id_t<component_particle_emitter_t>::value).find_as_const<component_particle_emitter_t>(entity);

		if (emitter != nullptr)
		{
			switch (emitter->shape)
			{
			case particle_spawn_shape_e::box: {
				for (u8 axis = 0; axis < 3; ++axis)
				{
					const vec3f_t axis_dir	 = get_quat_axis(transform.abs_rot, axis);
					const f32	  scale_comp = math::max(get_vec3_component(abs_scale, axis), EDITOR_COMPONENT_HANDLE_MIN_SCALE);
					const f32	  val		 = math::max(get_vec3_component(emitter->box_half_extents, axis), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

					for (i8 sign = -1; sign <= 1; sign += 2)
					{
						const vec3f_t dir = axis_dir * static_cast<f32>(sign);

						push({
							.position		= transform.abs_pos + dir * (val * scale_comp),
							.drag_axis		= dir,
							.ref_origin		= transform.abs_pos,
							.component_type = type_id_t<component_particle_emitter_t>::value,
							.id				= make_handle_id(static_cast<u8>(handle_kind_e::particle_box_extent), axis, sign),
							.value_scale	= scale_comp,
							.current_value	= val,
							.axis_index		= axis,
							.sign			= sign,
							.kind			= handle_kind_e::particle_box_extent,
							.supports_alt	= true,
						});
					}
				}
				break;
			}
			case particle_spawn_shape_e::sphere: {
				const f32 val			= math::max(emitter->shape_radius, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const f32 scaled_radius = val * max_scale;
				const u8  axes[2]		= {0, 2};

				for (u8 axis : axes)
				{
					const vec3f_t axis_dir = get_unit_axis(axis);

					for (i8 sign = -1; sign <= 1; sign += 2)
					{
						const vec3f_t dir = axis_dir * static_cast<f32>(sign);

						push({
							.position		= transform.abs_pos + dir * scaled_radius,
							.drag_axis		= dir,
							.ref_origin		= transform.abs_pos,
							.component_type = type_id_t<component_particle_emitter_t>::value,
							.id				= make_handle_id(static_cast<u8>(handle_kind_e::particle_sphere_radius), axis, sign),
							.value_scale	= max_scale,
							.current_value	= val,
							.axis_index		= axis,
							.sign			= sign,
							.kind			= handle_kind_e::particle_sphere_radius,
						});
					}
				}
				break;
			}
			case particle_spawn_shape_e::cone: {
				const f32	  scale_z	  = math::max(abs_scale.z, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
				const f32	  cone_len	  = math::max(emitter->cone_length, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
				const f32	  scaled_len  = cone_len * scale_z;
				const f32	  angle_deg	  = math::clamp(emitter->cone_angle_degrees, EDITOR_COMPONENT_HANDLE_MIN_CONE_DEG, EDITOR_COMPONENT_HANDLE_MAX_CONE_DEG);
				const f32	  angle_rad	  = angle_deg * DEG_2_RAD;
				const vec3f_t forward	  = transform.abs_rot.get_forward();
				const vec3f_t right		  = transform.abs_rot.get_right();
				const f32	  axial		  = math::cos(angle_rad) * scaled_len;
				const f32	  radial	  = math::sin(angle_rad) * scaled_len;
				const vec3f_t ring_center = transform.abs_pos + forward * axial;

				push({
					.position		= transform.abs_pos + forward * scaled_len,
					.drag_axis		= forward,
					.ref_origin		= transform.abs_pos,
					.component_type = type_id_t<component_particle_emitter_t>::value,
					.id				= make_handle_id(static_cast<u8>(handle_kind_e::particle_cone_length), 2, 1),
					.value_scale	= scale_z,
					.current_value	= cone_len,
					.axis_index		= 2,
					.sign			= 1,
					.kind			= handle_kind_e::particle_cone_length,
				});

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					const vec3f_t dir = right * static_cast<f32>(sign);

					push({
						.position		= ring_center + dir * radial,
						.drag_axis		= dir,
						.ref_origin		= ring_center,
						.ref_axis		= forward,
						.component_type = type_id_t<component_particle_emitter_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::particle_cone_angle), 0, sign),
						.value_scale	= math::max(axial, 0.01f),
						.current_value	= angle_deg,
						.axis_index		= 0,
						.sign			= sign,
						.kind			= handle_kind_e::particle_cone_angle,
					});
				}
				break;
			}
			default:
				break;
			}
		}

		const component_line_renderer_t* line = world.get_component_table(type_id_t<component_line_renderer_t>::value).find_as_const<component_line_renderer_t>(entity);

		if (line != nullptr)
		{
			const u32 point_count = static_cast<u32>(line->positions.size());

			for (u32 i = 0; i < point_count; ++i)
			{
				const vec3f_t world_pos = line->world_space ? line->positions[i] : (transform.abs_mat * line->positions[i]);

				push({
					.position		= world_pos,
					.drag_axis		= vec3f_t::up,
					.ref_origin		= transform.abs_pos,
					.component_type = type_id_t<component_line_renderer_t>::value,
					.id				= make_handle_id(static_cast<u8>(handle_kind_e::line_point), 0, 1, static_cast<u8>(i)),
					.value_scale	= xz_scale,
					.sub_index		= static_cast<u8>(i),
					.kind			= handle_kind_e::line_point,
					.drag_mode		= drag_mode_e::free_point,
				});
			}
		}

		const component_blockout_brush_t* brush = world.get_component_table(type_id_t<component_blockout_brush_t>::value).find_as_const<component_blockout_brush_t>(entity);

		if (brush != nullptr)
		{
			const vec3f_t right		= transform.abs_rot.get_right();
			const vec3f_t up		= transform.abs_rot.get_up();
			const vec3f_t forward	= transform.abs_rot.get_forward();
			const vec3f_t axes[3]	= {right, up, forward};
			const f32	  scales[3] = {math::max(abs_scale.x, EDITOR_COMPONENT_HANDLE_MIN_SCALE), math::max(abs_scale.y, EDITOR_COMPONENT_HANDLE_MIN_SCALE), math::max(abs_scale.z, EDITOR_COMPONENT_HANDLE_MIN_SCALE)};
			const f32	  sizes[3]	= {math::max(brush->size.x, 0.02f), math::max(brush->size.y, 0.02f), math::max(brush->size.z, 0.02f)};
			const f32	  hx		= sizes[0] * 0.5f;
			const f32	  hy		= sizes[1] * 0.5f;
			const f32	  hz		= sizes[2] * 0.5f;

			// 6-face pull handles (Y-only extrude handles for poly_extrude)
			for (u8 axis = 0; axis < 3; ++axis)
			{
				if (brush->shape == blockout_shape_e::poly_extrude && axis != 1)
					continue;

				for (i8 sign = -1; sign <= 1; sign += 2)
				{
					vec3f_t local_pos = vec3f_t::zero;

					if (axis == 0)
						local_pos.x = static_cast<f32>(sign) * hx;
					else if (axis == 1)
						local_pos.y = static_cast<f32>(sign) * hy;
					else
						local_pos.z = static_cast<f32>(sign) * hz;

					push({
						.position		= transform.abs_mat * local_pos,
						.drag_axis		= axes[axis] * static_cast<f32>(sign),
						.ref_origin		= transform.abs_pos,
						.component_type = type_id_t<component_blockout_brush_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::blockout_face_pull), axis, sign),
						.value_scale	= scales[axis],
						.current_value	= sizes[axis],
						.axis_index		= axis,
						.sign			= sign,
						.kind			= handle_kind_e::blockout_face_pull,
						.supports_alt	= true,
						.is_collider	= true,
					});
				}
			}

			if (brush->shape == blockout_shape_e::ramp)
			{
				const f32	  curve = math::clamp(brush->curve, -1.0f, 1.0f);
				const vec2f_t p0{hz, -hy};
				const vec2f_t p2{-hz, hy};
				const vec2f_t corner = curve < 0.0f ? vec2f_t{-hz, -hy} : vec2f_t{hz, hy};
				const vec2f_t p1	 = corner * (std::fabs(curve) * 0.92f);
				const vec2f_t mid	 = p0 * 0.25f + p1 * 0.5f + p2 * 0.25f;
				const vec3f_t local_mid{0.0f, mid.y, mid.x};
				const vec3f_t drag_dir = (up * hz + forward * (-hy)).normalized();

				push({
					.position		   = transform.abs_mat * local_mid,
					.drag_axis		   = drag_dir.is_zero() ? up : drag_dir,
					.ref_origin		   = transform.abs_pos,
					.component_type	   = type_id_t<component_blockout_brush_t>::value,
					.id				   = make_handle_id(static_cast<u8>(handle_kind_e::blockout_ramp_curve), 1, 1),
					.value_scale	   = math::max(math::sqrt(hy * hy + hz * hz) * 0.5f * scales[1], 0.1f),
					.current_value	   = curve,
					.axis_index		   = 1,
					.sign			   = 1,
					.kind			   = handle_kind_e::blockout_ramp_curve,
					.is_accent_magenta = true,
				});
			}
			else if (brush->shape == blockout_shape_e::stairs)
			{
				push({
					.position		   = transform.abs_mat * vec3f_t{hx + 0.15f, 0.0f, 0.0f},
					.drag_axis		   = up,
					.ref_origin		   = transform.abs_pos,
					.component_type	   = type_id_t<component_blockout_brush_t>::value,
					.id				   = make_handle_id(static_cast<u8>(handle_kind_e::blockout_stair_steps), 1, 1),
					.value_scale	   = scales[1],
					.current_value	   = static_cast<f32>(brush->step_count),
					.axis_index		   = 1,
					.sign			   = 1,
					.kind			   = handle_kind_e::blockout_stair_steps,
					.is_accent_magenta = true,
				});
			}
			else if (brush->shape == blockout_shape_e::cylinder)
			{
				const f32 inner_r = math::clamp(brush->inner_radius, 0.0f, math::min(hx, hz) * 0.94f);

				push({
					.position		   = transform.abs_mat * vec3f_t{inner_r, hy, 0.0f},
					.drag_axis		   = right,
					.ref_origin		   = transform.abs_pos,
					.component_type	   = type_id_t<component_blockout_brush_t>::value,
					.id				   = make_handle_id(static_cast<u8>(handle_kind_e::blockout_cylinder_inner_radius), 0, 1),
					.value_scale	   = scales[0],
					.current_value	   = inner_r,
					.axis_index		   = 0,
					.sign			   = 1,
					.kind			   = handle_kind_e::blockout_cylinder_inner_radius,
					.is_accent_magenta = true,
				});

				push({
					.position		   = transform.abs_mat * vec3f_t{0.0f, 0.0f, hz},
					.drag_axis		   = forward * -1.0f,
					.ref_origin		   = transform.abs_pos,
					.component_type	   = type_id_t<component_blockout_brush_t>::value,
					.id				   = make_handle_id(static_cast<u8>(handle_kind_e::blockout_cylinder_bowl_curve), 2, 1),
					.value_scale	   = math::max(hz * scales[2], 0.1f),
					.current_value	   = brush->bowl_curve,
					.axis_index		   = 2,
					.sign			   = 1,
					.kind			   = handle_kind_e::blockout_cylinder_bowl_curve,
					.is_accent_magenta = true,
				});
			}
			else if (brush->shape == blockout_shape_e::arch)
			{
				const f32 spring_y = -hy + (hy * 2.0f) * math::clamp(brush->arch_height, 0.1f, 0.9f);

				push({
					.position		   = transform.abs_mat * vec3f_t{0.0f, spring_y, hz},
					.drag_axis		   = up,
					.ref_origin		   = transform.abs_pos,
					.component_type	   = type_id_t<component_blockout_brush_t>::value,
					.id				   = make_handle_id(static_cast<u8>(handle_kind_e::blockout_arch_height), 1, 1),
					.value_scale	   = math::max(sizes[1] * scales[1], 0.05f),
					.current_value	   = brush->arch_height,
					.axis_index		   = 1,
					.sign			   = 1,
					.kind			   = handle_kind_e::blockout_arch_height,
					.is_accent_magenta = true,
				});
			}
			else if (brush->shape == blockout_shape_e::poly_extrude)
			{
				const u32 pt_count = static_cast<u32>(brush->poly_points.size());

				for (u32 i = 0; i < pt_count; ++i)
				{
					const blockout_poly_point_t& p_curr	   = brush->poly_points[i];
					const vec3f_t				 world_pos = transform.abs_mat * vec3f_t{p_curr.position.x, -hy, p_curr.position.y};

					push({
						.position		= world_pos,
						.drag_axis		= up,
						.ref_origin		= transform.abs_pos,
						.component_type = type_id_t<component_blockout_brush_t>::value,
						.id				= make_handle_id(static_cast<u8>(handle_kind_e::blockout_poly_point), 0, 1, static_cast<u8>(i)),
						.value_scale	= xz_scale,
						.sub_index		= static_cast<u8>(i),
						.kind			= handle_kind_e::blockout_poly_point,
						.drag_mode		= drag_mode_e::free_point,
						.is_collider	= true,
					});

					if (pt_count >= 3)
					{
						const blockout_poly_point_t& p_prev	  = brush->poly_points[(i + pt_count - 1) % pt_count];
						const blockout_poly_point_t& p_next	  = brush->poly_points[(i + 1) % pt_count];
						const vec2f_t				 d_prev	  = (p_prev.position - p_curr.position).normalized();
						const vec2f_t				 d_next	  = (p_next.position - p_curr.position).normalized();
						const vec2f_t				 bisector = (d_prev + d_next).normalized();

						if (!bisector.is_zero())
						{
							const f32	  offset   = 0.22f + p_curr.fillet_radius * 0.5f;
							const vec2f_t f_pos_2d = p_curr.position + bisector * offset;
							const vec3f_t f_world  = transform.abs_mat * vec3f_t{f_pos_2d.x, -hy, f_pos_2d.y};
							const vec3f_t f_dir_w  = (transform.abs_mat * vec3f_t{bisector.x, 0.0f, bisector.y} - transform.abs_mat.get_translation()).normalized();

							push({
								.position		   = f_world,
								.drag_axis		   = f_dir_w.is_zero() ? right : f_dir_w,
								.ref_origin		   = world_pos,
								.component_type	   = type_id_t<component_blockout_brush_t>::value,
								.id				   = make_handle_id(static_cast<u8>(handle_kind_e::blockout_poly_fillet), 0, 1, static_cast<u8>(i)),
								.value_scale	   = xz_scale,
								.current_value	   = p_curr.fillet_radius,
								.sub_index		   = static_cast<u8>(i),
								.kind			   = handle_kind_e::blockout_poly_fillet,
								.is_accent_magenta = true,
							});
						}
					}
				}
			}
		}

		return count;
	}

	bool editor_world_component_handles_t::find_handle_by_id(entity_id_t entity, u32 id, handle_desc_t& out_handle) const
	{
		handle_desc_t handles[MAX_HANDLES] = {};
		const u32	  count				   = collect_handles(entity, handles, MAX_HANDLES);

		for (u32 i = 0; i < count; ++i)
		{
			if (handles[i].id == id)
			{
				out_handle = handles[i];
				return true;
			}
		}

		return false;
	}

	void editor_world_component_handles_t::update_hover(const world_renderer_view_t& view, vec2u16_t resolution, vec2f_t relative_position)
	{
		if (_action_active)
			return;

		_hovered_id = INVALID_HANDLE_ID;

		if (resolution.x == 0 || resolution.y == 0)
			return;

		const entity_id_t entity = resolve_target_entity();

		if (entity == NULL_ENTITY_ID)
			return;

		handle_desc_t handles[MAX_HANDLES] = {};
		const u32	  count				   = collect_handles(entity, handles, MAX_HANDLES);

		if (count == 0)
			return;

		const vec2f_t mouse_px = {
			relative_position.x * static_cast<f32>(resolution.x),
			relative_position.y * static_cast<f32>(resolution.y),
		};

		const f32 hit_radius_sqr = EDITOR_COMPONENT_HANDLE_HIT_RADIUS_PX * EDITOR_COMPONENT_HANDLE_HIT_RADIUS_PX;
		f32		  best_dist_sqr	 = hit_radius_sqr;
		f32		  best_clip_w	 = 1.0e9f;

		for (u32 i = 0; i < count; ++i)
		{
			const vec4f_t clip = view.view_proj * vec4f_t(handles[i].position.x, handles[i].position.y, handles[i].position.z, 1.0f);

			if (clip.w <= MATH_EPS)
				continue;

			vec2f_t screen_rel = vec2f_t::zero;

			if (!world_screen_t::world_position_to_relative_position(view.view_proj, handles[i].position, screen_rel))
				continue;

			const vec2f_t handle_px = {
				screen_rel.x * static_cast<f32>(resolution.x),
				screen_rel.y * static_cast<f32>(resolution.y),
			};

			const f32 dist_sqr = (mouse_px - handle_px).magnitude_sqr();

			if (dist_sqr < best_dist_sqr || (math::abs(dist_sqr - best_dist_sqr) < 1.0f && clip.w < best_clip_w))
			{
				best_dist_sqr = dist_sqr;
				best_clip_w	  = clip.w;
				_hovered_id	  = handles[i].id;
			}
		}
	}

	void editor_world_component_handles_t::clear_hover()
	{
		if (!_action_active)
			_hovered_id = INVALID_HANDLE_ID;
	}

	bool editor_world_component_handles_t::begin_action(const world_renderer_view_t& view, vec2u16_t resolution, vec2f_t relative_position)
	{
		SFG_ASSERT(!_action_active);

		update_hover(view, resolution, relative_position);

		if (_hovered_id == INVALID_HANDLE_ID)
			return false;

		const entity_id_t entity = resolve_target_entity();

		if (entity == NULL_ENTITY_ID)
			return false;

		handle_desc_t handle = {};

		if (!find_handle_by_id(entity, _hovered_id, handle))
			return false;

		ecs_component_table_t* comp_table = _world->find_component_table(handle.component_type);

		if (comp_table == nullptr || !comp_table->has(entity))
			return false;

		void* comp_ptr = comp_table->get(entity);

		if (comp_ptr == nullptr)
			return false;

		ostream_t initial_comp_stream = {};

		if (!reflection_registry_t::get().type_to_stream(handle.component_type, comp_ptr, nullptr, initial_comp_stream))
		{
			SFG_ERR("failed to serialize initial component state for component handle on entity {0}", entity);
			return false;
		}

		const bool needs_transform_backup = handle.kind == handle_kind_e::decal_half_extent || handle.kind == handle_kind_e::reflection_probe_extent || handle.kind == handle_kind_e::particle_box_extent || handle.kind == handle_kind_e::blockout_face_pull;
		ostream_t  initial_xform_stream	  = {};

		if (needs_transform_backup)
		{
			component_transform_t initial_xform = {
				.pos   = _world->get_entity_pos_local(entity),
				.rot   = _world->get_entity_rot_local(entity),
				.scale = _world->get_entity_scale_local(entity),
			};

			if (!reflection_registry_t::get().type_to_stream(type_id_t<component_transform_t>::value, &initial_xform, nullptr, initial_xform_stream))
			{
				SFG_ERR("failed to serialize initial transform state for component handle on entity {0}", entity);
				return false;
			}
		}

		world_ray_t ray = {};

		if (!world_screen_t::relative_position_to_world_ray(view.inv_view_proj, relative_position, ray))
			return false;

		_initial_component_stream = std::move(initial_comp_stream);
		_initial_transform_stream = std::move(initial_xform_stream);
		_has_initial_transform	  = needs_transform_backup;
		_transform_modified		  = false;
		_active_handle			  = handle;
		_active_component_type	  = handle.component_type;
		_active_entity			  = entity;
		_active_selection_gen	  = _context->get_selection_generation();
		_initial_handle_position  = handle.position;
		_initial_entity_local_pos = _world->get_entity_pos_local(entity);
		_initial_local_offset	  = vec3f_t::zero;
		_initial_line_world_pos	  = handle.position;
		_initial_value			  = handle.current_value;
		_initial_secondary_value  = 0.0f;
		_active_readout_pos		  = handle.position;
		_active_readout[0]		  = '\0';

		if (handle.kind == handle_kind_e::physical_box_extent || handle.kind == handle_kind_e::physical_capsule_half_height || handle.kind == handle_kind_e::physical_cylinder_half_height)
		{
			const component_physical_t& phys = *static_cast<const component_physical_t*>(comp_ptr);
			_initial_local_offset			 = phys.local_position;
		}
		else if (handle.kind == handle_kind_e::compound_box_extent || handle.kind == handle_kind_e::compound_capsule_half_height || handle.kind == handle_kind_e::compound_cylinder_half_height)
		{
			const component_compound_shape_t& comp = *static_cast<const component_compound_shape_t*>(comp_ptr);
			_initial_local_offset				   = comp.local_position;
		}
		else if (handle.kind == handle_kind_e::character_mover_half_height)
		{
			const component_character_mover_t& mover = *static_cast<const component_character_mover_t*>(comp_ptr);
			_initial_local_offset					 = mover.shape_offset;
		}
		else if (handle.kind == handle_kind_e::light_spot_cone)
		{
			const component_light_t& light = *static_cast<const component_light_t*>(comp_ptr);
			_initial_secondary_value	   = light.inner_cone_degrees;
		}
		else if (handle.kind == handle_kind_e::audio_min_distance)
		{
			const component_audio_source_t& audio = *static_cast<const component_audio_source_t*>(comp_ptr);
			_initial_secondary_value			  = audio.max_distance;
		}
		else if (handle.kind == handle_kind_e::audio_max_distance)
		{
			const component_audio_source_t& audio = *static_cast<const component_audio_source_t*>(comp_ptr);
			_initial_secondary_value			  = audio.min_distance;
		}

		const vec3f_t cam_forward = vec3f_t(-view.inv_view[8], -view.inv_view[9], -view.inv_view[10]).normalized();
		_initial_plane_normal	  = handle.kind == handle_kind_e::blockout_poly_point ? handle.drag_axis : cam_forward;
		_plane_valid			  = calculate_plane_point(ray, _initial_handle_position, _initial_plane_normal, _initial_plane_point);
		_axis_valid				  = calculate_axis_parameter(ray, _initial_handle_position, handle.drag_axis, _initial_axis_param);
		_action_active			  = true;

		return true;
	}

	void editor_world_component_handles_t::update_action(const world_renderer_view_t& view, vec2u16_t resolution, vec2f_t relative_position)
	{
		if (!_action_active)
			return;

		if (resolution.x == 0 || resolution.y == 0 || _active_entity == NULL_ENTITY_ID || !_world->is_alive(_active_entity) || _context->get_selection_generation() != _active_selection_gen)
		{
			cancel_action();
			return;
		}

		ecs_component_table_t* comp_table = _world->find_component_table(_active_component_type);

		if (comp_table == nullptr || !comp_table->has(_active_entity))
		{
			cancel_action();
			return;
		}

		world_ray_t ray = {};

		if (!world_screen_t::relative_position_to_world_ray(view.inv_view_proj, relative_position, ray))
			return;

		const editor_world_view_settings_t& settings	 = editor_settings_t::get().configurable.world_view_settings;
		const bool							snapping	 = is_snapping_active(*_context);
		const f32							snap_linear	 = snapping ? settings.snap_translate : 0.0f;
		const f32							snap_angle	 = snapping ? settings.snap_rotate : 0.0f;
		const bool							alt_pressed	 = process_t::is_key_down(input_code_e::key_lalt) || process_t::is_key_down(input_code_e::key_ralt);
		const bool							shift_active = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

		if (_active_handle.drag_mode == drag_mode_e::free_point && _active_handle.kind == handle_kind_e::line_point)
		{
			component_line_renderer_t& line = comp_table->get_as<component_line_renderer_t>(_active_entity);

			if (_active_handle.sub_index >= line.positions.size())
				return;

			vec3f_t new_world_pos = _initial_line_world_pos;

			if (shift_active)
			{
				f32 current_param = 0.0f;

				if (calculate_axis_parameter(ray, _initial_line_world_pos, vec3f_t::up, current_param))
				{
					new_world_pos = _initial_line_world_pos + vec3f_t::up * current_param;

					if (snap_linear > MATH_EPS)
						new_world_pos.y = snap_scalar(new_world_pos.y, snap_linear);
				}
			}
			else if (_plane_valid)
			{
				vec3f_t current_plane_pt = vec3f_t::zero;

				if (calculate_plane_point(ray, _initial_handle_position, _initial_plane_normal, current_plane_pt))
				{
					new_world_pos = _initial_line_world_pos + (current_plane_pt - _initial_plane_point);

					if (snap_linear > MATH_EPS)
					{
						new_world_pos.x = snap_scalar(new_world_pos.x, snap_linear);
						new_world_pos.y = snap_scalar(new_world_pos.y, snap_linear);
						new_world_pos.z = snap_scalar(new_world_pos.z, snap_linear);
					}
				}
			}

			if (line.world_space)
				line.positions[_active_handle.sub_index] = new_world_pos;
			else
			{
				const mat4x3_t inv_abs					 = _world->calculate_entity_abs_matrix(_active_entity).inverse();
				line.positions[_active_handle.sub_index] = inv_abs * new_world_pos;
			}

			_active_readout_pos = new_world_pos;
			format_vec3_readout(_active_readout, sizeof(_active_readout), _active_handle.sub_index, line.positions[_active_handle.sub_index]);
			return;
		}

		if (_active_handle.drag_mode == drag_mode_e::free_point && _active_handle.kind == handle_kind_e::blockout_poly_point)
		{
			component_blockout_brush_t& brush = comp_table->get_as<component_blockout_brush_t>(_active_entity);

			if (_active_handle.sub_index >= brush.poly_points.size() || !_plane_valid)
				return;

			vec3f_t current_plane_pt = vec3f_t::zero;

			if (!calculate_plane_point(ray, _initial_handle_position, _initial_plane_normal, current_plane_pt))
				return;

			vec3f_t new_world_pos = _initial_line_world_pos + (current_plane_pt - _initial_plane_point);

			if (snap_linear > MATH_EPS)
			{
				new_world_pos.x = snap_scalar(new_world_pos.x, snap_linear);
				new_world_pos.z = snap_scalar(new_world_pos.z, snap_linear);
			}

			const mat4x3_t inv_abs								 = _world->calculate_entity_abs_matrix(_active_entity).inverse();
			const vec3f_t  local_p								 = inv_abs * new_world_pos;
			brush.poly_points[_active_handle.sub_index].position = {local_p.x, local_p.z};

			_active_readout_pos = new_world_pos;
			char* cur			= _active_readout;
			char* end			= _active_readout + sizeof(_active_readout);
			char_util::append(cur, end, "Pt ");
			char_util::append_u64(cur, end, _active_handle.sub_index);
			char_util::append(cur, end, ": (");
			char_util::append_double(cur, end, local_p.x, 2);
			char_util::append(cur, end, ", ");
			char_util::append_double(cur, end, local_p.z, 2);
			char_util::append(cur, end, ")");
			return;
		}

		if (!_axis_valid)
			return;

		f32 current_param = 0.0f;

		if (!calculate_axis_parameter(ray, _initial_handle_position, _active_handle.drag_axis, current_param))
			return;

		const f32	world_delta	  = current_param - _initial_axis_param;
		const u8	axis_idx	  = _active_handle.axis_index;
		const f32	sign_f		  = static_cast<f32>(_active_handle.sign);
		const char* axis_names[3] = {"X", "Y", "Z"};

		auto apply_entity_face_shift = [&](f32 extent_delta_local) {
			const f32	   world_shift_len = extent_delta_local * _active_handle.value_scale;
			const vec3f_t  world_shift	   = _active_handle.drag_axis * world_shift_len;
			const mat4x3_t parent_inv	   = _world->calculate_entity_parent_abs_matrix(_active_entity).inverse();
			const vec3f_t  local_shift	   = (parent_inv * world_shift) - parent_inv.get_translation();

			_world->set_entity_pos_local(_active_entity, _initial_entity_local_pos + local_shift);
			_world->mark_entity_teleported(_active_entity);
			_world->update_world_transforms();
			_transform_modified = true;
		};

		auto reset_entity_face_shift = [&]() {
			if (_has_initial_transform && _transform_modified)
			{
				_world->set_entity_pos_local(_active_entity, _initial_entity_local_pos);
				_world->mark_entity_teleported(_active_entity);
				_world->update_world_transforms();
				_transform_modified = false;
			}
		};

		switch (_active_handle.kind)
		{
		case handle_kind_e::decal_half_extent: {
			component_decal_renderer_t& decal = comp_table->get_as<component_decal_renderer_t>(_active_entity);
			const f32					scale = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			const f32					delta = (alt_pressed ? world_delta * 0.5f : world_delta) / scale;
			f32							val	  = math::max(_initial_value + delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			set_vec3_component(decal.half_extents, axis_idx, val);

			if (alt_pressed)
				apply_entity_face_shift(val - _initial_value);
			else
				reset_entity_face_shift();

			char  label[32] = {};
			char* cur		= label;
			char* end		= label + sizeof(label);
			char_util::append(cur, end, "Half Extent ");
			char_util::append(cur, end, axis_names[axis_idx]);
			format_scalar_readout(_active_readout, sizeof(_active_readout), label, val);
			break;
		}
		case handle_kind_e::reflection_probe_extent: {
			component_reflection_probe_t& probe = comp_table->get_as<component_reflection_probe_t>(_active_entity);
			const f32					  scale = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			const f32					  delta = (alt_pressed ? world_delta * 0.5f : world_delta) / scale;
			f32							  val	= math::max(_initial_value + delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			set_vec3_component(probe.extents, axis_idx, val);

			if (alt_pressed)
				apply_entity_face_shift(val - _initial_value);
			else
				reset_entity_face_shift();

			char  label[32] = {};
			char* cur		= label;
			char* end		= label + sizeof(label);
			char_util::append(cur, end, "Probe Extent ");
			char_util::append(cur, end, axis_names[axis_idx]);
			format_scalar_readout(_active_readout, sizeof(_active_readout), label, val);
			break;
		}
		case handle_kind_e::particle_box_extent: {
			component_particle_emitter_t& emitter = comp_table->get_as<component_particle_emitter_t>(_active_entity);
			const f32					  scale	  = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			const f32					  delta	  = (alt_pressed ? world_delta * 0.5f : world_delta) / scale;
			f32							  val	  = math::max(_initial_value + delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			set_vec3_component(emitter.box_half_extents, axis_idx, val);

			if (alt_pressed)
				apply_entity_face_shift(val - _initial_value);
			else
				reset_entity_face_shift();

			char  label[32] = {};
			char* cur		= label;
			char* end		= label + sizeof(label);
			char_util::append(cur, end, "Spawn Box ");
			char_util::append(cur, end, axis_names[axis_idx]);
			format_scalar_readout(_active_readout, sizeof(_active_readout), label, val);
			break;
		}
		case handle_kind_e::physical_box_extent:
		case handle_kind_e::compound_box_extent: {
			const bool is_phys = _active_handle.kind == handle_kind_e::physical_box_extent;
			const f32  scale   = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			const f32  delta   = (alt_pressed ? world_delta * 0.5f : world_delta) / scale;
			f32		   val	   = math::max(_initial_value + delta, EDITOR_COMPONENT_HANDLE_PHYSICS_MIN_BOX);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_PHYSICS_MIN_BOX);

			if (is_phys)
			{
				component_physical_t& phys = comp_table->get_as<component_physical_t>(_active_entity);
				set_vec3_component(phys.half_extent, axis_idx, val);

				if (alt_pressed)
				{
					const vec3f_t local_shift = phys.local_rotation * (get_unit_axis(axis_idx) * (sign_f * (val - _initial_value)));
					phys.local_position		  = _initial_local_offset + local_shift;
				}
				else
					phys.local_position = _initial_local_offset;
			}
			else
			{
				component_compound_shape_t& comp = comp_table->get_as<component_compound_shape_t>(_active_entity);
				set_vec3_component(comp.half_extent, axis_idx, val);

				if (alt_pressed)
				{
					const vec3f_t local_shift = comp.local_rotation * (get_unit_axis(axis_idx) * (sign_f * (val - _initial_value)));
					comp.local_position		  = _initial_local_offset + local_shift;
				}
				else
					comp.local_position = _initial_local_offset;
			}

			char  label[32] = {};
			char* cur		= label;
			char* end		= label + sizeof(label);
			char_util::append(cur, end, "Collider ");
			char_util::append(cur, end, axis_names[axis_idx]);
			format_scalar_readout(_active_readout, sizeof(_active_readout), label, val);
			break;
		}
		case handle_kind_e::physical_sphere_radius:
		case handle_kind_e::physical_capsule_radius:
		case handle_kind_e::physical_cylinder_radius:
		case handle_kind_e::compound_sphere_radius:
		case handle_kind_e::compound_capsule_radius:
		case handle_kind_e::compound_cylinder_radius: {
			const bool is_phys = _active_handle.kind == handle_kind_e::physical_sphere_radius || _active_handle.kind == handle_kind_e::physical_capsule_radius || _active_handle.kind == handle_kind_e::physical_cylinder_radius;
			const f32  scale   = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			f32		   val	   = math::max(_initial_value + world_delta / scale, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (is_phys)
				comp_table->get_as<component_physical_t>(_active_entity).radius = val;
			else
				comp_table->get_as<component_compound_shape_t>(_active_entity).radius = val;

			format_scalar_readout(_active_readout, sizeof(_active_readout), "Radius", val);
			break;
		}
		case handle_kind_e::physical_capsule_half_height:
		case handle_kind_e::physical_cylinder_half_height:
		case handle_kind_e::compound_capsule_half_height:
		case handle_kind_e::compound_cylinder_half_height: {
			const bool is_phys = _active_handle.kind == handle_kind_e::physical_capsule_half_height || _active_handle.kind == handle_kind_e::physical_cylinder_half_height;
			const f32  scale   = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			const f32  delta   = (alt_pressed ? world_delta * 0.5f : world_delta) / scale;
			f32		   val	   = math::max(_initial_value + delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (is_phys)
			{
				component_physical_t& phys = comp_table->get_as<component_physical_t>(_active_entity);
				phys.half_height		   = val;

				if (alt_pressed)
					phys.local_position = _initial_local_offset + phys.local_rotation * (vec3f_t::up * (sign_f * (val - _initial_value)));
				else
					phys.local_position = _initial_local_offset;
			}
			else
			{
				component_compound_shape_t& comp = comp_table->get_as<component_compound_shape_t>(_active_entity);
				comp.half_height				 = val;

				if (alt_pressed)
					comp.local_position = _initial_local_offset + comp.local_rotation * (vec3f_t::up * (sign_f * (val - _initial_value)));
				else
					comp.local_position = _initial_local_offset;
			}

			format_scalar_readout(_active_readout, sizeof(_active_readout), "Half Height", val);
			break;
		}
		case handle_kind_e::character_mover_radius: {
			component_character_mover_t& mover = comp_table->get_as<component_character_mover_t>(_active_entity);
			f32							 val   = math::max(_initial_value + world_delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			mover.radius = val;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Mover Radius", val);
			break;
		}
		case handle_kind_e::character_mover_half_height: {
			component_character_mover_t& mover = comp_table->get_as<component_character_mover_t>(_active_entity);
			const f32					 delta = alt_pressed ? world_delta * 0.5f : world_delta;
			f32							 val   = math::max(_initial_value + delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			mover.half_height = val;

			if (alt_pressed)
				mover.shape_offset = _initial_local_offset + vec3f_t::up * (sign_f * (val - _initial_value));
			else
				mover.shape_offset = _initial_local_offset;

			format_scalar_readout(_active_readout, sizeof(_active_readout), "Mover Half Height", val);
			break;
		}
		case handle_kind_e::light_point_range:
		case handle_kind_e::light_spot_range: {
			component_light_t& light = comp_table->get_as<component_light_t>(_active_entity);
			f32				   val	 = math::max(_initial_value + world_delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			light.range = val;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Light Range", val);
			break;
		}
		case handle_kind_e::light_spot_cone: {
			component_light_t& light	   = comp_table->get_as<component_light_t>(_active_entity);
			const f32		   range	   = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);
			const f32		   initial_rad = range * math::tan(_initial_value * DEG_2_RAD);
			const f32		   new_radial  = math::max(initial_rad + world_delta, 0.01f);
			f32				   angle_deg   = math::clamp(std::atan2(new_radial, range) * RAD_2_DEG, EDITOR_COMPONENT_HANDLE_MIN_CONE_DEG, EDITOR_COMPONENT_HANDLE_MAX_CONE_DEG);

			if (snap_angle > MATH_EPS)
				angle_deg = math::clamp(snap_scalar(angle_deg, snap_angle), EDITOR_COMPONENT_HANDLE_MIN_CONE_DEG, EDITOR_COMPONENT_HANDLE_MAX_CONE_DEG);

			light.outer_cone_degrees = angle_deg;
			light.inner_cone_degrees = math::min(_initial_secondary_value, angle_deg);
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Outer Cone", angle_deg, " deg");
			break;
		}
		case handle_kind_e::light_area_size: {
			component_light_t& light = comp_table->get_as<component_light_t>(_active_entity);
			f32				   val	 = math::max(_initial_value + world_delta * 2.0f, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (axis_idx == 0)
			{
				light.area_size.x = val;
				format_scalar_readout(_active_readout, sizeof(_active_readout), "Area Width", val);
			}
			else
			{
				light.area_size.y = val;
				format_scalar_readout(_active_readout, sizeof(_active_readout), "Area Height", val);
			}
			break;
		}
		case handle_kind_e::audio_min_distance: {
			component_audio_source_t& audio = comp_table->get_as<component_audio_source_t>(_active_entity);
			f32						  val	= math::max(_initial_value + world_delta, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			audio.min_distance = val;
			audio.max_distance = math::max(_initial_secondary_value, val);
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Min Distance", val);
			break;
		}
		case handle_kind_e::audio_max_distance: {
			component_audio_source_t& audio = comp_table->get_as<component_audio_source_t>(_active_entity);
			f32						  val	= math::max(_initial_value + world_delta, _initial_secondary_value);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), _initial_secondary_value);

			audio.max_distance = val;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Max Distance", val);
			break;
		}
		case handle_kind_e::particle_sphere_radius: {
			component_particle_emitter_t& emitter = comp_table->get_as<component_particle_emitter_t>(_active_entity);
			const f32					  scale	  = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			f32							  val	  = math::max(_initial_value + world_delta / scale, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			emitter.shape_radius = val;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Spawn Radius", val);
			break;
		}
		case handle_kind_e::particle_cone_length: {
			component_particle_emitter_t& emitter = comp_table->get_as<component_particle_emitter_t>(_active_entity);
			const f32					  scale	  = math::max(_active_handle.value_scale, EDITOR_COMPONENT_HANDLE_MIN_SCALE);
			f32							  val	  = math::max(_initial_value + world_delta / scale, EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			if (snap_linear > MATH_EPS)
				val = math::max(snap_scalar(val, snap_linear), EDITOR_COMPONENT_HANDLE_MIN_EXTENT);

			emitter.cone_length = val;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Cone Length", val);
			break;
		}
		case handle_kind_e::particle_cone_angle: {
			component_particle_emitter_t& emitter	  = comp_table->get_as<component_particle_emitter_t>(_active_entity);
			const f32					  axial		  = math::max(_active_handle.value_scale, 0.01f);
			const f32					  initial_rad = axial * math::tan(_initial_value * DEG_2_RAD);
			const f32					  new_radial  = math::max(initial_rad + world_delta, 0.01f);
			f32							  angle_deg	  = math::clamp(std::atan2(new_radial, axial) * RAD_2_DEG, EDITOR_COMPONENT_HANDLE_MIN_CONE_DEG, EDITOR_COMPONENT_HANDLE_MAX_CONE_DEG);

			if (snap_angle > MATH_EPS)
				angle_deg = math::clamp(snap_scalar(angle_deg, snap_angle), EDITOR_COMPONENT_HANDLE_MIN_CONE_DEG, EDITOR_COMPONENT_HANDLE_MAX_CONE_DEG);

			emitter.cone_angle_degrees = angle_deg;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Cone Angle", angle_deg, " deg");
			break;
		}
		case handle_kind_e::blockout_face_pull: {
			component_blockout_brush_t& brush		= comp_table->get_as<component_blockout_brush_t>(_active_entity);
			const f32					local_delta = world_delta / _active_handle.value_scale;
			f32							new_size	= 0.0f;

			if (alt_pressed)
			{
				new_size = math::max(_initial_value + local_delta * 2.0f, 0.05f);

				if (snap_linear > MATH_EPS)
					new_size = math::max(snap_scalar(new_size, snap_linear), 0.05f);

				reset_entity_face_shift();
			}
			else
			{
				new_size = math::max(_initial_value + local_delta, 0.05f);

				if (snap_linear > MATH_EPS)
					new_size = math::max(snap_scalar(new_size, snap_linear), 0.05f);

				apply_entity_face_shift((new_size - _initial_value) * 0.5f);
			}

			if (axis_idx == 0)
				brush.size.x = new_size;
			else if (axis_idx == 1)
				brush.size.y = new_size;
			else
				brush.size.z = new_size;

			if (brush.shape == blockout_shape_e::poly_extrude && axis_idx == 1)
				format_scalar_readout(_active_readout, sizeof(_active_readout), "Extrude H", new_size, "m");
			else
			{
				char  prefix[24] = {};
				char* cur		 = prefix;
				char* end		 = prefix + sizeof(prefix);
				char_util::append(cur, end, "Size ");
				char_util::append(cur, end, axis_names[axis_idx]);
				format_scalar_readout(_active_readout, sizeof(_active_readout), prefix, new_size, "m");
			}
			break;
		}
		case handle_kind_e::blockout_ramp_curve: {
			component_blockout_brush_t& brush = comp_table->get_as<component_blockout_brush_t>(_active_entity);
			f32							curve = math::clamp(_initial_value + (world_delta / _active_handle.value_scale), -1.0f, 1.0f);

			if (snap_linear > MATH_EPS)
				curve = math::clamp(snap_scalar(curve, 0.05f), -1.0f, 1.0f);

			brush.curve = curve;
			char* cur	= _active_readout;
			char* end	= _active_readout + sizeof(_active_readout);
			char_util::append(cur, end, "Curve: ");
			char_util::append_double(cur, end, curve, 2);
			char_util::append(cur, end, " | ");
			char_util::append_u64(cur, end, brush.segments);
			char_util::append(cur, end, " segs");
			break;
		}
		case handle_kind_e::blockout_stair_steps: {
			component_blockout_brush_t& brush	  = comp_table->get_as<component_blockout_brush_t>(_active_entity);
			const f32					raw_steps = _initial_value + (world_delta / _active_handle.value_scale) * 4.0f;
			const u16					steps	  = static_cast<u16>(math::clamp(static_cast<i32>(std::lround(raw_steps)), 1, 64));
			brush.step_count					  = steps;
			const f32 rise						  = math::max(brush.size.y, 0.02f) / static_cast<f32>(steps);
			char*	  cur						  = _active_readout;
			char*	  end						  = _active_readout + sizeof(_active_readout);
			char_util::append_u64(cur, end, steps);
			char_util::append(cur, end, " steps | Rise: ");
			char_util::append_double(cur, end, rise, 2);
			char_util::append(cur, end, "m");
			break;
		}
		case handle_kind_e::blockout_cylinder_inner_radius: {
			component_blockout_brush_t& brush	  = comp_table->get_as<component_blockout_brush_t>(_active_entity);
			const f32					max_inner = math::min(brush.size.x, brush.size.z) * 0.47f;
			f32							inner_r	  = math::clamp(_initial_value + (world_delta / _active_handle.value_scale), 0.0f, max_inner);

			if (snap_linear > MATH_EPS)
				inner_r = math::clamp(snap_scalar(inner_r, snap_linear), 0.0f, max_inner);

			brush.inner_radius = inner_r;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Inner R", inner_r, "m");
			break;
		}
		case handle_kind_e::blockout_cylinder_bowl_curve: {
			component_blockout_brush_t& brush = comp_table->get_as<component_blockout_brush_t>(_active_entity);
			f32							curve = math::clamp(_initial_value + (world_delta / _active_handle.value_scale), -1.0f, 1.0f);

			if (snap_linear > MATH_EPS)
				curve = math::clamp(snap_scalar(curve, 0.05f), -1.0f, 1.0f);

			brush.bowl_curve = curve;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Bowl Curve", curve, "");
			break;
		}
		case handle_kind_e::blockout_arch_height: {
			component_blockout_brush_t& brush  = comp_table->get_as<component_blockout_brush_t>(_active_entity);
			f32							spring = math::clamp(_initial_value + (world_delta / _active_handle.value_scale), 0.1f, 0.9f);

			if (snap_linear > MATH_EPS)
				spring = math::clamp(snap_scalar(spring, 0.05f), 0.1f, 0.9f);

			brush.arch_height = spring;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Arch Spring", spring * 100.0f, "%");
			break;
		}
		case handle_kind_e::blockout_poly_fillet: {
			component_blockout_brush_t& brush = comp_table->get_as<component_blockout_brush_t>(_active_entity);

			if (_active_handle.sub_index >= brush.poly_points.size())
				break;

			f32 radius = math::clamp(_initial_value + (world_delta / _active_handle.value_scale), 0.0f, 50.0f);

			if (snap_linear > MATH_EPS)
				radius = math::clamp(snap_scalar(radius, snap_linear), 0.0f, 50.0f);

			brush.poly_points[_active_handle.sub_index].fillet_radius = radius;
			format_scalar_readout(_active_readout, sizeof(_active_readout), "Fillet R", radius, "m");
			break;
		}
		default:
			break;
		}

		handle_desc_t updated_handle = {};

		if (find_handle_by_id(_active_entity, _active_handle.id, updated_handle))
			_active_readout_pos = updated_handle.position;
	}

	void editor_world_component_handles_t::end_action()
	{
		if (!_action_active)
			return;

		if (_active_entity == NULL_ENTITY_ID || !_world->is_alive(_active_entity) || _context->get_selection_generation() != _active_selection_gen)
		{
			cancel_action();
			return;
		}

		ecs_component_table_t* comp_table = _world->find_component_table(_active_component_type);

		if (comp_table == nullptr || !comp_table->has(_active_entity))
		{
			cancel_action();
			return;
		}

		void*	  comp_ptr	  = comp_table->get(_active_entity);
		ostream_t post_stream = {};

		if (comp_ptr == nullptr || !reflection_registry_t::get().type_to_stream(_active_component_type, comp_ptr, nullptr, post_stream))
		{
			SFG_ERR("failed to serialize post component handle state for entity {0}", _active_entity);
			cancel_action();
			return;
		}

		const entity_id_t entity = _active_entity;

		if (!editor_command_component_edit_t::edit(_context->get_world(), {.data = &entity, .size = 1}, _active_component_type, {.data = &_initial_component_stream, .size = 1}, {.data = &post_stream, .size = 1}))
		{
			cancel_action();
			return;
		}

		if (_has_initial_transform && _transform_modified)
		{
			component_transform_t post_xform = {
				.pos   = _world->get_entity_pos_local(entity),
				.rot   = _world->get_entity_rot_local(entity),
				.scale = _world->get_entity_scale_local(entity),
			};

			ostream_t post_xform_stream = {};

			if (reflection_registry_t::get().type_to_stream(type_id_t<component_transform_t>::value, &post_xform, nullptr, post_xform_stream))
			{
				editor_command_component_edit_t::edit(_context->get_world(), {.data = &entity, .size = 1}, type_id_t<component_transform_t>::value, {.data = &_initial_transform_stream, .size = 1}, {.data = &post_xform_stream, .size = 1});
			}
		}

		clear_action();
	}

	void editor_world_component_handles_t::cancel_action()
	{
		if (!_action_active)
			return;

		restore_initial_state();
		clear_action();
	}

	void editor_world_component_handles_t::restore_initial_state()
	{
		if (_world == nullptr || _active_entity == NULL_ENTITY_ID || !_world->is_alive(_active_entity))
			return;

		ecs_component_table_t* comp_table = _world->find_component_table(_active_component_type);

		if (comp_table != nullptr && comp_table->has(_active_entity) && _initial_component_stream.get_size() != 0)
		{
			void*	  comp_ptr	= comp_table->get(_active_entity);
			istream_t in_stream = istream_t(_initial_component_stream.get_raw(), _initial_component_stream.get_size());

			if (comp_ptr != nullptr)
				reflection_registry_t::get().type_from_stream(_active_component_type, comp_ptr, nullptr, in_stream);
		}

		if (_has_initial_transform && _transform_modified)
		{
			_world->set_entity_pos_local(_active_entity, _initial_entity_local_pos);
			_world->mark_entity_teleported(_active_entity);
			_world->update_world_transforms();
		}
	}

	void editor_world_component_handles_t::clear_action()
	{
		_initial_component_stream.destroy();
		_initial_transform_stream.destroy();
		_active_handle			  = {};
		_active_component_type	  = 0;
		_active_entity			  = NULL_ENTITY_ID;
		_active_selection_gen	  = 0;
		_initial_handle_position  = vec3f_t::zero;
		_initial_plane_normal	  = vec3f_t::forward;
		_initial_plane_point	  = vec3f_t::zero;
		_initial_entity_local_pos = vec3f_t::zero;
		_initial_local_offset	  = vec3f_t::zero;
		_initial_line_world_pos	  = vec3f_t::zero;
		_active_readout_pos		  = vec3f_t::zero;
		_active_readout[0]		  = '\0';
		_initial_axis_param		  = 0.0f;
		_initial_value			  = 0.0f;
		_initial_secondary_value  = 0.0f;
		_has_initial_transform	  = false;
		_transform_modified		  = false;
		_plane_valid			  = false;
		_axis_valid				  = false;
		_action_active			  = false;
	}

	void editor_world_component_handles_t::draw_debug(const world_renderer_view_t& view, vec2u16_t resolution) const
	{
		if (resolution.x == 0 || resolution.y == 0)
			return;

		const entity_id_t entity = _action_active ? _active_entity : resolve_target_entity();

		if (entity == NULL_ENTITY_ID || !_world->is_alive(entity))
			return;

		handle_desc_t handles[MAX_HANDLES] = {};
		const u32	  count				   = collect_handles(entity, handles, MAX_HANDLES);

		if (count == 0)
			return;

		world_debug_draw_t&	  debug_draw   = _world->get_debug_draw();
		const editor_theme_t& theme		   = editor_theme_t::get();
		const vec4f_t&		  accent_warn  = theme.color_accent_warn;
		const vec4f_t&		  accent0	   = theme.color_accent0_light;
		const vec4f_t&		  accent1	   = theme.color_accent1;
		const vec4f_t&		  accent2	   = theme.color_accent2;
		const color_t		  volume_col   = {accent_warn.x, accent_warn.y, accent_warn.z, accent_warn.w};
		const color_t		  magenta_col  = {accent0.x, accent0.y, accent0.z, 1.0f};
		const color_t		  collider_col = {accent1.x, accent1.y, accent1.z, accent1.w};
		const color_t		  active_col   = {accent2.x, accent2.y, accent2.z, accent2.w};
		const vec3f_t		  cam_right	   = vec3f_t(view.inv_view[0], view.inv_view[1], view.inv_view[2]).normalized();
		const vec3f_t		  cam_up	   = vec3f_t(view.inv_view[4], view.inv_view[5], view.inv_view[6]).normalized();
		const f32			  proj_y_abs   = math::abs(view.proj[5]);

		if (proj_y_abs <= MATH_EPS)
			return;

		const component_line_renderer_t* line = _world->get_component_table(type_id_t<component_line_renderer_t>::value).find_as_const<component_line_renderer_t>(entity);

		if (line != nullptr && line->positions.size() >= 2)
		{
			const component_system_transform_t& transform								   = _world->get_component_table(type_id_t<component_system_transform_t>::value).get_as_const<component_system_transform_t>(entity);
			vec3f_t								pts[component_line_renderer_t::MAX_POINTS] = {};
			const u32							pt_count								   = static_cast<u32>(line->positions.size());

			for (u32 i = 0; i < pt_count; ++i)
				pts[i] = line->world_space ? line->positions[i] : (transform.abs_mat * line->positions[i]);

			debug_draw.draw_polyline({.data = pts, .size = pt_count}, volume_col, 2.0f, debug_draw_depth_e::always_visible, line->closed);
		}

		const component_blockout_brush_t* brush = _world->get_component_table(type_id_t<component_blockout_brush_t>::value).find_as_const<component_blockout_brush_t>(entity);

		if (brush != nullptr)
		{
			const component_system_transform_t& transform = _world->get_component_table(type_id_t<component_system_transform_t>::value).get_as_const<component_system_transform_t>(entity);
			const f32							hy		  = math::max(brush->size.y, 0.02f) * 0.5f;
			const f32							hz		  = math::max(brush->size.z, 0.02f) * 0.5f;

			if (brush->shape == blockout_shape_e::ramp)
			{
				const f32	  curve = math::clamp(brush->curve, -1.0f, 1.0f);
				const vec2f_t p0{hz, -hy};
				const vec2f_t p2{-hz, hy};
				const vec2f_t corner  = curve < 0.0f ? vec2f_t{-hz, -hy} : vec2f_t{hz, hy};
				const vec2f_t p1	  = corner * (std::fabs(curve) * 0.92f);
				vec3f_t		  arc[25] = {};

				for (u32 s = 0; s <= 24; ++s)
				{
					const f32	  t	  = static_cast<f32>(s) / 24.0f;
					const f32	  omt = 1.0f - t;
					const vec2f_t pt  = p0 * (omt * omt) + p1 * (2.0f * omt * t) + p2 * (t * t);
					arc[s]			  = transform.abs_mat * vec3f_t{0.0f, pt.y, pt.x};
				}

				debug_draw.draw_polyline({.data = arc, .size = 25}, magenta_col, 2.2f, debug_draw_depth_e::always_visible, false);
			}
			else if (brush->shape == blockout_shape_e::poly_extrude && brush->poly_points.size() >= 3)
			{
				vec3f_t	  base_pts[component_blockout_brush_t::MAX_POLY_POINTS] = {};
				const u32 pt_count												= static_cast<u32>(brush->poly_points.size());

				for (u32 i = 0; i < pt_count; ++i)
					base_pts[i] = transform.abs_mat * vec3f_t{brush->poly_points[i].position.x, -hy, brush->poly_points[i].position.y};

				debug_draw.draw_polyline({.data = base_pts, .size = pt_count}, collider_col, 2.0f, debug_draw_depth_e::always_visible, true);
			}
		}

		for (u32 i = 0; i < count; ++i)
		{
			const handle_desc_t& handle	   = handles[i];
			const bool			 is_active = _action_active && handle.id == _active_handle.id;
			const bool			 is_hover  = !_action_active && handle.id == _hovered_id;

			if (_action_active && !is_active)
				continue;

			const vec4f_t clip = view.view_proj * vec4f_t(handle.position.x, handle.position.y, handle.position.z, 1.0f);

			if (clip.w <= MATH_EPS)
				continue;

			const f32	  world_per_px = 2.0f * clip.w / (static_cast<f32>(resolution.y) * proj_y_abs);
			const f32	  size_px	   = is_active ? EDITOR_COMPONENT_HANDLE_ACTIVE_SIZE_PX : (is_hover ? EDITOR_COMPONENT_HANDLE_HOVER_SIZE_PX : EDITOR_COMPONENT_HANDLE_IDLE_SIZE_PX);
			const color_t idle_col	   = handle.is_accent_magenta ? magenta_col : (handle.is_collider ? collider_col : volume_col);
			const color_t color		   = is_active ? active_col : (is_hover ? color_t::white : idle_col);
			const f32	  thickness	   = (is_active || is_hover) ? 2.5f : 2.0f;

			draw_diamond_marker(debug_draw, handle.position, cam_right, cam_up, size_px * world_per_px, color, thickness, is_active || is_hover);
		}

		if (_action_active && _active_readout[0] != '\0')
			debug_draw.draw_text_3d(_active_readout_pos, _active_readout, color_t::white, theme.text_small_px_size * 1.4f, debug_draw_depth_e::always_visible, debug_draw_text_alignment_e::bottom_center, {0.0f, -12.0f});
	}
}
