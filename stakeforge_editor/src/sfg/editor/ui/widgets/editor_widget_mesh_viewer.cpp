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

#include "editor/ui/widgets/editor_widget_mesh_viewer.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/assets/thumbnail/editor_asset_thumbnail_manager.hpp"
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
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_init_config.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_widget_mesh_viewer_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "mesh_viewer");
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
		ui.set_widget_debug_name(_top_pane, "mesh_viewer_top_pane");
		tree.attach(_root, _top_pane);

		ui::layout_in_t& top_in = tree.in(_top_pane);
		top_in.flow				= ui::flow_e::column;
		top_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		top_in.size_mode_y		= ui::axis_mode_e::sum_children;
		top_in.size_value		= {1.0f, 1.0f};
		top_in.child_spacing	= 0.0f;

		editor_misc_widgets_t::make_section_label(ui, _top_pane, "Mesh");

		_vertex_count_value	   = append_property_value_row("Vertices");
		_index_count_value	   = append_property_value_row("Indices");
		_triangle_count_value  = append_property_value_row("Total Triangles");
		_primitive_count_value = append_property_value_row("Primitives");
		_vertex_stride_value   = append_property_value_row("Vertex Stride");
		_is_skinned_value	   = append_property_value_row("Skinned");

		const editor_property_row_t preview_skeleton_row = editor_misc_widgets_t::make_property_row_with_label(ui, _top_pane, "Preview Skeleton");
		_preview_skeleton_row							 = preview_skeleton_row.row;
		_preview_skeleton_divider						 = editor_dividers_t::add_divider_hor(ui, _top_pane, theme.divider_thickness * 2.0f, theme.color_frame, theme.color_frame, ui::vg_gradient_e::none);

		u64* preview_skeleton_field = &_preview_skeleton;
		_preview_skeleton_ref.init(ui,
								   preview_skeleton_row.right,
								   {
									   .callbacks =
										   {
											   .edited	  = on_preview_skeleton_edited,
											   .user_data = this,
										   },
									   .fields	   = {.data = &preview_skeleton_field, .size = 1},
									   .asset_type = "skeleton"_hs,
									   .type	   = editor_widget_reference_type_e::asset,
								   });
		{
			ui::layout_in_t& ref_in = tree.in(_preview_skeleton_ref.get_root());
			ref_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			ref_in.pos_value.y		= 0.5f;
			ref_in.anchor_y			= ui::anchor_e::center;
			ref_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			ref_in.size_value.x		= 1.0f;
		}
		tree.set_visible(_preview_skeleton_row, false, false);
		tree.set_visible(_preview_skeleton_divider, false, false);

		editor_misc_widgets_t::make_section_label(ui, _root, "Cook Options");
		_cook_reflection.init(ui, _root, {});

		_preview_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_preview_pane, "mesh_viewer_preview_pane");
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

	void editor_widget_mesh_viewer_t::uninit()
	{
		clear_edit();
		destroy_preview_world();
		_world_view.uninit();
		_preview_skeleton_ref.uninit();
		_cook_reflection.uninit();
		_ui->deallocate_widget(_root);

		_configs.resize(0);
		_mesh_ids.resize(0);
		_field_states.resize(0);
		_vertex_count_text.resize(0);
		_index_count_text.resize(0);
		_triangle_count_text.resize(0);
		_primitive_count_text.resize(0);
		_vertex_stride_text.resize(0);
		_is_skinned_text.resize(0);

		_ui						  = nullptr;
		_preview_mesh_guid		  = NULL_SID;
		_preview_skeleton		  = NULL_SID;
		_root					  = NULL_WIDGET;
		_top_pane				  = NULL_WIDGET;
		_preview_pane			  = NULL_WIDGET;
		_preview_skeleton_row	  = NULL_WIDGET;
		_preview_skeleton_divider = NULL_WIDGET;
		_vertex_count_value		  = NULL_WIDGET;
		_index_count_value		  = NULL_WIDGET;
		_triangle_count_value	  = NULL_WIDGET;
		_primitive_count_value	  = NULL_WIDGET;
		_vertex_stride_value	  = NULL_WIDGET;
		_is_skinned_value		  = NULL_WIDGET;
		_block_edits			  = false;
	}

	void editor_widget_mesh_viewer_t::set_meshes(span_t<const sid_t> meshes)
	{
		clear_edit();
		_configs.resize(0);
		_mesh_ids.resize(0);
		_block_edits = false;
		_configs.reserve(meshes.size);
		_mesh_ids.reserve(meshes.size);

		const editor_asset_manager_t& assets = editor_asset_manager_t::get();

		for (size_t i = 0; i < meshes.size; ++i)
		{
			const sid_t			  asset_id = meshes.data[i];
			const editor_asset_t* asset	   = assets.find_asset(asset_id);

			if (asset == nullptr || asset->descriptor != "mesh"_hs)
				continue;

			mesh_cook_config_t config = {};

			if (!asset->cook_options.empty())
			{
				const nlohmann::json options = nlohmann::json::parse(asset->cook_options, nullptr, false);

				if (options.is_discarded() || !options.is_object())
				{
					SFG_ERR("invalid mesh cook options JSON for asset {0}", asset_id);
					continue;
				}

				if (!reflection_registry_t::get().type_from_json(type_id_t<mesh_cook_config_t>::value, &config, nullptr, options))
				{
					SFG_ERR("failed to deserialize mesh cook options for asset {0}", asset_id);
					continue;
				}
			}

			if (asset->runtime.is_engine_asset)
				_block_edits = true;

			_mesh_ids.push_back(asset_id);
			_configs.push_back(config);
		}

		const sid_t next_preview = _mesh_ids.size() == 1 ? _mesh_ids[0] : NULL_SID;

		if (next_preview == NULL_SID)
		{
			_preview_mesh_guid = NULL_SID;
			destroy_preview_world();

			if (_ui != nullptr)
				_ui->get_tree().set_visible(_preview_pane, false, false);
		}
		else
		{
			const bool changed = _preview_mesh_guid != next_preview || _world.is_null();
			_preview_mesh_guid = next_preview;

			if (_ui != nullptr)
				_ui->get_tree().set_visible(_preview_pane, true, false);

			if (_world.is_null())
				create_preview_world();

			if (changed)
				create_display_entity();
		}

		refresh_cook_options();
		refresh_preview_skeleton_reference();
		refresh_info();
	}

	void editor_widget_mesh_viewer_t::clear_meshes()
	{
		set_meshes({});
	}

	void editor_widget_mesh_viewer_t::refresh_preview()
	{
		if (_preview_mesh_guid != NULL_SID && !_world.is_null())
			create_display_entity();

		refresh_preview_skeleton_reference();
		refresh_info();
	}

	void editor_widget_mesh_viewer_t::create_preview_world()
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

		_world = controller.create_world(init_config, editor_world_camera_type_e::orbit, editor_world_edit_type_e::view_with_debug);

		editor_world_t* const editor_world = controller.get_editor_world(_world);

		_environment_entity = editor_world_util_t::install_default_scene_dark(editor_world->get_world());

		_world_view.set_edit_world(_world);
	}

	void editor_widget_mesh_viewer_t::destroy_preview_world()
	{
		if (_world.is_null())
			return;

		_world_view.set_edit_world({});
		editor_world_controller_t::get().destroy_world(_world);

		_world				= {};
		_display_entity		= NULL_ENTITY_ID;
		_environment_entity = NULL_ENTITY_ID;
	}

	void editor_widget_mesh_viewer_t::clear_display_entity()
	{
		if (_display_entity == NULL_ENTITY_ID || _world.is_null())
			return;

		world_t& world = editor_world_controller_t::get().get_editor_world(_world)->get_world();
		world.destroy_entity(_display_entity);
		_display_entity = NULL_ENTITY_ID;
	}

	void editor_widget_mesh_viewer_t::create_display_entity()
	{
		clear_display_entity();

		if (_preview_mesh_guid == NULL_SID || _world.is_null())
		{
			_preview_skeleton = NULL_SID;
			return;
		}

		world_t& world = editor_world_controller_t::get().get_editor_world(_world)->get_world();
		world.add_resource(resource_type_e::mesh, _preview_mesh_guid);
		world.load_all_used_resources();

		const mesh_internals_t*		internals  = resource_manager_t::get().find_internals<mesh_internals_t>(_preview_mesh_guid);
		const bool					is_skinned = internals != nullptr && internals->is_skinned != 0;
		const editor_asset_t*		asset	   = editor_asset_manager_t::get().find_asset(_preview_mesh_guid);
		vector_t<resource_handle_t> materials  = {};

		if (asset != nullptr && !asset->editor_metadata.empty())
		{
			const nlohmann::json metadata = nlohmann::json::parse(asset->editor_metadata, nullptr, false);

			if (!metadata.is_discarded() && metadata.is_object() && metadata.contains("preview_materials") && metadata["preview_materials"].is_array())
			{
				for (const nlohmann::json& item : metadata["preview_materials"])
				{
					if (materials.size() >= decltype(component_mesh_renderer_t::materials)::capacity)
						break;

					if (item.is_number_unsigned())
						materials.push_back(item.get<resource_handle_t>());
				}
			}
		}

		if (materials.empty())
		{
			for (size_t i = 0; i < decltype(component_mesh_renderer_t::materials)::capacity; ++i)
				materials.push_back(DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);
		}

		_display_entity = world.create_entity("mesh_viewer_mesh");

		if (is_skinned)
		{
			_preview_skeleton									= editor_asset_manager_t::get().resolve_mesh_preview_skeleton(_preview_mesh_guid);
			component_skinned_mesh_renderer_t& skinned_renderer = world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value).add_or_get_as<component_skinned_mesh_renderer_t>(_display_entity);
			skinned_renderer.mesh								= _preview_mesh_guid;
			skinned_renderer.skeleton							= _preview_skeleton;

			for (const resource_handle_t material : materials)
				skinned_renderer.materials.push_back(material);
		}
		else
		{
			_preview_skeleton						 = NULL_SID;
			component_mesh_renderer_t& mesh_renderer = world.get_component_table(type_id_t<component_mesh_renderer_t>::value).add_or_get_as<component_mesh_renderer_t>(_display_entity);
			mesh_renderer.mesh						 = _preview_mesh_guid;

			for (const resource_handle_t material : materials)
				mesh_renderer.materials.push_back(material);
		}

		world.scan_for_resources(_display_entity, true);

		if (internals != nullptr)
		{
			const vec3f_t display_position{0.0f, -internals->local_bounds.bounds_min.y, 0.0f};
			const aabb_t  display_bounds(internals->local_bounds.bounds_min + display_position, internals->local_bounds.bounds_max + display_position);
			const f32	  spotlight_y = display_bounds.bounds_max.y * 2.0f;

			world.set_entity_pos_local(_display_entity, display_position);
			world.set_entity_pos_local(_environment_entity, {0.0f, spotlight_y, 0.0f});

			component_light_t& light = world.get_component_table(type_id_t<component_light_t>::value).get_as<component_light_t>(_environment_entity);
			light.range				 = math::max(10.0f, spotlight_y * 2.0f);

			editor_world_controller_t::get().get_editor_world(_world)->fit_camera_to_bounds(display_bounds);
		}
	}

	void editor_widget_mesh_viewer_t::refresh_info()
	{
		if (_ui == nullptr)
			return;

		_vertex_count_text	  = "-";
		_index_count_text	  = "-";
		_triangle_count_text  = "-";
		_primitive_count_text = "-";
		_vertex_stride_text	  = "-";
		_is_skinned_text	  = "-";

		bool failed = false;

		if (_preview_mesh_guid != NULL_SID)
		{
			if (const mesh_internals_t* internals = resource_manager_t::get().find_internals<mesh_internals_t>(_preview_mesh_guid))
			{
				_vertex_count_text	  = std::to_string(internals->vertex_count);
				_index_count_text	  = std::to_string(internals->index_count);
				_triangle_count_text  = std::to_string(internals->index_count / 3);
				_primitive_count_text = std::to_string(internals->primitive_count);
				_vertex_stride_text	  = std::to_string(internals->vertex_stride);
				_is_skinned_text	  = internals->is_skinned ? "true" : "false";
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
		_ui->set_widget_text(_primitive_count_value, _primitive_count_text.c_str());
		_ui->set_widget_text(_vertex_stride_value, _vertex_stride_text.c_str());
		_ui->set_widget_text(_is_skinned_value, _is_skinned_text.c_str());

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
		paint.set_text(_primitive_count_value, _ui->widget_text(_primitive_count_value), _ui->widget_text_len(_primitive_count_value), value_paint);
		paint.set_text(_vertex_stride_value, _ui->widget_text(_vertex_stride_value), _ui->widget_text_len(_vertex_stride_value), value_paint);
		paint.set_text(_is_skinned_value, _ui->widget_text(_is_skinned_value), _ui->widget_text_len(_is_skinned_value), value_paint);
	}

	void editor_widget_mesh_viewer_t::refresh_preview_skeleton_reference()
	{
		if (_ui == nullptr)
			return;

		const mesh_internals_t* internals = _preview_mesh_guid != NULL_SID ? resource_manager_t::get().find_internals<mesh_internals_t>(_preview_mesh_guid) : nullptr;
		const bool				visible	  = internals != nullptr && internals->is_skinned != 0;

		ui::layout_tree_t& tree = _ui->get_tree();
		tree.set_visible(_preview_skeleton_row, visible, false);
		tree.set_visible(_preview_skeleton_divider, visible, false);

		if (!visible)
			return;

		u64* preview_skeleton_field = &_preview_skeleton;
		_preview_skeleton_ref.set_reference({
			.callbacks =
				{
					.edited	   = on_preview_skeleton_edited,
					.user_data = this,
				},
			.fields		= {.data = &preview_skeleton_field, .size = 1},
			.asset_type = "skeleton"_hs,
			.type		= editor_widget_reference_type_e::asset,
		});
	}

	void editor_widget_mesh_viewer_t::save_preview_skeleton()
	{
		if (_preview_mesh_guid == NULL_SID || _block_edits)
			return;

		editor_asset_manager_t& manager = editor_asset_manager_t::get();
		const editor_asset_t*	asset	= manager.find_asset(_preview_mesh_guid);

		if (asset == nullptr)
			return;

		nlohmann::json metadata = nlohmann::json::object();

		if (!asset->editor_metadata.empty())
		{
			const nlohmann::json parsed = nlohmann::json::parse(asset->editor_metadata, nullptr, false);

			if (!parsed.is_discarded() && parsed.is_object())
				metadata = parsed;
		}

		if (_preview_skeleton != NULL_SID)
			metadata["preview_skeleton"] = _preview_skeleton;
		else
			metadata.erase("preview_skeleton");

		manager.get_operations().save_editor_metadata(_preview_mesh_guid, metadata.dump());
		create_display_entity();
		refresh_preview_skeleton_reference();
		editor_asset_thumbnail_manager_t::get().request_render(_preview_mesh_guid);
	}

	void editor_widget_mesh_viewer_t::refresh_cook_options()
	{
		if (_ui == nullptr)
			return;

		if (_configs.empty())
		{
			_cook_reflection.set_reflection({});
			return;
		}

		editor_widget_callbacks_t callbacks = {};
		callbacks.edit_begin				= on_edit_begin;
		callbacks.edit_submitted			= on_edit_submitted;
		callbacks.user_data					= this;

		frame_vector_t<void*> objects = {};
		objects.reserve(_configs.size());

		for (mesh_cook_config_t& config : _configs)
			objects.push_back(&config);

		_cook_reflection.set_reflection({
			.fold_states = &_field_states,
			.callbacks	 = callbacks,
			.objects	 = {.data = objects.data(), .size = objects.size()},
			.type_id	 = type_id_t<mesh_cook_config_t>::value,
			.block_edits = _block_edits,
		});
	}

	void editor_widget_mesh_viewer_t::begin_edit()
	{
		clear_edit();
		_edit_previous_configs.assign(_configs.begin(), _configs.end());
		_edit_ids.assign(_mesh_ids.begin(), _mesh_ids.end());
		_edit_active = true;
	}

	void editor_widget_mesh_viewer_t::submit_edit()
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

			if (!reflection_registry_t::get().type_to_json(type_id_t<mesh_cook_config_t>::value, &_edit_previous_configs[i], nullptr, prev_json) ||
				!reflection_registry_t::get().type_to_json(type_id_t<mesh_cook_config_t>::value, &_configs[i], nullptr, post_json))
			{
				SFG_ERR("failed to serialize mesh cook options for asset {0}", _edit_ids[i]);
				clear_edit();
				return;
			}

			previous_jsons.push_back(prev_json.dump());
			post_jsons.push_back(post_json.dump());
		}

		editor_command_asset_cook_options_edit_t::edit({.data = _edit_ids.data(), .size = _edit_ids.size()}, {.data = previous_jsons.data(), .size = previous_jsons.size()}, {.data = post_jsons.data(), .size = post_jsons.size()});
		clear_edit();
	}

	void editor_widget_mesh_viewer_t::clear_edit()
	{
		_edit_previous_configs.resize(0);
		_edit_ids.resize(0);
		_edit_active = false;
	}

	ui::widget_id_t editor_widget_mesh_viewer_t::append_property_value_row(const char* label)
	{
		const editor_theme_t&		theme = editor_theme_t::get();
		const editor_property_row_t row	  = editor_misc_widgets_t::make_property_row_with_label(*_ui, _top_pane, label);
		const ui::widget_id_t		value = make_value_label(row.right);
		editor_dividers_t::add_divider_hor(*_ui, _top_pane, theme.divider_thickness * 2.0f, theme.color_frame, theme.color_frame, ui::vg_gradient_e::none);
		return value;
	}

	ui::widget_id_t editor_widget_mesh_viewer_t::make_value_label(ui::widget_id_t parent)
	{
		const editor_theme_t& theme = editor_theme_t::get();

		const ui::widget_id_t label = _ui->allocate_widget();
		_ui->set_widget_debug_name(label, "mesh_viewer_property_value");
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

	void editor_widget_mesh_viewer_t::on_edit_begin(void* user_data)
	{
		static_cast<editor_widget_mesh_viewer_t*>(user_data)->begin_edit();
	}

	void editor_widget_mesh_viewer_t::on_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_mesh_viewer_t*>(user_data)->submit_edit();
	}

	void editor_widget_mesh_viewer_t::on_preview_skeleton_edited(void* user_data)
	{
		static_cast<editor_widget_mesh_viewer_t*>(user_data)->save_preview_skeleton();
	}
}
