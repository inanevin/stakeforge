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

#include "editor/ui/widgets/editor_widget_bone_reference.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
	void editor_widget_bone_reference_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_bone_reference_config_t& config)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "bone_reference");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::fixed;
		root_in.size_value		 = {1.0f, theme.item_height};
		root_in.flow			 = ui::flow_e::row;

		_frame = ui.allocate_widget();
		ui.set_widget_debug_name(_frame, "bone_reference_frame");
		tree.attach(_root, _frame);

		ui::layout_in_t& frame_in = tree.in(_frame);
		frame_in.flags			  = ui::wf_visible | ui::wf_input | ui::wf_focusable;
		frame_in.size_mode_x	  = ui::axis_mode_e::fill;
		frame_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		frame_in.size_value		  = {1.0f, 1.0f};
		frame_in.flow			  = ui::flow_e::row;
		frame_in.child_margins	  = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		frame_in.child_clip_mode  = ui::clip_mode_e::cpu_rect;

		ui::vg_rect_paint_t rect = {};
		rect.fill_color_a		 = theme.color_light;
		rect.fill_color_b		 = theme.color_light;
		rect.rounding			 = theme.item_rounding;
		rect.outline_color		 = theme.color_panel_light1;
		rect.outline_thickness	 = theme.outline_thickness;
		paint.set_rect(_frame, rect);
		paint.set_hover_color(_frame, theme.color_panel_light1);
		paint.set_press_color(_frame, theme.color_panel_light);
		paint.set_focus_color(_frame, theme.color_accent0);
		paint.set_disabled_color(_frame, theme.color_frame_dark);

		ui::listener_bundle_t root_listener = {};
		root_listener.user_data				= this;
		root_listener.on_click				= on_root_click;
		root_listener.on_key				= on_root_key;
		ui.get_input().set_listener(_frame, root_listener);

		_label = ui.allocate_widget();
		ui.set_widget_debug_name(_label, "bone_reference_label");
		tree.attach(_frame, _label);

		ui::layout_in_t& label_in = tree.in(_label);
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value.y	  = 0.5f;
		label_in.anchor_y		  = ui::anchor_e::center;
		tree.draw_order(_label)	  = tree.draw_order(_frame) + 1;

		paint.set_text(_label, nullptr, 0, {.font = theme.font_default, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		paint.set_disabled_color(_label, theme.color_text_disabled);

		set_reference(config);
	}

	void editor_widget_bone_reference_t::uninit()
	{
		if (_popup != nullptr)
			editor_popup_controller_t::find(*_ui)->close_popup();

		_ui->deallocate_widget(_root);
		_ui		  = nullptr;
		_root	  = NULL_WIDGET;
		_frame	  = NULL_WIDGET;
		_label	  = NULL_WIDGET;
		_popup	  = nullptr;
		_selected = NULL_SID;
		_mixed	  = false;
		_fields.resize(0);
		_entities.resize(0);
		_bones.resize(0);
		_config = {};
	}

	void editor_widget_bone_reference_t::set_reference(const editor_widget_bone_reference_config_t& config)
	{
		SFG_ASSERT(config.fields.size != 0);

		if (config.fields.data != _fields.data())
			_fields.assign(config.fields.data, config.fields.data + config.fields.size);

		if (config.entities.data != _entities.data())
			_entities.assign(config.entities.data, config.entities.data + config.entities.size);

		_config			 = config;
		_config.fields	 = {.data = _fields.data(), .size = _fields.size()};
		_config.entities = {.data = _entities.data(), .size = _entities.size()};
		_mixed			 = false;

		const sid_t value = *_config.fields.data[0];

		for (size_t i = 1; i < _config.fields.size; ++i)
		{
			if (*_config.fields.data[i] != value)
			{
				_mixed = true;
				break;
			}
		}

		_selected = _mixed ? NULL_SID : value;

		collect_bones();
		refresh_title();
	}

	sid_t editor_widget_bone_reference_t::get_selected_value() const
	{
		if (_mixed)
			return _selected;

		return *_config.fields.data[0];
	}

	void editor_widget_bone_reference_t::collect_bones()
	{
		_bones.resize(0);

		if (_config.world.is_null() || _entities.empty())
			return;

		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_config.world);

		if (editor_world == nullptr)
			return;

		const world_t&				 world = editor_world->get_world();
		const ecs_component_table_t& table = world.get_component_table(type_id_t<component_skinned_mesh_renderer_t>::value);

		for (size_t entity_index = 0; entity_index < _entities.size(); ++entity_index)
		{
			const component_skinned_mesh_renderer_t* renderer = table.find_as_const<component_skinned_mesh_renderer_t>(_entities[entity_index]);
			skeleton_def_t							 skeleton = {};

			if (renderer == nullptr || !editor_asset_manager_t::get().load_skeleton_def(renderer->skeleton, skeleton))
			{
				_bones.resize(0);
				return;
			}

			if (entity_index == 0)
			{
				_bones.reserve(skeleton.joints.size());

				if (skeleton.evaluation_order.size() == skeleton.joints.size())
				{
					for (u32 joint_index : skeleton.evaluation_order)
					{
						const skeleton_joint_def_t& joint	  = skeleton.joints[joint_index];
						const sid_t					name_hash = joint.name_hash != NULL_SID ? joint.name_hash : TO_SID(joint.name.c_str());

						_bones.push_back({.name = joint.name, .name_hash = name_hash});
					}
				}
				else
				{
					for (const skeleton_joint_def_t& joint : skeleton.joints)
					{
						const sid_t name_hash = joint.name_hash != NULL_SID ? joint.name_hash : TO_SID(joint.name.c_str());
						_bones.push_back({.name = joint.name, .name_hash = name_hash});
					}
				}
			}
			else
			{
				for (auto it = _bones.begin(); it != _bones.end();)
				{
					const sid_t target_hash = it->name_hash;
					const auto	found		= std::find_if(skeleton.joints.begin(), skeleton.joints.end(), [target_hash](const skeleton_joint_def_t& joint) {
						const sid_t hash = joint.name_hash != NULL_SID ? joint.name_hash : TO_SID(joint.name.c_str());
						return hash == target_hash;
					});

					if (found == skeleton.joints.end())
						it = _bones.erase(it);
					else
						++it;
				}
			}

			if (_bones.empty())
				return;
		}
	}

	void editor_widget_bone_reference_t::refresh_title()
	{
		const editor_theme_t& theme		 = editor_theme_t::get();
		const char*			  label		 = "None";
		vec4f_t				  text_color = theme.color_text0;

		if (_mixed)
		{
			label	   = "Mixed";
			text_color = theme.color_accent_warn;
		}
		else
		{
			const sid_t selected = get_selected_value();

			if (selected != NULL_SID)
			{
				const auto found = std::find_if(_bones.begin(), _bones.end(), [selected](const editor_bone_picker_item_t& item) { return item.name_hash == selected; });

				if (found != _bones.end())
					label = found->name.c_str();
				else
				{
					label	   = "Missing";
					text_color = theme.color_accent_err;
				}
			}
		}

		_ui->set_widget_text(_label, label);

		_ui->get_paint().set_text(
			_label, _ui->widget_text(_label), _ui->widget_text_len(_label), {.font = theme.font_default, .color = text_color, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
	}

	void editor_widget_bone_reference_t::open_popup()
	{
		if (_bones.empty() && !_mixed && get_selected_value() == NULL_SID)
			return;

		editor_popup_controller_t* popup	= editor_popup_controller_t::find(*_ui);
		const editor_theme_t&	   theme	= editor_theme_t::get();
		const ui::layout_out_t&	   root_out = _ui->get_tree().out(_frame);
		const f32				   scale	= ui::get_valid_scale(_ui->get_ui_scale());
		const vec2f_t			   position = {root_out.pos.x, root_out.pos.y + root_out.size.y + theme.item_spacing * scale};

		popup->request_custom_popup({
			.install   = on_bone_popup_install,
			.uninstall = on_bone_popup_uninstall,
			.user_data = this,
			.pos	   = position,
		});

		_popup->focus_search();
	}

	void editor_widget_bone_reference_t::modify_reference(sid_t bone_hash)
	{
		for (size_t i = 0; i < _config.fields.size; ++i)
			*_config.fields.data[i] = bone_hash;

		_mixed	  = false;
		_selected = bone_hash;
		refresh_title();

		if (_config.callbacks.edited != nullptr)
			_config.callbacks.edited(_config.callbacks.user_data);
	}

	void editor_widget_bone_reference_t::on_root_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_bone_reference_t*>(user_data)->open_popup();
	}

	void editor_widget_bone_reference_t::on_root_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		if (ev.action != ui::key_action_e::press || ev.key != static_cast<u16>(input_code_e::key_return))
			return;

		static_cast<editor_widget_bone_reference_t*>(user_data)->open_popup();
	}

	void editor_widget_bone_reference_t::on_bone_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_widget_bone_reference_t& reference = *static_cast<editor_widget_bone_reference_t*>(user_data);
		reference._popup						  = new editor_popup_bone_t();

		reference._popup->init(ui,
							   parent,
							   {
								   .pressed	  = on_popup_bone_pressed,
								   .user_data = &reference,
								   .items	  = {.data = reference._bones.data(), .size = reference._bones.size()},
								   .selected  = reference.get_selected_value(),
							   });
	}

	void editor_widget_bone_reference_t::on_bone_popup_uninstall(ui::ui_context_t& ui, void* user_data)
	{
		editor_widget_bone_reference_t& reference = *static_cast<editor_widget_bone_reference_t*>(user_data);
		reference._popup->uninit();
		delete reference._popup;
		reference._popup = nullptr;
	}

	void editor_widget_bone_reference_t::on_popup_bone_pressed(sid_t bone_hash, void* user_data)
	{
		editor_widget_bone_reference_t& reference = *static_cast<editor_widget_bone_reference_t*>(user_data);

		if (reference._config.callbacks.edit_begin != nullptr)
			reference._config.callbacks.edit_begin(reference._config.callbacks.user_data);

		reference.modify_reference(bone_hash);

		if (reference._config.callbacks.edit_submitted != nullptr)
			reference._config.callbacks.edit_submitted(reference._config.callbacks.user_data);
	}
}
