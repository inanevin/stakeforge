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

#include "editor/ui/widgets/editor_widget_world_view_toolbars.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_settings.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"

#include <sfg/core/io/log.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/environment_debug_view.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
	namespace
	{
		constexpr f32 WORLD_VIEW_RAIL_BUTTON_SPACING = 4.0f;

		const editor_dropdown_item_t WORLD_VIEW_AMBIENT_ITEMS[] = {
			{.text = "Dark", .value = static_cast<u64>(editor_world_preview_environment_e::dark)},
			{.text = "Dark Ambient", .value = static_cast<u64>(editor_world_preview_environment_e::dark_ambient)},
			{.text = "Light", .value = static_cast<u64>(editor_world_preview_environment_e::light)},
			{.text = "Dusk", .value = static_cast<u64>(editor_world_preview_environment_e::dusk)},
			{.text = "Unlit", .value = static_cast<u64>(editor_world_preview_environment_e::unlit)},
		};

		const editor_dropdown_item_t WORLD_VIEW_DEBUG_VIEW_ITEMS[] = {
			{.text = "None", .value = static_cast<u64>(environment_debug_view_e::none)},
			{.text = "GI Diffuse", .value = static_cast<u64>(environment_debug_view_e::gi_diffuse)},
			{.text = "GI Specular", .value = static_cast<u64>(environment_debug_view_e::gi_specular)},
			{.text = "Cluster Heatmap", .value = static_cast<u64>(environment_debug_view_e::cluster_heatmap)},
			{.text = "Albedo", .value = static_cast<u64>(environment_debug_view_e::albedo)},
			{.text = "ORM", .value = static_cast<u64>(environment_debug_view_e::orm)},
			{.text = "Occlusion", .value = static_cast<u64>(environment_debug_view_e::occlusion)},
			{.text = "Roughness", .value = static_cast<u64>(environment_debug_view_e::roughness)},
			{.text = "Metallic", .value = static_cast<u64>(environment_debug_view_e::metallic)},
			{.text = "Depth", .value = static_cast<u64>(environment_debug_view_e::depth)},
			{.text = "Normals World", .value = static_cast<u64>(environment_debug_view_e::normals_world)},
			{.text = "Emissive", .value = static_cast<u64>(environment_debug_view_e::emissive)},
			{.text = "Motion Vectors", .value = static_cast<u64>(environment_debug_view_e::motion_vectors)},
		};

		const editor_dropdown_item_t WORLD_VIEW_FRAMING_ASPECT_ITEMS[] = {
			{.text = "None", .value = static_cast<u64>(editor_framing_aspect_e::none)},
			{.text = "16:9", .value = static_cast<u64>(editor_framing_aspect_e::aspect_16_9)},
			{.text = "16:10", .value = static_cast<u64>(editor_framing_aspect_e::aspect_16_10)},
			{.text = "2.39:1", .value = static_cast<u64>(editor_framing_aspect_e::aspect_239_1)},
			{.text = "4:3", .value = static_cast<u64>(editor_framing_aspect_e::aspect_4_3)},
			{.text = "1:1", .value = static_cast<u64>(editor_framing_aspect_e::aspect_1_1)},
		};

		template <typename F> void visit_selected_emitters(const editor_world_t& editor_world, F&& visit)
		{
			const span_t<const entity_id_t> selected = editor_world.get_edit_context().get_selected_entities();

			if (selected.size == 0)
				return;

			const world_t&				 world	  = editor_world.get_world();
			const ecs_component_table_t& emitters = world.get_component_table<component_particle_emitter_t>();

			if (emitters.is_empty())
				return;

			const ecs_component_table_t& hierarchy = world.get_component_table<component_hierarchy_t>();

			for (const entity_id_t root : selected)
			{
				if (!world.is_alive(root))
					continue;

				if (selected.size > 1)
				{
					entity_id_t parent = world.get_entity_parent(root);

					while (parent != NULL_ENTITY_ID && std::find(selected.begin(), selected.end(), parent) == selected.end())
						parent = world.get_entity_parent(parent);

					if (parent != NULL_ENTITY_ID)
						continue;
				}

				entity_id_t entity = root;

				while (entity != NULL_ENTITY_ID)
				{
					if (emitters.has(entity) && !visit(entity, world.is_entity_enabled(entity)))
						return;

					const component_hierarchy_t* node = &hierarchy.get_as_const<component_hierarchy_t>(entity);

					if (node->first_child != NULL_ENTITY_ID)
					{
						entity = node->first_child;
						continue;
					}

					while (entity != root && node->next_sibling == NULL_ENTITY_ID)
					{
						entity = node->parent;
						node   = &hierarchy.get_as_const<component_hierarchy_t>(entity);
					}

					entity = entity == root ? NULL_ENTITY_ID : node->next_sibling;
				}
			}
		}
	}

	void editor_widget_world_view_toolbars_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&					tree		  = ui.get_tree();
		ui::paint_layer_t&					paint		  = ui.get_paint();
		const editor_theme_t&				theme		  = editor_theme_t::get();
		const editor_world_view_settings_t& view_settings = editor_settings_t::get().configurable.world_view_settings;

		const f32 bar_height = theme.action_button_height + theme.margin_vertical * 2.0f;

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "world_view_toolbars");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::fixed;
		root_in.size_value		 = {1.0f, bar_height + theme.divider_thickness};
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;

		_bar = ui.allocate_widget();
		ui.set_widget_debug_name(_bar, "world_view_toolbar_bar");
		tree.attach(_root, _bar);

		ui::layout_in_t& bar_in = tree.in(_bar);
		bar_in.flags |= ui::wf_input;
		bar_in.size_mode_x	 = ui::axis_mode_e::parent_relative;
		bar_in.size_mode_y	 = ui::axis_mode_e::fixed;
		bar_in.size_value	 = {1.0f, bar_height};
		bar_in.flow			 = ui::flow_e::row;
		bar_in.child_spacing = 0.0f;
		bar_in.child_margins = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

		const ui::vg_rect_paint_t bar_rect{
			.fill_color_a = theme.color_frame_light,
			.fill_color_b = theme.color_frame_light,
		};

		paint.set_rect(_bar, bar_rect);

		_bottom_divider = editor_dividers_t::add_divider_hor(ui, _root, theme.divider_thickness, theme.color_divider_dark, theme.color_divider_dark, ui::vg_gradient_e::none);
		ui.set_widget_debug_name(_bottom_divider, "world_view_toolbar_bottom_divider");

		_left_group = ui.allocate_widget();
		ui.set_widget_debug_name(_left_group, "world_view_toolbar_left_group");
		tree.attach(_bar, _left_group);
		tree.draw_order(_left_group) = tree.draw_order(_bar) + 1;

		ui::layout_in_t& left_in = tree.in(_left_group);
		left_in.size_mode_x		 = ui::axis_mode_e::sum_children;
		left_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		left_in.size_value		 = {0.0f, 1.0f};
		left_in.flow			 = ui::flow_e::row;
		left_in.child_spacing	 = WORLD_VIEW_RAIL_BUTTON_SPACING;

		const ui::widget_id_t filler = ui.allocate_widget();
		ui.set_widget_debug_name(filler, "world_view_toolbar_filler");
		tree.attach(_bar, filler);

		ui::layout_in_t& filler_in = tree.in(filler);
		filler_in.size_mode_x	   = ui::axis_mode_e::fill;
		filler_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		filler_in.size_value	   = {1.0f, 1.0f};

		_right_group = ui.allocate_widget();
		ui.set_widget_debug_name(_right_group, "world_view_toolbar_right_group");
		tree.attach(_bar, _right_group);
		tree.draw_order(_right_group) = tree.draw_order(_bar) + 1;

		ui::layout_in_t& right_in = tree.in(_right_group);
		right_in.size_mode_x	  = ui::axis_mode_e::sum_children;
		right_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		right_in.size_value		  = {0.0f, 1.0f};
		right_in.flow			  = ui::flow_e::row;
		right_in.child_spacing	  = WORLD_VIEW_RAIL_BUTTON_SPACING;

		editor_icon_button_config_t mode_config = {};
		mode_config.style						= editor_icon_button_style_e::rail_mode;
		mode_config.toggle_enabled				= true;
		mode_config.user_data					= this;

		editor_icon_button_config_t toggle_config = {};
		toggle_config.style						  = editor_icon_button_style_e::rail_toggle;
		toggle_config.toggle_enabled			  = true;
		toggle_config.user_data					  = this;

		const struct
		{
			const char*						icon;
			const char*						tooltip;
			editor_transform_control_type_e type;
		} transform_button_specs[3] = {
			{ICON_MOVE, "Move", editor_transform_control_type_e::move},
			{ICON_ROTATE, "Rotate", editor_transform_control_type_e::rotate},
			{ICON_SCALE, "Scale", editor_transform_control_type_e::scale},
		};

		mode_config.on_clicked = on_transform_control_toggled;

		for (size_t i = 0; i < 3; ++i)
		{
			_transform_button_data[i] = {.toolbar = this, .type = transform_button_specs[i].type};
			mode_config.icon		  = transform_button_specs[i].icon;
			mode_config.toggled_icon  = transform_button_specs[i].icon;
			mode_config.tooltip		  = transform_button_specs[i].tooltip;
			mode_config.toggled		  = transform_button_specs[i].type == editor_transform_control_type_e::move;
			mode_config.user_data	  = &_transform_button_data[i];
			_transform_buttons[i].init(ui, _left_group, mode_config);
		}

		_transform_divider = editor_dividers_t::add_rail_divider(ui, _left_group, "world_view_toolbar_transform_divider");

		toggle_config.icon		   = ICON_L;
		toggle_config.toggled_icon = ICON_WORLD;
		toggle_config.tooltip	   = "Locality";
		toggle_config.toggled	   = false;
		toggle_config.on_clicked   = on_locality_toggled;
		_locality_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_FILLED_CIRCLE;
		toggle_config.toggled_icon = ICON_CUBES;
		toggle_config.tooltip	   = "Pivot (Anchor / Center)";
		toggle_config.toggled	   = false;
		toggle_config.on_clicked   = on_pivot_toggled;
		_pivot_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_MAGNET_OFF;
		toggle_config.toggled_icon = ICON_MAGNET;
		toggle_config.tooltip	   = "Snapping";
		toggle_config.toggled	   = view_settings.snapping_enabled;
		toggle_config.on_clicked   = on_snapping_toggled;
		_snapping_button.init(ui, _left_group, toggle_config);

		editor_icon_button_config_t tools_config = {};
		tools_config.style						 = editor_icon_button_style_e::rail;
		tools_config.icon						 = ICON_HAMMER;
		tools_config.tooltip					 = "Transform Tools (Align / Distribute / Mirror / Randomize)";
		tools_config.on_clicked					 = on_transform_tools_pressed;
		tools_config.user_data					 = this;
		_transform_tools_button.init(ui, _left_group, tools_config);

		editor_icon_button_config_t blockout_config = {};
		blockout_config.style						= editor_icon_button_style_e::rail_mode;
		blockout_config.toggle_enabled				= true;
		blockout_config.icon						= ICON_CUBES;
		blockout_config.toggled_icon				= ICON_CUBES;
		blockout_config.tooltip						= "Blockout Mode (B) — Parametric Whitebox Brushes & Carving";
		blockout_config.toggled						= false;
		blockout_config.on_clicked					= on_blockout_toggled;
		blockout_config.user_data					= this;
		_blockout_button.init(ui, _left_group, blockout_config);

		_controls_divider = editor_dividers_t::add_rail_divider(ui, _left_group, "world_view_toolbar_controls_divider");

		const struct
		{
			const char*			icon;
			const char*			tooltip;
			editor_world_view_e view;
		} shading_button_specs[2] = {
			{ICON_LIT, "Lit", editor_world_view_e::lit},
			{ICON_UNLIT, "Unlit", editor_world_view_e::unlit},
		};

		mode_config.on_clicked = on_shading_toggled;

		for (size_t i = 0; i < std::size(_shading_buttons); ++i)
		{
			_shading_button_data[i]	 = {.toolbar = this, .view = shading_button_specs[i].view};
			mode_config.icon		 = shading_button_specs[i].icon;
			mode_config.toggled_icon = shading_button_specs[i].icon;
			mode_config.tooltip		 = shading_button_specs[i].tooltip;
			mode_config.toggled		 = shading_button_specs[i].view == editor_world_view_e::lit;
			mode_config.user_data	 = &_shading_button_data[i];
			_shading_buttons[i].init(ui, _left_group, mode_config);
		}

		const editor_dropdown_config_t ambient_config = {
			.items				  = WORLD_VIEW_AMBIENT_ITEMS,
			.title				  = "Ambient",
			.selected			  = on_ambient_selected,
			.pressed			  = on_ambient_pressed,
			.build_title		  = on_ambient_build_title,
			.user_data			  = this,
			.title_user_data	  = this,
			.item_count			  = static_cast<u16>(std::size(WORLD_VIEW_AMBIENT_ITEMS)),
			.width				  = editor_dropdown_width_e::sum_children,
			.pos_y				  = editor_dropdown_pos_y_e::center,
			.title_from_selection = true,
		};

		_ambient_dropdown.init(ui, _left_group, ambient_config);

		editor_misc_widgets_t::add_spacer(ui, _left_group, {theme.item_spacing, 1.0f});

		const editor_dropdown_config_t debug_view_config = {
			.items				  = WORLD_VIEW_DEBUG_VIEW_ITEMS,
			.title				  = "Debug View",
			.selected			  = on_debug_view_selected,
			.pressed			  = on_debug_view_pressed,
			.build_title		  = on_debug_view_build_title,
			.user_data			  = this,
			.title_user_data	  = this,
			.item_count			  = static_cast<u16>(std::size(WORLD_VIEW_DEBUG_VIEW_ITEMS)),
			.width				  = editor_dropdown_width_e::sum_children,
			.pos_y				  = editor_dropdown_pos_y_e::center,
			.title_from_selection = true,
		};

		_debug_view_dropdown.init(ui, _left_group, debug_view_config);

		_shading_divider = editor_dividers_t::add_rail_divider(ui, _left_group, "world_view_toolbar_shading_divider");

		toggle_config.icon		   = ICON_FRAME;
		toggle_config.toggled_icon = ICON_FRAME;
		toggle_config.tooltip	   = "Grid";
		toggle_config.toggled	   = view_settings.grid_enabled;
		toggle_config.on_clicked   = on_grid_toggled;
		_grid_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_FRAME_DOTTED;
		toggle_config.toggled_icon = ICON_FRAME_DOTTED;
		toggle_config.tooltip	   = "Bounding Boxes";
		toggle_config.toggled	   = view_settings.aabb_enabled;
		toggle_config.on_clicked   = on_bounding_boxes_toggled;
		_bounding_boxes_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_MESH;
		toggle_config.toggled_icon = ICON_MESH;
		toggle_config.tooltip	   = "Wireframe";
		toggle_config.toggled	   = false;
		toggle_config.on_clicked   = on_wireframe_toggled;
		_wireframe_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_CUBES;
		toggle_config.toggled_icon = ICON_CUBES;
		toggle_config.tooltip	   = "Physics Debug";
		toggle_config.toggled	   = view_settings.physics_debug_enabled;
		toggle_config.on_clicked   = on_physics_debug_toggled;
		_physics_debug_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_CAMERA;
		toggle_config.toggled_icon = ICON_CAMERA;
		toggle_config.tooltip	   = "Game View (G)";
		toggle_config.toggled	   = false;
		toggle_config.on_clicked   = on_game_view_toggled;
		_game_view_button.init(ui, _left_group, toggle_config);

		editor_icon_button_config_t reset_camera_config = {};
		reset_camera_config.style						= editor_icon_button_style_e::rail;
		reset_camera_config.icon						= ICON_RESET;
		reset_camera_config.tooltip						= "Reset Camera";
		reset_camera_config.on_clicked					= on_reset_camera_pressed;
		reset_camera_config.user_data					= this;
		_reset_camera_button.init(ui, _left_group, reset_camera_config);

		_particle_divider = editor_dividers_t::add_rail_divider(ui, _left_group, "world_view_toolbar_particle_divider");

		_particle_play_button.init(ui,
								   _left_group,
								   {
									   .icon	   = ICON_PLAY,
									   .tooltip	   = "Play Particles on Selection and Children",
									   .on_clicked = [](bool toggled, void* user_data) { static_cast<editor_widget_world_view_toolbars_t*>(user_data)->reset_selected_emitters(true); },
									   .user_data  = this,
									   .style	   = editor_icon_button_style_e::rail,
								   });

		_particle_reset_button.init(ui,
									_left_group,
									{
										.icon		= ICON_RESET,
										.tooltip	= "Reset Particles on Selection and Children (Stop and Clear)",
										.on_clicked = [](bool toggled, void* user_data) { static_cast<editor_widget_world_view_toolbars_t*>(user_data)->reset_selected_emitters(false); },
										.user_data	= this,
										.style		= editor_icon_button_style_e::rail,
									});

		refresh_particle_controls(nullptr);

		_ragdoll_sim_divider = editor_dividers_t::add_rail_divider(ui, _left_group, "world_view_toolbar_ragdoll_sim_divider");

		_ragdoll_simulate_button.init(ui,
									  _left_group,
									  {
										  .icon		  = ICON_PLAY,
										  .tooltip	  = "Simulate",
										  .on_clicked = on_ragdoll_simulate_pressed,
										  .user_data  = this,
										  .size		  = theme.action_button_height,
										  .icon_size  = theme.text_big_px_size,
										  .style	  = editor_icon_button_style_e::toolbar_accent,
									  });

		_ragdoll_reset_button.init(ui,
								   _left_group,
								   {
									   .icon	   = ICON_RESET,
									   .tooltip	   = "Reset Pose",
									   .on_clicked = on_ragdoll_reset_pressed,
									   .user_data  = this,
									   .size	   = theme.action_button_height,
									   .icon_size  = theme.text_big_px_size,
									   .style	   = editor_icon_button_style_e::toolbar,
								   });

		_ragdoll_debug_divider = editor_dividers_t::add_rail_divider(ui, _left_group, "world_view_toolbar_ragdoll_debug_divider");

		toggle_config.icon		   = ICON_MESH;
		toggle_config.toggled_icon = ICON_MESH;
		toggle_config.tooltip	   = "Mesh";
		toggle_config.toggled	   = true;
		toggle_config.on_clicked   = on_ragdoll_mesh_toggled;
		_ragdoll_mesh_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_ANIMATION;
		toggle_config.toggled_icon = ICON_ANIMATION;
		toggle_config.tooltip	   = "Skeleton";
		toggle_config.toggled	   = false;
		toggle_config.on_clicked   = on_ragdoll_skeleton_toggled;
		_ragdoll_skeleton_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_CUBES;
		toggle_config.toggled_icon = ICON_CUBES;
		toggle_config.tooltip	   = "Capsules";
		toggle_config.toggled	   = true;
		toggle_config.on_clicked   = on_ragdoll_capsules_toggled;
		_ragdoll_capsules_button.init(ui, _left_group, toggle_config);

		toggle_config.icon		   = ICON_TRIANGLE;
		toggle_config.toggled_icon = ICON_TRIANGLE;
		toggle_config.tooltip	   = "Limits";
		toggle_config.toggled	   = true;
		toggle_config.on_clicked   = on_ragdoll_limits_toggled;
		_ragdoll_limits_button.init(ui, _left_group, toggle_config);

		const editor_dropdown_config_t framing_aspect_config = {
			.items				  = WORLD_VIEW_FRAMING_ASPECT_ITEMS,
			.title				  = "Aspect",
			.selected			  = on_framing_aspect_selected,
			.pressed			  = on_framing_aspect_pressed,
			.build_title		  = on_framing_aspect_build_title,
			.user_data			  = this,
			.title_user_data	  = this,
			.item_count			  = static_cast<u16>(std::size(WORLD_VIEW_FRAMING_ASPECT_ITEMS)),
			.width				  = editor_dropdown_width_e::fixed,
			.pos_y				  = editor_dropdown_pos_y_e::center,
			.fixed_width		  = theme.item_height * 4.0f,
			.title_from_selection = true,
			.clip_title			  = true,
		};

		_framing_aspect_dropdown.init(ui, _right_group, framing_aspect_config);

		editor_misc_widgets_t::add_spacer(ui, _right_group, {theme.item_spacing, 1.0f});

		editor_icon_button_config_t framing_config = {};
		framing_config.style					   = editor_icon_button_style_e::rail_toggle;
		framing_config.toggle_enabled			   = false;
		framing_config.toggled					   = view_settings.framing_guides.is_any_enabled();
		framing_config.icon						   = ICON_FRAME;
		framing_config.toggled_icon				   = ICON_FRAME;
		framing_config.tooltip					   = "Framing Guides (Thirds / Crosshair / Safe Frames / Mask)";
		framing_config.on_clicked				   = on_framing_guides_pressed;
		framing_config.user_data				   = this;
		_framing_guides_button.init(ui, _right_group, framing_config);

		toggle_config.icon		   = ICON_ANIMATION;
		toggle_config.toggled_icon = ICON_ANIMATION;
		toggle_config.tooltip	   = "Sequencer";
		toggle_config.toggled	   = false;
		toggle_config.on_clicked   = on_sequencer_toggled;
		_sequencer_button.init(ui, _right_group, toggle_config);
		tree.set_visible(_sequencer_button.get_root(), false);

		toggle_config.icon		   = ICON_GAUGE;
		toggle_config.toggled_icon = ICON_GAUGE;
		toggle_config.tooltip	   = "Performance Metrics";
		toggle_config.toggled	   = view_settings.perf_metrics_enabled;
		toggle_config.on_clicked   = on_perf_metrics_toggled;
		_perf_metrics_button.init(ui, _right_group, toggle_config);

		editor_icon_button_config_t settings_config = {};
		settings_config.style						= editor_icon_button_style_e::rail;
		settings_config.icon						= ICON_SETTINGS_WHEEL;
		settings_config.tooltip						= "Settings";
		settings_config.on_clicked					= on_settings_pressed;
		settings_config.user_data					= this;
		_settings_button.init(ui, _right_group, settings_config);

		ui.set_pre_layout_tick(_root, on_shading_tick, this);
	}

	void editor_widget_world_view_toolbars_t::uninit()
	{
		if (_settings_popup.is_initialized() || _transform_tools_popup.is_initialized() || _framing_guides_popup_root != NULL_WIDGET)
			editor_popup_controller_t::find(*_ui)->close_popup(false);

		_ragdoll_limits_button.uninit();
		_ragdoll_capsules_button.uninit();
		_ragdoll_skeleton_button.uninit();
		_ragdoll_mesh_button.uninit();
		_ragdoll_reset_button.uninit();
		_ragdoll_simulate_button.uninit();
		_particle_reset_button.uninit();
		_particle_play_button.uninit();
		_reset_camera_button.uninit();
		_game_view_button.uninit();
		_physics_debug_button.uninit();
		_wireframe_button.uninit();
		_bounding_boxes_button.uninit();
		_grid_button.uninit();
		_debug_view_dropdown.uninit();
		_ambient_dropdown.uninit();
		_blockout_button.uninit();
		_transform_tools_button.uninit();
		_snapping_button.uninit();
		_pivot_button.uninit();
		_locality_button.uninit();

		for (editor_icon_button_t& button : _transform_buttons)
			button.uninit();

		for (editor_icon_button_t& button : _shading_buttons)
			button.uninit();

		_sequencer_button.uninit();
		_framing_aspect_dropdown.uninit();
		_framing_guides_button.uninit();
		_perf_metrics_button.uninit();
		_settings_button.uninit();

		_ui->deallocate_widget(_root);

		_ui						   = nullptr;
		_edit_world				   = {};
		_ragdoll_callbacks		   = {};
		_on_sequencer_toggled	   = nullptr;
		_sequencer_user_data	   = nullptr;
		_root					   = NULL_WIDGET;
		_bar					   = NULL_WIDGET;
		_left_group				   = NULL_WIDGET;
		_right_group			   = NULL_WIDGET;
		_transform_divider		   = NULL_WIDGET;
		_controls_divider		   = NULL_WIDGET;
		_shading_divider		   = NULL_WIDGET;
		_particle_divider		   = NULL_WIDGET;
		_ragdoll_sim_divider	   = NULL_WIDGET;
		_ragdoll_debug_divider	   = NULL_WIDGET;
		_framing_guides_popup_root = NULL_WIDGET;
		_bottom_divider			   = NULL_WIDGET;
		_edit_type				   = editor_world_edit_type_e::full_control;
		_last_preview_environment  = editor_world_preview_environment_e::dark;
	}

	void editor_widget_world_view_toolbars_t::set_edit_world(editor_world_handle_t world, editor_world_edit_type_e edit_type)
	{
		_edit_world = world;
		_edit_type	= edit_type;

		const bool			  full_control	 = _edit_type == editor_world_edit_type_e::full_control;
		const bool			  preview_viewer = !full_control && _edit_type != editor_world_edit_type_e::view_only;
		const bool			  ragdoll_editor = _edit_type == editor_world_edit_type_e::ragdoll_editor;
		const editor_world_t* editor_world	 = _edit_world.is_null() ? nullptr : editor_world_controller_t::get().get_editor_world(_edit_world);
		const bool			  gizmo_control	 = editor_world != nullptr && editor_world->is_gizmo_editing_supported();
		const bool			  allow_scale	 = editor_world != nullptr && editor_world->is_gizmo_scale_allowed();

		ui::layout_tree_t& tree = _ui->get_tree();
		tree.set_visible(_root, _edit_type != editor_world_edit_type_e::view_only);
		tree.set_visible(_transform_buttons[0].get_root(), gizmo_control);
		tree.set_visible(_transform_buttons[1].get_root(), gizmo_control);
		tree.set_visible(_transform_buttons[2].get_root(), gizmo_control && allow_scale);
		tree.set_visible(_transform_divider, gizmo_control);
		tree.set_visible(_locality_button.get_root(), gizmo_control);
		tree.set_visible(_pivot_button.get_root(), gizmo_control && full_control);
		tree.set_visible(_snapping_button.get_root(), gizmo_control);
		tree.set_visible(_transform_tools_button.get_root(), gizmo_control && full_control);
		tree.set_visible(_blockout_button.get_root(), gizmo_control && full_control);
		tree.set_visible(_controls_divider, gizmo_control);
		tree.set_visible(_shading_buttons[0].get_root(), full_control);
		tree.set_visible(_shading_buttons[1].get_root(), full_control);
		tree.set_visible(_ambient_dropdown.get_root(), preview_viewer);
		tree.set_visible(_wireframe_button.get_root(), _edit_type != editor_world_edit_type_e::view_only);
		tree.set_visible(_debug_view_dropdown.get_root(), _edit_type != editor_world_edit_type_e::view_only);
		tree.set_visible(_physics_debug_button.get_root(), full_control);
		tree.set_visible(_game_view_button.get_root(), _edit_type != editor_world_edit_type_e::view_only);
		tree.set_visible(_reset_camera_button.get_root(), preview_viewer);
		tree.set_visible(_ragdoll_sim_divider, ragdoll_editor);
		tree.set_visible(_ragdoll_simulate_button.get_root(), ragdoll_editor);
		tree.set_visible(_ragdoll_reset_button.get_root(), ragdoll_editor);
		tree.set_visible(_ragdoll_debug_divider, ragdoll_editor);
		tree.set_visible(_ragdoll_mesh_button.get_root(), ragdoll_editor);
		tree.set_visible(_ragdoll_skeleton_button.get_root(), ragdoll_editor);
		tree.set_visible(_ragdoll_capsules_button.get_root(), ragdoll_editor);
		tree.set_visible(_ragdoll_limits_button.get_root(), ragdoll_editor);
		tree.set_visible(_right_group, full_control);
		refresh_particle_controls(editor_world);

		const editor_world_view_settings_t& view_settings = editor_settings_t::get().configurable.world_view_settings;

		if (!_edit_world.is_null() && _edit_type == editor_world_edit_type_e::full_control)
			editor_world_controller_t::get().get_editor_world(_edit_world)->get_world().set_stats_debug_type(view_settings.perf_metrics_enabled ? world_stats_debug_type_e::detailed : world_stats_debug_type_e::none);

		if (!_edit_world.is_null() && _edit_type != editor_world_edit_type_e::view_only)
		{
			editor_world_edit_context_t& context = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();

			context.set_transform_snapping(view_settings.snapping_enabled ? editor_transform_snapping_e::default_ : editor_transform_snapping_e::none);
			context.set_grid_enabled(view_settings.grid_enabled);
			context.set_bounding_boxes_enabled(view_settings.aabb_enabled);
			context.set_physics_debug_enabled(view_settings.physics_debug_enabled);

			refresh();
		}
	}

	void editor_widget_world_view_toolbars_t::refresh_particle_controls(const editor_world_t* editor_world)
	{
		bool visible  = false;
		bool disabled = true;

		if (editor_world != nullptr && _edit_type == editor_world_edit_type_e::full_control)
		{
			_particle_selection_generation	= editor_world->get_edit_context().get_selection_generation();
			_particle_command_generation	= editor_command_system_t::get().get_generation();
			_particle_visibility_generation = editor_world->get_input_controller().get_visibility_generation();

			visit_selected_emitters(*editor_world, [&](entity_id_t entity, bool enabled) {
				visible	 = true;
				disabled = !enabled;
				return disabled;
			});
		}

		ui::layout_tree_t& tree = _ui->get_tree();
		tree.set_visible(_particle_divider, visible);
		tree.set_visible(_particle_play_button.get_root(), visible);
		tree.set_visible(_particle_reset_button.get_root(), visible);

		if (visible && tree.is_disabled(_particle_play_button.get_root()) != disabled)
		{
			_particle_play_button.set_disabled(disabled);
			_particle_reset_button.set_disabled(disabled);
		}
	}

	void editor_widget_world_view_toolbars_t::reset_selected_emitters(bool play)
	{
		editor_world_t&				 editor_world = *editor_world_controller_t::get().get_editor_world(_edit_world);
		world_particle_simulation_t& simulation	  = editor_world.get_world().get_particle_simulation();

		visit_selected_emitters(editor_world, [&](entity_id_t entity, bool enabled) {
			if (!enabled)
				return true;

			simulation.restart(entity);

			if (!play)
				simulation.stop(entity, true);

			return true;
		});
	}

	void editor_widget_world_view_toolbars_t::set_ragdoll_callbacks(const editor_world_view_ragdoll_callbacks_t& callbacks)
	{
		_ragdoll_callbacks = callbacks;
	}

	void editor_widget_world_view_toolbars_t::set_ragdoll_state(const editor_world_view_ragdoll_state_t& state)
	{
		_ragdoll_simulate_button.set_disabled(!state.simulate_enabled);
		_ragdoll_reset_button.set_disabled(!state.reset_enabled);
		_ragdoll_mesh_button.set_toggled(state.show_mesh);
		_ragdoll_skeleton_button.set_toggled(state.show_skeleton);
		_ragdoll_capsules_button.set_toggled(state.show_capsules);
		_ragdoll_limits_button.set_toggled(state.show_limits);
	}

	void editor_widget_world_view_toolbars_t::set_sequencer_callback(void (*on_toggled)(bool enabled, void* user_data), void* user_data)
	{
		_on_sequencer_toggled = on_toggled;
		_sequencer_user_data  = user_data;

		if (_ui != nullptr)
			_ui->get_tree().set_visible(_sequencer_button.get_root(), _on_sequencer_toggled != nullptr);
	}

	void editor_widget_world_view_toolbars_t::set_sequencer_toggled(bool enabled)
	{
		_sequencer_button.set_toggled(enabled);
	}

	void editor_widget_world_view_toolbars_t::on_sequencer_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._on_sequencer_toggled != nullptr)
			toolbar._on_sequencer_toggled(toggled, toolbar._sequencer_user_data);
	}

	void editor_widget_world_view_toolbars_t::set_transform_control_type(editor_transform_control_type_e type)
	{
		editor_world_t& world = *editor_world_controller_t::get().get_editor_world(_edit_world);
		world.cancel_gizmo_action();
		world.end_asset_placement();
		world.get_blockout_tool().set_mode(editor_blockout_tool_mode_e::select_edit);
		world.get_edit_context().set_transform_control_type(type);
		refresh();
	}

	void editor_widget_world_view_toolbars_t::toggle_transform_locality()
	{
		editor_world_edit_context_t& context = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		context.set_transform_locality(context.get_transform_locality() == editor_transform_locality_e::world ? editor_transform_locality_e::local : editor_transform_locality_e::world);
		refresh();
	}

	void editor_widget_world_view_toolbars_t::toggle_transform_pivot()
	{
		editor_world_t&				 world	 = *editor_world_controller_t::get().get_editor_world(_edit_world);
		editor_world_edit_context_t& context = world.get_edit_context();

		world.cancel_gizmo_action();
		context.set_transform_pivot(context.get_transform_pivot() == editor_transform_pivot_e::center ? editor_transform_pivot_e::anchor : editor_transform_pivot_e::center);
		refresh();
	}

	void editor_widget_world_view_toolbars_t::toggle_transform_snapping()
	{
		editor_world_edit_context_t& context = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		context.set_transform_snapping(context.get_transform_snapping() == editor_transform_snapping_e::default_ ? editor_transform_snapping_e::none : editor_transform_snapping_e::default_);
		save_editor_settings();
		refresh();
	}

	void editor_widget_world_view_toolbars_t::toggle_wireframe()
	{
		world_t& world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		world.set_wireframe(!world.is_wireframe());
		refresh();
	}

	void editor_widget_world_view_toolbars_t::toggle_game_view()
	{
		editor_world_t&				 editor_world = *editor_world_controller_t::get().get_editor_world(_edit_world);
		editor_world_edit_context_t& context	  = editor_world.get_edit_context();

		editor_world.cancel_gizmo_action();
		editor_world.cancel_component_handle_action();
		context.set_game_view_enabled(!context.is_game_view_enabled());
		refresh();
	}

	void editor_widget_world_view_toolbars_t::refresh()
	{
		editor_world_t* const			   editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		const editor_world_edit_context_t& context		= editor_world->get_edit_context();

		_grid_button.set_toggled(context.is_grid_enabled());
		_bounding_boxes_button.set_toggled(context.is_bounding_boxes_enabled());
		_game_view_button.set_toggled(context.is_game_view_enabled());
		_wireframe_button.set_toggled(editor_world->get_world().is_wireframe());
		_last_preview_environment = editor_world->get_preview_environment();
		_ambient_dropdown.refresh_title();
		_debug_view_dropdown.refresh_title();

		for (size_t i = 0; i < 3; ++i)
			_transform_buttons[i].set_toggled(_transform_button_data[i].type == context.get_transform_control_type());

		for (size_t i = 0; i < std::size(_shading_buttons); ++i)
			_shading_buttons[i].set_toggled(_shading_button_data[i].view == context.get_world_view());

		_locality_button.set_toggled(context.get_transform_locality() == editor_transform_locality_e::world);
		_pivot_button.set_toggled(context.get_transform_pivot() == editor_transform_pivot_e::center);
		_snapping_button.set_toggled(context.get_transform_snapping() == editor_transform_snapping_e::default_);

		if (_edit_type != editor_world_edit_type_e::full_control)
			return;

		_physics_debug_button.set_toggled(context.is_physics_debug_enabled());
		_perf_metrics_button.set_toggled(editor_world->get_world().get_stats_debug_type() == world_stats_debug_type_e::detailed);
		_blockout_button.set_toggled(editor_world->get_blockout_tool().is_enabled());
		_framing_guides_button.set_toggled(editor_settings_t::get().configurable.world_view_settings.framing_guides.is_any_enabled());
		_framing_aspect_dropdown.refresh_title();
	}

	void editor_widget_world_view_toolbars_t::save_editor_settings()
	{
		const editor_world_edit_context_t& context	= editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		editor_settings_t&				   settings = editor_settings_t::get();

		settings.configurable.world_view_settings.snapping_enabled		= context.get_transform_snapping() == editor_transform_snapping_e::default_;
		settings.configurable.world_view_settings.grid_enabled			= context.is_grid_enabled();
		settings.configurable.world_view_settings.aabb_enabled			= context.is_bounding_boxes_enabled();
		settings.configurable.world_view_settings.physics_debug_enabled = context.is_physics_debug_enabled();

		if (!settings.save())
			SFG_ERR("failed to save world view settings");
	}

	void editor_widget_world_view_toolbars_t::on_transform_control_toggled(bool toggled, void* user_data)
	{
		transform_button_data_t& data = *static_cast<transform_button_data_t*>(user_data);
		data.toolbar->set_transform_control_type(data.type);
	}

	void editor_widget_world_view_toolbars_t::on_blockout_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._edit_world.is_null())
			return;

		editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(toolbar._edit_world);

		if (editor_world == nullptr)
			return;

		editor_world->end_asset_placement();
		editor_world->get_blockout_tool().set_enabled(toggled);
		toolbar.refresh();
	}

	void editor_widget_world_view_toolbars_t::on_shading_toggled(bool toggled, void* user_data)
	{
		shading_button_data_t& data = *static_cast<shading_button_data_t*>(user_data);
		editor_world_controller_t::get().get_editor_world(data.toolbar->_edit_world)->get_edit_context().set_world_view(data.view);
		data.toolbar->refresh();
	}

	u16 editor_widget_world_view_toolbars_t::on_ambient_selected(void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._edit_world.is_null())
			return static_cast<u16>(editor_world_preview_environment_e::dark);

		return static_cast<u16>(editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_preview_environment());
	}

	void editor_widget_world_view_toolbars_t::on_ambient_pressed(u16 value, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._edit_world.is_null())
			return;

		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->set_preview_environment(static_cast<editor_world_preview_environment_e>(value));
		toolbar.refresh();
	}

	const char* editor_widget_world_view_toolbars_t::on_ambient_build_title(u64 value, void* user_data)
	{
		for (const editor_dropdown_item_t& item : WORLD_VIEW_AMBIENT_ITEMS)
		{
			if (item.value == value)
				return item.text;
		}

		return "Ambient";
	}

	void editor_widget_world_view_toolbars_t::on_wireframe_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_world().set_wireframe(toggled);
	}

	u16 editor_widget_world_view_toolbars_t::on_debug_view_selected(void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._edit_world.is_null())
			return static_cast<u16>(environment_debug_view_e::none);

		return static_cast<u16>(editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_world().get_debug_view());
	}

	void editor_widget_world_view_toolbars_t::on_debug_view_pressed(u16 value, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._edit_world.is_null())
			return;

		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_world().set_debug_view(static_cast<environment_debug_view_e>(value));
		toolbar.refresh();
	}

	const char* editor_widget_world_view_toolbars_t::on_debug_view_build_title(u64 value, void* user_data)
	{
		if (value == static_cast<u64>(environment_debug_view_e::none))
			return "Debug View";

		for (const editor_dropdown_item_t& item : WORLD_VIEW_DEBUG_VIEW_ITEMS)
		{
			if (item.value == value)
				return item.text;
		}

		return "Debug View";
	}

	void editor_widget_world_view_toolbars_t::on_game_view_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar	  = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_t&						 editor_world = *editor_world_controller_t::get().get_editor_world(toolbar._edit_world);

		editor_world.cancel_gizmo_action();
		editor_world.cancel_component_handle_action();
		editor_world.get_edit_context().set_game_view_enabled(toggled);
	}

	void editor_widget_world_view_toolbars_t::on_reset_camera_pressed(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._edit_world.is_null())
			return;

		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->reset_camera();
	}

	void editor_widget_world_view_toolbars_t::on_shading_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._edit_world.is_null())
			return;

		editor_world_t* const			   editor_world = editor_world_controller_t::get().get_editor_world(toolbar._edit_world);
		const editor_world_edit_context_t& context		= editor_world->get_edit_context();

		if (toolbar._edit_type == editor_world_edit_type_e::full_control)
		{
			const bool selection_changed  = toolbar._particle_selection_generation != context.get_selection_generation();
			const bool command_changed	  = toolbar._particle_command_generation != editor_command_system_t::get().get_generation();
			const bool visibility_changed = toolbar._particle_visibility_generation != editor_world->get_input_controller().get_visibility_generation();
			const bool live_selection	  = editor_world->get_world().is_playing() && context.get_selected_entities().size != 0;

			if (selection_changed || command_changed || visibility_changed || live_selection)
				toolbar.refresh_particle_controls(editor_world);
		}

		const editor_world_view_e view		= context.get_world_view();
		const bool				  guides_on = editor_settings_t::get().configurable.world_view_settings.framing_guides.is_any_enabled();

		bool needs_sync = toolbar._game_view_button.is_toggled() != context.is_game_view_enabled() || toolbar._wireframe_button.is_toggled() != editor_world->get_world().is_wireframe() ||
						  toolbar._last_preview_environment != editor_world->get_preview_environment() || toolbar._framing_guides_button.is_toggled() != guides_on;

		for (size_t i = 0; !needs_sync && i < std::size(toolbar._shading_buttons); ++i)
			needs_sync = toolbar._shading_buttons[i].is_toggled() != (toolbar._shading_button_data[i].view == view);

		if (needs_sync)
		{
			toolbar._framing_guides_button.set_toggled(guides_on);
			toolbar._framing_aspect_dropdown.refresh_title();
			toolbar.refresh();
		}
	}

	void editor_widget_world_view_toolbars_t::on_settings_pressed(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar	 = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		const editor_theme_t&				 theme		 = editor_theme_t::get();
		const f32							 scale		 = ui::get_valid_scale(toolbar._ui->get_ui_scale());
		const f32							 popup_width = theme.item_width * 3.0f * scale;
		const ui::layout_out_t&				 out		 = toolbar._ui->get_tree().out(toolbar._settings_button.get_root());

		editor_popup_controller_t::find(*toolbar._ui)
			->request_custom_popup({
				.install   = on_settings_popup_install,
				.uninstall = on_settings_popup_uninstall,
				.user_data = &toolbar,
				.pos	   = {out.pos.x + out.size.x - popup_width, out.pos.y + out.size.y + theme.item_spacing},
			});
	}

	void editor_widget_world_view_toolbars_t::on_settings_edit_submitted(void* user_data)
	{
		editor_settings_t& settings = editor_settings_t::get();
		settings.configurable.normalize();
		if (!settings.save())
			SFG_ERR("failed to save world view settings");
	}

	void editor_widget_world_view_toolbars_t::on_settings_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		toolbar._settings_popup.init(ui,
									 parent,
									 {
										 .callbacks =
											 {
												 .edit_submitted = on_settings_edit_submitted,
												 .user_data		 = &toolbar,
											 },
										 .settings = &editor_settings_t::get().configurable.world_view_settings,
									 });
	}

	void editor_widget_world_view_toolbars_t::on_settings_popup_uninstall(ui::ui_context_t& ui, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		toolbar._settings_popup.uninit();
	}

	u16 editor_widget_world_view_toolbars_t::on_framing_aspect_selected(void* user_data)
	{
		return static_cast<u16>(editor_settings_t::get().configurable.world_view_settings.framing_guides.aspect);
	}

	void editor_widget_world_view_toolbars_t::on_framing_aspect_pressed(u16 value, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar					= *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_settings_t&					 settings					= editor_settings_t::get();
		settings.configurable.world_view_settings.framing_guides.aspect = static_cast<editor_framing_aspect_e>(value);
		toolbar._framing_guides_button.set_toggled(settings.configurable.world_view_settings.framing_guides.is_any_enabled());
		toolbar._framing_aspect_dropdown.refresh_title();

		if (!settings.save())
			SFG_ERR("failed to save framing guide settings");
	}

	const char* editor_widget_world_view_toolbars_t::on_framing_aspect_build_title(u64 value, void* user_data)
	{
		if (value == static_cast<u64>(editor_framing_aspect_e::none))
			return "Aspect";

		for (const editor_dropdown_item_t& item : WORLD_VIEW_FRAMING_ASPECT_ITEMS)
		{
			if (item.value == value)
				return item.text;
		}

		return "Aspect";
	}

	void editor_widget_world_view_toolbars_t::on_framing_guides_pressed(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar	 = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		const editor_theme_t&				 theme		 = editor_theme_t::get();
		const f32							 scale		 = ui::get_valid_scale(toolbar._ui->get_ui_scale());
		const f32							 popup_width = theme.item_width * 2.8f * scale;
		const ui::layout_out_t&				 out		 = toolbar._ui->get_tree().out(toolbar._framing_guides_button.get_root());

		editor_popup_controller_t::find(*toolbar._ui)
			->request_custom_popup({
				.install   = on_framing_guides_popup_install,
				.uninstall = on_framing_guides_popup_uninstall,
				.user_data = &toolbar,
				.pos	   = {out.pos.x + out.size.x - popup_width, out.pos.y + out.size.y + theme.item_spacing},
			});
	}

	void editor_widget_world_view_toolbars_t::on_framing_guides_edited(void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		toolbar._framing_guides_button.set_toggled(editor_settings_t::get().configurable.world_view_settings.framing_guides.is_any_enabled());
	}

	void editor_widget_world_view_toolbars_t::on_framing_guides_edit_submitted(void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar  = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_settings_t&					 settings = editor_settings_t::get();
		settings.configurable.normalize();
		toolbar._framing_guides_button.set_toggled(settings.configurable.world_view_settings.framing_guides.is_any_enabled());

		if (!settings.save())
			SFG_ERR("failed to save framing guide settings");
	}

	void editor_widget_world_view_toolbars_t::on_framing_guides_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		ui::layout_tree_t&					 tree	 = ui.get_tree();
		const editor_theme_t&				 theme	 = editor_theme_t::get();

		toolbar._framing_guides_popup_root = ui.allocate_widget();
		ui.set_widget_debug_name(toolbar._framing_guides_popup_root, "world_view_framing_guides_popup");
		tree.attach(parent, toolbar._framing_guides_popup_root);

		ui::layout_in_t& root_in = tree.in(toolbar._framing_guides_popup_root);
		root_in.size_mode_x		 = ui::axis_mode_e::fixed;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value.x	 = theme.item_width * 2.8f;
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;

		void* guides = &editor_settings_t::get().configurable.world_view_settings.framing_guides;
		toolbar._framing_guides_reflection.init(ui,
												toolbar._framing_guides_popup_root,
												{
													.callbacks =
														{
															.edited			= on_framing_guides_edited,
															.edit_submitted = on_framing_guides_edit_submitted,
															.user_data		= &toolbar,
														},
													.objects = {.data = &guides, .size = 1},
													.type_id = type_id_t<editor_framing_guides_settings_t>::value,
												});
	}

	void editor_widget_world_view_toolbars_t::on_framing_guides_popup_uninstall(ui::ui_context_t& ui, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		toolbar._framing_guides_reflection.uninit();
		ui.deallocate_widget(toolbar._framing_guides_popup_root);
		toolbar._framing_guides_popup_root = NULL_WIDGET;
	}

	void editor_widget_world_view_toolbars_t::on_transform_tools_pressed(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		const editor_theme_t&				 theme	 = editor_theme_t::get();
		const ui::layout_out_t&				 out	 = toolbar._ui->get_tree().out(toolbar._transform_tools_button.get_root());

		editor_popup_controller_t::find(*toolbar._ui)
			->request_custom_popup({
				.install   = on_transform_tools_popup_install,
				.uninstall = on_transform_tools_popup_uninstall,
				.user_data = &toolbar,
				.pos	   = {out.pos.x, out.pos.y + out.size.y + theme.item_spacing},
			});
	}

	void editor_widget_world_view_toolbars_t::on_transform_tools_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		toolbar._transform_tools_popup.init(ui,
											parent,
											{
												.state = &toolbar._transform_tools_state,
												.world = toolbar._edit_world,
											});
	}

	void editor_widget_world_view_toolbars_t::on_transform_tools_popup_uninstall(ui::ui_context_t& ui, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		toolbar._transform_tools_popup.uninit();
	}

	void editor_widget_world_view_toolbars_t::on_locality_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_edit_context().set_transform_locality(toggled ? editor_transform_locality_e::world : editor_transform_locality_e::local);
	}

	void editor_widget_world_view_toolbars_t::on_pivot_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_t&						 world	 = *editor_world_controller_t::get().get_editor_world(toolbar._edit_world);

		world.cancel_gizmo_action();
		world.get_edit_context().set_transform_pivot(toggled ? editor_transform_pivot_e::center : editor_transform_pivot_e::anchor);
	}

	void editor_widget_world_view_toolbars_t::on_snapping_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_edit_context().set_transform_snapping(toggled ? editor_transform_snapping_e::default_ : editor_transform_snapping_e::none);
		toolbar.save_editor_settings();
	}

	void editor_widget_world_view_toolbars_t::on_grid_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_edit_context().set_grid_enabled(toggled);
		toolbar.save_editor_settings();
	}

	void editor_widget_world_view_toolbars_t::on_bounding_boxes_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_edit_context().set_bounding_boxes_enabled(toggled);
		toolbar.save_editor_settings();
	}

	void editor_widget_world_view_toolbars_t::on_physics_debug_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_edit_context().set_physics_debug_enabled(toggled);
		toolbar.save_editor_settings();
	}

	void editor_widget_world_view_toolbars_t::on_perf_metrics_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar  = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);
		editor_settings_t&					 settings = editor_settings_t::get();

		editor_world_controller_t::get().get_editor_world(toolbar._edit_world)->get_world().set_stats_debug_type(toggled ? world_stats_debug_type_e::detailed : world_stats_debug_type_e::none);

		settings.configurable.world_view_settings.perf_metrics_enabled = toggled;

		if (!settings.save())
			SFG_ERR("failed to save world view settings");
	}

	void editor_widget_world_view_toolbars_t::on_ragdoll_simulate_pressed(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._ragdoll_callbacks.on_simulate != nullptr)
			toolbar._ragdoll_callbacks.on_simulate(toolbar._ragdoll_callbacks.user_data);
	}

	void editor_widget_world_view_toolbars_t::on_ragdoll_reset_pressed(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._ragdoll_callbacks.on_reset != nullptr)
			toolbar._ragdoll_callbacks.on_reset(toolbar._ragdoll_callbacks.user_data);
	}

	void editor_widget_world_view_toolbars_t::on_ragdoll_mesh_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._ragdoll_callbacks.on_mesh_toggled != nullptr)
			toolbar._ragdoll_callbacks.on_mesh_toggled(toggled, toolbar._ragdoll_callbacks.user_data);
	}

	void editor_widget_world_view_toolbars_t::on_ragdoll_skeleton_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._ragdoll_callbacks.on_skeleton_toggled != nullptr)
			toolbar._ragdoll_callbacks.on_skeleton_toggled(toggled, toolbar._ragdoll_callbacks.user_data);
	}

	void editor_widget_world_view_toolbars_t::on_ragdoll_capsules_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._ragdoll_callbacks.on_capsules_toggled != nullptr)
			toolbar._ragdoll_callbacks.on_capsules_toggled(toggled, toolbar._ragdoll_callbacks.user_data);
	}

	void editor_widget_world_view_toolbars_t::on_ragdoll_limits_toggled(bool toggled, void* user_data)
	{
		editor_widget_world_view_toolbars_t& toolbar = *static_cast<editor_widget_world_view_toolbars_t*>(user_data);

		if (toolbar._ragdoll_callbacks.on_limits_toggled != nullptr)
			toolbar._ragdoll_callbacks.on_limits_toggled(toggled, toolbar._ragdoll_callbacks.user_data);
	}
}
