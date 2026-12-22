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
#include "editor/ui/widgets/inspector/editor_widget_inspector.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/blockout/editor_blockout_controller.hpp"
#include "editor/blockout/editor_blockout_mesh_builder.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/commands/editor_command_component_edit.hpp"
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/ui/widgets/editor_widget_entity_info.hpp"
#include "editor/ui/widgets/editor_widget_directional_shadows.hpp"
#include "editor/ui/widgets/sequencer/editor_widget_sequence_bindings.hpp"
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/reflection/reflection_icons.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/resources/world_cook.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <algorithm>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_widget_inspector_t::set_display_entity(entity_id_t entity)
	{
		const entity_id_t entities[] = {entity};
		set_display_entity({.data = entities, .size = 1});
	}

	void editor_widget_inspector_t::set_display_entity(span_t<const entity_id_t> entities)
	{
		if (entities.size == 0)
			_display_entities.resize(0);
		else
			_display_entities.assign(entities.data, entities.data + entities.size);

		refresh_display();
	}

	void editor_widget_inspector_t::prepare_component_reload()
	{
		save_display_state();
		clear_display();
		_copied_component_stream.destroy();
		_copied_component_type = 0;
	}

	void editor_widget_inspector_t::refresh_display()
	{
		save_display_state();
		clear_display();
		if (!_display_entities.empty())
			create_entity_display();
	}

	void editor_widget_inspector_t::save_display_state()
	{
		for (const component_display_t& display : _component_displays)
		{
			display.reflect->save_fold_states();
			component_display_state_t* state = find_component_display_state(display.type_id);
			if (state == nullptr)
			{
				_component_states.push_back({.type_id = display.type_id});
				state = &_component_states.back();
			}
			state->folded = display.fold->is_folded();
		}
	}

	void editor_widget_inspector_t::clear_display()
	{
		clear_entity_info_edit();
		clear_component_edit();

		if (_entity_info != nullptr)
		{
			_entity_info->uninit();
			delete _entity_info;
			_entity_info = nullptr;
		}

		if (_entity_info_fold != nullptr)
		{
			_entity_info_fold->uninit();
			delete _entity_info_fold;
			_entity_info_fold = nullptr;
		}

		if (_add_component_button != nullptr)
		{
			_add_component_button->uninit();
			delete _add_component_button;
			_add_component_button = nullptr;
		}

		if (_add_component_row != NULL_WIDGET)
		{
			_ui->deallocate_widget(_add_component_row);
			_add_component_row = NULL_WIDGET;
		}
		for (component_display_t& display : _component_displays)
		{
			if (display.action_btn_a != nullptr)
			{
				display.action_btn_a->uninit();
				delete display.action_btn_a;
			}

			if (display.action_row != NULL_WIDGET)
				_ui->deallocate_widget(display.action_row);

			display.reflect->uninit();
			display.fold->uninit();
			delete display.reflect;
			delete display.fold;
			delete display.edit_user_data;
		}
		_component_displays.resize(0);
	}

	void editor_widget_inspector_t::create_entity_display()
	{
		if (_display_entities.empty())
			return;

		world_t&		  world				= editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		const bool		  prefab_referenced = _allow_prefab_blocks && is_selection_prefab_referenced();
		const bool		  prefab_blocked	= _allow_prefab_blocks && is_selection_prefab_child();
		const entity_id_t first_entity		= _display_entities.front();

		_entity_info	  = new editor_widget_entity_info_t();
		_entity_info_fold = new editor_widget_fold_t();
		_entity_info_fold->init(*_ui, _column, {.label = "Entity Info", .folded = false, .settings_button = !prefab_blocked});
		_entity_info->init(*_ui, _entity_info_fold->get_body(), {.break_prefab = on_entity_info_break_prefab, .user_data = this, .world = _edit_world, .is_prefab = prefab_referenced, .block_edits = prefab_blocked});
		_entity_info->set_name_submitted_callback(on_entity_info_name_submitted, this);
		_entity_info->set_edit_callbacks({.edit_begin = on_entity_info_edit_begin, .edit_submitted = on_entity_info_edit_submitted, .user_data = this});
		_entity_info->set_entities(world, {.data = _display_entities.data(), .size = _display_entities.size()});

		if (!prefab_blocked)
		{
			ui::listener_bundle_t entity_info_settings_listener = {};
			entity_info_settings_listener.user_data				= this;
			entity_info_settings_listener.on_click				= on_entity_info_settings_clicked;
			_ui->get_input().set_listener(_entity_info_fold->get_settings_button(), entity_info_settings_listener);
		}

		for (const ecs_component_table_t& component_table : world.get_component_tables())
		{
			if (!component_table.has(first_entity))
				continue;

			const reflected_type_t* reflected_type = reflection_registry_t::get().find_type(component_table.get_type_desc().type_id);

			if (reflected_type == nullptr || reflected_type->flags.is_set(reflected_type_flag_no_ui))
				continue;

			bool common_component = true;

			for (size_t i = 1; i < _display_entities.size(); ++i)
			{
				if (!component_table.has(_display_entities[i]))
				{
					common_component = false;
					break;
				}
			}

			if (!common_component)
				continue;

			_component_displays.push_back({});
			component_display_t& display = _component_displays.back();
			display.fold				 = new editor_widget_fold_t();
			display.reflect				 = new editor_widget_reflection_t();
			display.edit_user_data		 = new component_edit_callback_data_t{.panel = this, .component_type = component_table.get_type_desc().type_id};
			display.type_id				 = component_table.get_type_desc().type_id;
			display.objects.reserve(_display_entities.size());

			ecs_component_table_t& mutable_table = world.get_component_table(display.type_id);

			for (entity_id_t entity : _display_entities)
				display.objects.push_back(mutable_table.get(entity));

			component_display_state_t* state = find_component_display_state(display.type_id);

			display.fold->init(*_ui,
							   _column,
							   {.label			 = reflected_type->display_name != nullptr ? reflected_type->display_name : reflected_type->name,
								.icon			 = reflected_type->icon[0] != '\0' ? reflected_type->icon : ICON_COMPONENT_GENERIC,
								.folded			 = state != nullptr && state->folded,
								.settings_button = !prefab_blocked});

			display.reflect->init(*_ui,
								  display.fold->get_body(),
								  {
									  .fold_states = &_field_states,
									  .callbacks =
										  {
											  .edit_begin	  = on_component_edit_begin,
											  .edit_submitted = on_component_edit_submitted,
											  .user_data	  = display.edit_user_data,
										  },
									  .objects					= {.data = display.objects.data(), .size = display.objects.size()},
									  .entities					= {.data = _display_entities.data(), .size = _display_entities.size()},
									  .type_id					= component_table.get_type_desc().type_id,
									  .world					= _edit_world,
									  .dropdown_items			= resolve_dropdown_items,
									  .dropdown_items_user_data = display.edit_user_data,
									  .override_field			= override_field,
									  .override_field_user_data = display.edit_user_data,
									  .block_edits				= prefab_blocked,
								  });

			if (!prefab_blocked)
			{
				ui::listener_bundle_t settings_listener = {};
				settings_listener.user_data				= this;
				settings_listener.on_click				= on_component_settings_clicked;
				_ui->get_input().set_listener(display.fold->get_settings_button(), settings_listener);

				const bool is_blockout_brush = display.type_id == type_id_t<component_blockout_brush_t>::value;

				if (_display_entities.size() == 1 && is_blockout_brush)
				{
					const editor_theme_t& theme = editor_theme_t::get();
					ui::layout_tree_t&	  tree	= _ui->get_tree();

					display.action_row = _ui->allocate_widget();
					_ui->set_widget_debug_name(display.action_row, "inspector_blockout_actions");
					tree.attach(display.fold->get_body(), display.action_row);

					ui::layout_in_t& row_in = tree.in(display.action_row);
					row_in.flow				= ui::flow_e::row;
					row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
					row_in.size_mode_y		= ui::axis_mode_e::fixed;
					row_in.size_value		= {1.0f, theme.action_button_height + theme.margin_vertical};
					row_in.child_spacing	= theme.item_spacing;
					row_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

					display.action_btn_a = new editor_widget_button_t();
					display.action_btn_a->init(*_ui, display.action_row, {.text = "Bake to Static Mesh", .style = editor_widget_button_style_e::accent_subtle});

					ui::listener_bundle_t bake_listener = {};
					bake_listener.user_data				= this;
					bake_listener.on_click				= on_blockout_bake_clicked;
					_ui->get_input().set_listener(display.action_btn_a->get_root(), bake_listener);
				}
			}
		}

		if (!prefab_blocked)
			create_add_component_button();
	}

	void editor_widget_inspector_t::refresh_component_reflection(sid_t component_type)
	{
		component_display_t* display = find_component_display(component_type);

		if (display == nullptr)
			return;

		display->reflect->save_fold_states();
		display->reflect->uninit();
		delete display->reflect;

		const bool prefab_blocked = _allow_prefab_blocks && is_selection_prefab_child();
		display->reflect		  = new editor_widget_reflection_t();

		display->reflect->init(*_ui,
							   display->fold->get_body(),
							   {
								   .fold_states = &_field_states,
								   .callbacks =
									   {
										   .edit_begin	   = on_component_edit_begin,
										   .edit_submitted = on_component_edit_submitted,
										   .user_data	   = display->edit_user_data,
									   },
								   .objects					 = {.data = display->objects.data(), .size = display->objects.size()},
								   .entities				 = {.data = _display_entities.data(), .size = _display_entities.size()},
								   .type_id					 = display->type_id,
								   .world					 = _edit_world,
								   .dropdown_items			 = resolve_dropdown_items,
								   .dropdown_items_user_data = display->edit_user_data,
								   .override_field			 = override_field,
								   .override_field_user_data = display->edit_user_data,
								   .block_edits				 = prefab_blocked,
							   });

		if (component_type == type_id_t<component_skinned_mesh_renderer_t>::value)
			refresh_skeleton_dependent_components();

		if (component_type == type_id_t<component_blockout_brush_t>::value)
		{
			if (editor_world_t* ew = editor_world_controller_t::get().get_editor_world(_edit_world))
			{
				world_t&			   world	 = ew->get_world();
				ecs_component_table_t& brush_tbl = world.get_component_table(type_id_t<component_blockout_brush_t>::value);

				for (entity_id_t entity : _display_entities)
				{
					if (world.is_alive(entity) && brush_tbl.has(entity))
					{
						component_blockout_brush_t& brush = brush_tbl.get_as<component_blockout_brush_t>(entity);

						if (brush.shape == blockout_shape_e::poly_extrude)
							editor_blockout_mesh_builder_t::ensure_default_poly_points(brush);
					}
				}
			}
		}
	}

	editor_widget_reflection_field_override_t editor_widget_inspector_t::override_field(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_reflection_field_context_t& context, void* user_data)
	{
		const component_edit_callback_data_t& data = *static_cast<const component_edit_callback_data_t*>(user_data);

		if (data.component_type == type_id_t<component_sequence_player_t>::value && context.type_id == type_id_t<component_sequence_player_t>::value && context.field->field_identifier == "bindings"_hs)
		{
			editor_widget_sequence_bindings_t* bindings = new editor_widget_sequence_bindings_t();
			bindings->init(ui, parent, context);

			return {
				.destroy =
					[](void* override_data) {
						editor_widget_sequence_bindings_t* widget = static_cast<editor_widget_sequence_bindings_t*>(override_data);
						widget->uninit();
						delete widget;
					},
				.user_data = bindings,
				.fold	   = bindings->get_fold(),
				.root	   = bindings->get_root(),
			};
		}

		if (data.component_type != type_id_t<component_light_t>::value)
			return {};

		if (context.type_id != type_id_t<component_light_t>::value)
			return {};

		if (context.field->field_identifier != "directional_shadows"_hs)
			return {};

		editor_widget_directional_shadows_t* shadows = new editor_widget_directional_shadows_t();
		shadows->init(ui, parent, context);

		return {
			.destroy =
				[](void* override_data) {
					editor_widget_directional_shadows_t* widget = static_cast<editor_widget_directional_shadows_t*>(override_data);
					widget->uninit();
					delete widget;
				},
			.user_data = shadows,
			.fold	   = shadows->get_fold(),
			.root	   = shadows->get_root(),
		};
	}

	span_t<const editor_widget_reflection_dropdown_item_t> editor_widget_inspector_t::resolve_dropdown_items(sid_t field_id, sid_t owner_field_id, u32 element_index, void* user_data)
	{
		component_edit_callback_data_t& data = *static_cast<component_edit_callback_data_t*>(user_data);

		if (data.component_type != type_id_t<component_animation_player_t>::value || field_id != "mask"_hs)
			return {};

		editor_widget_inspector_t&	 panel = *data.panel;
		world_t&					 world = editor_world_controller_t::get().get_editor_world(panel._edit_world)->get_world();
		const ecs_component_table_t& table = world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value);

		panel._mask_dropdown_names.resize(0);
		panel._mask_dropdown_items.resize(0);
		panel._mask_dropdown_items.push_back({.text = "None", .value = NULL_SID});

		for (size_t entity_index = 0; entity_index < panel._display_entities.size(); ++entity_index)
		{
			const component_skinned_mesh_renderer_t* renderer = table.find_as_const<component_skinned_mesh_renderer_t>(panel._display_entities[entity_index]);
			skeleton_def_t							 skeleton = {};

			if (renderer == nullptr || !editor_asset_manager_t::get().load_skeleton_def(renderer->skeleton, skeleton))
			{
				panel._mask_dropdown_names.resize(0);
				break;
			}

			if (entity_index == 0)
			{
				panel._mask_dropdown_names.reserve(skeleton.masks.size());

				for (const skeleton_mask_def_t& mask : skeleton.masks)
					panel._mask_dropdown_names.emplace_back(mask.name);
			}
			else
			{
				for (auto name = panel._mask_dropdown_names.begin(); name != panel._mask_dropdown_names.end();)
				{
					const sid_t name_hash = TO_SID(name->c_str());
					const auto	mask	  = std::find_if(skeleton.masks.begin(), skeleton.masks.end(), [name_hash](const skeleton_mask_def_t& value) { return TO_SID(static_cast<const char*>(value.name)) == name_hash; });

					if (mask == skeleton.masks.end())
						name = panel._mask_dropdown_names.erase(name);
					else
						++name;
				}
			}

			if (panel._mask_dropdown_names.empty())
				break;
		}

		panel._mask_dropdown_items.reserve(panel._mask_dropdown_names.size() + 1);

		for (const string_t& name : panel._mask_dropdown_names)
			panel._mask_dropdown_items.push_back({.text = name.c_str(), .value = TO_SID(name.c_str())});

		return {.data = panel._mask_dropdown_items.data(), .size = panel._mask_dropdown_items.size()};
	}

	bool editor_widget_inspector_t::serialize_component_streams(sid_t component_type, span_t<const entity_id_t> entities, vector_t<ostream_t>& out_streams) const
	{
		out_streams.resize(0);

		if (_edit_world.is_null() || entities.size == 0)
			return false;

		world_t&			   world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		ecs_component_table_t& table = world.get_component_table(component_type);

		out_streams.reserve(entities.size);

		for (size_t i = 0; i < entities.size; ++i)
		{
			if (!table.has(entities.data[i]))
			{
				out_streams.resize(0);
				return false;
			}

			ostream_t stream = {};

			if (!reflection_registry_t::get().type_to_stream(table.get_type_desc().type_id, table.get(entities.data[i]), nullptr, stream))
			{
				out_streams.resize(0);
				return false;
			}

			out_streams.push_back(std::move(stream));
		}

		return true;
	}

	bool editor_widget_inspector_t::read_entity_infos(span_t<const entity_id_t> entities, vector_t<editor_entity_info_data_t>& out_infos) const
	{
		out_infos.resize(0);
		if (_edit_world.is_null() || entities.size == 0)
			return false;

		world_t& world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		out_infos.reserve(entities.size);
		for (size_t i = 0; i < entities.size; ++i)
			out_infos.push_back(editor_commands_entity_info_t::read(world, entities.data[i]));
		return true;
	}

	bool editor_widget_inspector_t::is_selection_prefab_referenced() const
	{
		world_t&					 world		  = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		const ecs_component_table_t& prefab_table = world.get_component_table(type_id_t<component_prefab_reference_t>::value);

		for (entity_id_t entity : _display_entities)
		{
			if (prefab_table.has(entity))
				return true;
		}

		return false;
	}

	bool editor_widget_inspector_t::is_selection_prefab_child() const
	{
		const editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		const world_t&		  world		   = editor_world->get_world();
		for (entity_id_t entity : _display_entities)
		{
			if (!editor_world->get_edit_context().is_entity_mutation_allowed(world, entity))
				return true;
		}
		return false;
	}

	void editor_widget_inspector_t::break_prefabs()
	{
		world_t&					 world		  = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		const ecs_component_table_t& prefab_table = world.get_component_table(type_id_t<component_prefab_reference_t>::value);
		frame_vector_t<entity_id_t>	 roots		  = {};
		roots.reserve(_display_entities.size());

		for (entity_id_t entity : _display_entities)
		{
			if (!prefab_table.has(entity))
				continue;

			for (entity_id_t current = entity; current != NULL_ENTITY_ID; current = world.get_entity_parent(current))
			{
				const component_prefab_reference_t* ref = prefab_table.find_as_const<component_prefab_reference_t>(current);

				if (ref != nullptr && ref->is_root)
				{
					if (std::find(roots.begin(), roots.end(), current) == roots.end())
						roots.push_back(current);
					break;
				}
			}
		}

		for (entity_id_t root : roots)
			world_cooker_t::break_prefab_chain(world, root);

		if (!roots.empty())
		{
			editor_world_controller_t::get().mark_world_dirty(_edit_world);
			refresh_display();

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
				static_cast<editor_panel_entities_t*>(panel)->refresh_entities();
		}
	}

	void editor_widget_inspector_t::begin_entity_info_edit()
	{
		clear_entity_info_edit();
		if (_allow_prefab_blocks && is_selection_prefab_child())
			return;
		_entity_info_edit_entities.assign(_display_entities.begin(), _display_entities.end());
		if (!read_entity_infos({.data = _entity_info_edit_entities.data(), .size = _entity_info_edit_entities.size()}, _entity_info_edit_prev_infos))
		{
			clear_entity_info_edit();
			return;
		}
		_entity_info_edit_active = true;
	}

	void editor_widget_inspector_t::submit_entity_info_edit()
	{
		if (!_entity_info_edit_active)
			return;

		vector_t<editor_entity_info_data_t> post_infos = {};
		const bool							has_post   = read_entity_infos({.data = _entity_info_edit_entities.data(), .size = _entity_info_edit_entities.size()}, post_infos);

		if (has_post)
		{
			editor_panel_world_t* const world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));
			const bool					auto_key =
				world_panel != nullptr && world_panel->is_sequencer_open() && world_panel->get_sequencer().has_active_sequence() && world_panel->get_sequencer().is_auto_key_enabled() && world_panel->get_sequencer().get_edit_world() == _edit_world;

			frame_vector_t<entity_id_t>				  entities_copy = {};
			frame_vector_t<editor_entity_info_data_t> prev_copy		= {};
			frame_vector_t<editor_entity_info_data_t> post_copy		= {};

			if (auto_key)
			{
				entities_copy.assign(_entity_info_edit_entities.begin(), _entity_info_edit_entities.end());
				prev_copy.assign(_entity_info_edit_prev_infos.begin(), _entity_info_edit_prev_infos.end());
				post_copy.assign(post_infos.begin(), post_infos.end());
			}

			editor_commands_entity_info_t::edit(_edit_world,
												{.data = _entity_info_edit_entities.data(), .size = _entity_info_edit_entities.size()},
												{.data = _entity_info_edit_prev_infos.data(), .size = _entity_info_edit_prev_infos.size()},
												{.data = post_infos.data(), .size = post_infos.size()});

			if (auto_key)
			{
				editor_widget_sequencer_t& seq = world_panel->get_sequencer();

				for (size_t i = 0; i < entities_copy.size(); ++i)
				{
					const entity_id_t entity		= entities_copy[i];
					const bool		  pos_changed	= !post_copy[i].pos.equals(prev_copy[i].pos, 0.0001f);
					const bool		  rot_changed	= math::abs(post_copy[i].rot.dot(prev_copy[i].rot)) < 0.99999f;
					const bool		  scale_changed = !post_copy[i].scale.equals(prev_copy[i].scale, 0.0001f);

					if (pos_changed)
						seq.capture_base_transform_value(entity, sequence_track_kind_e::transform_pos, {prev_copy[i].pos.x, prev_copy[i].pos.y, prev_copy[i].pos.z, 0.0f});

					if (rot_changed)
						seq.capture_base_transform_value(entity, sequence_track_kind_e::transform_rot, {prev_copy[i].rot.x, prev_copy[i].rot.y, prev_copy[i].rot.z, prev_copy[i].rot.w});

					if (scale_changed)
						seq.capture_base_transform_value(entity, sequence_track_kind_e::transform_scale, {prev_copy[i].scale.x, prev_copy[i].scale.y, prev_copy[i].scale.z, 0.0f});

					if (pos_changed || rot_changed || scale_changed)
						seq.key_entity_transform(entity, pos_changed, rot_changed, scale_changed);
				}
			}
		}

		clear_entity_info_edit();
	}

	void editor_widget_inspector_t::clear_entity_info_edit()
	{
		_entity_info_edit_entities.resize(0);
		_entity_info_edit_prev_infos.resize(0);

		_entity_info_edit_active = false;
	}

	void editor_widget_inspector_t::begin_component_edit(sid_t component_type)
	{
		clear_component_edit();
		if (_allow_prefab_blocks && is_selection_prefab_child())
			return;
		_component_edit_entities.assign(_display_entities.begin(), _display_entities.end());
		if (!serialize_component_streams(component_type, {.data = _component_edit_entities.data(), .size = _component_edit_entities.size()}, _component_edit_prev_streams))
		{
			clear_component_edit();
			return;
		}
		_component_edit_type   = component_type;
		_component_edit_active = true;
	}

	void editor_widget_inspector_t::submit_component_edit(sid_t component_type)
	{
		if (!_component_edit_active || _component_edit_type != component_type)
			return;

		vector_t<ostream_t> post_streams = {};

		if (serialize_component_streams(component_type, {.data = _component_edit_entities.data(), .size = _component_edit_entities.size()}, post_streams))
		{
			editor_command_component_edit_t::edit(_edit_world,
												  {.data = _component_edit_entities.data(), .size = _component_edit_entities.size()},
												  component_type,
												  {.data = _component_edit_prev_streams.data(), .size = _component_edit_prev_streams.size()},
												  {.data = post_streams.data(), .size = post_streams.size()});
		}

		clear_component_edit();

		if (component_type == type_id_t<component_skinned_mesh_renderer_t>::value)
			refresh_skeleton_dependent_components();

		if (component_type == type_id_t<component_blockout_brush_t>::value)
		{
			if (editor_world_t* ew = editor_world_controller_t::get().get_editor_world(_edit_world))
			{
				world_t&			   world	 = ew->get_world();
				ecs_component_table_t& brush_tbl = world.get_component_table(type_id_t<component_blockout_brush_t>::value);

				for (entity_id_t entity : _display_entities)
				{
					if (world.is_alive(entity) && brush_tbl.has(entity))
					{
						component_blockout_brush_t& brush = brush_tbl.get_as<component_blockout_brush_t>(entity);

						if (brush.shape == blockout_shape_e::poly_extrude)
							editor_blockout_mesh_builder_t::ensure_default_poly_points(brush);
					}
				}
			}
		}

		if (component_type == type_id_t<component_sequence_player_t>::value)
		{
			if (editor_world_t* ew = editor_world_controller_t::get().get_editor_world(_edit_world))
				ew->get_world().get_sequence_controller().invalidate_bindings();

			if (editor_panel_world_t* world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD)))
			{
				if (world_panel->get_sequencer().get_edit_world() == _edit_world)
					world_panel->get_sequencer().on_player_component_changed();
			}
		}
	}

	void editor_widget_inspector_t::refresh_skeleton_dependent_components()
	{
		frame_vector_t<sid_t> types_to_refresh = {};

		for (const component_display_t& display : _component_displays)
		{
			const bool is_player	  = display.type_id == type_id_t<component_animation_player_t>::value;
			const bool uses_bone_refs = display.reflect != nullptr && display.reflect->is_using_bone_references();

			if (is_player || uses_bone_refs)
				types_to_refresh.push_back(display.type_id);
		}

		for (sid_t type_id : types_to_refresh)
			refresh_component_reflection(type_id);
	}

	void editor_widget_inspector_t::clear_component_edit()
	{
		_component_edit_entities.resize(0);
		_component_edit_prev_streams.resize(0);

		_component_edit_type   = 0;
		_component_edit_active = false;
	}

	bool editor_widget_inspector_t::is_displaying_any_entity(span_t<const entity_id_t> entities) const
	{
		for (size_t i = 0; i < entities.size; ++i)
		{
			if (std::find(_display_entities.begin(), _display_entities.end(), entities.data[i]) != _display_entities.end())
				return true;
		}
		return false;
	}

	editor_widget_inspector_t::component_display_t* editor_widget_inspector_t::find_component_display(sid_t type_id)
	{
		for (component_display_t& display : _component_displays)
		{
			if (display.type_id == type_id)
				return &display;
		}
		return nullptr;
	}

	editor_widget_inspector_t::component_display_state_t* editor_widget_inspector_t::find_component_display_state(sid_t type_id)
	{
		for (component_display_state_t& state : _component_states)
		{
			if (state.type_id == type_id)
				return &state;
		}
		return nullptr;
	}

	void editor_widget_inspector_t::on_blockout_bake_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_inspector_t& inspector = *static_cast<editor_widget_inspector_t*>(user_data);

		if (inspector._display_entities.size() != 1 || inspector._edit_world.is_null())
			return;

		if (editor_blockout_controller_t::bake_entity_to_static_mesh(inspector._edit_world, inspector._display_entities[0]))
		{
			inspector.refresh_display();

			if (editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ENTITIES))
				static_cast<editor_panel_entities_t*>(panel)->refresh_entities();
		}
	}

}
