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

#include "editor/ui/widgets/editor_widget_cubemap_editor.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_asset_cook_options.hpp"
#include "editor/ui/panels/editor_theme.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/common/type_id.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_widget_cubemap_editor_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();
		_root						= ui.allocate_widget();
		ui.set_widget_debug_name(_root, "cubemap_editor");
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

		_fold.init(ui, _root, {.label = "Cubemap", .folded = false});
		tree.set_visible(_fold.get_root(), false, false);
	}

	void editor_widget_cubemap_editor_t::uninit()
	{
		clear_edit();
		clear_display();
		_fold.uninit();
		_ui->deallocate_widget(_root);

		_configs.resize(0);
		_cubemap_ids.resize(0);
		_field_states.resize(0);
		_ui			 = nullptr;
		_root		 = NULL_WIDGET;
		_block_edits = false;
	}

	void editor_widget_cubemap_editor_t::set_cubemaps(span_t<const sid_t> cubemaps)
	{
		clear_edit();
		clear_display();
		_configs.resize(0);
		_cubemap_ids.resize(0);
		_block_edits = false;
		_configs.reserve(cubemaps.size);
		_cubemap_ids.reserve(cubemaps.size);

		const editor_asset_manager_t& assets = editor_asset_manager_t::get();

		for (size_t i = 0; i < cubemaps.size; ++i)
		{
			const sid_t			  asset_id = cubemaps.data[i];
			const editor_asset_t* asset	   = assets.find_asset(asset_id);

			if (asset == nullptr || asset->descriptor != "cubemap"_hs)
				continue;

			cubemap_cook_config_t config = {};

			if (!asset->cook_options.empty())
			{
				const nlohmann::json options = nlohmann::json::parse(asset->cook_options, nullptr, false);

				if (options.is_discarded() || !options.is_object())
				{
					SFG_ERR("invalid cubemap cook options JSON for asset {0}", asset_id);
					continue;
				}

				if (!reflection_registry_t::get().type_from_json(type_id_t<cubemap_cook_config_t>::value, &config, nullptr, options))
				{
					SFG_ERR("failed to deserialize cubemap cook options for asset {0}", asset_id);
					continue;
				}
			}

			if (asset->runtime.is_engine_asset)
				_block_edits = true;

			_cubemap_ids.push_back(asset_id);
			_configs.push_back(config);
		}

		refresh_display();
	}

	void editor_widget_cubemap_editor_t::refresh_display()
	{
		if (_configs.empty())
			return;

		_ui->get_tree().set_visible(_fold.get_root(), true, false);

		editor_widget_callbacks_t callbacks = {};
		callbacks.edit_begin				= on_edit_begin;
		callbacks.edit_submitted			= on_edit_submitted;
		callbacks.user_data					= this;

		frame_vector_t<void*> objects = {};
		objects.reserve(_configs.size());

		for (cubemap_cook_config_t& config : _configs)
			objects.push_back(&config);

		_reflection.init(*_ui,
						 _fold.get_body(),
						 {
							 .fold_states = &_field_states,
							 .callbacks	  = callbacks,
							 .objects	  = {.data = objects.data(), .size = objects.size()},
							 .type_id	  = type_id_t<cubemap_cook_config_t>::value,
							 .block_edits = _block_edits,
						 });
		_reflection_initialized = true;
	}

	void editor_widget_cubemap_editor_t::clear_display()
	{
		if (_reflection_initialized)
		{
			_reflection.uninit();
			_reflection_initialized = false;
		}

		if (_ui != nullptr && _fold.get_root() != NULL_WIDGET)
			_ui->get_tree().set_visible(_fold.get_root(), false, false);
	}

	void editor_widget_cubemap_editor_t::begin_edit()
	{
		clear_edit();
		_edit_previous_configs.assign(_configs.begin(), _configs.end());
		_edit_ids.assign(_cubemap_ids.begin(), _cubemap_ids.end());
		_edit_active = true;
	}

	void editor_widget_cubemap_editor_t::submit_edit()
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

			if (!reflection_registry_t::get().type_to_json(type_id_t<cubemap_cook_config_t>::value, &_edit_previous_configs[i], nullptr, prev_json) ||
				!reflection_registry_t::get().type_to_json(type_id_t<cubemap_cook_config_t>::value, &_configs[i], nullptr, post_json))
			{
				SFG_ERR("failed to serialize cubemap cook options for asset {0}", _edit_ids[i]);
				clear_edit();
				return;
			}

			previous_jsons.push_back(prev_json.dump());
			post_jsons.push_back(post_json.dump());
		}

		editor_command_asset_cook_options_edit_t::edit({.data = _edit_ids.data(), .size = _edit_ids.size()}, {.data = previous_jsons.data(), .size = previous_jsons.size()}, {.data = post_jsons.data(), .size = post_jsons.size()});
		clear_edit();
	}

	void editor_widget_cubemap_editor_t::clear_edit()
	{
		_edit_previous_configs.resize(0);
		_edit_ids.resize(0);
		_edit_active = false;
	}

	void editor_widget_cubemap_editor_t::on_edit_begin(void* user_data)
	{
		static_cast<editor_widget_cubemap_editor_t*>(user_data)->begin_edit();
	}

	void editor_widget_cubemap_editor_t::on_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_cubemap_editor_t*>(user_data)->submit_edit();
	}
}
