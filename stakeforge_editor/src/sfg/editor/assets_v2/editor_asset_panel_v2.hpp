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
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include <sfg/core/data/string.hpp>

namespace sfg
{
	class SFG_EDITOR_API editor_asset_panel_v2_t final : public editor_panel_t
	{
	public:
		editor_asset_panel_v2_t();
		~editor_asset_panel_v2_t() override								   = default;
		editor_asset_panel_v2_t(const editor_asset_panel_v2_t&)			   = delete;
		editor_asset_panel_v2_t& operator=(const editor_asset_panel_v2_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context& ui, ui::widget_id_t parent) override;
		void uninit() override;

	private:
		editor_icon_button_t  _filter_button				= {};
		editor_icon_button_t  _import_button				= {};
		editor_icon_button_t  _show_file_assets_button		= {};
		editor_icon_button_t  _asset_favourites_only_button = {};
		editor_input_field_t  _search_input					= {};
		editor_input_field_t  _asset_search_input			= {};
		editor_dropdown_t	  _asset_type_dropdown			= {};
		editor_dropdown_t	  _item_style_dropdown			= {};
		editor_split_border_t _split_border					= {};
		editor_scrollbar_t	  _left_scrollbar				= {};
		editor_scrollbar_t	  _right_scrollbar				= {};
		string_t			  _search_str					= {};
		string_t			  _asset_search_str				= {};
		ui::widget_id_t		  _left_pane					= NULL_WIDGET;
		ui::widget_id_t		  _left_pane_top_row			= NULL_WIDGET;
		ui::widget_id_t		  _left_pane_body				= NULL_WIDGET;
		ui::widget_id_t		  _body_pane					= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_top				= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_top_divider		= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_mid				= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_divider			= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_bottom				= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_bottom_divider		= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_path				= NULL_WIDGET;
		ui::widget_id_t		  _body_pane_controls			= NULL_WIDGET;
		f32					  _pane_split					= 0.3f;
	};
}
