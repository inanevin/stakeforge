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

#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class input_router_t;
	class paint_layer_t;
	class ui_context_t;
	class vg_canvas_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	struct editor_widget_fold_config_t
	{
		ui::vg_rect_paint_t background						  = {};
		const char*			label							  = nullptr;
		const char*			icon							  = nullptr;
		const char*			badge							  = nullptr;
		void (*on_pressed)(void* user_data)					  = nullptr;
		void (*on_fold_changed)(bool folded, void* user_data) = nullptr;
		void* user_data										  = nullptr;
		bool  folded										  = false;
		bool  remove_button									  = false;
		bool  settings_button								  = false;
		bool  background_frame								  = false;
		bool  header_frame									  = true;
		bool  card_style									  = false;
		bool  card_selected									  = false;
		bool  card_nested									  = false;
		bool  card_accent_diamond							  = false;
		bool  card_accent_rail								  = true;
		bool  badge_pill									  = true;
	};

	class SFG_EDITOR_API editor_widget_fold_t final
	{
	public:
		editor_widget_fold_t()										 = default;
		~editor_widget_fold_t()										 = default;
		editor_widget_fold_t(const editor_widget_fold_t&)			 = delete;
		editor_widget_fold_t& operator=(const editor_widget_fold_t&) = delete;

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_fold_config_t& config);
		void uninit();
		void set_fold(bool folded);
		void set_text(const char* text);
		void set_badge_text(const char* text);
		void set_card_selected(bool selected);

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

		inline ui::widget_id_t get_header() const
		{
			return _header;
		}

		inline ui::widget_id_t get_body() const
		{
			return _body;
		}

		inline ui::widget_id_t get_settings_button() const
		{
			return _settings_button;
		}

		inline ui::widget_id_t get_remove_button() const
		{
			return _remove_button;
		}

		inline bool is_folded() const
		{
			return _folded;
		}

	private:
		void refresh();
		void refresh_card_style();
		void refresh_badge_style();

		static void draw_card_root(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_card_diamond(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void on_header_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_background_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);

	private:
		ui::ui_context_t* _ui								   = nullptr;
		void (*_on_pressed)(void* user_data)				   = nullptr;
		void (*_on_fold_changed)(bool folded, void* user_data) = nullptr;
		void*			_user_data							   = nullptr;
		ui::widget_id_t _root								   = NULL_WIDGET;
		ui::widget_id_t _header								   = NULL_WIDGET;
		ui::widget_id_t _icon								   = NULL_WIDGET;
		ui::widget_id_t _diamond							   = NULL_WIDGET;
		ui::widget_id_t _label								   = NULL_WIDGET;
		ui::widget_id_t _badge_frame						   = NULL_WIDGET;
		ui::widget_id_t _badge_label						   = NULL_WIDGET;
		ui::widget_id_t _body								   = NULL_WIDGET;
		ui::widget_id_t _settings_button					   = NULL_WIDGET;
		ui::widget_id_t _remove_button						   = NULL_WIDGET;
		bool			_folded								   = false;
		bool			_card_style							   = false;
		bool			_card_selected						   = false;
		bool			_card_nested						   = false;
		bool			_card_accent_rail					   = true;
		bool			_badge_pill							   = true;
	};
}
