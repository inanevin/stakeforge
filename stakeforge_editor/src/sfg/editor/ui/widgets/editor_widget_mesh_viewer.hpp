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

#include "editor/ui/widgets/editor_widget_reference.hpp"
#include "editor/ui/widgets/editor_widget_reflection.hpp"
#include "editor/ui/widgets/editor_widget_world_view.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	namespace ui
	{
		class ui_context;
	}

	class SFG_EDITOR_API editor_widget_mesh_viewer_t final
	{
	public:
		editor_widget_mesh_viewer_t()											   = default;
		~editor_widget_mesh_viewer_t()											   = default;
		editor_widget_mesh_viewer_t(const editor_widget_mesh_viewer_t&)			   = delete;
		editor_widget_mesh_viewer_t& operator=(const editor_widget_mesh_viewer_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context& ui, ui::widget_id_t parent);
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void set_meshes(span_t<const sid_t> meshes);
		void clear_meshes();
		void refresh_preview();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		void			create_preview_world();
		void			destroy_preview_world();
		void			clear_display_entity();
		void			create_display_entity();
		void			refresh_info();
		void			refresh_preview_skeleton_reference();
		void			refresh_cook_options();
		void			save_preview_skeleton();
		void			begin_edit();
		void			submit_edit();
		void			clear_edit();
		ui::widget_id_t append_property_value_row(const char* label);
		ui::widget_id_t make_value_label(ui::widget_id_t parent);

		static void on_edit_begin(void* user_data);
		static void on_edit_submitted(void* user_data);
		static void on_preview_skeleton_edited(void* user_data);

	private:
		editor_widget_world_view_t						_world_view				  = {};
		editor_widget_reference_t						_preview_skeleton_ref	  = {};
		editor_widget_reflection_t						_cook_reflection		  = {};
		vector_t<editor_widget_reflection_fold_state_t> _field_states			  = {};
		vector_t<mesh_cook_config_t>					_configs				  = {};
		vector_t<sid_t>									_mesh_ids				  = {};
		vector_t<mesh_cook_config_t>					_edit_previous_configs	  = {};
		vector_t<sid_t>									_edit_ids				  = {};
		string_t										_vertex_count_text		  = {};
		string_t										_index_count_text		  = {};
		string_t										_triangle_count_text	  = {};
		string_t										_primitive_count_text	  = {};
		string_t										_vertex_stride_text		  = {};
		string_t										_is_skinned_text		  = {};
		ui::ui_context*									_ui						  = nullptr;
		editor_world_handle_t							_world					  = {};
		sid_t											_preview_mesh_guid		  = NULL_SID;
		u64												_preview_skeleton		  = NULL_SID;
		entity_id_t										_display_entity			  = NULL_ENTITY_ID;
		entity_id_t										_environment_entity		  = NULL_ENTITY_ID;
		ui::widget_id_t									_root					  = NULL_WIDGET;
		ui::widget_id_t									_top_pane				  = NULL_WIDGET;
		ui::widget_id_t									_preview_pane			  = NULL_WIDGET;
		ui::widget_id_t									_preview_skeleton_row	  = NULL_WIDGET;
		ui::widget_id_t									_preview_skeleton_divider = NULL_WIDGET;
		ui::widget_id_t									_vertex_count_value		  = NULL_WIDGET;
		ui::widget_id_t									_index_count_value		  = NULL_WIDGET;
		ui::widget_id_t									_triangle_count_value	  = NULL_WIDGET;
		ui::widget_id_t									_primitive_count_value	  = NULL_WIDGET;
		ui::widget_id_t									_vertex_stride_value	  = NULL_WIDGET;
		ui::widget_id_t									_is_skinned_value		  = NULL_WIDGET;
		bool											_block_edits			  = false;
		bool											_edit_active			  = false;
	};
}
