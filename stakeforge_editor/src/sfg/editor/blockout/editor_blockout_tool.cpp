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

#include "editor/blockout/editor_blockout_tool.hpp"
#include "editor/blockout/editor_blockout_controller.hpp"
#include "editor/blockout/editor_blockout_mesh_builder.hpp"

#include "editor/commands/editor_command_entity_util.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/istream.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/physics/physics_types.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/system_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/runtime/world/world_screen.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_view.hpp>

#include <cmath>

namespace sfg
{
#define BLOCKOUT_DEFAULT_HEIGHT		 2.0f
#define BLOCKOUT_DEFAULT_EXTENT		 2.0f
#define BLOCKOUT_MIN_DRAG_FOOTPRINT	 0.15f
#define BLOCKOUT_POLY_CLOSE_PX		 14.0f
#define BLOCKOUT_GROUND_MAX_RAY_DIST 250.0f
#define BLOCKOUT_FALLBACK_RAY_DIST	 8.0f

	namespace
	{
		struct blockout_spawn_payload_t
		{
			chunk_handle32_t	  previous_selection   = {};
			chunk_handle32_t	  entity_stream		   = {};
			editor_world_handle_t world				   = {};
			entity_guid_t		  entity_guid		   = NULL_ENTITY_GUID;
			entity_guid_t		  previous_anchor_guid = NULL_ENTITY_GUID;
			u32					  stream_size		   = 0;
		};

		bool blockout_spawn_undo(editor_command_system_t& system, editor_command_t& command)
		{
			blockout_spawn_payload_t& payload	   = system.get_payload_as<blockout_spawn_payload_t>(command);
			editor_world_t*			  editor_world = editor_world_controller_t::get().get_editor_world(payload.world);

			if (editor_world == nullptr)
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = world.find_by_guid(payload.entity_guid);

			if (entity == NULL_ENTITY_ID)
				return false;

			world.destroy_entity_tree(entity);
			editor_command_entity_util_t::restore_selection(payload.world, system.get_aux_data(), payload.previous_selection, payload.previous_anchor_guid);
			world.update_world_transforms();
			editor_world->get_blockout_controller().sync(world, false, &editor_world->get_edit_context());
			editor_world_controller_t::get().mark_world_dirty(payload.world);

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
				static_cast<editor_panel_entities_t*>(panel)->refresh_entities();

			return true;
		}

		bool blockout_spawn_redo(editor_command_system_t& system, editor_command_t& command)
		{
			blockout_spawn_payload_t& payload	   = system.get_payload_as<blockout_spawn_payload_t>(command);
			editor_world_t*			  editor_world = editor_world_controller_t::get().get_editor_world(payload.world);

			if (editor_world == nullptr || payload.stream_size == 0)
				return false;

			u8* data = system.get_aux_data().get<u8>(payload.entity_stream);

			if (data == nullptr)
				return false;

			world_t& world = editor_world->get_world();

			if (world.find_by_guid(payload.entity_guid) != NULL_ENTITY_ID)
				return false;

			istream_t stream = {};
			stream.open(data, payload.stream_size);

			const entity_id_t spawned = world_cooker_t::entity_from_stream(world, stream, false);

			if (spawned == NULL_ENTITY_ID)
				return false;

			world.update_world_transforms();
			editor_world->get_blockout_controller().sync(world, false, &editor_world->get_edit_context());
			editor_world->get_edit_context().apply_entity_selection({.data = &spawned, .size = 1}, spawned);
			editor_world_controller_t::get().mark_world_dirty(payload.world);

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
				static_cast<editor_panel_entities_t*>(panel)->refresh_entities();

			return true;
		}

		bool blockout_spawn_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			blockout_spawn_payload_t& payload = system.get_payload_as<blockout_spawn_payload_t>(command);

			if (payload.previous_selection.size != 0)
			{
				system.get_aux_data().free(payload.previous_selection);
				payload.previous_selection = {};
			}

			if (payload.entity_stream.size != 0)
			{
				system.get_aux_data().free(payload.entity_stream);
				payload.entity_stream = {};
			}

			return true;
		}

