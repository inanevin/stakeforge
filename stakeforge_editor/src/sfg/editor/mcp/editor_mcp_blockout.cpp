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

#include "editor/mcp/editor_mcp_blockout.hpp"

#include "editor/assets/editor_asset_manager.hpp"
#include "editor/blockout/editor_blockout_controller.hpp"
#include "editor/blockout/editor_blockout_mesh_builder.hpp"
#include "editor/blockout/editor_blockout_tool.hpp"
#include "editor/commands/editor_commands_component.hpp"
#include "editor/commands/editor_commands_entity_info.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_def.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace sfg
{
#define EDITOR_MCP_BLOCKOUT_DEFAULT_LIMIT 200u
#define EDITOR_MCP_BLOCKOUT_MAX_LIMIT	  2000u

	namespace
	{
		string_t to_lower_copy(const string_t& input)
		{
			string_t result = input;

			for (char& ch : result)
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

			return result;
		}

		string_t normalize_rel_path(const string_t& input)
		{
			string_t result = input;
			file_system_t::fix_path(result);

			while (!result.empty() && result.front() == '/')
				result.erase(result.begin());

			while (!result.empty() && result.back() == '/')
				result.pop_back();

			return result;
		}

		bool parse_vec2(const nlohmann::json& j, vec2f_t& out_vec)
		{
			if (j.is_array() && j.size() == 2 && j[0].is_number() && j[1].is_number())
			{
				out_vec = vec2f_t(j[0].get<f32>(), j[1].get<f32>());
				return true;
			}

			if (j.is_object() && j.contains("x") && j.contains("y") && j["x"].is_number() && j["y"].is_number())
			{
				out_vec = vec2f_t(j["x"].get<f32>(), j["y"].get<f32>());
				return true;
			}

			if (j.is_object() && j.contains("x") && j.contains("z") && j["x"].is_number() && j["z"].is_number())
			{
				out_vec = vec2f_t(j["x"].get<f32>(), j["z"].get<f32>());
				return true;
			}

			return false;
		}

		bool parse_vec3(const nlohmann::json& j, vec3f_t& out_vec)
		{
			if (j.is_array() && j.size() == 3 && j[0].is_number() && j[1].is_number() && j[2].is_number())
			{
				out_vec = vec3f_t(j[0].get<f32>(), j[1].get<f32>(), j[2].get<f32>());
				return true;
			}

			if (j.is_object() && j.contains("x") && j.contains("y") && j.contains("z") && j["x"].is_number() && j["y"].is_number() && j["z"].is_number())
			{
				out_vec = vec3f_t(j["x"].get<f32>(), j["y"].get<f32>(), j["z"].get<f32>());
				return true;
			}

			return false;
		}

		bool parse_quat(const nlohmann::json& j, quat_t& out_quat)
		{
			if (j.is_array() && j.size() == 4 && j[0].is_number() && j[1].is_number() && j[2].is_number() && j[3].is_number())
			{
				out_quat = quat_t(j[0].get<f32>(), j[1].get<f32>(), j[2].get<f32>(), j[3].get<f32>()).normalized();
				return true;
			}

			if (j.is_object() && j.contains("x") && j.contains("y") && j.contains("z") && j.contains("w") && j["x"].is_number() && j["y"].is_number() && j["z"].is_number() && j["w"].is_number())
			{
				out_quat = quat_t(j["x"].get<f32>(), j["y"].get<f32>(), j["z"].get<f32>(), j["w"].get<f32>()).normalized();
				return true;
			}

			return false;
		}

		nlohmann::json vec2_to_json(const vec2f_t& v)
		{
			return nlohmann::json::array({v.x, v.y});
		}

		nlohmann::json vec3_to_json(const vec3f_t& v)
		{
			return nlohmann::json::array({v.x, v.y, v.z});
		}

		const char* shape_to_string(blockout_shape_e shape)
		{
			switch (shape)
			{
			case blockout_shape_e::box:
				return "box";
			case blockout_shape_e::ramp:
				return "ramp";
			case blockout_shape_e::stairs:
				return "stairs";
			case blockout_shape_e::cylinder:
				return "cylinder";
			case blockout_shape_e::arch:
				return "arch";
			case blockout_shape_e::poly_extrude:
				return "poly_extrude";
			}

			return "box";
		}

		bool parse_shape(const string_t& str, blockout_shape_e& out_shape)
		{
			const string_t lower = to_lower_copy(str);

			if (lower == "box")
			{
				out_shape = blockout_shape_e::box;
				return true;
			}

			if (lower == "ramp")
			{
				out_shape = blockout_shape_e::ramp;
				return true;
			}

			if (lower == "stairs")
			{
				out_shape = blockout_shape_e::stairs;
				return true;
			}

			if (lower == "cylinder")
			{
				out_shape = blockout_shape_e::cylinder;
				return true;
			}

			if (lower == "arch")
			{
				out_shape = blockout_shape_e::arch;
				return true;
			}

			if (lower == "poly_extrude" || lower == "poly")
			{
				out_shape = blockout_shape_e::poly_extrude;
				return true;
			}

			return false;
		}

		const char* uv_mode_to_string(blockout_uv_mode_e mode)
		{
			switch (mode)
			{
			case blockout_uv_mode_e::local_box:
				return "local_box";
			case blockout_uv_mode_e::world_box:
				return "world_box";
			}

			return "local_box";
		}

		bool parse_uv_mode(const string_t& str, blockout_uv_mode_e& out_mode)
		{
			const string_t lower = to_lower_copy(str);

			if (lower == "local_box" || lower == "local")
			{
				out_mode = blockout_uv_mode_e::local_box;
				return true;
			}

			if (lower == "world_box" || lower == "world")
			{
				out_mode = blockout_uv_mode_e::world_box;
				return true;
			}

			return false;
		}

		const char* arch_mode_to_string(blockout_arch_mode_e mode)
		{
			switch (mode)
			{
			case blockout_arch_mode_e::frame_wall:
				return "frame_wall";
			case blockout_arch_mode_e::solid_plug:
				return "solid_plug";
			}

			return "frame_wall";
		}

		bool parse_arch_mode(const string_t& str, blockout_arch_mode_e& out_mode)
		{
			const string_t lower = to_lower_copy(str);

			if (lower == "frame_wall")
			{
				out_mode = blockout_arch_mode_e::frame_wall;
				return true;
			}

			if (lower == "solid_plug")
			{
				out_mode = blockout_arch_mode_e::solid_plug;
				return true;
			}

			return false;
		}

		const char* stair_style_to_string(blockout_stair_style_e style)
		{
			switch (style)
			{
			case blockout_stair_style_e::solid:
				return "solid";
			case blockout_stair_style_e::floating:
				return "floating";
			}

			return "solid";
		}

		bool parse_stair_style(const string_t& str, blockout_stair_style_e& out_style)
		{
			const string_t lower = to_lower_copy(str);

			if (lower == "solid")
			{
				out_style = blockout_stair_style_e::solid;
				return true;
			}

			if (lower == "floating")
			{
				out_style = blockout_stair_style_e::floating;
				return true;
			}

			return false;
		}

		const char* tool_mode_to_string(editor_blockout_tool_mode_e mode)
		{
			switch (mode)
			{
			case editor_blockout_tool_mode_e::select_edit:
				return "select_edit";
			case editor_blockout_tool_mode_e::place_box:
				return "place_box";
			case editor_blockout_tool_mode_e::place_ramp:
				return "place_ramp";
			case editor_blockout_tool_mode_e::place_stairs:
				return "place_stairs";
			case editor_blockout_tool_mode_e::place_cylinder:
				return "place_cylinder";
			case editor_blockout_tool_mode_e::place_arch:
				return "place_arch";
			case editor_blockout_tool_mode_e::draw_poly:
				return "draw_poly";
			}

			return "select_edit";
		}

		bool parse_tool_mode(const string_t& str, editor_blockout_tool_mode_e& out_mode)
		{
			const string_t lower = to_lower_copy(str);

			if (lower == "select_edit" || lower == "select")
			{
				out_mode = editor_blockout_tool_mode_e::select_edit;
				return true;
			}

			if (lower == "place_box" || lower == "box")
			{
				out_mode = editor_blockout_tool_mode_e::place_box;
				return true;
			}

			if (lower == "place_ramp" || lower == "ramp")
			{
				out_mode = editor_blockout_tool_mode_e::place_ramp;
				return true;
			}

			if (lower == "place_stairs" || lower == "stairs")
			{
				out_mode = editor_blockout_tool_mode_e::place_stairs;
				return true;
			}

			if (lower == "place_cylinder" || lower == "cylinder")
			{
				out_mode = editor_blockout_tool_mode_e::place_cylinder;
				return true;
			}

			if (lower == "place_arch" || lower == "arch")
			{
				out_mode = editor_blockout_tool_mode_e::place_arch;
				return true;
			}

			if (lower == "draw_poly" || lower == "poly_extrude" || lower == "poly")
			{
				out_mode = editor_blockout_tool_mode_e::draw_poly;
				return true;
			}

			return false;
		}

		bool require_main_world(editor_world_handle_t& out_handle, editor_world_t*& out_editor_world, string_t& out_error)
		{
			editor_world_controller_t& worlds = editor_world_controller_t::get();
			out_handle						  = worlds.get_main_world_handle();

			if (out_handle.is_null())
			{
				out_error = "no main world is currently loaded";
				return false;
			}

			out_editor_world = worlds.get_editor_world(out_handle);

			if (out_editor_world == nullptr)
			{
				out_error = "main editor world is unavailable";
				return false;
			}

			return true;
		}

		entity_id_t resolve_entity(const world_t& world, const nlohmann::json& params, string_t& out_error)
		{
			entity_guid_t guid = params.value<entity_guid_t>("guid", NULL_ENTITY_GUID);

			if (guid == NULL_ENTITY_GUID)
				guid = params.value<entity_guid_t>("entity_guid", NULL_ENTITY_GUID);

			if (guid != NULL_ENTITY_GUID)
			{
				const entity_id_t id = world.find_by_guid(guid);

				if (id == NULL_ENTITY_ID || !world.is_alive(id))
				{
					out_error = "entity not found for guid";
					return NULL_ENTITY_ID;
				}

				return id;
			}

			const string_t name = params.value<std::string>("name", "");

			if (!name.empty())
			{
				const entity_id_t id = world.find_by_name(name.c_str());

				if (id == NULL_ENTITY_ID || !world.is_alive(id))
				{
					out_error = "entity not found for name: " + name;
					return NULL_ENTITY_ID;
				}

				return id;
			}

			out_error = "entity lookup requires 'guid' or 'name'";
			return NULL_ENTITY_ID;
		}

		bool resolve_material_handle(const nlohmann::json& entry, resource_handle_t& out_guid, string_t& out_error)
		{
			if (entry.is_number_unsigned() || entry.is_number_integer())
			{
				out_guid = entry.get<resource_handle_t>();
				return true;
			}

			if (entry.is_string())
			{
				const string_t raw	 = entry.get<std::string>();
				const string_t lower = to_lower_copy(normalize_rel_path(raw));

				if (lower.empty() || lower == "default" || lower == "default_opaque")
				{
					out_guid = DEFAULT_OPAQUE_MATERIAL_ASSET_GUID;
					return true;
				}

				const editor_asset_manager_t& manager = editor_asset_manager_t::get();

				for (const auto& [asset_guid, asset] : manager.get_assets())
				{
					if (asset.descriptor != "material"_hs)
						continue;

					const string_t candidate = to_lower_copy(normalize_rel_path(asset.runtime.relative_path));

					if (candidate == lower || candidate == lower + ".sfg_asset")
					{
						out_guid = asset_guid;
						return true;
					}
				}

				out_error = "material asset not found: " + raw;
				return false;
			}

			out_error = "each entry in 'materials' must be a material asset GUID (integer) or relative path (string)";
			return false;
		}

		bool commit_component_paste(editor_world_handle_t world_hdl, entity_id_t entity, sid_t type_id, const void* comp_ptr, string_t& out_error)
		{
			ostream_t stream = {};

			if (!reflection_registry_t::get().type_to_stream(type_id, const_cast<void*>(comp_ptr), nullptr, stream) || stream.get_size() == 0)
			{
				out_error = "failed to serialize component stream";
				return false;
			}

			if (!editor_commands_component_t::paste(world_hdl, entity, type_id, stream.get_raw(), stream.get_size()))
			{
				out_error = "failed to commit component edit command";
				return false;
			}

			return true;
		}

		bool apply_transform_and_name(editor_world_handle_t world_hdl, world_t& world, entity_id_t entity, const nlohmann::json& params, const char* default_space, bool treat_name_as_rename, string_t& out_error)
		{
			const editor_entity_info_data_t prev	= editor_commands_entity_info_t::read(world, entity);
			editor_entity_info_data_t		post	= prev;
			bool							changed = false;

			const string_t space = to_lower_copy(params.value<std::string>("space", default_space));

			if (space != "local" && space != "world")
			{
				out_error = "space must be 'local' or 'world'";
				return false;
			}

			const bool use_world_space = space == "world";
			vec3f_t	   parent_pos	   = vec3f_t::zero;
			quat_t	   parent_rot	   = quat_t::identity;
			vec3f_t	   parent_scale	   = vec3f_t::one;
			mat4x3_t   parent_mat	   = mat4x3_t::identity;

			if (use_world_space)
				world.calculate_entity_parent_abs_transform(entity, parent_pos, parent_rot, parent_scale, parent_mat);

			const char* name_key = params.contains("new_name") ? "new_name" : (treat_name_as_rename && params.contains("name") ? "name" : nullptr);

			if (name_key != nullptr && params[name_key].is_string())
			{
				const string_t new_name = params[name_key].get<std::string>();

				if (!new_name.empty())
				{
					const size_t n = std::min<size_t>(new_name.size(), EDITOR_ENTITY_INFO_NAME_SIZE - 1);
					SFG_MEMSET(post.name, 0, sizeof(post.name));
					SFG_MEMCPY(post.name, new_name.data(), n);
					changed = true;
				}
			}

			if (params.contains("position"))
			{
				vec3f_t pos = vec3f_t::zero;

				if (!parse_vec3(params["position"], pos))
				{
					out_error = "invalid 'position' (expected [x, y, z] or {x, y, z})";
					return false;
				}

				post.pos = use_world_space ? world_t::abs_pos_to_local(pos, parent_mat) : pos;
				changed	 = true;
			}

			if (params.contains("rotation_quat"))
			{
				quat_t rot = quat_t::identity;

				if (!parse_quat(params["rotation_quat"], rot))
				{
					out_error = "invalid 'rotation_quat' (expected [x, y, z, w] or {x, y, z, w})";
					return false;
				}

				post.rot = use_world_space ? world_t::abs_rot_to_local(rot, parent_rot).normalized() : rot;
				changed	 = true;
			}
			else if (params.contains("rotation_euler_degrees"))
			{
				vec3f_t euler = vec3f_t::zero;

				if (!parse_vec3(params["rotation_euler_degrees"], euler))
				{
					out_error = "invalid 'rotation_euler_degrees' (expected [pitch_x, yaw_y, roll_z])";
					return false;
				}

				const quat_t rot = quat_t::from_euler(euler.x, euler.y, euler.z).normalized();
				post.rot		 = use_world_space ? world_t::abs_rot_to_local(rot, parent_rot).normalized() : rot;
				changed			 = true;
			}

			if (params.contains("scale"))
			{
				vec3f_t scl = vec3f_t::one;

				if (!parse_vec3(params["scale"], scl))
				{
					out_error = "invalid 'scale' (expected [x, y, z] or {x, y, z})";
					return false;
				}

				post.scale = use_world_space ? world_t::abs_scale_to_local(scl, parent_scale) : scl;
				changed	   = true;
			}

			if (changed)
			{
				if (!editor_commands_entity_info_t::edit(world_hdl, {.data = &entity, .size = 1}, {.data = &prev, .size = 1}, {.data = &post, .size = 1}, true))
				{
					out_error = "failed to apply entity transform/name edit";
					return false;
				}

				world.update_world_transforms();
			}

			if (params.contains("enabled") && params["enabled"].is_boolean())
			{
				const bool recurse = params.value<bool>("recurse_children", true);
				world.set_entity_enabled(entity, params["enabled"].get<bool>(), recurse);
				editor_world_controller_t::get().mark_world_dirty(world_hdl);
			}

			return true;
		}

		bool apply_brush_fields_from_json(const nlohmann::json& params, component_blockout_brush_t& brush, bool& out_changed, string_t& out_error)
		{
			out_changed = false;

			if (params.contains("shape"))
			{
				if (!params["shape"].is_string() || !parse_shape(params["shape"].get<std::string>(), brush.shape))
				{
					out_error = "invalid 'shape' (expected box, ramp, stairs, cylinder, arch, or poly_extrude)";
					return false;
				}

				out_changed = true;
			}

			if (params.contains("size"))
			{
				vec3f_t size = vec3f_t::one;

				if (!parse_vec3(params["size"], size))
				{
					out_error = "invalid 'size' (expected [width_x, height_y, depth_z])";
					return false;
				}

				brush.size	= vec3f_t(math::max(size.x, 0.05f), math::max(size.y, 0.05f), math::max(size.z, 0.05f));
				out_changed = true;
			}

			if (params.contains("curve"))
			{
				if (!params["curve"].is_number())
				{
					out_error = "invalid 'curve' (expected number in [-1, 1])";
					return false;
				}

				brush.curve = math::clamp(params["curve"].get<f32>(), -1.0f, 1.0f);
				out_changed = true;
			}

			if (params.contains("bowl_curve"))
			{
				if (!params["bowl_curve"].is_number())
				{
					out_error = "invalid 'bowl_curve' (expected number in [-1, 1])";
					return false;
				}

				brush.bowl_curve = math::clamp(params["bowl_curve"].get<f32>(), -1.0f, 1.0f);
				out_changed		 = true;
			}

			if (params.contains("inner_radius"))
			{
				if (!params["inner_radius"].is_number())
				{
					out_error = "invalid 'inner_radius' (expected non-negative number)";
					return false;
				}

				brush.inner_radius = math::max(params["inner_radius"].get<f32>(), 0.0f);
				out_changed		   = true;
			}

			if (params.contains("sweep_degrees"))
			{
				if (!params["sweep_degrees"].is_number())
				{
					out_error = "invalid 'sweep_degrees' (expected number in [15, 360])";
					return false;
				}

				brush.sweep_degrees = math::clamp(params["sweep_degrees"].get<f32>(), 15.0f, 360.0f);
				out_changed			= true;
			}

			if (params.contains("arch_height"))
			{
				if (!params["arch_height"].is_number())
				{
					out_error = "invalid 'arch_height' (expected number in [0.1, 0.9])";
					return false;
				}

				brush.arch_height = math::clamp(params["arch_height"].get<f32>(), 0.1f, 0.9f);
				out_changed		  = true;
			}

			if (params.contains("arch_wall_thickness"))
			{
				if (!params["arch_wall_thickness"].is_number())
				{
					out_error = "invalid 'arch_wall_thickness' (expected positive number)";
					return false;
				}

				brush.arch_wall_thickness = math::max(params["arch_wall_thickness"].get<f32>(), 0.05f);
				out_changed				  = true;
			}

			if (params.contains("arch_mode"))
			{
				if (!params["arch_mode"].is_string() || !parse_arch_mode(params["arch_mode"].get<std::string>(), brush.arch_mode))
				{
					out_error = "invalid 'arch_mode' (expected frame_wall or solid_plug)";
					return false;
				}

				out_changed = true;
			}

			if (params.contains("bevel_size"))
			{
				if (!params["bevel_size"].is_number())
				{
					out_error = "invalid 'bevel_size' (expected non-negative number)";
					return false;
				}

				brush.bevel_size = math::max(params["bevel_size"].get<f32>(), 0.0f);
				out_changed		 = true;
			}

			if (params.contains("step_count"))
			{
				if (!params["step_count"].is_number_integer())
				{
					out_error = "invalid 'step_count' (expected integer in [1, 64])";
					return false;
				}

				brush.step_count = static_cast<u16>(math::clamp(params["step_count"].get<i32>(), 1, 64));
				out_changed		 = true;
			}

			if (params.contains("stair_style"))
			{
				if (!params["stair_style"].is_string() || !parse_stair_style(params["stair_style"].get<std::string>(), brush.stair_style))
				{
					out_error = "invalid 'stair_style' (expected solid or floating)";
					return false;
				}

				out_changed = true;
			}

			if (params.contains("stair_slab_thickness"))
			{
				if (!params["stair_slab_thickness"].is_number())
				{
					out_error = "invalid 'stair_slab_thickness' (expected positive number)";
					return false;
				}

				brush.stair_slab_thickness = math::max(params["stair_slab_thickness"].get<f32>(), 0.05f);
				out_changed				   = true;
			}

			if (params.contains("segments"))
			{
				if (!params["segments"].is_number_integer())
				{
					out_error = "invalid 'segments' (expected integer in [3, 64])";
					return false;
				}

				brush.segments = static_cast<u16>(math::clamp(params["segments"].get<i32>(), 3, 64));
				out_changed	   = true;
			}

			if (params.contains("poly_points"))
			{
				const nlohmann::json& pts = params["poly_points"];

				if (!pts.is_array() || pts.size() < 3 || pts.size() > component_blockout_brush_t::MAX_POLY_POINTS)
				{
					out_error = "invalid 'poly_points' (expected array of 3 to 24 points)";
					return false;
				}

				brush.poly_points.resize(0);

				for (const nlohmann::json& pt : pts)
				{
					blockout_poly_point_t out_pt = {};

					if (pt.is_array())
					{
						if (!parse_vec2(pt, out_pt.position))
						{
							out_error = "invalid poly_points entry (expected [x, z] or {x, z, fillet_radius?})";
							return false;
						}
					}
					else if (pt.is_object())
					{
						if (pt.contains("position"))
						{
							if (!parse_vec2(pt["position"], out_pt.position))
							{
								out_error = "invalid poly_points.position (expected [x, z] or {x, y})";
								return false;
							}
						}
						else if (!parse_vec2(pt, out_pt.position))
						{
							out_error = "invalid poly_points object (expected {x, z} or {position: [x, z]})";
							return false;
						}

						if (pt.contains("fillet_radius"))
						{
							if (!pt["fillet_radius"].is_number())
							{
								out_error = "invalid poly_points.fillet_radius (expected non-negative number)";
								return false;
							}

							out_pt.fillet_radius = math::max(pt["fillet_radius"].get<f32>(), 0.0f);
						}
					}
					else
					{
						out_error = "invalid poly_points entry";
						return false;
					}

					brush.poly_points.push_back(out_pt);
				}

				out_changed = true;
			}

			if (params.contains("uv_mode"))
			{
				if (!params["uv_mode"].is_string() || !parse_uv_mode(params["uv_mode"].get<std::string>(), brush.uv_mode))
				{
					out_error = "invalid 'uv_mode' (expected local_box or world_box)";
					return false;
				}

				out_changed = true;
			}

			if (params.contains("uv_scale"))
			{
				if (!parse_vec2(params["uv_scale"], brush.uv_scale))
				{
					out_error = "invalid 'uv_scale' (expected [u, v] or {x, y})";
					return false;
				}

				out_changed = true;
			}

			if (params.contains("uv_offset"))
			{
				if (!parse_vec2(params["uv_offset"], brush.uv_offset))
				{
					out_error = "invalid 'uv_offset' (expected [u, v] or {x, y})";
					return false;
				}

				out_changed = true;
			}

			if (params.contains("uv_rotation"))
			{
				if (!params["uv_rotation"].is_number())
				{
					out_error = "invalid 'uv_rotation' (expected number in degrees)";
					return false;
				}

				brush.uv_rotation = params["uv_rotation"].get<f32>();
				out_changed		  = true;
			}

			if (params.contains("auto_collider"))
			{
				if (!params["auto_collider"].is_boolean())
				{
					out_error = "invalid 'auto_collider' (expected boolean)";
					return false;
				}

				brush.auto_collider = params["auto_collider"].get<bool>();
				out_changed			= true;
			}

			if (params.contains("smooth_stair_collision"))
			{
				if (!params["smooth_stair_collision"].is_boolean())
				{
					out_error = "invalid 'smooth_stair_collision' (expected boolean)";
					return false;
				}

				brush.smooth_stair_collision = params["smooth_stair_collision"].get<bool>();
				out_changed					 = true;
			}

			auto apply_slot = [&](const char* key, u8& dst) -> bool {
				if (!params.contains(key))
					return true;

				if (!params[key].is_number_integer())
				{
					out_error = string_t("invalid '") + key + "' (expected integer in [0, 7])";
					return false;
				}

				dst			= static_cast<u8>(math::clamp(params[key].get<i32>(), 0, 7));
				out_changed = true;
				return true;
			};

			if (!apply_slot("material_slot_top", brush.material_slot_top) || !apply_slot("material_slot_side", brush.material_slot_side) || !apply_slot("material_slot_bottom", brush.material_slot_bottom))
				return false;

			if (brush.shape == blockout_shape_e::poly_extrude && brush.poly_points.size() < 3)
			{
				editor_blockout_mesh_builder_t::ensure_default_poly_points(brush);
				out_changed = true;
			}

			return true;
		}

		bool apply_renderer_overrides(editor_world_handle_t world_hdl, world_t& world, entity_id_t entity, const nlohmann::json& params, string_t& out_error)
		{
			const bool has_materials = params.contains("materials");
			const bool has_shadows	 = params.contains("cast_shadows");
			const bool has_gi		 = params.contains("dynamic_gi");

			if (!has_materials && !has_shadows && !has_gi)
				return true;

			ecs_component_table_t& mesh_table = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);

			if (!mesh_table.has(entity))
				return true;

			component_mesh_renderer_t updated = mesh_table.get_as_const<component_mesh_renderer_t>(entity);

			if (has_materials)
			{
				if (!params["materials"].is_array() || params["materials"].empty())
				{
					out_error = "invalid 'materials' (expected non-empty array of material GUIDs or relative paths)";
					return false;
				}

				updated.materials.resize(0);

				for (const nlohmann::json& entry : params["materials"])
				{
					if (updated.materials.size() >= updated.materials.capacity)
						break;

					resource_handle_t mat_guid = NULL_RESOURCE_HANDLE;

					if (!resolve_material_handle(entry, mat_guid, out_error))
						return false;

					updated.materials.push_back(mat_guid);
				}
			}

			if (has_shadows)
			{
				if (!params["cast_shadows"].is_boolean())
				{
					out_error = "invalid 'cast_shadows' (expected boolean)";
					return false;
				}

				updated.cast_shadows = params["cast_shadows"].get<bool>();
			}

			if (has_gi)
			{
				if (!params["dynamic_gi"].is_boolean())
				{
					out_error = "invalid 'dynamic_gi' (expected boolean)";
					return false;
				}

				updated.dynamic_gi = params["dynamic_gi"].get<bool>();
			}

			return commit_component_paste(world_hdl, entity, type_id_t<component_mesh_renderer_t>::value, &updated, out_error);
		}

		nlohmann::json serialize_brush_recipe(const component_blockout_brush_t& brush)
		{
			nlohmann::json j			= nlohmann::json::object();
			j["shape"]					= shape_to_string(brush.shape);
			j["size"]					= vec3_to_json(brush.size);
			j["uv_mode"]				= uv_mode_to_string(brush.uv_mode);
			j["uv_scale"]				= vec2_to_json(brush.uv_scale);
			j["uv_offset"]				= vec2_to_json(brush.uv_offset);
			j["uv_rotation"]			= brush.uv_rotation;
			j["curve"]					= brush.curve;
			j["bowl_curve"]				= brush.bowl_curve;
			j["inner_radius"]			= brush.inner_radius;
			j["sweep_degrees"]			= brush.sweep_degrees;
			j["arch_height"]			= brush.arch_height;
			j["arch_wall_thickness"]	= brush.arch_wall_thickness;
			j["arch_mode"]				= arch_mode_to_string(brush.arch_mode);
			j["bevel_size"]				= brush.bevel_size;
			j["step_count"]				= brush.step_count;
			j["stair_style"]			= stair_style_to_string(brush.stair_style);
			j["stair_slab_thickness"]	= brush.stair_slab_thickness;
			j["segments"]				= brush.segments;
			j["material_slot_top"]		= brush.material_slot_top;
			j["material_slot_side"]		= brush.material_slot_side;
			j["material_slot_bottom"]	= brush.material_slot_bottom;
			j["auto_collider"]			= brush.auto_collider;
			j["smooth_stair_collision"] = brush.smooth_stair_collision;

			if (brush.shape == blockout_shape_e::poly_extrude)
			{
				nlohmann::json pts = nlohmann::json::array();

				for (const blockout_poly_point_t& pt : brush.poly_points)
				{
					pts.push_back({
						{"x", pt.position.x},
						{"z", pt.position.y},
						{"fillet_radius", pt.fillet_radius},
					});
				}

				j["poly_points"] = pts;
			}

			return j;
		}

		nlohmann::json serialize_mesh_stats(const world_t& world, entity_id_t entity)
		{
			mesh_def_t					 mesh_def = {};
			physics_collision_mesh_def_t col_def  = {};
			bool						 has_col  = false;
			nlohmann::json				 stats	  = nlohmann::json::object();

			if (!editor_blockout_controller_t::evaluate_entity_defs(world, entity, false, mesh_def, &col_def, has_col))
			{
				stats["valid"] = false;
				return stats;
			}

			size_t total_verts = 0;
			size_t total_tris  = 0;

			for (const primitive_static_def_t& prim : mesh_def.static_primitives)
			{
				total_verts += prim.vertices.size();
				total_tris += prim.indices.size() / 3;
			}

			stats["valid"]					  = true;
			stats["vertex_count"]			  = total_verts;
			stats["triangle_count"]			  = total_tris;
			stats["submesh_count"]			  = mesh_def.static_primitives.size();
			stats["local_bounds_min"]		  = vec3_to_json(mesh_def.local_bounds.bounds_min);
			stats["local_bounds_max"]		  = vec3_to_json(mesh_def.local_bounds.bounds_max);
			stats["has_collision"]			  = has_col;
			stats["collision_triangle_count"] = has_col ? (col_def.indices.size() / 3) : 0u;
			return stats;
		}

		nlohmann::json serialize_blockout_entity(const world_t& world, entity_id_t entity, bool include_stats)
		{
			const ecs_component_table_t& brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);
			const ecs_component_table_t& mesh_table	 = world.get_component_table(type_id_t<component_mesh_renderer_t>::value);
			const ecs_component_table_t& phys_table	 = world.get_component_table(type_id_t<component_physical_t>::value);
			const entity_id_t			 parent_id	 = world.get_entity_parent(entity);

			vec3f_t	 abs_pos   = vec3f_t::zero;
			quat_t	 abs_rot   = quat_t::identity;
			vec3f_t	 abs_scale = vec3f_t::one;
			mat4x3_t abs_mat   = mat4x3_t::identity;
			world.calculate_entity_abs_transform(entity, abs_pos, abs_rot, abs_scale, abs_mat);

			nlohmann::json out				= nlohmann::json::object();
			out["guid"]						= world.get_entity_guid(entity);
			out["name"]						= world.get_entity_name(entity);
			out["enabled"]					= world.is_entity_enabled(entity);
			out["parent_guid"]				= (parent_id != NULL_ENTITY_ID && world.is_alive(parent_id)) ? world.get_entity_guid(parent_id) : NULL_ENTITY_GUID;
			out["local_position"]			= vec3_to_json(world.get_entity_pos_local(entity));
			out["local_rotation_euler_deg"] = vec3_to_json(quat_t::to_euler(world.get_entity_rot_local(entity)));
			out["local_scale"]				= vec3_to_json(world.get_entity_scale_local(entity));
			out["world_position"]			= vec3_to_json(abs_pos);

			if (brush_table.has(entity))
				out["brush"] = serialize_brush_recipe(brush_table.get_as_const<component_blockout_brush_t>(entity));

			if (mesh_table.has(entity))
			{
				const component_mesh_renderer_t& mr		   = mesh_table.get_as_const<component_mesh_renderer_t>(entity);
				const editor_asset_manager_t&	 assets	   = editor_asset_manager_t::get();
				nlohmann::json					 materials = nlohmann::json::array();

				for (resource_handle_t mat : mr.materials)
				{
					const editor_asset_t* asset = assets.find_asset(mat);
					materials.push_back({
						{"guid", mat},
						{"path", asset != nullptr ? asset->runtime.relative_path : (mat == DEFAULT_OPAQUE_MATERIAL_ASSET_GUID ? "default_opaque" : "")},
					});
				}

				out["derived_mesh_guid"] = mr.mesh;
				out["materials"]		 = materials;
				out["cast_shadows"]		 = mr.cast_shadows;
				out["dynamic_gi"]		 = mr.dynamic_gi;
			}
			else
				out["derived_mesh_guid"] = NULL_RESOURCE_HANDLE;

			if (phys_table.has(entity))
				out["derived_collision_guid"] = phys_table.get_as_const<component_physical_t>(entity).collision_mesh;
			else
				out["derived_collision_guid"] = NULL_RESOURCE_HANDLE;

			if (include_stats)
				out["mesh_stats"] = serialize_mesh_stats(world, entity);

			return out;
		}

		entity_id_t create_single_brush_from_json(editor_world_handle_t world_hdl, editor_world_t& editor_world, const nlohmann::json& params, entity_id_t default_parent, const char* default_space, string_t& out_error)
		{
			world_t&		 world = editor_world.get_world();
			blockout_shape_e shape = blockout_shape_e::box;

			if (params.contains("shape"))
			{
				if (!params["shape"].is_string() || !parse_shape(params["shape"].get<std::string>(), shape))
				{
					out_error = "invalid 'shape' (expected box, ramp, stairs, cylinder, arch, or poly_extrude)";
					return NULL_ENTITY_ID;
				}
			}

			vec3f_t size = {2.0f, 2.0f, 2.0f};

			if (params.contains("size"))
			{
				if (!parse_vec3(params["size"], size))
				{
					out_error = "invalid 'size' (expected [width_x, height_y, depth_z])";
					return NULL_ENTITY_ID;
				}

				size = vec3f_t(math::max(size.x, 0.05f), math::max(size.y, 0.05f), math::max(size.z, 0.05f));
			}

			entity_id_t			parent_id	= default_parent;
			const entity_guid_t parent_guid = params.value<entity_guid_t>("parent_guid", NULL_ENTITY_GUID);

			if (parent_guid != NULL_ENTITY_GUID)
			{
				parent_id = world.find_by_guid(parent_guid);

				if (parent_id == NULL_ENTITY_ID || !world.is_alive(parent_id))
				{
					out_error = "parent_guid not found";
					return NULL_ENTITY_ID;
				}
			}

			const entity_id_t entity = editor_blockout_tool_t::spawn_brush_entity(world_hdl, shape, vec3f_t::zero, size, parent_id);

			if (entity == NULL_ENTITY_ID)
			{
				out_error = "failed to spawn blockout brush";
				return NULL_ENTITY_ID;
			}

			if (!apply_transform_and_name(world_hdl, world, entity, params, default_space, true, out_error))
				return NULL_ENTITY_ID;

			ecs_component_table_t&	   brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);
			component_blockout_brush_t brush_copy  = brush_table.get_as_const<component_blockout_brush_t>(entity);
			bool					   changed	   = false;

			if (!apply_brush_fields_from_json(params, brush_copy, changed, out_error))
				return NULL_ENTITY_ID;

			if (changed)
			{
				if (!commit_component_paste(world_hdl, entity, type_id_t<component_blockout_brush_t>::value, &brush_copy, out_error))
					return NULL_ENTITY_ID;
			}

			world.update_world_transforms();

			if (!editor_world.get_blockout_controller().sync(world, false, &editor_world.get_edit_context()))
			{
				out_error = "Failed to generate blockout resources.";
				return NULL_ENTITY_ID;
			}

			if (!apply_renderer_overrides(world_hdl, world, entity, params, out_error))
				return NULL_ENTITY_ID;

			return entity;
		}

		bool handle_blockout_list(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			const world_t&				 world		  = editor_world->get_world();
			const ecs_component_table_t& alive_table  = world.get_component_table(type_id_t<component_alive_t>::value);
			const ecs_component_table_t& brush_table  = world.get_component_table(type_id_t<component_blockout_brush_t>::value);
			const string_t				 filter_lower = to_lower_copy(params.value<std::string>("filter", ""));
			const string_t				 shape_str	  = params.value<std::string>("shape", "");
			const u32					 limit		  = std::clamp<u32>(params.value<u32>("limit", EDITOR_MCP_BLOCKOUT_DEFAULT_LIMIT), 1u, EDITOR_MCP_BLOCKOUT_MAX_LIMIT);
			const u32					 offset		  = params.value<u32>("offset", 0u);

			blockout_shape_e shape_filter	  = blockout_shape_e::box;
			bool			 has_shape_filter = false;

			if (!shape_str.empty())
			{
				if (!parse_shape(shape_str, shape_filter))
				{
					out_error = "invalid 'shape' filter";
					return false;
				}

				has_shape_filter = true;
			}

			frame_vector_t<entity_id_t>		matched = {};
			const ecs_component_table_ref_t refs[]	= {alive_table.ref(), brush_table.ref()};

			for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
			{
				const component_blockout_brush_t& brush = row.get<component_blockout_brush_t>(1);

				if (has_shape_filter && brush.shape != shape_filter)
					continue;

				const char* name = world.get_entity_name(row.id);

				if (!filter_lower.empty() && to_lower_copy(name != nullptr ? name : "").find(filter_lower) == string_t::npos)
					continue;

				matched.push_back(row.id);
			}

			const u32	   total = static_cast<u32>(matched.size());
			const u32	   start = std::min(offset, total);
			const u32	   end	 = std::min(start + limit, total);
			nlohmann::json items = nlohmann::json::array();

			for (u32 i = start; i < end; ++i)
				items.push_back(serialize_blockout_entity(world, matched[i], false));

			out_result			  = nlohmann::json::object();
			out_result["total"]	  = total;
			out_result["offset"]  = start;
			out_result["count"]	  = items.size();
			out_result["entries"] = items;
			return true;
		}

		bool handle_blockout_get(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			const ecs_component_table_t& brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);

			if (!brush_table.has(entity))
			{
				out_error = "entity does not have a blockout brush component";
				return false;
			}

			world.update_world_transforms();
			out_result = serialize_blockout_entity(world, entity, true);
			return true;
		}

		bool handle_blockout_create_brush(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			const entity_id_t entity = create_single_brush_from_json(world_hdl, *editor_world, params, NULL_ENTITY_ID, "world", out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
				static_cast<editor_panel_entities_t*>(panel)->refresh_entities();

			out_result = serialize_blockout_entity(editor_world->get_world(), entity, true);
			return true;
		}

		bool handle_blockout_update(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			ecs_component_table_t& brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);

			if (!brush_table.has(entity))
			{
				out_error = "entity does not have a blockout brush component";
				return false;
			}

			if (!apply_transform_and_name(world_hdl, world, entity, params, "local", false, out_error))
				return false;

			component_blockout_brush_t brush_copy = brush_table.get_as_const<component_blockout_brush_t>(entity);
			bool					   changed	  = false;

			if (!apply_brush_fields_from_json(params, brush_copy, changed, out_error))
				return false;

			if (changed)
			{
				if (!commit_component_paste(world_hdl, entity, type_id_t<component_blockout_brush_t>::value, &brush_copy, out_error))
					return false;
			}

			if (!apply_renderer_overrides(world_hdl, world, entity, params, out_error))
				return false;

			world.update_world_transforms();

			if (!editor_world->get_blockout_controller().sync(world, false, &editor_world->get_edit_context()))
			{
				out_error = "Failed to generate blockout resources.";
				return false;
			}

			out_result = serialize_blockout_entity(world, entity, true);
			return true;
		}

		bool handle_blockout_bake(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			world_t&		  world	 = editor_world->get_world();
			const entity_id_t entity = resolve_entity(world, params, out_error);

			if (entity == NULL_ENTITY_ID)
				return false;

			const ecs_component_table_t& brush_table = world.get_component_table(type_id_t<component_blockout_brush_t>::value);

			if (!brush_table.has(entity))
			{
				out_error = "entity does not have a blockout brush component";
				return false;
			}

			world.update_world_transforms();
			blockout_bake_result_t bake_result = {};

			if (!editor_blockout_controller_t::bake_entity_to_static_mesh(world_hdl, entity, &bake_result))
			{
				out_error = "failed to bake blockout entity to static mesh";
				return false;
			}

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
				static_cast<editor_panel_entities_t*>(panel)->refresh_entities();

			out_result							  = nlohmann::json::object();
			out_result["target_entity_guid"]	  = bake_result.target_entity != NULL_ENTITY_ID && world.is_alive(bake_result.target_entity) ? world.get_entity_guid(bake_result.target_entity) : NULL_ENTITY_GUID;
			out_result["target_entity_name"]	  = bake_result.target_entity != NULL_ENTITY_ID && world.is_alive(bake_result.target_entity) ? world.get_entity_name(bake_result.target_entity) : "";
			out_result["mesh_asset_guid"]		  = bake_result.mesh_asset_guid;
			out_result["mesh_relative_path"]	  = bake_result.mesh_relative_path;
			out_result["collision_asset_guid"]	  = bake_result.collision_asset_guid;
			out_result["collision_relative_path"] = bake_result.collision_relative_path;
			return true;
		}

		bool handle_blockout_tool_state(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			editor_world_handle_t world_hdl	   = {};
			editor_world_t*		  editor_world = nullptr;

			if (!require_main_world(world_hdl, editor_world, out_error))
				return false;

			editor_blockout_tool_t& tool = editor_world->get_blockout_tool();

			if (params.contains("enabled"))
			{
				if (!params["enabled"].is_boolean())
				{
					out_error = "invalid 'enabled' (expected boolean)";
					return false;
				}

				tool.set_enabled(params["enabled"].get<bool>());
			}

			if (params.contains("mode"))
			{
				editor_blockout_tool_mode_e mode = editor_blockout_tool_mode_e::select_edit;

				if (!params["mode"].is_string() || !parse_tool_mode(params["mode"].get<std::string>(), mode))
				{
					out_error = "invalid 'mode' (expected select_edit, place_box, place_ramp, place_stairs, place_cylinder, place_arch, or draw_poly)";
					return false;
				}

				tool.set_mode(mode);
			}

			out_result				 = nlohmann::json::object();
			out_result["enabled"]	 = tool.is_enabled();
			out_result["mode"]		 = tool_mode_to_string(tool.get_mode());
			out_result["drawing"]	 = tool.is_drawing_active();
			out_result["generation"] = tool.get_state_generation();
			return true;
		}
	}

	bool editor_mcp_dispatch_blockout_method(const string_t& method, const nlohmann::json& params, bool& out_ok, nlohmann::json& out_result, string_t& out_error)
	{
		if (method == "blockout_list")
		{
			out_ok = handle_blockout_list(params, out_result, out_error);
			return true;
		}

		if (method == "blockout_get")
		{
			out_ok = handle_blockout_get(params, out_result, out_error);
			return true;
		}

		if (method == "blockout_create_brush")
		{
			out_ok = handle_blockout_create_brush(params, out_result, out_error);
			return true;
		}

		if (method == "blockout_update")
		{
			out_ok = handle_blockout_update(params, out_result, out_error);
			return true;
		}

		if (method == "blockout_bake")
		{
			out_ok = handle_blockout_bake(params, out_result, out_error);
			return true;
		}

		if (method == "blockout_tool_state")
		{
			out_ok = handle_blockout_tool_state(params, out_result, out_error);
			return true;
		}

		return false;
	}
}
