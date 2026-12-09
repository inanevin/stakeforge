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

#include "editor/ui/widgets/editor_widget_texture_sampler_editor.hpp"
#include "editor/assets_v2/editor_asset_manager_v2.hpp"
#include "editor/commands/editor_commands_texture_sampler.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_dividers.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_widget_texture_sampler_editor_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t& tree = ui.get_tree();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "texture_sampler_editor");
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
	}

	void editor_widget_texture_sampler_editor_t::uninit()
	{
		clear_display();
		_ui->deallocate_widget(_root);

		_samplers.resize(0);
		_sampler_ids.resize(0);
		_edit_previous_samplers.resize(0);
		_edit_sampler_ids.resize(0);
		_field_states.resize(0);
		_ui						= nullptr;
		_root					= NULL_WIDGET;
		_reflection_initialized = false;
		_edit_active			= false;
	}

	void editor_widget_texture_sampler_editor_t::set_texture_samplers(span_t<const sid_t> samplers)
	{
		clear_sampler_edit();
		clear_display();
		_samplers.resize(0);
		_sampler_ids.resize(0);
		_samplers.reserve(samplers.size);
		_sampler_ids.reserve(samplers.size);

		const editor_asset_manager_v2_t& assets = editor_asset_manager_v2_t::get();
		for (size_t i = 0; i < samplers.size; ++i)
		{
			const sid_t				 sampler_id = samplers.data[i];
			const editor_asset_v2_t* asset		= assets.find_asset(sampler_id);
			if (asset == nullptr || asset->descriptor != "texture_sampler"_hs || asset->embedded_source.empty())
				continue;

			sampler_desc_t		 sampler		 = {};
			const nlohmann::json embedded_source = nlohmann::json::parse(asset->embedded_source, nullptr, false);

			if (embedded_source.is_discarded() || !embedded_source.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<sampler_desc_t>::value, &sampler, nullptr, embedded_source))
				continue;

			_sampler_ids.push_back(sampler_id);
			_samplers.push_back(sampler);
		}

		refresh_display();
	}

	void editor_widget_texture_sampler_editor_t::refresh_display()
	{
		if (_samplers.empty())
			return;

		_labels.push_back(editor_misc_widgets_t::make_section_label(*_ui, _root, "Texture Sampler"));

		editor_widget_callbacks_t callbacks = {};
		callbacks.edit_begin				= on_sampler_edit_begin;
		callbacks.edited					= on_sampler_edited;
		callbacks.edit_submitted			= on_sampler_edit_submitted;
		callbacks.user_data					= this;

		frame_vector_t<void*> objects;
		objects.reserve(_samplers.size());
		for (sampler_desc_t& sampler : _samplers)
			objects.push_back(&sampler);

		_reflection.init(*_ui,
						 _root,
						 {
							 .fold_states = &_field_states,
							 .callbacks	  = callbacks,
							 .objects	  = {.data = objects.data(), .size = objects.size()},
							 .type_id	  = type_id_t<sampler_desc_t>::value,
						 });
		_reflection_initialized = true;
	}

	void editor_widget_texture_sampler_editor_t::clear_display()
	{
		if (_reflection_initialized)
		{
			_reflection.uninit();
			_reflection_initialized = false;
		}

		for (ui::widget_id_t label : _labels)
			_ui->deallocate_widget(label);
		for (ui::widget_id_t row : _rows)
			_ui->deallocate_widget(row);
		for (ui::widget_id_t divider : _dividers)
			_ui->deallocate_widget(divider);

		_rows.resize(0);
		_dividers.resize(0);
		_labels.resize(0);
	}

	void editor_widget_texture_sampler_editor_t::append_property_row(ui::widget_id_t row)
	{
		_rows.push_back(row);
		_dividers.push_back(editor_dividers_t::add_divider_hor(*_ui, _root, editor_theme_t::get().divider_thickness * 2.0f, editor_theme_t::get().color_frame, editor_theme_t::get().color_frame, ui::vg_gradient_e::none));
	}

	void editor_widget_texture_sampler_editor_t::begin_sampler_edit()
	{
		clear_sampler_edit();
		_edit_previous_samplers.assign(_samplers.begin(), _samplers.end());
		_edit_sampler_ids.assign(_sampler_ids.begin(), _sampler_ids.end());
		_edit_active = true;
	}

	void editor_widget_texture_sampler_editor_t::submit_sampler_edit()
	{
		if (!_edit_active)
			return;

		editor_command_texture_sampler_edit_t::edit({.data = _edit_sampler_ids.data(), .size = _edit_sampler_ids.size()}, {.data = _edit_previous_samplers.data(), .size = _edit_previous_samplers.size()}, {.data = _samplers.data(), .size = _samplers.size()});
		clear_sampler_edit();
	}

	void editor_widget_texture_sampler_editor_t::clear_sampler_edit()
	{
		_edit_previous_samplers.resize(0);
		_edit_sampler_ids.resize(0);
		_edit_active = false;
	}

	void editor_widget_texture_sampler_editor_t::on_sampler_edit_begin()
	{
		begin_sampler_edit();
	}

	void editor_widget_texture_sampler_editor_t::on_sampler_edited()
	{
	}

	void editor_widget_texture_sampler_editor_t::on_sampler_edit_submitted()
	{
		submit_sampler_edit();
	}

	void editor_widget_texture_sampler_editor_t::on_sampler_edit_begin(void* user_data)
	{
		static_cast<editor_widget_texture_sampler_editor_t*>(user_data)->on_sampler_edit_begin();
	}

	void editor_widget_texture_sampler_editor_t::on_sampler_edited(void* user_data)
	{
		static_cast<editor_widget_texture_sampler_editor_t*>(user_data)->on_sampler_edited();
	}

	void editor_widget_texture_sampler_editor_t::on_sampler_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_texture_sampler_editor_t*>(user_data)->on_sampler_edit_submitted();
	}

}
