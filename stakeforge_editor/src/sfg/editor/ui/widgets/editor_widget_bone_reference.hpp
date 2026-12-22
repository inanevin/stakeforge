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

#include "editor/ui/widgets/editor_widgets_common.hpp"
#include "editor/ui/widgets/popups/editor_popup_bone.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg::ui
{
	class input_router_t;
	class ui_context_t;
	struct key_event_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	struct editor_widget_bone_reference_config_t
	{
		editor_widget_callbacks_t callbacks = {};
		span_t<u64*>			  fields	= {};
		span_t<const entity_id_t> entities	= {};
		editor_world_handle_t	  world		= {};
	};

	class SFG_EDITOR_API editor_widget_bone_reference_t final
	{
	public:
		editor_widget_bone_reference_t()												 = default;
		~editor_widget_bone_reference_t()												 = default;
		editor_widget_bone_reference_t(const editor_widget_bone_reference_t&)			 = delete;
		editor_widget_bone_reference_t& operator=(const editor_widget_bone_reference_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_bone_reference_config_t& config);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_reference(const editor_widget_bone_reference_config_t& config);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		sid_t get_selected_value() const;
		void  collect_bones();
		void  refresh_title();
		void  open_popup();
		void  modify_reference(sid_t bone_hash);

		static void on_root_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_root_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data);
		static void on_bone_popup_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data);
		static void on_bone_popup_uninstall(ui::ui_context_t& ui, void* user_data);
		static void on_popup_bone_pressed(sid_t bone_hash, void* user_data);

	private:
		editor_widget_bone_reference_config_t _config	= {};
		vector_t<u64*>						  _fields	= {};
		vector_t<entity_id_t>				  _entities = {};
		vector_t<editor_bone_picker_item_t>	  _bones	= {};
		editor_popup_bone_t*				  _popup	= nullptr;
		ui::ui_context_t*					  _ui		= nullptr;
		sid_t								  _selected = NULL_SID;
		ui::widget_id_t						  _root		= NULL_WIDGET;
		ui::widget_id_t						  _frame	= NULL_WIDGET;
		ui::widget_id_t						  _label	= NULL_WIDGET;
		bool								  _mixed	= false;
	};
}
