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

#include "editor/ui/widgets/editor_widget_directional_shadows.hpp"
#include "editor/ui/widgets/editor_widget_cascade_preview.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_fold_label.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widget_reflection.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
#define SHADOW_DISTRIBUTION_INPUT 3
#define SHADOW_MANUAL_INPUT_START 4

	void editor_widget_directional_shadows_t::init(ui::ui_context& ui, ui::widget_id_t parent, const editor_widget_reflection_field_context_t& context)
	{
		_ui		   = &ui;
		_callbacks = context.callbacks;
		_settings.reserve(context.objects.size);

		for (void* object : context.objects)
			_settings.push_back(reinterpret_cast<directional_shadow_settings_t*>(static_cast<u8*>(object) + context.field->offset));

		const editor_theme_t&		 theme	  = editor_theme_t::get();
		ui::layout_tree_t&			 tree	  = ui.get_tree();
		editor_tooltip_controller_t& tooltips = *editor_tooltip_controller_t::find(ui);
		_fold								  = new editor_widget_fold_label_t();

		_fold->init(ui,
					parent,
					{
						.label		 = context.field->display_name,
						.indentation = context.indentation,
						.folded		 = context.folded,
						.sub_item	 = context.sub_item,
					});

		_root = _fold->get_root();
		tooltips.set_tooltip(_root, {.text = context.field->tooltip});
		const f32						indentation = context.indentation + theme.indent_horizontal;
		const editor_widget_callbacks_t callbacks{.edit_begin = on_edit_begin, .edited = on_edited, .edit_submitted = on_edit_submitted, .user_data = this};

		const sid_t field_ids[] = {
			"shadow_distance"_hs,
			"filter"_hs,
			"cascade_blend_fraction"_hs,
			"cascade_count"_hs,
			"use_logarithmic_distribution"_hs,
			"cascade_split_lambda"_hs,
			"manual_cascade_splits"_hs,
		};

		const reflected_type_t& type   = *reflection_registry_t::get().find_type(context.field->sub_type_id);
		frame_vector_t<u8*>		values = {};
		values.reserve(_settings.size());
		u32 input_index = 0;

		for (sid_t field_id : field_ids)
		{
			const reflected_field_t* field = nullptr;

			for (u32 field_index = type.fields.start; field_index < type.fields.end; ++field_index)
			{
				const reflected_field_t* candidate = reflection_registry_t::get().get_field(field_index);

				if (candidate->field_identifier == field_id)
				{
					field = candidate;
					break;
				}
			}

			SFG_ASSERT(field != nullptr);

			if (field_id == "filter"_hs)
			{
				values.resize(0);

				for (directional_shadow_settings_t* settings : _settings)
					values.push_back(reinterpret_cast<u8*>(&settings->filter));

				const reflected_type_t&				   enum_type = *reflection_registry_t::get().find_type(field->sub_type_id);
				frame_vector_t<editor_dropdown_item_t> items	 = {};
				items.reserve(enum_type.fields.end - enum_type.fields.start);

				for (u32 i = enum_type.fields.start; i < enum_type.fields.end; ++i)
				{
					const reflected_field_t& enum_field = *reflection_registry_t::get().get_field(i);
					items.push_back({.text = enum_field.display_name, .value = i - enum_type.fields.start});
				}

				const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _fold->get_body(), field->display_name, true, false, indentation);
				_filter_label					= row.label;
				tooltips.set_tooltip(row.label, {.text = field->tooltip});
				_filter = new editor_dropdown_t();

				_filter->init(ui,
							  row.right,
							  {
								  .items	  = items.data(),
								  .field	  = {.fields = {.data = values.data(), .size = values.size()}, .field_size = field->size},
								  .callbacks  = callbacks,
								  .item_count = static_cast<u16>(items.size()),
								  .width	  = editor_dropdown_width_e::parent_relative,
								  .pos_y	  = editor_dropdown_pos_y_e::center,
							  });

				continue;
			}

			if (field->value_type == reflected_value_type_e::boolean)
			{
				values.resize(0);

				for (directional_shadow_settings_t* settings : _settings)
					values.push_back(reinterpret_cast<u8*>(&settings->use_logarithmic_distribution));

				const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _fold->get_body(), field->display_name, true, false, indentation);
				_distribution_label				= row.label;
				tooltips.set_tooltip(row.label, {.text = "Use automatic splits blended between uniform and logarithmic spacing."});
				_distribution = new editor_checkbox_t();
				_distribution->init(ui, row.right, {.field = {.fields = {.data = values.data(), .size = values.size()}}, .callbacks = callbacks});
				ui::layout_in_t& checkbox_in = tree.in(_distribution->get_root());
				checkbox_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
				checkbox_in.anchor_y		 = ui::anchor_e::center;
				checkbox_in.pos_value.y		 = 0.5f;
				continue;
			}

			const bool manual	   = field->value_type == reflected_value_type_e::container;
			const u8   input_count = manual ? directional_shadow_settings_t::MAX_CASCADES - 1 : 1;

			for (u8 split_index = 0; split_index < input_count; ++split_index)
			{
				values.resize(0);

				for (directional_shadow_settings_t* settings : _settings)
					values.push_back(reinterpret_cast<u8*>(settings) + field->offset + (manual ? split_index * sizeof(f32) : 0));

				char  label[32] = {};
				char* cursor	= label;
				char* end		= label + sizeof(label);

				if (manual)
				{
					char_util::append(cursor, end, "Cascade ");
					char_util::append_u32(cursor, end, split_index);
				}

				const editor_property_row_t row = editor_misc_widgets_t::make_property_row_with_label(ui, _fold->get_body(), manual ? label : field->display_name, true, false, indentation);
				_rows[input_index]				= row.row;
				_labels[input_index]			= row.label;
				tooltips.set_tooltip(row.label, {.text = field->tooltip});
				editor_input_field_t* input = new editor_input_field_t();
				_inputs[input_index++]		= input;

				input->init(ui,
							row.right,
							{
								.field =
									{
										.fields		= {.data = values.data(), .size = values.size()},
										.field_size = manual ? sizeof(f32) : field->size,
										.type		= editor_input_field_field_type_e::pod_number,
										.is_slider	= true,
									},
								.callbacks	= callbacks,
								.increment	= field->ui_definition.clamp_granularity,
								.min_value	= manual ? 0.0f : field->ui_definition.min_clamp,
								.max_value	= manual ? 1.0f : field->ui_definition.max_clamp,
								.is_integer = field->value_type == reflected_value_type_e::u8,
								.is_clamped = true,
							});

				ui::layout_in_t& input_in = tree.in(input->get_root());
				input_in.size_mode_x	  = ui::axis_mode_e::fill;
				input_in.size_mode_y	  = ui::axis_mode_e::fixed;
				input_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
				input_in.anchor_y		  = ui::anchor_e::center;
				input_in.pos_value.y	  = 0.5f;
				input_in.size_value		  = {1.0f, theme.item_height};
			}
		}

		SFG_ASSERT(input_index == std::size(_inputs));
		_preview = new editor_widget_cascade_preview_t();
		_preview->init(ui, _fold->get_body(), {.data = _settings.data(), .size = _settings.size()}, context.world, indentation);
		refresh_visibility();
	}

	void editor_widget_directional_shadows_t::uninit()
	{
		editor_tooltip_controller_t& tooltips = *editor_tooltip_controller_t::find(*_ui);
		tooltips.clear_tooltip(_root);
		tooltips.clear_tooltip(_distribution_label);
		tooltips.clear_tooltip(_filter_label);

		for (ui::widget_id_t label : _labels)
			tooltips.clear_tooltip(label);

		_preview->uninit();
		delete _preview;
		_distribution->uninit();
		delete _distribution;
		_filter->uninit();
		delete _filter;

		for (editor_input_field_t* input : _inputs)
		{
			input->uninit();
			delete input;
		}

		_fold->uninit();
		delete _fold;
		_settings.resize(0);
		_ui			  = nullptr;
		_fold		  = nullptr;
		_distribution = nullptr;
		_filter		  = nullptr;
		_preview	  = nullptr;
		_root		  = NULL_WIDGET;
	}

	void editor_widget_directional_shadows_t::refresh_visibility()
	{
		bool logarithmic   = true;
		bool manual		   = true;
		u8	 cascade_count = directional_shadow_settings_t::MAX_CASCADES;

		for (const directional_shadow_settings_t* settings : _settings)
		{
			logarithmic &= settings->use_logarithmic_distribution;
			manual &= !settings->use_logarithmic_distribution;
			cascade_count = math::min(cascade_count, settings->cascade_count);
		}

		ui::layout_tree_t& tree = _ui->get_tree();
		tree.set_visible(_rows[SHADOW_DISTRIBUTION_INPUT], logarithmic);

		for (u8 i = 0; i < directional_shadow_settings_t::MAX_CASCADES - 1; ++i)
			tree.set_visible(_rows[SHADOW_MANUAL_INPUT_START + i], manual && i + 1 < cascade_count);

		editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, _fold->get_body());
	}

	void editor_widget_directional_shadows_t::on_edit_begin(void* user_data)
	{
		editor_widget_directional_shadows_t& widget = *static_cast<editor_widget_directional_shadows_t*>(user_data);

		if (widget._callbacks.edit_begin != nullptr)
			widget._callbacks.edit_begin(widget._callbacks.user_data);
	}

	void editor_widget_directional_shadows_t::on_edited(void* user_data)
	{
		editor_widget_directional_shadows_t& widget = *static_cast<editor_widget_directional_shadows_t*>(user_data);

		widget.refresh_visibility();

		if (widget._callbacks.edited != nullptr)
			widget._callbacks.edited(widget._callbacks.user_data);
	}

	void editor_widget_directional_shadows_t::on_edit_submitted(void* user_data)
	{
		editor_widget_directional_shadows_t& widget = *static_cast<editor_widget_directional_shadows_t*>(user_data);

		for (editor_input_field_t* input : widget._inputs)
			input->refresh_field_data();

		widget._distribution->refresh_field_data();
		widget._filter->refresh_field_data();
		widget.refresh_visibility();

		if (widget._callbacks.edit_submitted != nullptr)
			widget._callbacks.edit_submitted(widget._callbacks.user_data);
	}
}
