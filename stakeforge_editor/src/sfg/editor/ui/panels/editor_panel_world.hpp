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

#pragma once

#include "editor/editor_exports.hpp"

#include "editor/ui/panels/editor_panel.hpp"
#include "editor/ui/widgets/editor_split_border.hpp"
#include "editor/ui/widgets/editor_widget_world_view.hpp"
#include "editor/ui/widgets/sequencer/editor_widget_sequencer.hpp"
#include <sfg/core/data/string.hpp>

namespace sfg
{
	class SFG_EDITOR_API editor_panel_world_t final : public editor_panel_t
	{
	public:
		editor_panel_world_t();
		~editor_panel_world_t() override							 = default;
		editor_panel_world_t(const editor_panel_world_t&)			 = delete;
		editor_panel_world_t& operator=(const editor_panel_world_t&) = delete;

		void init(ui::ui_context_t& ui, ui::widget_id_t parent) override;
		void uninit() override;
		void serialize(nlohmann::json& j) const override;
		void deserialize(const nlohmann::json& j) override;
		void make_visible(bool visible) override;
		void set_edit_world(editor_world_handle_t world);
		void set_panel_name(const char* name);
		void set_world_dirty(bool dirty);
		void set_surface_minimized(bool minimized);
		void set_sequencer_open(bool open);

		inline editor_widget_world_view_t& get_world_view()
		{
			return _world_view;
		}

		inline editor_widget_sequencer_t& get_sequencer()
		{
			return _sequencer;
		}

		inline bool is_sequencer_open() const
		{
			return _sequencer_open;
		}

	private:
		void apply_pane_split();

		static void on_sequencer_toggled(bool enabled, void* user_data);
		static void on_split_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data);

	private:
		editor_widget_world_view_t _world_view;
		editor_widget_sequencer_t  _sequencer;
		editor_split_border_t	   _split_border;
		string_t				   _panel_name		  = {};
		ui::widget_id_t			   _world_view_pane	  = NULL_WIDGET;
		ui::widget_id_t			   _sequencer_pane	  = NULL_WIDGET;
		f32						   _sequencer_split	  = 0.62f;
		bool					   _world_dirty		  = false;
		bool					   _panel_visible	  = false;
		bool					   _surface_minimized = false;
		bool					   _sequencer_open	  = false;
	};
}
