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
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include <sfg/core/io/assert.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	editor_panel_world_t::editor_panel_world_t()
	{
		set_type(EDITOR_PANEL_TYPE_WORLD);
		refresh_title();
		set_icon(ICON_GLOBE);
	}

	void editor_panel_world_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		tree.in(_root).flow			 = ui::flow_e::column;
		tree.in(_root).child_spacing = 0.0f;

		_world_view_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_world_view_pane, "world_panel_view_pane");
		tree.attach(_root, _world_view_pane);

		ui::layout_in_t& vp_in = tree.in(_world_view_pane);
		vp_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		vp_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		vp_in.size_value	   = {1.0f, 1.0f};
		vp_in.flow			   = ui::flow_e::column;

		_world_view.init(ui, _world_view_pane);
		_world_view.get_toolbars().set_sequencer_callback(on_sequencer_toggled, this);

		_split_border.init(ui, _root, {.on_drag = on_split_drag, .user_data = this, .direction = editor_split_border_direction_e::vertical});
		tree.in(_split_border.get_root()).size_mode_x = ui::axis_mode_e::parent_relative;
		tree.in(_split_border.get_root()).size_mode_y = ui::axis_mode_e::fixed;
		tree.in(_split_border.get_root()).size_value  = {1.0f, theme.border_thickness * 2.0f};

		_sequencer_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_sequencer_pane, "world_panel_sequencer_pane");
		tree.attach(_root, _sequencer_pane);

		ui::layout_in_t& seq_in = tree.in(_sequencer_pane);
		seq_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		seq_in.size_mode_y		= ui::axis_mode_e::fill;
		seq_in.size_value		= {1.0f, 1.0f};
		seq_in.flow				= ui::flow_e::column;

		_sequencer.init(ui, _sequencer_pane);

		_panel_visible	   = false;
		_surface_minimized = editor_surface_controller_t::get().get_surface_by_ui(ui).is_minimized;

		editor_world_controller_t& worlds = editor_world_controller_t::get();
		_world_view.set_edit_world(worlds.get_main_world_handle());
		_sequencer.set_edit_world(worlds.get_main_world_handle());
		set_panel_name(worlds.get_main_world_handle().is_null() ? "" : worlds.get_main_world_name());
		set_world_dirty(worlds.is_main_world_dirty());

		_world_view.get_toolbars().set_sequencer_toggled(_sequencer_open);
		_sequencer.set_active(_sequencer_open);
		apply_pane_split();
	}

	void editor_panel_world_t::uninit()
	{
		_panel_visible	   = false;
		_surface_minimized = false;
		editor_world_controller_t::get().set_main_world_render_enabled(false);
		_sequencer.uninit();
		_split_border.uninit();
		_world_view.uninit();
		editor_panel_t::uninit();
	}

	void editor_panel_world_t::serialize(nlohmann::json& j) const
	{
		j					 = nlohmann::json::object();
		j["sequencer_open"]	 = _sequencer_open;
		j["sequencer_split"] = _sequencer_split;
		_sequencer.serialize(j["sequencer"]);
	}

	void editor_panel_world_t::deserialize(const nlohmann::json& j)
	{
		_sequencer_open	 = j.value<bool>("sequencer_open", false);
		_sequencer_split = math::clamp(j.value<f32>("sequencer_split", _sequencer_split), 0.25f, 0.85f);

		if (j.contains("sequencer") && j["sequencer"].is_object())
			_sequencer.deserialize(j["sequencer"]);
	}

	void editor_panel_world_t::make_visible(bool visible)
	{
		editor_panel_t::make_visible(visible);
		_panel_visible = visible;
		editor_world_controller_t::get().set_main_world_render_enabled(_panel_visible && !_surface_minimized);
	}

	void editor_panel_world_t::set_edit_world(editor_world_handle_t world)
	{
		_world_view.set_edit_world(world);
		_sequencer.set_edit_world(world);
	}

	void editor_panel_world_t::set_panel_name(const char* name)
	{
		_panel_name = name;
		refresh_title(_panel_name.c_str(), nullptr, _world_dirty);
	}

	void editor_panel_world_t::set_world_dirty(bool dirty)
	{
		if (_world_dirty == dirty)
			return;

		_world_dirty = dirty;
		refresh_title(_panel_name.c_str(), nullptr, _world_dirty);
	}

	void editor_panel_world_t::set_surface_minimized(bool minimized)
	{
		if (_surface_minimized == minimized)
			return;

		_surface_minimized = minimized;
		editor_world_controller_t::get().set_main_world_render_enabled(_panel_visible && !_surface_minimized);
	}

	void editor_panel_world_t::set_sequencer_open(bool open)
	{
		if (_sequencer_open == open)
			return;

		_sequencer_open = open;
		_world_view.get_toolbars().set_sequencer_toggled(_sequencer_open);
		_sequencer.set_active(_sequencer_open);
		apply_pane_split();
	}

	void editor_panel_world_t::apply_pane_split()
	{
		if (_ui == nullptr)
			return;

		ui::layout_tree_t& tree = _ui->get_tree();
		tree.set_visible(_split_border.get_root(), _sequencer_open);
		tree.set_visible(_sequencer_pane, _sequencer_open);

		_sequencer_split					   = math::clamp(_sequencer_split, 0.25f, 0.85f);
		tree.in(_world_view_pane).size_value.y = _sequencer_open ? _sequencer_split : 1.0f;
	}

	void editor_panel_world_t::on_sequencer_toggled(bool enabled, void* user_data)
	{
		static_cast<editor_panel_world_t*>(user_data)->set_sequencer_open(enabled);
	}

	void editor_panel_world_t::on_split_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_panel_world_t&	panel = *static_cast<editor_panel_world_t*>(user_data);
		const ui::layout_out_t& out	  = panel._ui->get_tree().out(panel._root);

		if (out.size.y <= 1.0f)
			return;

		panel._sequencer_split = math::clamp((pos.y - out.pos.y) / out.size.y, 0.25f, 0.85f);
		panel.apply_pane_split();
	}
}
