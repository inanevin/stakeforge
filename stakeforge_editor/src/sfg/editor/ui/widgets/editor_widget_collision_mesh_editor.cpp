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

#include "editor/ui/widgets/editor_widget_collision_mesh_editor.hpp"
#include "editor/assets_v2/editor_asset_manager_v2.hpp"
#include "editor/commands/editor_commands_asset_cook_options.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_util.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/aabb.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_debug_draw.hpp>
#include <sfg/core/runtime/world/world_init_config.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		constexpr u32 COLLISION_VIEWER_DEBUG_TRIANGLE_INDEX_MAX = 164000 / 3 * 3;
	}

	void editor_widget_collision_mesh_editor_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "collision_mesh_editor");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		root_in.pos_mode_y		 = ui::pos_mode_e::flow;
		root_in.pos_value		 = {0.0f, 0.0f};
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value		 = {1.0f, 1.0f};
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;

		_top_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_top_pane, "collision_mesh_editor_top_pane");
		tree.attach(_root, _top_pane);

		ui::layout_in_t& top_in = tree.in(_top_pane);
		top_in.flow				= ui::flow_e::column;
		top_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		top_in.size_mode_y		= ui::axis_mode_e::sum_children;
		top_in.size_value		= {1.0f, 1.0f};
		top_in.child_spacing	= 0.0f;

		editor_misc_widgets_t::make_section_label(ui, _top_pane, "Collision Mesh");

		_vertex_count_value	  = append_property_value_row("Vertices");
		_index_count_value	  = append_property_value_row("Indices");
		_triangle_count_value = append_property_value_row("Total Triangles");

		editor_misc_widgets_t::make_section_label(ui, _root, "Cook Options");
		_reflection.init(ui, _root, {});

		_preview_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_preview_pane, "collision_mesh_editor_preview_pane");
		tree.attach(_root, _preview_pane);

		ui::layout_in_t& preview_in = tree.in(_preview_pane);
		preview_in.flow				= ui::flow_e::none;
		preview_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		preview_in.size_mode_y		= ui::axis_mode_e::fixed;
		preview_in.size_value		= {1.0f, theme.item_height * 22.0f};

		ui::vg_rect_paint_t preview_rect = {};
		preview_rect.fill_color_a		 = theme.color_frame;
		preview_rect.fill_color_b		 = theme.color_frame;
		paint.set_rect(_preview_pane, preview_rect);

		_world_view.init(ui, _preview_pane);
		tree.set_visible(_preview_pane, false, false);

		refresh_info();
	}

	void editor_widget_collision_mesh_editor_t::uninit()
	{
		clear_edit();
		unload_preview_resource();
		destroy_preview_world();
		_world_view.uninit();
		_reflection.uninit();
		_ui->deallocate_widget(_root);

		_configs.resize(0);
		_collision_mesh_ids.resize(0);
		_field_states.resize(0);
		_vertex_count_text.resize(0);
		_index_count_text.resize(0);
		_triangle_count_text.resize(0);

		_ui					  = nullptr;
		_preview_guid		  = NULL_SID;
		_display_offset		  = vec3f_t::zero;
		_root				  = NULL_WIDGET;
		_top_pane			  = NULL_WIDGET;
		_preview_pane		  = NULL_WIDGET;
		_vertex_count_value	  = NULL_WIDGET;
		_index_count_value	  = NULL_WIDGET;
		_triangle_count_value = NULL_WIDGET;
		_block_edits		  = false;
	}

	void editor_widget_collision_mesh_editor_t::set_collision_meshes(span_t<const sid_t> collision_meshes)
	{
		clear_edit();
		_configs.resize(0);
		_collision_mesh_ids.resize(0);
		_block_edits = false;
		_configs.reserve(collision_meshes.size);
		_collision_mesh_ids.reserve(collision_meshes.size);

		const editor_asset_manager_v2_t& assets = editor_asset_manager_v2_t::get();

		for (size_t i = 0; i < collision_meshes.size; ++i)
		{
			const sid_t				 asset_id = collision_meshes.data[i];
			const editor_asset_v2_t* asset	  = assets.find_asset(asset_id);

			if (asset == nullptr || asset->descriptor != "physics_collision_mesh"_hs)
				continue;

			physics_collision_mesh_cook_config_t config = {};

			if (!asset->cook_options.empty())
			{
				const nlohmann::json options = nlohmann::json::parse(asset->cook_options, nullptr, false);

				if (options.is_discarded() || !options.is_object())
				{
					SFG_ERR("invalid collision mesh cook options JSON for asset {0}", asset_id);
					continue;
				}

				if (!reflection_registry_t::get().type_from_json(type_id_t<physics_collision_mesh_cook_config_t>::value, &config, nullptr, options))
				{
					SFG_ERR("failed to deserialize collision mesh cook options for asset {0}", asset_id);
					continue;
				}
			}

			if (asset->runtime.is_engine_asset)
				_block_edits = true;

			_collision_mesh_ids.push_back(asset_id);
			_configs.push_back(config);
		}

		const sid_t next_preview = _collision_mesh_ids.size() == 1 ? _collision_mesh_ids[0] : NULL_SID;

		if (next_preview == NULL_SID)
		{
			unload_preview_resource();
			_preview_guid = NULL_SID;
			destroy_preview_world();

			if (_ui != nullptr)
				_ui->get_tree().set_visible(_preview_pane, false, false);
		}
		else
		{
			const bool changed = _preview_guid != next_preview || _world.is_null();

			if (_preview_guid != next_preview)
				unload_preview_resource();

			_preview_guid = next_preview;

			if (_ui != nullptr)
				_ui->get_tree().set_visible(_preview_pane, true, false);

			if (_world.is_null())
				create_preview_world();

			if (changed || !_preview_loaded)
			{
				load_preview_resource();
				fit_preview_camera();
			}
		}

		refresh_cook_options();
		refresh_info();
	}

	void editor_widget_collision_mesh_editor_t::clear_collision_meshes()
	{
		set_collision_meshes({});
	}

	void editor_widget_collision_mesh_editor_t::refresh_preview()
	{
		if (_preview_guid != NULL_SID && !_world.is_null())
		{
			if (!_preview_loaded)
				load_preview_resource();

			fit_preview_camera();
		}

		refresh_info();
	}

	void editor_widget_collision_mesh_editor_t::create_preview_world()
	{
		if (!_world.is_null())
			return;

		vec2u16_t render_resolution = vec2u16_t(512, 512);

		if (_ui != nullptr && _preview_pane != NULL_WIDGET)
		{
			const ui::layout_out_t& out = _ui->get_tree().out(_preview_pane);

			if (out.size.x >= 64.0f && out.size.y >= 64.0f)
				render_resolution = vec2u16_t(static_cast<u16>(out.size.x), static_cast<u16>(out.size.y));
		}

		const world_config_t init_config{
			.world			= world_init_config_t::make_preview(render_resolution),
			.render_context = world_render_context_config_t::make_preview(render_resolution),
		};

		editor_world_controller_t& controller = editor_world_controller_t::get();

		_world = controller.create_world(init_config, editor_world_camera_type_e::orbit, editor_world_edit_type_e::view_with_debug, on_preview_world_tick, this);

		editor_world_t* const editor_world = controller.get_editor_world(_world);

		_environment_entity = editor_world_util_t::install_default_scene_dark_ambient(editor_world->get_world());

		_world_view.set_edit_world(_world);
	}

	void editor_widget_collision_mesh_editor_t::destroy_preview_world()
	{
		if (_world.is_null())
			return;

		_world_view.set_edit_world({});
		editor_world_controller_t::get().destroy_world(_world);

		_world				= {};
		_environment_entity = NULL_ENTITY_ID;
		_display_offset		= vec3f_t::zero;
	}

	void editor_widget_collision_mesh_editor_t::load_preview_resource()
	{
		if (_preview_guid == NULL_SID || _preview_loaded)
			return;

		_preview_failed = resource_manager_t::get().load_resource(_preview_guid, resource_type_e::physics_collision_mesh) == resource_state_e::failed;
		_preview_loaded = !_preview_failed;
	}

	void editor_widget_collision_mesh_editor_t::unload_preview_resource()
	{
		if (_preview_loaded && _preview_guid != NULL_SID)
			resource_manager_t::get().unload_resource(_preview_guid);

		_preview_loaded = false;
		_preview_failed = false;
		_display_offset = vec3f_t::zero;
	}

	void editor_widget_collision_mesh_editor_t::fit_preview_camera()
	{
		if (!_preview_loaded || _preview_guid == NULL_SID || _world.is_null())
			return;

		const physics_collision_mesh_runtime_t* collision_mesh = resource_manager_t::get().find_runtime<physics_collision_mesh_runtime_t>(_preview_guid);

		if (collision_mesh == nullptr || collision_mesh->vertex_count == 0)
			return;

		const vec3f_t* vertices	  = resource_manager_t::get().get_memory().get<vec3f_t>(collision_mesh->vertices);
		vec3f_t		   bounds_min = vertices[0];
		vec3f_t		   bounds_max = vertices[0];

		for (u32 i = 1; i < collision_mesh->vertex_count; ++i)
		{
			bounds_min = vec3f_t::min(bounds_min, vertices[i]);
			bounds_max = vec3f_t::max(bounds_max, vertices[i]);
		}

		const vec3f_t center = (bounds_min + bounds_max) * 0.5f;
		_display_offset		 = vec3f_t(-center.x, -bounds_min.y, -center.z);

		const aabb_t display_bounds(bounds_min + _display_offset, bounds_max + _display_offset);

		editor_world_controller_t::get().get_editor_world(_world)->fit_camera_to_bounds(display_bounds);
	}

	void editor_widget_collision_mesh_editor_t::refresh_info()
	{
		if (_ui == nullptr)
			return;

		_vertex_count_text	 = "-";
		_index_count_text	 = "-";
		_triangle_count_text = "-";

		bool failed = false;

		if (_preview_guid != NULL_SID)
		{
			const physics_collision_mesh_runtime_t* collision_mesh = _preview_loaded ? resource_manager_t::get().find_runtime<physics_collision_mesh_runtime_t>(_preview_guid) : nullptr;

			if (collision_mesh != nullptr)
			{
				_vertex_count_text	 = std::to_string(collision_mesh->vertex_count);
				_index_count_text	 = std::to_string(collision_mesh->index_count);
				_triangle_count_text = std::to_string(collision_mesh->index_count / 3);
			}
			else
			{
				_vertex_count_text = "Failed";
				failed			   = true;
			}
		}

		_ui->set_widget_text(_vertex_count_value, _vertex_count_text.c_str());
		_ui->set_widget_text(_index_count_value, _index_count_text.c_str());
		_ui->set_widget_text(_triangle_count_value, _triangle_count_text.c_str());

		ui::paint_layer_t&		  paint		  = _ui->get_paint();
		const editor_theme_t&	  theme		  = editor_theme_t::get();
		const ui::vg_text_style_t value_paint = {
			.font		 = theme.font_default,
			.color		 = failed ? theme.color_accent_warn : theme.color_text0,
			.point_size	 = theme.text_default_px_size,
			.spacing	 = 0,
			.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
		};

		paint.set_text(_vertex_count_value, _ui->widget_text(_vertex_count_value), _ui->widget_text_len(_vertex_count_value), value_paint);
		paint.set_text(_index_count_value, _ui->widget_text(_index_count_value), _ui->widget_text_len(_index_count_value), value_paint);
		paint.set_text(_triangle_count_value, _ui->widget_text(_triangle_count_value), _ui->widget_text_len(_triangle_count_value), value_paint);
	}

	void editor_widget_collision_mesh_editor_t::refresh_cook_options()
	{
		if (_ui == nullptr)
			return;

		if (_configs.empty())
		{
			_reflection.set_reflection({});
			return;
		}

		editor_widget_callbacks_t callbacks = {};
		callbacks.edit_begin				= on_edit_begin;
		callbacks.edit_submitted			= on_edit_submitted;
		callbacks.user_data					= this;

		frame_vector_t<void*> objects = {};
		objects.reserve(_configs.size());

		for (physics_collision_mesh_cook_config_t& config : _configs)
			objects.push_back(&config);

		_reflection.set_reflection({
			.fold_states = &_field_states,
			.callbacks	 = callbacks,
			.objects	 = {.data = objects.data(), .size = objects.size()},
			.type_id	 = type_id_t<physics_collision_mesh_cook_config_t>::value,
			.block_edits = _block_edits,
		});
	}

	void editor_widget_collision_mesh_editor_t::begin_edit()
	{
		clear_edit();
		_edit_previous_configs.assign(_configs.begin(), _configs.end());
		_edit_ids.assign(_collision_mesh_ids.begin(), _collision_mesh_ids.end());
		_edit_active = true;
	}

	void editor_widget_collision_mesh_editor_t::submit_edit()
	{
		if (!_edit_active)
			return;

		frame_vector_t<string_t> previous_jsons = {};
		frame_vector_t<string_t> post_jsons		= {};
		previous_jsons.reserve(_edit_ids.size());
		post_jsons.reserve(_edit_ids.size());

		for (size_t i = 0; i < _edit_ids.size(); ++i)
		{
			nlohmann::json prev_json = nlohmann::json::object();
			nlohmann::json post_json = nlohmann::json::object();

			if (!reflection_registry_t::get().type_to_json(type_id_t<physics_collision_mesh_cook_config_t>::value, &_edit_previous_configs[i], nullptr, prev_json) ||
				!reflection_registry_t::get().type_to_json(type_id_t<physics_collision_mesh_cook_config_t>::value, &_configs[i], nullptr, post_json))
			{
				SFG_ERR("failed to serialize collision mesh cook options for asset {0}", _edit_ids[i]);
				clear_edit();
				return;
			}

			previous_jsons.push_back(prev_json.dump());
			post_jsons.push_back(post_json.dump());
		}

		editor_command_asset_cook_options_edit_t::edit({.data = _edit_ids.data(), .size = _edit_ids.size()}, {.data = previous_jsons.data(), .size = previous_jsons.size()}, {.data = post_jsons.data(), .size = post_jsons.size()});
		clear_edit();
	}

	void editor_widget_collision_mesh_editor_t::clear_edit()
	{
		_edit_previous_configs.resize(0);
		_edit_ids.resize(0);
		_edit_active = false;
	}

	ui::widget_id_t editor_widget_collision_mesh_editor_t::append_property_value_row(const char* label)
	{
		const editor_theme_t&		theme = editor_theme_t::get();
		const editor_property_row_t row	  = editor_misc_widgets_t::make_property_row_with_label(*_ui, _top_pane, label);
		const ui::widget_id_t		value = make_value_label(row.right);
		editor_dividers_t::add_divider_hor(*_ui, _top_pane, theme.divider_thickness * 2.0f, theme.color_frame, theme.color_frame, ui::vg_gradient_e::none);
		return value;
	}

	ui::widget_id_t editor_widget_collision_mesh_editor_t::make_value_label(ui::widget_id_t parent)
	{
		const editor_theme_t& theme = editor_theme_t::get();

		const ui::widget_id_t label = _ui->allocate_widget();
		_ui->set_widget_debug_name(label, "collision_mesh_editor_property_value");
		_ui->get_tree().attach(parent, label);

		ui::layout_in_t& label_in = _ui->get_tree().in(label);
		label_in.flags			  = ui::wf_visible;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;
		label_in.size_mode_x	  = ui::axis_mode_e::fill;
		label_in.size_mode_y	  = ui::axis_mode_e::fixed;
		label_in.size_value		  = {1.0f, theme.text_default_px_size};

		_ui->set_widget_text(label, "");
		_ui->get_paint().set_text(
			label, _ui->widget_text(label), _ui->widget_text_len(label), {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		return label;
	}

	void editor_widget_collision_mesh_editor_t::on_preview_world_tick(world_t& world, f32, void* user_data)
	{
		const editor_widget_collision_mesh_editor_t& editor = *static_cast<const editor_widget_collision_mesh_editor_t*>(user_data);

		if (!editor._preview_loaded || editor._preview_guid == NULL_SID)
			return;

		const physics_collision_mesh_runtime_t* collision_mesh = resource_manager_t::get().find_runtime<physics_collision_mesh_runtime_t>(editor._preview_guid);

		if (collision_mesh == nullptr || collision_mesh->index_count < 3)
			return;

		const chunk_allocator_t& aux		 = resource_manager_t::get().get_memory();
		const vec3f_t*			 vertices	 = aux.get<vec3f_t>(collision_mesh->vertices);
		const primitive_index*	 indices	 = aux.get<primitive_index>(collision_mesh->indices);
		const u32				 index_count = math::min(collision_mesh->index_count, COLLISION_VIEWER_DEBUG_TRIANGLE_INDEX_MAX);

		world_debug_draw_t& debug_draw = world.get_debug_draw();
		const vec4f_t&		accent	   = editor_theme_t::get().color_accent1;
		const color_t		color(accent.x, accent.y, accent.z, accent.w);

		for (u32 i = 0; i < index_count; i += 3)
		{
			debug_draw.draw_triangle(vertices[indices[i]] + editor._display_offset, vertices[indices[i + 1]] + editor._display_offset, vertices[indices[i + 2]] + editor._display_offset, color);
		}
	}

	void editor_widget_collision_mesh_editor_t::on_edit_begin(void* user_data)
	{
		static_cast<editor_widget_collision_mesh_editor_t*>(user_data)->begin_edit();
	}

	void editor_widget_collision_mesh_editor_t::on_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_collision_mesh_editor_t*>(user_data)->submit_edit();
	}
}
