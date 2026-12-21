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
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class ui_context_t;
}

namespace sfg
{
	class editor_widget_fold_label_t;
	class editor_widget_reference_t;
	struct component_sequence_player_t;
	struct editor_widget_reflection_field_context_t;

	class SFG_EDITOR_API editor_widget_sequence_bindings_t final
	{
	public:
		editor_widget_sequence_bindings_t()													   = default;
		~editor_widget_sequence_bindings_t()												   = default;
		editor_widget_sequence_bindings_t(const editor_widget_sequence_bindings_t&)			   = delete;
		editor_widget_sequence_bindings_t& operator=(const editor_widget_sequence_bindings_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_reflection_field_context_t& context);
		void uninit();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

		inline editor_widget_fold_label_t* get_fold() const
		{
			return _fold;
		}

	private:
		struct slot_row_t
		{
			editor_widget_sequence_bindings_t* owner	 = nullptr;
			editor_widget_reference_t*		   reference = nullptr;
			vector_t<u64>					   guids	 = {};
			sid_t							   slot_id	 = NULL_SID;
			ui::widget_id_t					   row		 = NULL_WIDGET;
		};

		void		clear_rows();
		void		rebuild_rows();
		void		add_info_row(const char* text, f32 indentation);
		void		apply_slot_row_to_players(const slot_row_t& row);
		static void on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);
		static void on_slot_edit_begin(void* user_data);
		static void on_slot_edited(void* user_data);
		static void on_slot_edit_submitted(void* user_data);

	private:
		editor_widget_callbacks_t			   _callbacks				= {};
		vector_t<component_sequence_player_t*> _players					= {};
		vector_t<slot_row_t*>				   _slot_rows				= {};
		ui::ui_context_t*					   _ui						= nullptr;
		editor_widget_fold_label_t*			   _fold					= nullptr;
		sid_t								   _displayed_sequence_guid = NULL_SID;
		editor_world_handle_t				   _world					= {};
		f32									   _indentation				= 0.0f;
		ui::widget_id_t						   _root					= NULL_WIDGET;
		ui::widget_id_t						   _info_row				= NULL_WIDGET;
		bool								   _displayed_mixed			= false;
	};
}
