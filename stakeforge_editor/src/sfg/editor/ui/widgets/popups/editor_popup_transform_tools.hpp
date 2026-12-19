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

#include "editor/commands/editor_commands_world_view.hpp"
#include "editor/ui/widgets/editor_widget_button.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_vec_fields.hpp"
#include "editor/world/editor_world_handle.hpp"
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class input_router_t;
	class ui_context_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	struct editor_transform_tools_state_t
	{
		vec3f_t					 rand_pos_range		   = vec3f_t::zero;
		vec3f_t					 rand_rot_range		   = vec3f_t::zero;
		vec3f_t					 rand_scale_min		   = vec3f_t::one;
		vec3f_t					 rand_scale_max		   = vec3f_t::one;
		u32						 rand_seed			   = 1;
		editor_align_reference_e align_reference	   = editor_align_reference_e::anchor;
		editor_mirror_pivot_e	 mirror_pivot		   = editor_mirror_pivot_e::selection_center;
		u8						 align_use_bounds	   = 0;
		u8						 distribute_use_bounds = 0;
		u8						 mirror_duplicate	   = 1;
		u8						 mirror_rotation	   = 1;
		u8						 rand_uniform_scale	   = 1;
		u8						 rand_local_space	   = 1;
	};

	struct editor_popup_transform_tools_config_t
	{
		editor_transform_tools_state_t* state = nullptr;
		editor_world_handle_t			world = {};
	};

	class SFG_EDITOR_API editor_popup_transform_tools_t final
	{
	public:
		editor_popup_transform_tools_t()												 = default;
		~editor_popup_transform_tools_t()												 = default;
		editor_popup_transform_tools_t(const editor_popup_transform_tools_t&)			 = delete;
		editor_popup_transform_tools_t& operator=(const editor_popup_transform_tools_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_popup_transform_tools_config_t& config);
		void uninit();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		inline bool is_initialized() const
		{
			return _ui != nullptr && _root != NULL_WIDGET;
		}

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

	private:
		struct action_binding_t
		{
			editor_popup_transform_tools_t* popup = nullptr;
			u8								value = 0;
		};

		void refresh_mode_buttons();

		static void on_align_ref_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_align_axis_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_distribute_axis_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_mirror_pivot_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_mirror_axis_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_randomize_apply_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);

	private:
		editor_widget_button_t			_align_ref_buttons[4]		 = {};
		editor_widget_button_t			_align_axis_buttons[3]		 = {};
		editor_widget_button_t			_distribute_axis_buttons[3]	 = {};
		editor_widget_button_t			_mirror_pivot_buttons[3]	 = {};
		editor_widget_button_t			_mirror_axis_buttons[3]		 = {};
		editor_widget_button_t			_randomize_apply_button		 = {};
		editor_checkbox_t				_align_bounds_checkbox		 = {};
		editor_checkbox_t				_distribute_bounds_checkbox	 = {};
		editor_checkbox_t				_mirror_duplicate_checkbox	 = {};
		editor_checkbox_t				_mirror_rotation_checkbox	 = {};
		editor_checkbox_t				_rand_uniform_scale_checkbox = {};
		editor_checkbox_t				_rand_local_space_checkbox	 = {};
		editor_vec3_field_t				_rand_pos_field				 = {};
		editor_vec3_field_t				_rand_rot_field				 = {};
		editor_vec3_field_t				_rand_scale_min_field		 = {};
		editor_vec3_field_t				_rand_scale_max_field		 = {};
		editor_input_field_t			_rand_seed_field			 = {};
		action_binding_t				_align_ref_bindings[4]		 = {};
		action_binding_t				_align_axis_bindings[3]		 = {};
		action_binding_t				_distribute_axis_bindings[3] = {};
		action_binding_t				_mirror_pivot_bindings[3]	 = {};
		action_binding_t				_mirror_axis_bindings[3]	 = {};
		editor_transform_tools_state_t* _state						 = nullptr;
		ui::ui_context_t*				_ui							 = nullptr;
		editor_world_handle_t			_world						 = {};
		ui::widget_id_t					_root						 = NULL_WIDGET;
	};
}