		void record_spawn_undo(editor_world_handle_t world_handle, entity_id_t spawned_entity, span_t<const entity_id_t> prev_selection, entity_id_t prev_anchor)
		{
			editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(world_handle);

			if (editor_world == nullptr)
				return;

			world_t&  world		 = editor_world->get_world();
			ostream_t ent_stream = {};
			world_cooker_t::entity_to_stream(world, spawned_entity, ent_stream);

			if (ent_stream.get_size() == 0)
				return;

			editor_command_system_t& cmd_sys	= editor_command_system_t::get();
			chunk_allocator_t&		 aux		= cmd_sys.get_aux_data();
			const chunk_handle32_t	 stream_h	= aux.allocate_bytes(ent_stream.get_size(), alignof(u8));
			u8*						 stream_dst = aux.get<u8>(stream_h);
			SFG_MEMCPY(stream_dst, ent_stream.get_raw(), ent_stream.get_size());

			const entity_guid_t	   prev_anchor_guid = prev_anchor != NULL_ENTITY_ID && world.is_alive(prev_anchor) ? world.get_entity_guid(prev_anchor) : NULL_ENTITY_GUID;
			const chunk_handle32_t sel_h			= editor_command_entity_util_t::capture_entities(world, aux, prev_selection);

			const blockout_spawn_payload_t payload{
				.previous_selection	  = sel_h,
				.entity_stream		  = stream_h,
				.world				  = world_handle,
				.entity_guid		  = world.get_entity_guid(spawned_entity),
				.previous_anchor_guid = prev_anchor_guid,
				.stream_size		  = static_cast<u32>(ent_stream.get_size()),
			};

			const editor_command_issue_desc_t issue_desc{
				.undo			   = blockout_spawn_undo,
				.redo			   = blockout_spawn_redo,
				.cleanup		   = blockout_spawn_cleanup,
				.debug_name		   = "blockout_spawn",
				.type			   = editor_command_type_e::custom,
				.world			   = world_handle,
				.run_redo		   = false,
				.entity_generation = true,
			};

			cmd_sys.issue_command(issue_desc, payload);
		}

		const char* get_shape_default_name(blockout_shape_e shape)
		{
			switch (shape)
			{
			case blockout_shape_e::box:
				return "Blockout_Box";
			case blockout_shape_e::ramp:
				return "Blockout_Ramp";
			case blockout_shape_e::stairs:
				return "Blockout_Stairs";
			case blockout_shape_e::cylinder:
				return "Blockout_Cylinder";
			case blockout_shape_e::arch:
				return "Blockout_Arch";
			case blockout_shape_e::poly_extrude:
				return "Blockout_Poly";
			default:
				return "Blockout_Brush";
			}
		}

		blockout_shape_e mode_to_shape(editor_blockout_tool_mode_e mode)
		{
			switch (mode)
			{
			case editor_blockout_tool_mode_e::place_box:
				return blockout_shape_e::box;
			case editor_blockout_tool_mode_e::place_ramp:
				return blockout_shape_e::ramp;
			case editor_blockout_tool_mode_e::place_stairs:
				return blockout_shape_e::stairs;
			case editor_blockout_tool_mode_e::place_cylinder:
				return blockout_shape_e::cylinder;
			case editor_blockout_tool_mode_e::place_arch:
				return blockout_shape_e::arch;
			case editor_blockout_tool_mode_e::draw_poly:
				return blockout_shape_e::poly_extrude;
			default:
				return blockout_shape_e::box;
			}
		}

		f32 snap_val(f32 v, f32 step)
		{
			if (step <= MATH_EPS)
				return v;

			return std::round(v / step) * step;
		}

