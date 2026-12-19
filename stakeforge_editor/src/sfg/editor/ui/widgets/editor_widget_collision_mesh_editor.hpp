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

#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_reflection.hpp"
#include "editor/ui/widgets/editor_widget_world_view.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/string.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	class world_t;

	namespace ui
	{
		class ui_context_t;
	}

	class SFG_EDITOR_API editor_widget_collision_mesh_editor_t final
	{
	public:
		editor_widget_collision_mesh_editor_t()														   = default;
		~editor_widget_collision_mesh_editor_t()													   = default;
		editor_widget_collision_mesh_editor_t(const editor_widget_collision_mesh_editor_t&)			   = delete;
		editor_widget_collision_mesh_editor_t& operator=(const editor_widget_collision_mesh_editor_t&) = delete;

		void init(ui::ui_context_t& ui, ui::widget_id_t parent);
		void uninit();
		void set_collision_meshes(span_t<const sid_t> collision_meshes);
		void clear_collision_meshes();
		void refresh_preview();

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		void			create_preview_world();
		void			destroy_preview_world();
		void			load_preview_resource();
		void			unload_preview_resource();
		void			fit_preview_camera();
		void			refresh_info();
		void			refresh_cook_options();
		void			begin_edit();
		void			submit_edit();
		void			clear_edit();
		ui::widget_id_t append_property_value_row(const char* label);

		static void on_preview_world_tick(world_t& world, f32 dt_seconds, void* user_data);
		static void on_edit_begin(void* user_data);
		static void on_edit_submitted(void* user_data);

	private:
		editor_widget_world_view_t						_world_view			   = {};
		editor_widget_fold_t							_info_fold			   = {};
		editor_widget_fold_t							_cook_fold			   = {};
		editor_widget_reflection_t						_reflection			   = {};
		vector_t<editor_widget_reflection_fold_state_t> _field_states		   = {};
		vector_t<physics_collision_mesh_cook_config_t>	_configs			   = {};
		vector_t<sid_t>									_collision_mesh_ids	   = {};
		vector_t<physics_collision_mesh_cook_config_t>	_edit_previous_configs = {};
		vector_t<sid_t>									_edit_ids			   = {};
		string_t										_vertex_count_text	   = {};
		string_t										_index_count_text	   = {};
		string_t										_triangle_count_text   = {};
		ui::ui_context_t*								_ui					   = nullptr;
		editor_world_handle_t							_world				   = {};
		sid_t											_preview_guid		   = NULL_SID;
		vec3f_t											_display_offset		   = vec3f_t::zero;
		entity_id_t										_environment_entity	   = NULL_ENTITY_ID;
		ui::widget_id_t									_root				   = NULL_WIDGET;
		ui::widget_id_t									_preview_pane		   = NULL_WIDGET;
		ui::widget_id_t									_vertex_count_value	   = NULL_WIDGET;
		ui::widget_id_t									_index_count_value	   = NULL_WIDGET;
		ui::widget_id_t									_triangle_count_value  = NULL_WIDGET;
		bool											_preview_loaded		   = false;
		bool											_preview_failed		   = false;
		bool											_block_edits		   = false;
		bool											_edit_active		   = false;
	};
}
