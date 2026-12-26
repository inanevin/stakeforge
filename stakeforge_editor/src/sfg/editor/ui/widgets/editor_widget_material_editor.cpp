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

#include "editor/ui/widgets/editor_widget_material_editor.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_material.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widget_reference.hpp"
#include "editor/ui/widgets/editor_widgets_color_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/ui/widgets/editor_widgets_vec_fields.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/shader_cook.hpp>
#include <sfg/core/runtime/resources/shader_types.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_widget_material_editor_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "material_editor");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		root_in.pos_mode_y		 = ui::pos_mode_e::flow;
		root_in.pos_value		 = {0.0f, 0.0f};
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value		 = {1.0f, 1.0f};
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = theme.item_spacing;
		root_in.child_margins	 = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};
	}

	void editor_widget_material_editor_t::uninit()
	{
		clear_display();
		_ui->deallocate_widget(_root);

		_materials.resize(0);
		_material_ids.resize(0);
		_edit_previous_materials.resize(0);
		_edit_material_ids.resize(0);
		_shader_edit_previous_materials.resize(0);
		_shader_edit_material_ids.resize(0);
		_ui					= nullptr;
		_root				= NULL_WIDGET;
		_edit_active		= false;
		_shader_edit_active = false;
	}

	void editor_widget_material_editor_t::set_materials(span_t<const sid_t> materials)
	{
		clear_material_edit();
		clear_shader_edit();
		clear_display();
		_materials.resize(0);
		_material_ids.resize(0);
		_materials.reserve(materials.size);
		_material_ids.reserve(materials.size);

		const editor_asset_manager_t& assets = editor_asset_manager_t::get();
		for (size_t i = 0; i < materials.size; ++i)
		{
			const sid_t			  material_id = materials.data[i];
			const editor_asset_t* asset		  = assets.find_asset(material_id);
			if (asset == nullptr || asset->descriptor != "material"_hs || asset->embedded_source.empty())
				continue;

			material_def_t		 material		 = {};
			const nlohmann::json embedded_source = nlohmann::json::parse(asset->embedded_source, nullptr, false);

			if (embedded_source.is_discarded() || !embedded_source.is_object())
				continue;

			embedded_source.get_to(material);

			_material_ids.push_back(material_id);
			_materials.push_back(material);
		}

		refresh_display();
	}

	void editor_widget_material_editor_t::refresh_display()
	{
		if (_materials.empty())
			return;

		refresh_display_common();

		if (has_matching_material_layout())
			refresh_display_data();

		for (editor_widget_fold_t* fold : _folds)
			editor_misc_widgets_t::apply_alternating_row_backgrounds(*_ui, fold->get_body());
	}

	void editor_widget_material_editor_t::refresh_display_common()
	{
		editor_widget_callbacks_t callbacks = {};
		callbacks.edit_begin				= on_material_edit_begin;
		callbacks.edited					= on_material_edited;
		callbacks.edit_submitted			= on_material_edit_submitted;
		callbacks.user_data					= this;

		editor_widget_callbacks_t shader_callbacks = {};
		shader_callbacks.edit_begin				   = on_shader_edit_begin;
		shader_callbacks.edited					   = on_shader_edited;
		shader_callbacks.edit_submitted			   = on_shader_edit_submitted;
		shader_callbacks.user_data				   = this;

		editor_widget_fold_t* const common_fold = append_section_fold("Material");
		const ui::widget_id_t		common_body = common_fold->get_body();

		frame_vector_t<u64*> shader_fields = {};
		shader_fields.reserve(_materials.size());

		for (material_def_t& material : _materials)
			shader_fields.push_back(reinterpret_cast<u64*>(&material.shader));

		const editor_property_row_t shader_row = editor_misc_widgets_t::make_property_row_with_label(*_ui, common_body, "Shader");
		editor_widget_reference_t*	shader_ref = new editor_widget_reference_t();

		shader_ref->init(*_ui,
						 shader_row.right,
						 {
							 .callbacks	 = shader_callbacks,
							 .fields	 = {.data = shader_fields.data(), .size = shader_fields.size()},
							 .asset_type = "shader"_hs,
							 .type		 = editor_widget_reference_type_e::asset,
						 });

		fit_control(shader_ref->get_root());
		_references.push_back(shader_ref);

		frame_vector_t<u8*> fields = {};

		const auto append_bool_property = [&](const char* label, bool material_def_t::* member) {
			fields.resize(0);

			for (material_def_t& material : _materials)
				fields.push_back(reinterpret_cast<u8*>(&(material.*member)));

			const editor_property_row_t row		= editor_misc_widgets_t::make_property_row_with_label(*_ui, common_body, label);
			editor_checkbox_t*			control = new editor_checkbox_t();
			control->init(*_ui, row.right, {.field = {.fields = {.data = fields.data(), .size = fields.size()}}, .callbacks = callbacks});
			_ui->get_tree().in(control->get_root()).pos_mode_y	= ui::pos_mode_e::relative_in_parent;
			_ui->get_tree().in(control->get_root()).anchor_y	= ui::anchor_e::center;
			_ui->get_tree().in(control->get_root()).pos_value.y = 0.5f;
			_checkboxes.push_back(control);
		};

		const editor_asset_t* shader_asset = _materials.empty() ? nullptr : editor_asset_manager_t::get().find_asset(_materials.front().shader);
		shader_type_e		  shader_type  = shader_type_e::invalid;

		if (shader_asset != nullptr && shader_asset->descriptor == "shader"_hs && !shader_asset->cook_options.empty())
		{
			const nlohmann::json shader_options = nlohmann::json::parse(shader_asset->cook_options, nullptr, false);

			if (!shader_options.is_discarded() && shader_options.is_object())
			{
				shader_cook_config_t shader_config = {};

				if (reflection_registry_t::get().type_from_json(type_id_t<shader_cook_config_t>::value, &shader_config, nullptr, shader_options))
					shader_type = shader_config.type;
			}
		}

		if (shader_type == shader_type_e::decal_shader)
			return;

		const bool is_particle_shader = shader_type == shader_type_e::particle_shader;
		const bool is_line_shader	  = shader_type == shader_type_e::line_shader;

		fields.reserve(_materials.size());

		if (!is_line_shader)
			append_bool_property("Write Shadows", &material_def_t::write_shadows);

		append_bool_property("Write Reflections", &material_def_t::write_reflections);

		if (!is_line_shader)
		{
			append_bool_property("Double Sided", &material_def_t::double_sided);
			append_bool_property("Alpha Cutoff", &material_def_t::use_alpha_cutoff);
		}

		fields.resize(0);

		for (material_def_t& material : _materials)
			fields.push_back(reinterpret_cast<u8*>(&material.blend_mode));

		const editor_property_row_t row		 = editor_misc_widgets_t::make_property_row_with_label(*_ui, common_body, "Blend Mode");
		editor_dropdown_t*			dropdown = new editor_dropdown_t();

		if (is_particle_shader || is_line_shader)
		{
			const editor_dropdown_item_t items[] = {
				{.text = "Opaque", .value = static_cast<u64>(material_blend_mode_e::opaque)},
				{.text = "Alpha", .value = static_cast<u64>(material_blend_mode_e::alpha)},
				{.text = "Premultiplied Alpha", .value = static_cast<u64>(material_blend_mode_e::premultiplied_alpha)},
				{.text = "Additive", .value = static_cast<u64>(material_blend_mode_e::additive)},
			};

			dropdown->init(*_ui,
						   row.right,
						   {
							   .items	   = is_line_shader ? items : items + 1,
							   .field	   = {.fields = {.data = fields.data(), .size = fields.size()}, .field_size = sizeof(material_blend_mode_e)},
							   .callbacks  = callbacks,
							   .item_count = static_cast<u16>(std::size(items) - (is_line_shader ? 0 : 1)),
							   .width	   = editor_dropdown_width_e::parent_relative,
							   .pos_y	   = editor_dropdown_pos_y_e::center,
						   });
		}
		else
		{
			const editor_dropdown_item_t items[] = {
				{.text = "Opaque", .value = static_cast<u64>(material_blend_mode_e::opaque)},
				{.text = "Alpha", .value = static_cast<u64>(material_blend_mode_e::alpha)},
			};

			dropdown->init(*_ui,
						   row.right,
						   {
							   .items	   = items,
							   .field	   = {.fields = {.data = fields.data(), .size = fields.size()}, .field_size = sizeof(material_blend_mode_e)},
							   .callbacks  = callbacks,
							   .item_count = static_cast<u16>(std::size(items)),
							   .width	   = editor_dropdown_width_e::parent_relative,
							   .pos_y	   = editor_dropdown_pos_y_e::center,
						   });
		}

		fit_control(dropdown->get_root());
		_dropdowns.push_back(dropdown);
	}

	void editor_widget_material_editor_t::refresh_display_data()
	{
		const material_def_t& layout = _materials.front();

		editor_widget_callbacks_t callbacks = {};
		callbacks.edit_begin				= on_material_edit_begin;
		callbacks.edited					= on_material_edited;
		callbacks.edit_submitted			= on_material_edit_submitted;
		callbacks.user_data					= this;

		if (!layout.textures.empty())
		{
			const ui::widget_id_t textures_body = append_section_fold("Textures")->get_body();
			frame_vector_t<u64*>  fields		= {};
			fields.reserve(_materials.size());

			for (size_t texture_index = 0; texture_index < layout.textures.size(); ++texture_index)
			{
				fields.resize(0);

				for (material_def_t& material : _materials)
					fields.push_back(reinterpret_cast<u64*>(&material.textures[texture_index].texture));

				const material_texture_value_t& texture_slot = layout.textures[texture_index];
				const char*						label		 = !texture_slot.name.empty() ? texture_slot.name.c_str() : "Texture";
				sid_t							asset_type	 = "texture"_hs;

				switch (texture_slot.type)
				{
				case shader_texture_type_e::texture_cube:
					asset_type = "cubemap"_hs;
					break;
				default:
					break;
				}

				const editor_property_row_t row		= editor_misc_widgets_t::make_property_row_with_label(*_ui, textures_body, label);
				editor_widget_reference_t*	control = new editor_widget_reference_t();

				control->init(*_ui,
							  row.right,
							  {
								  .callbacks  = callbacks,
								  .fields	  = {.data = fields.data(), .size = fields.size()},
								  .asset_type = asset_type,
								  .type		  = editor_widget_reference_type_e::asset,
							  });

				fit_control(control->get_root());
				_references.push_back(control);
			}
		}

		if (!layout.samplers.empty())
		{
			const ui::widget_id_t samplers_body = append_section_fold("Samplers")->get_body();
			frame_vector_t<u64*>  fields		= {};
			fields.reserve(_materials.size());

			for (size_t sampler_index = 0; sampler_index < layout.samplers.size(); ++sampler_index)
			{
				fields.resize(0);

				for (material_def_t& material : _materials)
					fields.push_back(reinterpret_cast<u64*>(&material.samplers[sampler_index].sampler));

				const material_sampler_value_t& sampler_slot = layout.samplers[sampler_index];
				const char*						label		 = !sampler_slot.name.empty() ? sampler_slot.name.c_str() : "Sampler";
				const editor_property_row_t		row			 = editor_misc_widgets_t::make_property_row_with_label(*_ui, samplers_body, label);
				editor_widget_reference_t*		control		 = new editor_widget_reference_t();

				control->init(*_ui,
							  row.right,
							  {
								  .callbacks  = callbacks,
								  .fields	  = {.data = fields.data(), .size = fields.size()},
								  .asset_type = "texture_sampler"_hs,
								  .type		  = editor_widget_reference_type_e::asset,
							  });

				fit_control(control->get_root());
				_references.push_back(control);
			}
		}

		if (!layout.parameters.empty())
		{
			const ui::widget_id_t	 parameters_body = append_section_fold("Material Parameters")->get_body();
			frame_vector_t<u8*>		 fields			 = {};
			frame_vector_t<vec2f_t*> vec2_fields	 = {};
			frame_vector_t<vec4f_t*> vec4_fields	 = {};
			frame_vector_t<f32*>	 color_fields	 = {};

			for (size_t parameter_index = 0; parameter_index < layout.parameters.size(); ++parameter_index)
			{
				const material_param_value_t& definition = layout.parameters[parameter_index];
				const char*					  label		 = !definition.name.empty() ? definition.name.c_str() : "Parameter";
				const editor_property_row_t	  row		 = editor_misc_widgets_t::make_property_row_with_label(*_ui, parameters_body, label);

				if (definition.hint == shader_param_hint_e::toggle)
				{
					fields.resize(0);
					fields.reserve(_materials.size());

					for (material_def_t& material : _materials)
						fields.push_back(reinterpret_cast<u8*>(&material.parameters[parameter_index].value_u32[0]));

					editor_checkbox_t* control = new editor_checkbox_t();
					control->init(*_ui, row.right, {.field = {.fields = {.data = fields.data(), .size = fields.size()}, .field_size = sizeof(u32)}, .callbacks = callbacks});
					_ui->get_tree().in(control->get_root()).pos_mode_y	= ui::pos_mode_e::relative_in_parent;
					_ui->get_tree().in(control->get_root()).anchor_y	= ui::anchor_e::center;
					_ui->get_tree().in(control->get_root()).pos_value.y = 0.5f;
					_checkboxes.push_back(control);
					continue;
				}

				switch (definition.type)
				{
				case shader_param_type_e::f32: {
					fields.resize(0);
					fields.reserve(_materials.size());

					for (material_def_t& material : _materials)
						fields.push_back(reinterpret_cast<u8*>(&material.parameters[parameter_index].value[0]));

					const bool			  has_range = definition.max_value[0] > definition.min_value[0];
					editor_input_field_t* control	= new editor_input_field_t();

					control->init(*_ui,
								  row.right,
								  {
									  .field =
										  {
											  .fields	  = {.data = fields.data(), .size = fields.size()},
											  .field_size = sizeof(f32),
											  .type		  = editor_input_field_field_type_e::pod_number,
											  .is_slider  = has_range,
										  },
									  .callbacks   = callbacks,
									  .placeholder = label,
									  .increment   = 0.01f,
									  .min_value   = definition.min_value[0],
									  .max_value   = definition.max_value[0],
								  });

					fit_control(control->get_root());
					_inputs.push_back(control);
					break;
				}
				case shader_param_type_e::u32: {
					fields.resize(0);
					fields.reserve(_materials.size());

					for (material_def_t& material : _materials)
						fields.push_back(reinterpret_cast<u8*>(&material.parameters[parameter_index].value_u32[0]));

					const bool			  has_range = definition.max_value_u32[0] > definition.min_value_u32[0];
					editor_input_field_t* control	= new editor_input_field_t();

					control->init(*_ui,
								  row.right,
								  {
									  .field =
										  {
											  .fields	  = {.data = fields.data(), .size = fields.size()},
											  .field_size = sizeof(u32),
											  .type		  = editor_input_field_field_type_e::pod_number,
											  .is_slider  = has_range,
										  },
									  .callbacks   = callbacks,
									  .placeholder = label,
									  .increment   = 1.0f,
									  .min_value   = static_cast<f32>(definition.min_value_u32[0]),
									  .max_value   = static_cast<f32>(definition.max_value_u32[0]),
									  .is_integer  = true,
								  });

					fit_control(control->get_root());
					_inputs.push_back(control);
					break;
				}
				case shader_param_type_e::vec2: {
					vec2_fields.resize(0);
					vec2_fields.reserve(_materials.size());

					for (material_def_t& material : _materials)
						vec2_fields.push_back(reinterpret_cast<vec2f_t*>(material.parameters[parameter_index].value));

					editor_vec2_field_t* control = new editor_vec2_field_t();
					control->init(*_ui, row.right, {.field = {.fields = {.data = vec2_fields.data(), .size = vec2_fields.size()}}, .callbacks = callbacks});
					fit_control(control->get_root());
					_vec2_fields.push_back(control);
					break;
				}
				case shader_param_type_e::vec4: {
					if (definition.hint == shader_param_hint_e::color || definition.hint == shader_param_hint_e::color_hdr)
					{
						color_fields.resize(0);
						color_fields.reserve(_materials.size());

						for (material_def_t& material : _materials)
							color_fields.push_back(material.parameters[parameter_index].value);

						editor_color_field_t* control = new editor_color_field_t();

						control->init(*_ui,
									  row.right,
									  {
										  .field	 = {.float4_fields = {.data = color_fields.data(), .size = color_fields.size()}},
										  .callbacks = callbacks,
										  .hdr		 = definition.hint == shader_param_hint_e::color_hdr,
									  });

						fit_control(control->get_root());
						_color_fields.push_back(control);
						break;
					}

					vec4_fields.resize(0);
					vec4_fields.reserve(_materials.size());

					for (material_def_t& material : _materials)
						vec4_fields.push_back(reinterpret_cast<vec4f_t*>(material.parameters[parameter_index].value));

					editor_vec4_field_t* control = new editor_vec4_field_t();
					control->init(*_ui, row.right, {.field = {.fields = {.data = vec4_fields.data(), .size = vec4_fields.size()}}, .callbacks = callbacks});
					fit_control(control->get_root());
					_vec4_fields.push_back(control);
					break;
				}
				default:
					break;
				}
			}
		}
	}

	void editor_widget_material_editor_t::clear_display()
	{
		for (editor_widget_reference_t* reference : _references)
		{
			reference->uninit();
			delete reference;
		}
		for (editor_checkbox_t* checkbox : _checkboxes)
		{
			checkbox->uninit();
			delete checkbox;
		}
		for (editor_color_field_t* color : _color_fields)
		{
			color->uninit();
			delete color;
		}
		for (editor_dropdown_t* dropdown : _dropdowns)
		{
			dropdown->uninit();
			delete dropdown;
		}
		for (editor_input_field_t* input : _inputs)
		{
			input->uninit();
			delete input;
		}
		for (editor_vec2_field_t* vec : _vec2_fields)
		{
			vec->uninit();
			delete vec;
		}
		for (editor_vec4_field_t* vec : _vec4_fields)
		{
			vec->uninit();
			delete vec;
		}
		for (editor_widget_fold_t* fold : _folds)
		{
			fold->uninit();
			delete fold;
		}

		_references.resize(0);
		_checkboxes.resize(0);
		_color_fields.resize(0);
		_dropdowns.resize(0);
		_inputs.resize(0);
		_vec2_fields.resize(0);
		_vec4_fields.resize(0);
		_folds.resize(0);
	}

	void editor_widget_material_editor_t::fit_control(ui::widget_id_t widget)
	{
		ui::layout_in_t& in = _ui->get_tree().in(widget);
		in.size_mode_x		= ui::axis_mode_e::fill;
		in.size_mode_y		= ui::axis_mode_e::fixed;
		in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		in.anchor_y			= ui::anchor_e::center;
		in.pos_value.y		= 0.5f;
		in.size_value		= {1.0f, editor_theme_t::get().item_height};
	}

	editor_widget_fold_t* editor_widget_material_editor_t::append_section_fold(const char* label)
	{
		editor_widget_fold_t* fold = new editor_widget_fold_t();
		fold->init(*_ui, _root, {.label = label, .folded = false});
		_ui->get_tree().in(fold->get_body()).child_spacing = 0.0f;
		_folds.push_back(fold);
		return fold;
	}

	bool editor_widget_material_editor_t::has_matching_material_layout() const
	{
		if (_materials.empty())
			return false;

		const material_def_t& first = _materials.front();

		for (size_t i = 1; i < _materials.size(); ++i)
		{
			const material_def_t& other = _materials[i];

			if (other.textures.size() != first.textures.size() || other.samplers.size() != first.samplers.size() || other.parameters.size() != first.parameters.size())
				return false;

			for (size_t t = 0; t < first.textures.size(); ++t)
			{
				if (other.textures[t].name != first.textures[t].name || other.textures[t].type != first.textures[t].type)
					return false;
			}

			for (size_t s = 0; s < first.samplers.size(); ++s)
			{
				if (other.samplers[s].name != first.samplers[s].name)
					return false;
			}

			for (size_t p = 0; p < first.parameters.size(); ++p)
			{
				if (other.parameters[p].name != first.parameters[p].name || other.parameters[p].type != first.parameters[p].type || other.parameters[p].hint != first.parameters[p].hint)
					return false;
			}
		}

		return !first.textures.empty() || !first.samplers.empty() || !first.parameters.empty();
	}

	void editor_widget_material_editor_t::begin_material_edit()
	{
		clear_material_edit();
		_edit_previous_materials.assign(_materials.begin(), _materials.end());
		_edit_material_ids.assign(_material_ids.begin(), _material_ids.end());
		_edit_active = true;
	}

	void editor_widget_material_editor_t::submit_material_edit()
	{
		if (!_edit_active)
			return;

		editor_command_material_edit_t::edit({.data = _edit_material_ids.data(), .size = _edit_material_ids.size()}, {.data = _edit_previous_materials.data(), .size = _edit_previous_materials.size()}, {.data = _materials.data(), .size = _materials.size()});
		clear_material_edit();
	}

	void editor_widget_material_editor_t::clear_material_edit()
	{
		_edit_previous_materials.resize(0);
		_edit_material_ids.resize(0);
		_edit_active = false;
	}

	void editor_widget_material_editor_t::begin_shader_edit()
	{
		clear_shader_edit();
		_shader_edit_previous_materials.assign(_materials.begin(), _materials.end());
		_shader_edit_material_ids.assign(_material_ids.begin(), _material_ids.end());
		_shader_edit_active = true;
	}

	void editor_widget_material_editor_t::submit_shader_edit()
	{
		if (!_shader_edit_active)
			return;

		frame_vector_t<resource_handle_t> post_shaders = {};
		post_shaders.reserve(_materials.size());

		for (const material_def_t& material : _materials)
			post_shaders.push_back(material.shader);

		editor_command_shader_edit_t::edit(
			{.data = _shader_edit_material_ids.data(), .size = _shader_edit_material_ids.size()}, {.data = _shader_edit_previous_materials.data(), .size = _shader_edit_previous_materials.size()}, {.data = post_shaders.data(), .size = post_shaders.size()});

		clear_shader_edit();

		frame_vector_t<sid_t> material_ids = {};
		material_ids.assign(_material_ids.begin(), _material_ids.end());
		set_materials({.data = material_ids.data(), .size = material_ids.size()});
	}

	void editor_widget_material_editor_t::clear_shader_edit()
	{
		_shader_edit_previous_materials.resize(0);
		_shader_edit_material_ids.resize(0);
		_shader_edit_active = false;
	}

	void editor_widget_material_editor_t::on_material_edit_begin()
	{
		begin_material_edit();
	}

	void editor_widget_material_editor_t::on_material_edited()
	{
	}

	void editor_widget_material_editor_t::on_material_edit_submitted()
	{
		submit_material_edit();
	}

	void editor_widget_material_editor_t::on_shader_edit_begin()
	{
		begin_shader_edit();
	}

	void editor_widget_material_editor_t::on_shader_edited()
	{
	}

	void editor_widget_material_editor_t::on_shader_edit_submitted()
	{
		submit_shader_edit();
	}

	void editor_widget_material_editor_t::on_material_edit_begin(void* user_data)
	{
		static_cast<editor_widget_material_editor_t*>(user_data)->on_material_edit_begin();
	}

	void editor_widget_material_editor_t::on_material_edited(void* user_data)
	{
		static_cast<editor_widget_material_editor_t*>(user_data)->on_material_edited();
	}

	void editor_widget_material_editor_t::on_material_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_material_editor_t*>(user_data)->on_material_edit_submitted();
	}

	void editor_widget_material_editor_t::on_shader_edit_begin(void* user_data)
	{
		static_cast<editor_widget_material_editor_t*>(user_data)->on_shader_edit_begin();
	}

	void editor_widget_material_editor_t::on_shader_edited(void* user_data)
	{
		static_cast<editor_widget_material_editor_t*>(user_data)->on_shader_edited();
	}

	void editor_widget_material_editor_t::on_shader_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_material_editor_t*>(user_data)->on_shader_edit_submitted();
	}

}