		entity_id_t spawn_brush_entity_impl(editor_world_handle_t world_handle, blockout_shape_e shape, const vec3f_t& world_pos, const vec3f_t& size, entity_id_t explicit_parent, span_t<const vec3f_t> poly_world_points)
		{
			editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(world_handle);

			if (editor_world == nullptr)
				return NULL_ENTITY_ID;

			world_t&						world	  = editor_world->get_world();
			editor_world_edit_context_t&	edit_ctx  = editor_world->get_edit_context();
			const span_t<const entity_id_t> prev_sel  = edit_ctx.get_selected_entities();
			frame_vector_t<entity_id_t>		prev_copy = {};
			prev_copy.assign(prev_sel.data, prev_sel.data + prev_sel.size);
			const entity_id_t prev_anchor = edit_ctx.get_entity_anchor();

			const entity_id_t entity = world.create_entity(get_shape_default_name(shape), NULL_ENTITY_GUID);

			if (explicit_parent != NULL_ENTITY_ID && world.is_alive(explicit_parent))
			{
				world.attach_to(entity, explicit_parent, false);
				const mat4x3_t parent_inv = world.calculate_entity_abs_matrix(explicit_parent).inverse();
				world.set_entity_pos_local(entity, parent_inv * world_pos);
			}
			else
				world.set_entity_pos_local(entity, world_pos);

			ecs_component_table_t&		brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);
			component_blockout_brush_t& brush		= brush_table.add_or_get_as<component_blockout_brush_t>(entity);
			brush.shape								= shape;
			brush.size								= size;

			if (shape == blockout_shape_e::ramp)
			{
				brush.curve	   = -0.55f;
				brush.segments = 16;
			}
			else if (shape == blockout_shape_e::stairs)
			{
				brush.step_count			 = 8;
				brush.smooth_stair_collision = true;
			}
			else if (shape == blockout_shape_e::cylinder)
			{
				brush.segments		= 24;
				brush.sweep_degrees = 360.0f;
			}
			else if (shape == blockout_shape_e::arch)
			{
				brush.segments	= 12;
				brush.arch_mode = blockout_arch_mode_e::frame_wall;
			}
			else if (shape == blockout_shape_e::poly_extrude)
			{
				brush.segments = 8;

				if (poly_world_points.size >= 3)
				{
					world.update_world_transforms();
					const mat4x3_t inv_abs = world.calculate_entity_abs_matrix(entity).inverse();
					brush.poly_points.resize(0);

					for (size_t i = 0; i < poly_world_points.size && brush.poly_points.size() < component_blockout_brush_t::MAX_POLY_POINTS; ++i)
					{
						const vec3f_t local_p = inv_abs * poly_world_points.data[i];
						brush.poly_points.push_back({.position = {local_p.x, local_p.z}, .fillet_radius = 0.0f});
					}
				}
				else
					editor_blockout_mesh_builder_t::ensure_default_poly_points(brush);
			}

			world.update_world_transforms();
			editor_world->get_blockout_controller().sync(world, false, &edit_ctx);

			record_spawn_undo(world_handle, entity, {.data = prev_copy.data(), .size = prev_copy.size()}, prev_anchor);
			edit_ctx.apply_entity_selection({.data = &entity, .size = 1}, entity);
			editor_world_controller_t::get().mark_world_dirty(world_handle);

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
				static_cast<editor_panel_entities_t*>(panel)->refresh_entities();

