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

#include "editor/ui/widgets/editor_widget_entity_info.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>

namespace sfg
{
	namespace
	{
		void fit_control(ui::ui_context_t& ui, ui::widget_id_t id)
		{
			const editor_theme_t& theme = editor_theme_t::get();

			ui::layout_in_t& in = ui.get_tree().in(id);
			in.size_mode_x		= ui::axis_mode_e::fill;
			in.size_mode_y		= ui::axis_mode_e::fixed;
			in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			in.anchor_y			= ui::anchor_e::center;
			in.pos_value.y		= 0.5f;
			in.size_value		= {1.0f, theme.item_height};
		}

	}

	void editor_widget_entity_info_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_entity_info_config_t& config)
	{
		_ui						= &ui;
		_edit_world				= config.world;
		_world					= &editor_world_controller_t::get().get_editor_world(config.world)->get_world();
		_break_prefab_callback	= config.break_prefab;
		_break_prefab_user_data = config.user_data;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "entity_info");
		tree.attach(parent, _root);
		ui.set_pre_layout_tick(_root, on_pre_layout_tick, this);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value		 = {1.0f, 1.0f};
		root_in.flow			 = ui::flow_e::column;

		_fields_root = ui.allocate_widget();
		ui.set_widget_debug_name(_fields_root, "entity_info_fields");
		tree.attach(_root, _fields_root);

		ui::layout_in_t& fields_in = tree.in(_fields_root);
		fields_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		fields_in.size_mode_y	   = ui::axis_mode_e::sum_children;
		fields_in.size_value	   = {1.0f, 1.0f};
		fields_in.flow			   = ui::flow_e::column;

		const editor_property_row_t name_row	= editor_misc_widgets_t::make_property_row_with_label(ui, _fields_root, "Name");
		u8*							name_field	= reinterpret_cast<u8*>(_name_fallback);
		editor_input_field_config_t name_config = {};
		name_config.placeholder					= "Name";
		name_config.callbacks.edit_begin		= on_edit_begin;
		name_config.callbacks.edit_submitted	= on_name_input_submitted;
		name_config.callbacks.user_data			= this;
		name_config.field						= {
			.fields		= {.data = &name_field, .size = 1},
			.field_size = sizeof(component_name_t::text),
			.type		= editor_input_field_field_type_e::char_array,
		};
		_name_input.init(ui, name_row.right, name_config);
		fit_control(ui, _name_input.get_root());

		const editor_property_row_t guid_row = editor_misc_widgets_t::make_property_row_with_label(ui, _fields_root, "GUID");
		_guid_label							 = ui.allocate_widget();
		ui.set_widget_debug_name(_guid_label, "entity_info_guid_label");
		tree.attach(guid_row.right, _guid_label);
		tree.draw_order(_guid_label) = tree.draw_order(guid_row.right) + 1;

		ui::layout_in_t& guid_label_in = tree.in(_guid_label);
		guid_label_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		guid_label_in.size_mode_y	   = ui::axis_mode_e::fixed;
		guid_label_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		guid_label_in.anchor_y		   = ui::anchor_e::center;
		guid_label_in.pos_value.y	   = 0.5f;
		guid_label_in.size_value	   = {1.0f, theme.item_height};

		ui.set_widget_text(_guid_label, "");

		ui.get_paint().set_text(_guid_label,
								ui.widget_text(_guid_label),
								ui.widget_text_len(_guid_label),
								{.font = theme.font_default_mono, .color = theme.color_text1, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		const auto add_transform_key_btn = [&](u32 idx, ui::widget_id_t row_right, const char* tooltip) {
			const ui::widget_id_t btn = editor_icon_widgets_t::add_naked_icon_button(ui, row_right, ICON_KEYFRAME, 14.0f, theme.color_text2, theme.color_text0, theme.color_accent2, theme.color_text_disabled);
			_keyframe_buttons[idx]	  = btn;
			_keyframe_icons[idx]	  = tree.node(btn).first_child;
			tree.set_visible(btn, false);
			ui.get_input().set_listener(btn, {.on_click = on_keyframe_clicked, .user_data = this});

			if (editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(ui))
				tc->set_tooltip(btn, {.text = tooltip});
		};

		const editor_property_row_t position_row	= editor_misc_widgets_t::make_property_row_with_label(ui, _fields_root, "Position");
		editor_vec3_field_config_t	position_config = {};
		position_config.callbacks.edit_begin		= on_edit_begin;
		position_config.callbacks.edited			= on_position_changed;
		position_config.callbacks.edit_submitted	= on_edit_submitted;
		position_config.callbacks.user_data			= this;
		_position_field.init(ui, position_row.right, position_config);
		fit_control(ui, _position_field.get_root());
		add_transform_key_btn(0, position_row.right, "Key Position");

		const editor_property_row_t rotation_row	= editor_misc_widgets_t::make_property_row_with_label(ui, _fields_root, "Rotation");
		editor_quat_field_config_t	rotation_config = {};
		rotation_config.callbacks.edit_begin		= on_edit_begin;
		rotation_config.callbacks.edited			= on_rotation_changed;
		rotation_config.callbacks.edit_submitted	= on_edit_submitted;
		rotation_config.callbacks.user_data			= this;
		_rotation_field.init(ui, rotation_row.right, rotation_config);
		fit_control(ui, _rotation_field.get_root());
		add_transform_key_btn(1, rotation_row.right, "Key Rotation");

		const editor_property_row_t scale_row	 = editor_misc_widgets_t::make_property_row_with_label(ui, _fields_root, "Scale");
		editor_vec3_field_config_t	scale_config = {};
		scale_config.callbacks.edit_begin		 = on_edit_begin;
		scale_config.callbacks.edited			 = on_scale_changed;
		scale_config.callbacks.edit_submitted	 = on_edit_submitted;
		scale_config.callbacks.user_data		 = this;
		_scale_field.init(ui, scale_row.right, scale_config);
		fit_control(ui, _scale_field.get_root());
		add_transform_key_btn(2, scale_row.right, "Key Scale");

		editor_misc_widgets_t::apply_alternating_row_backgrounds(ui, _fields_root);

		if (config.block_edits)
			_blocker = editor_misc_widgets_t::add_edit_blocker(ui, _fields_root);

		if (config.is_prefab)
		{
			const ui::widget_id_t notice_row = ui.allocate_widget();
			ui.set_widget_debug_name(notice_row, "entity_info_prefab_notice_row");
			tree.attach(_root, notice_row);

			ui::layout_in_t& notice_row_in = tree.in(notice_row);
			notice_row_in.flow			   = ui::flow_e::row;
			notice_row_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
			notice_row_in.size_mode_y	   = ui::axis_mode_e::sum_children;
			notice_row_in.size_value	   = {1.0f, 1.0f};
			notice_row_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

			const char* notice_text = config.block_edits ? "Prefab child editing is disabled. Break Prefab to edit it." : "Prefab instance. Break Prefab to detach it.";
			_prefab_notice			= editor_misc_widgets_t::make_notice_box(ui, notice_row, notice_text, editor_notice_severity_e::warning, "entity_info_prefab_notice");

			editor_misc_widgets_t::add_spacer(ui, _root, {theme.item_spacing, theme.item_spacing});

			const ui::widget_id_t break_row = ui.allocate_widget();
			ui.set_widget_debug_name(break_row, "entity_info_break_prefab_row");
			tree.attach(_root, break_row);

			ui::layout_in_t& break_row_in = tree.in(break_row);
			break_row_in.flow			  = ui::flow_e::row;
			break_row_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
			break_row_in.size_mode_y	  = ui::axis_mode_e::fixed;
			break_row_in.size_value		  = {1.0f, theme.action_button_height};
			break_row_in.child_margins	  = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};

			_break_prefab_button.init(ui,
									  break_row,
									  {
										  .text	 = "Break Prefab",
										  .style = editor_widget_button_style_e::accent_subtle,
									  });

			ui::listener_bundle_t listener = {};
			listener.user_data			   = this;
			listener.on_click			   = on_break_prefab_clicked;
			ui.get_input().set_listener(_break_prefab_button.get_root(), listener);
		}
	}

	void editor_widget_entity_info_t::uninit()
	{
		if (editor_tooltip_controller_t* tc = editor_tooltip_controller_t::find(*_ui))
		{
			for (u32 i = 0; i < 3; ++i)
			{
				if (_keyframe_buttons[i] != NULL_WIDGET)
					tc->clear_tooltip(_keyframe_buttons[i]);
			}
		}

		if (_break_prefab_button.get_root() != NULL_WIDGET)
			_break_prefab_button.uninit();
		_scale_field.uninit();
		_rotation_field.uninit();
		_position_field.uninit();
		_name_input.uninit();
		_ui->deallocate_widget(_root);

		_ui						 = nullptr;
		_world					 = nullptr;
		_edit_world				 = {};
		_root					 = NULL_WIDGET;
		_guid_label				 = NULL_WIDGET;
		_prefab_notice			 = {};
		_fields_root			 = NULL_WIDGET;
		_blocker				 = NULL_WIDGET;
		_last_sequencer_revision = 0;
		_last_sequencer_visible	 = false;

		for (u32 i = 0; i < 3; ++i)
		{
			_keyframe_buttons[i] = NULL_WIDGET;
			_keyframe_icons[i]	 = NULL_WIDGET;
		}
		_entity					  = NULL_ENTITY_ID;
		_name_fallback[0]		  = '\0';
		_name_submitted_callback  = nullptr;
		_name_submitted_user_data = nullptr;
		_break_prefab_callback	  = nullptr;
		_break_prefab_user_data	  = nullptr;
		_callbacks				  = {};
		_entities.resize(0);
	}

	void editor_widget_entity_info_t::set_entity(world_t& world, entity_id_t entity)
	{
		const entity_id_t entities[] = {entity};
		set_entities(world, {.data = entities, .size = 1});
	}

	void editor_widget_entity_info_t::set_entities(world_t& world, span_t<const entity_id_t> entities)
	{
		_world	= &world;
		_entity = entities.data[0];
		_entities.assign(entities.data, entities.data + entities.size);
		refresh_controls();
	}

	void editor_widget_entity_info_t::set_name_submitted_callback(editor_widget_entity_info_name_submitted_fn callback, void* user_data)
	{
		_name_submitted_callback  = callback;
		_name_submitted_user_data = user_data;
	}

	void editor_widget_entity_info_t::set_edit_callbacks(const editor_widget_callbacks_t& callbacks)
	{
		_callbacks = callbacks;
	}

	void editor_widget_entity_info_t::refresh_controls()
	{
		if (_entities.size() > 1)
		{
			_ui->set_widget_text(_guid_label, "Mixed");
		}
		else
		{
			char text[32] = {};
			std::snprintf(text, sizeof(text), "%llu", static_cast<unsigned long long>(_world->get_entity_guid(_entity)));
			_ui->set_widget_text(_guid_label, text);
		}

		const editor_theme_t& theme = editor_theme_t::get();
		_ui->get_paint().set_text(_guid_label,
								  _ui->widget_text(_guid_label),
								  _ui->widget_text_len(_guid_label),
								  {.font = theme.font_default_mono, .color = theme.color_text1, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		frame_vector_t<u8*> name_values = {};
		name_values.reserve(_entities.size());

		ecs_component_table_t* name_table = _world->find_component_table(type_id_t<component_name_t>::value);

		for (entity_id_t entity : _entities)
		{
			component_name_t& name = name_table->get_as<component_name_t>(entity);
			name_values.push_back(reinterpret_cast<u8*>(name.text));
		}

		_name_input.update_field_data({
			.fields		= {.data = name_values.data(), .size = name_values.size()},
			.field_size = sizeof(component_name_t::text),
			.type		= editor_input_field_field_type_e::char_array,
		});

		refresh_transform_controls(false);
	}

	void editor_widget_entity_info_t::refresh_transform_controls(bool preserve_edits)
	{
		const bool refresh_position = !preserve_edits || !_position_field.is_editing();
		const bool refresh_rotation = !preserve_edits || !_rotation_field.is_editing();
		const bool refresh_scale	= !preserve_edits || !_scale_field.is_editing();

		if (!refresh_position && !refresh_rotation && !refresh_scale)
			return;

		frame_vector_t<vec3f_t*> position_values = {};
		frame_vector_t<quat_t*>	 rotation_values = {};
		frame_vector_t<vec3f_t*> scale_values	 = {};
		position_values.reserve(refresh_position ? _entities.size() : 0);
		rotation_values.reserve(refresh_rotation ? _entities.size() : 0);
		scale_values.reserve(refresh_scale ? _entities.size() : 0);

		ecs_component_table_t* transform_table = _world->find_component_table(type_id_t<component_transform_t>::value);

		for (entity_id_t entity : _entities)
		{
			component_transform_t& transform = transform_table->get_as<component_transform_t>(entity);

			if (refresh_position)
				position_values.push_back(&transform.pos);

			if (refresh_rotation)
				rotation_values.push_back(&transform.rot);

			if (refresh_scale)
				scale_values.push_back(&transform.scale);
		}

		if (refresh_position)
			_position_field.update_field_data({.fields = {.data = position_values.data(), .size = position_values.size()}});

		if (refresh_rotation)
			_rotation_field.update_field_data({.fields = {.data = rotation_values.data(), .size = rotation_values.size()}});

		if (refresh_scale)
			_scale_field.update_field_data({.fields = {.data = scale_values.data(), .size = scale_values.size()}});
	}

	void editor_widget_entity_info_t::on_edit_begin(void* user_data)
	{
		static_cast<editor_widget_entity_info_t*>(user_data)->begin_edit();
	}

	void editor_widget_entity_info_t::on_name_input_submitted(void* user_data)
	{
		editor_widget_entity_info_t& entity_info = *static_cast<editor_widget_entity_info_t*>(user_data);
		entity_info.submit_names();
		entity_info.submit_edit();
	}

	void editor_widget_entity_info_t::on_position_changed(void* user_data)
	{
		editor_widget_entity_info_t& entity_info = *static_cast<editor_widget_entity_info_t*>(user_data);

		entity_info.apply_position_values();
	}

	void editor_widget_entity_info_t::on_rotation_changed(void* user_data)
	{
		editor_widget_entity_info_t& entity_info = *static_cast<editor_widget_entity_info_t*>(user_data);

		entity_info.apply_rotation_values();
	}

	void editor_widget_entity_info_t::on_scale_changed(void* user_data)
	{
		editor_widget_entity_info_t& entity_info = *static_cast<editor_widget_entity_info_t*>(user_data);

		entity_info.apply_scale_values();
	}

	void editor_widget_entity_info_t::on_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_entity_info_t*>(user_data)->submit_edit();
	}

	void editor_widget_entity_info_t::on_break_prefab_clicked(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_entity_info_t& entity_info = *static_cast<editor_widget_entity_info_t*>(user_data);
		if (entity_info._break_prefab_callback != nullptr)
			entity_info._break_prefab_callback(entity_info._break_prefab_user_data);
	}

	void editor_widget_entity_info_t::on_keyframe_clicked(ui::input_router_t&, ui::widget_id_t id, const vec2f_t&, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_entity_info_t& info		 = *static_cast<editor_widget_entity_info_t*>(user_data);
		editor_panel_world_t* const	 world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));

		if (world_panel == nullptr || !world_panel->is_sequencer_open())
			return;

		editor_widget_sequencer_t& seq = world_panel->get_sequencer();

		if (!seq.has_active_sequence() || seq.get_edit_world() != info._edit_world)
			return;

		const bool key_pos	 = id == info._keyframe_buttons[0];
		const bool key_rot	 = id == info._keyframe_buttons[1];
		const bool key_scale = id == info._keyframe_buttons[2];

		for (entity_id_t entity : info._entities)
			seq.key_entity_transform(entity, key_pos, key_rot, key_scale);

		info.refresh_keyframe_buttons();
	}

	void editor_widget_entity_info_t::on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_entity_info_t& info = *static_cast<editor_widget_entity_info_t*>(user_data);
		info.refresh_transform_controls(true);
		info.refresh_keyframe_buttons();
	}

	void editor_widget_entity_info_t::refresh_keyframe_buttons()
	{
		if (_ui == nullptr || _keyframe_buttons[0] == NULL_WIDGET)
			return;

		editor_panel_world_t* const world_panel = static_cast<editor_panel_world_t*>(editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WORLD));
		const bool					visible		= world_panel != nullptr && world_panel->is_sequencer_open() && world_panel->get_sequencer().has_active_sequence() && world_panel->get_sequencer().get_edit_world() == _edit_world && !_entities.empty();
		const u64					rev			= visible ? world_panel->get_sequencer().get_visual_revision() : 0;

		if (visible == _last_sequencer_visible && rev == _last_sequencer_revision)
			return;

		_last_sequencer_visible	 = visible;
		_last_sequencer_revision = rev;

		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		static constexpr sequence_track_kind_e kinds[3] = {
			sequence_track_kind_e::transform_pos,
			sequence_track_kind_e::transform_rot,
			sequence_track_kind_e::transform_scale,
		};

		for (u32 i = 0; i < 3; ++i)
		{
			tree.set_visible(_keyframe_buttons[i], visible);

			if (!visible || _keyframe_icons[i] == NULL_WIDGET)
				continue;

			bool		   at_cursor = false;
			const bool	   tracked	 = world_panel->get_sequencer().has_transform_track(_entities[0], kinds[i], at_cursor);
			const vec4f_t& col		 = at_cursor ? theme.color_accent2 : (tracked ? theme.color_accent1 : theme.color_text2);

			paint.set_text(_keyframe_icons[i],
						   _ui->widget_text(_keyframe_icons[i]),
						   _ui->widget_text_len(_keyframe_icons[i]),
						   {.font = theme.font_icons, .color = col, .point_size = 14.0f, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type(), .tight_bounds = true});
		}
	}

	void editor_widget_entity_info_t::begin_edit()
	{
		if (_callbacks.edit_begin != nullptr)
			_callbacks.edit_begin(_callbacks.user_data);
	}

	void editor_widget_entity_info_t::submit_edit()
	{
		if (_callbacks.edit_submitted != nullptr)
			_callbacks.edit_submitted(_callbacks.user_data);
	}

	void editor_widget_entity_info_t::apply_position_values()
	{
		if (_entities.empty())
			return;

		ecs_component_table_t* transform_table = _world->find_component_table(type_id_t<component_transform_t>::value);

		for (entity_id_t entity : _entities)
		{
			const component_transform_t& transform = transform_table->get_as<component_transform_t>(entity);
			_world->set_entity_pos_local(entity, transform.pos);
		}
	}

	void editor_widget_entity_info_t::apply_rotation_values()
	{
		if (_entities.empty())
			return;

		ecs_component_table_t* transform_table = _world->find_component_table(type_id_t<component_transform_t>::value);

		for (entity_id_t entity : _entities)
		{
			const component_transform_t& transform = transform_table->get_as<component_transform_t>(entity);
			_world->set_entity_rot_local(entity, transform.rot);
		}
	}

	void editor_widget_entity_info_t::apply_scale_values()
	{
		if (_entities.empty())
			return;

		ecs_component_table_t* transform_table = _world->find_component_table(type_id_t<component_transform_t>::value);

		for (entity_id_t entity : _entities)
		{
			const component_transform_t& transform = transform_table->get_as<component_transform_t>(entity);
			_world->set_entity_scale_local(entity, transform.scale);
		}
	}

	void editor_widget_entity_info_t::submit_names()
	{
		if (_name_submitted_callback == nullptr)
			return;

		for (entity_id_t entity : _entities)
			_name_submitted_callback(entity, _name_submitted_user_data);
	}
}