			return entity;
		}
	}

	void editor_blockout_tool_t::init(editor_world_t& editor_world, editor_world_handle_t handle)
	{
		_editor_world	  = &editor_world;
		_world_handle	  = handle;
		_mode			  = editor_blockout_tool_mode_e::select_edit;
		_enabled		  = false;
		_drag_placing	  = false;
		_hover_valid	  = false;
		_state_generation = 0;
		_poly_points_world.resize(0);
	}

	void editor_blockout_tool_t::uninit()
	{
		set_enabled(false);
		_editor_world = nullptr;
		_world_handle = {};
	}

	void editor_blockout_tool_t::set_enabled(bool enabled)
	{
		if (_enabled == enabled)
			return;

		_enabled = enabled;
		cancel_active();

		if (!_enabled)
			_mode = editor_blockout_tool_mode_e::select_edit;

		update_pointer_capture();
		++_state_generation;
	}

	void editor_blockout_tool_t::set_mode(editor_blockout_tool_mode_e mode)
	{
		if (_mode == mode)
			return;

		cancel_active();
		_mode = mode;

		if (mode != editor_blockout_tool_mode_e::select_edit && !_enabled)
			_enabled = true;

		update_pointer_capture();
		++_state_generation;
	}

	void editor_blockout_tool_t::cancel_active()
	{
		_drag_placing = false;
		_poly_points_world.resize(0);
	}

	void editor_blockout_tool_t::update_pointer_capture()
	{
		if (_editor_world == nullptr)
			return;

		if (_enabled && _mode != editor_blockout_tool_mode_e::select_edit)
		{
			_editor_world->get_input_controller().set_pointer_drag_callbacks({
				.begin	   = on_drag_begin,
				.update	   = on_drag_update,
				.end	   = on_drag_end,
				.user_data = this,
			});
		}
		else
		{
			_editor_world->get_input_controller().set_pointer_drag_callbacks({});
			_editor_world->clear_surface_probe();
		}
	}

	f32 editor_blockout_tool_t::resolve_snap_step() const
	{
		if (_editor_world == nullptr)
			return 0.0f;

		const editor_world_edit_context_t& ctx		   = _editor_world->get_edit_context();
		const bool						   ctrl		   = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
		const bool						   snap_active = (ctx.get_transform_snapping() == editor_transform_snapping_e::default_) != ctrl;
		return snap_active ? editor_settings_t::get().configurable.world_view_settings.snap_translate : 0.0f;
	}

	bool editor_blockout_tool_t::resolve_placement_point(vec2f_t relative_position, vec3f_t& out_point) const
	{
		if (_editor_world == nullptr)
			return false;

		const f32						  snap_step = resolve_snap_step();
		const editor_world_surface_hit_t& hit		= _editor_world->get_last_surface_hit();

		if (hit.valid && hit.hit_surface && !_drag_placing && _poly_points_world.empty())
		{
			out_point = hit.world_position;

			if (snap_step > MATH_EPS)
			{
				out_point.x = snap_val(out_point.x, snap_step);
				out_point.y = snap_val(out_point.y, snap_step);
				out_point.z = snap_val(out_point.z, snap_step);
			}

			return true;
		}

		physics_raycast_t ray = {};

		if (!_editor_world->get_camera_ray(relative_position, ray))
			return false;

		const f32 plane_y = _drag_placing ? _drag_start.y : (!_poly_points_world.empty() ? _poly_points_world[0].y : 0.0f);

		if (math::abs(ray.direction.y) > 0.001f)
		{
			const f32 dist = (plane_y - ray.origin.y) / ray.direction.y;

			if (dist > 0.0f && dist <= BLOCKOUT_GROUND_MAX_RAY_DIST)
			{
				out_point	= ray.origin + ray.direction * dist;
				out_point.y = plane_y;

				if (snap_step > MATH_EPS)
				{
					out_point.x = snap_val(out_point.x, snap_step);
					out_point.z = snap_val(out_point.z, snap_step);
				}

				return true;
			}
		}

		out_point = ray.origin + ray.direction * BLOCKOUT_FALLBACK_RAY_DIST;

		if (snap_step > MATH_EPS)
		{
			out_point.x = snap_val(out_point.x, snap_step);
			out_point.y = snap_val(out_point.y, snap_step);
			out_point.z = snap_val(out_point.z, snap_step);
		}

		return true;
	}

	void editor_blockout_tool_t::update_hover(vec2f_t relative_position)
	{
		if (!_enabled || _mode == editor_blockout_tool_mode_e::select_edit || _editor_world == nullptr)
		{
			_hover_valid = false;
			return;
		}

		_editor_world->set_surface_probe(relative_position, true, false);
		_hover_valid = resolve_placement_point(relative_position, _hover_point);
	}

	bool editor_blockout_tool_t::key_press(u16 key)
	{
		if (_editor_world == nullptr)
			return false;

		if (key == static_cast<u16>(input_code_e::key_b))
		{
			set_enabled(!_enabled);
			_editor_world->get_input_controller().show_toast(_enabled ? "Blockout Mode" : "Select Mode", 1.1f);
			return true;
		}

		if (!_enabled)
			return false;

		if (key == static_cast<u16>(input_code_e::key_escape))
		{
			if (is_drawing_active())
			{
				cancel_active();
				return true;
			}

			if (_mode != editor_blockout_tool_mode_e::select_edit)
			{
				set_mode(editor_blockout_tool_mode_e::select_edit);
				return true;
			}

			return false;
		}

		if (_mode == editor_blockout_tool_mode_e::draw_poly && !_poly_points_world.empty())
		{
			if (key == static_cast<u16>(input_code_e::key_return))
				return commit_poly_draw();

			if (key == static_cast<u16>(input_code_e::key_backspace))
			{
				_poly_points_world.pop_back();
				return true;
			}
		}

		return false;
	}

	bool editor_blockout_tool_t::on_drag_begin(const vec2f_t& relative_position, void* user_data)
	{
		editor_blockout_tool_t& tool = *static_cast<editor_blockout_tool_t*>(user_data);

		if (!tool._enabled || tool._mode == editor_blockout_tool_mode_e::select_edit || tool._editor_world == nullptr)
			return false;

		vec3f_t point = vec3f_t::zero;

		if (!tool.resolve_placement_point(relative_position, point))
			return false;

		if (tool._mode == editor_blockout_tool_mode_e::draw_poly)
		{
			// close polygon when clicking near first point
			if (tool._poly_points_world.size() >= 3)
			{
				const f32 close_dist = math::max(tool.resolve_snap_step() * 0.75f, 0.35f);

				if (vec3f_t::distance(point, tool._poly_points_world[0]) <= close_dist)
				{
					tool.commit_poly_draw();
					return true;
				}
			}

			if (tool._poly_points_world.size() < component_blockout_brush_t::MAX_POLY_POINTS)
			{
				if (tool._poly_points_world.empty() || vec3f_t::distance(point, tool._poly_points_world.back()) > 0.05f)
					tool._poly_points_world.push_back(point);
			}

			return true;
		}

		tool._drag_start   = point;
		tool._drag_current = point;
		tool._drag_placing = true;
		return true;
	}

	void editor_blockout_tool_t::on_drag_update(const vec2f_t& relative_position, void* user_data)
	{
		editor_blockout_tool_t& tool = *static_cast<editor_blockout_tool_t*>(user_data);

		if (!tool._drag_placing)
			return;

		vec3f_t point = vec3f_t::zero;

		if (tool.resolve_placement_point(relative_position, point))
			tool._drag_current = point;
	}

	void editor_blockout_tool_t::on_drag_end(void* user_data)
	{
		editor_blockout_tool_t& tool = *static_cast<editor_blockout_tool_t*>(user_data);

		if (!tool._drag_placing)
			return;

		tool._drag_placing = false;

		const vec3f_t min_p	 = vec3f_t::min(tool._drag_start, tool._drag_current);
		const vec3f_t max_p	 = vec3f_t::max(tool._drag_start, tool._drag_current);
		const f32	  dx	 = max_p.x - min_p.x;
		const f32	  dz	 = max_p.z - min_p.z;
		const f32	  width	 = dx >= BLOCKOUT_MIN_DRAG_FOOTPRINT ? dx : BLOCKOUT_DEFAULT_EXTENT;
		const f32	  depth	 = dz >= BLOCKOUT_MIN_DRAG_FOOTPRINT ? dz : BLOCKOUT_DEFAULT_EXTENT;
		const f32	  height = BLOCKOUT_DEFAULT_HEIGHT;

		vec3f_t center = vec3f_t::zero;

		if (dx >= BLOCKOUT_MIN_DRAG_FOOTPRINT || dz >= BLOCKOUT_MIN_DRAG_FOOTPRINT)
			center = {(min_p.x + max_p.x) * 0.5f, tool._drag_start.y + height * 0.5f, (min_p.z + max_p.z) * 0.5f};
		else
			center = {tool._drag_start.x, tool._drag_start.y + height * 0.5f, tool._drag_start.z};

		const blockout_shape_e shape = mode_to_shape(tool._mode);
		spawn_brush_entity(tool._world_handle, shape, center, {width, height, depth}, NULL_ENTITY_ID);

		const bool keep_placing = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

		if (!keep_placing)
			tool.set_mode(editor_blockout_tool_mode_e::select_edit);
	}

	bool editor_blockout_tool_t::commit_poly_draw()
	{
		if (_editor_world == nullptr || _poly_points_world.size() < 3)
			return false;

		vec3f_t centroid = vec3f_t::zero;

		for (const vec3f_t& pt : _poly_points_world)
			centroid += pt;

		centroid = centroid / static_cast<f32>(_poly_points_world.size());

		const f32	  height	= BLOCKOUT_DEFAULT_HEIGHT;
		const vec3f_t world_pos = {centroid.x, centroid.y + height * 0.5f, centroid.z};
		vec2f_t		  min_xz	= {1e30f, 1e30f};
		vec2f_t		  max_xz	= {-1e30f, -1e30f};

		for (const vec3f_t& pt : _poly_points_world)
		{
			const vec2f_t rel{pt.x - centroid.x, pt.z - centroid.z};
			min_xz = vec2f_t::min(min_xz, rel);
			max_xz = vec2f_t::max(max_xz, rel);
		}

		const vec3f_t bounds_size{math::max(max_xz.x - min_xz.x, 0.2f), height, math::max(max_xz.y - min_xz.y, 0.2f)};
		spawn_brush_entity_impl(_world_handle, blockout_shape_e::poly_extrude, world_pos, bounds_size, NULL_ENTITY_ID, {.data = _poly_points_world.data(), .size = _poly_points_world.size()});

		_poly_points_world.resize(0);
		set_mode(editor_blockout_tool_mode_e::select_edit);
		return true;
	}

	entity_id_t editor_blockout_tool_t::spawn_brush_entity(editor_world_handle_t world_handle, blockout_shape_e shape, const vec3f_t& world_pos, const vec3f_t& size, entity_id_t explicit_parent)
	{
		return spawn_brush_entity_impl(world_handle, shape, world_pos, size, explicit_parent, {});
	}

	void editor_blockout_tool_t::draw_debug(const world_renderer_view_t& view, vec2u16_t resolution) const
	{
		if (_editor_world == nullptr || resolution.x == 0 || resolution.y == 0)
			return;

		world_t&			  world		 = _editor_world->get_world();
		world_debug_draw_t&	  debug_draw = world.get_debug_draw();
		const editor_theme_t& theme		 = editor_theme_t::get();
		const color_t		  cyan_col	 = {theme.color_accent1.x, theme.color_accent1.y, theme.color_accent1.z, 1.0f};
		const color_t		  orange_col = {theme.color_accent2.x, theme.color_accent2.y, theme.color_accent2.z, 1.0f};

		const ecs_component_table_t&	brush_table		= world.get_component_table(type_id_t<component_blockout_brush_t>::value);
		const ecs_component_table_t&	sys_xform_table = world.get_component_table(type_id_t<component_system_transform_t>::value);
		const span_t<const entity_id_t> selected		= _editor_world->get_edit_context().get_selected_entities();

		// draw smooth stair collision slope preview when a stair brush is selected
		if (selected.size == 1 && brush_table.has(selected.data[0]))
		{
			const entity_id_t				  entity = selected.data[0];
			const component_blockout_brush_t& brush	 = brush_table.get_as_const<component_blockout_brush_t>(entity);

			if (brush.shape == blockout_shape_e::stairs && brush.smooth_stair_collision && brush.auto_collider)
			{
				const mat4x3_t world_mat = sys_xform_table.has(entity) ? sys_xform_table.get_as_const<component_system_transform_t>(entity).abs_mat : mat4x3_t::identity;
				const f32	   hx		 = math::max(brush.size.x, 0.02f) * 0.5f;
				const f32	   hy		 = math::max(brush.size.y, 0.02f) * 0.5f;
				const f32	   hz		 = math::max(brush.size.z, 0.02f) * 0.5f;
				const vec3f_t  p0		 = world_mat * vec3f_t{-hx, -hy, hz};
				const vec3f_t  p1		 = world_mat * vec3f_t{hx, -hy, hz};
				const vec3f_t  p2		 = world_mat * vec3f_t{hx, hy, -hz};
				const vec3f_t  p3		 = world_mat * vec3f_t{-hx, hy, -hz};
				const color_t  slope_f	 = {cyan_col.x, cyan_col.y, cyan_col.z, 0.12f};

				debug_draw.draw_triangle(p0, p1, p2, slope_f, debug_draw_depth_e::depth_tested);
				debug_draw.draw_triangle(p0, p2, p3, slope_f, debug_draw_depth_e::depth_tested);
				debug_draw.draw_line(p0, p1, cyan_col, 1.8f, debug_draw_depth_e::always_visible);
				debug_draw.draw_line(p1, p2, cyan_col, 1.8f, debug_draw_depth_e::always_visible);
				debug_draw.draw_line(p2, p3, cyan_col, 1.8f, debug_draw_depth_e::always_visible);
				debug_draw.draw_line(p3, p0, cyan_col, 1.8f, debug_draw_depth_e::always_visible);
			}
		}

		// draw active footprint placement preview
		if (_drag_placing)
		{
			const vec3f_t min_p	 = vec3f_t::min(_drag_start, _drag_current);
			const vec3f_t max_p	 = vec3f_t::max(_drag_start, _drag_current);
			const f32	  w		 = math::max(max_p.x - min_p.x, BLOCKOUT_MIN_DRAG_FOOTPRINT);
			const f32	  d		 = math::max(max_p.z - min_p.z, BLOCKOUT_MIN_DRAG_FOOTPRINT);
			const f32	  h		 = BLOCKOUT_DEFAULT_HEIGHT;
			const vec3f_t center = {(min_p.x + max_p.x) * 0.5f, _drag_start.y + h * 0.5f, (min_p.z + max_p.z) * 0.5f};

			debug_draw.draw_box(mat4x3_t::translation(center), {w * 0.5f, h * 0.5f, d * 0.5f}, cyan_col, 2.0f, debug_draw_depth_e::always_visible);

			char  label[64] = {};
			char* cur		= label;
			char* end		= label + sizeof(label);
			char_util::append_double(cur, end, w, 2);
			char_util::append(cur, end, "m x ");
			char_util::append_double(cur, end, d, 2);
			char_util::append(cur, end, "m");
			debug_draw.draw_text_3d(center + vec3f_t{0.0f, h * 0.5f + 0.15f, 0.0f}, label, color_t::white, theme.text_small_px_size * 1.4f, debug_draw_depth_e::always_visible, debug_draw_text_alignment_e::bottom_center);
		}

		// draw active 2D poly-extrude footprint being clicked out
		if (_mode == editor_blockout_tool_mode_e::draw_poly)
		{
			if (!_poly_points_world.empty())
			{
				const u32 count = static_cast<u32>(_poly_points_world.size());

				for (u32 i = 0; i < count; ++i)
				{
					debug_draw.draw_sphere(_poly_points_world[i], 0.09f, i == 0 ? orange_col : cyan_col, 2.0f, debug_draw_depth_e::always_visible, 12);

					if (i + 1 < count)
						debug_draw.draw_line(_poly_points_world[i], _poly_points_world[i + 1], cyan_col, 2.2f, debug_draw_depth_e::always_visible);
				}

				if (_hover_valid)
				{
					debug_draw.draw_line(_poly_points_world.back(), _hover_point, orange_col, 2.0f, debug_draw_depth_e::always_visible);

					if (count >= 2)
						debug_draw.draw_line(_hover_point, _poly_points_world[0], {cyan_col.x, cyan_col.y, cyan_col.z, 0.55f}, 1.5f, debug_draw_depth_e::always_visible);

					char  label[64] = {};
					char* cur		= label;
					char* end		= label + sizeof(label);
					char_util::append_double(cur, end, vec3f_t::distance(_poly_points_world.back(), _hover_point), 2);
					char_util::append(cur, end, "m  (");
					char_util::append_u64(cur, end, count);
					char_util::append(cur, end, " pts)");
					debug_draw.draw_text_3d(_hover_point + vec3f_t{0.0f, 0.18f, 0.0f}, label, color_t::white, theme.text_small_px_size * 1.35f, debug_draw_depth_e::always_visible, debug_draw_text_alignment_e::bottom_center);
				}
			}
			else if (_hover_valid)
				debug_draw.draw_circle(_hover_point, 0.16f, vec3f_t::up, cyan_col, 2.0f, debug_draw_depth_e::always_visible, 16);
		}
		else if (_enabled && _mode != editor_blockout_tool_mode_e::select_edit && !_drag_placing && _hover_valid)
			debug_draw.draw_circle(_hover_point, 0.18f, vec3f_t::up, cyan_col, 2.0f, debug_draw_depth_e::always_visible, 20);
	}
}
