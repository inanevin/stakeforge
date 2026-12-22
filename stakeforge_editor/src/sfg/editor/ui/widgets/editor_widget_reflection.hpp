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
#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/vector.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg::ui
{
	class input_router_t;
	class ui_context_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	class editor_checkbox_t;
	class editor_color_field_t;
	class editor_dropdown_t;
	class editor_input_field_t;
	class editor_quat_field_t;
	class editor_vec2_field_t;
	class editor_vec2u16_field_t;
	class editor_vec3_field_t;
	class editor_vec4_field_t;
	class editor_widget_fold_label_t;
	class editor_widget_bone_reference_t;
	class editor_widget_reference_t;
	struct reflected_field_t;
	struct reflected_type_t;

	struct editor_widget_reflection_dropdown_item_t
	{
		const char* text  = nullptr;
		u64			value = 0;
	};

	using editor_widget_reflection_dropdown_items_fn = span_t<const editor_widget_reflection_dropdown_item_t> (*)(sid_t field_id, sid_t owner_field_id, u32 element_index, void* user_data);

	struct editor_widget_reflection_fold_state_t
	{
		sid_t type_id  = 0;
		sid_t field_id = 0;
		bool  folded   = false;
	};

	struct editor_widget_reflection_field_context_t
	{
		const reflected_field_t*  field		   = nullptr;
		span_t<void*>			  objects	   = {};
		span_t<void*>			  root_objects = {};
		editor_widget_callbacks_t callbacks	   = {};
		sid_t					  type_id	   = 0;
		editor_world_handle_t	  world		   = {};
		f32						  indentation  = 0.0f;
		bool					  folded	   = false;
		bool					  sub_item	   = false;
	};

	struct editor_widget_reflection_field_override_t
	{
		editor_widget_callback_fn	destroy	  = nullptr; // releases the widget subtree and its owned state
		void*						user_data = nullptr;
		editor_widget_fold_label_t* fold	  = nullptr;
		ui::widget_id_t				root	  = NULL_WIDGET;
	};

	using editor_widget_reflection_override_field_fn = editor_widget_reflection_field_override_t (*)(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_reflection_field_context_t& context, void* user_data);

	struct editor_widget_reflection_config_t
	{
		vector_t<editor_widget_reflection_fold_state_t>* fold_states			  = nullptr;
		editor_widget_callbacks_t						 callbacks				  = {};
		span_t<const sid_t>								 excluded_fields		  = {};
		span_t<void*>									 objects				  = {};
		span_t<const entity_id_t>						 entities				  = {};
		sid_t											 type_id				  = 0;
		editor_world_handle_t							 world					  = {};
		editor_widget_reflection_dropdown_items_fn		 dropdown_items			  = nullptr;
		void*											 dropdown_items_user_data = nullptr;
		editor_widget_reflection_override_field_fn		 override_field			  = nullptr; // a null root selects the default field widget
		void*											 override_field_user_data = nullptr;
		bool											 block_edits			  = false;
		bool											 elevate_draw_order		  = false;
	};

	class SFG_EDITOR_API editor_widget_reflection_t final
	{
	public:
		editor_widget_reflection_t()											 = default;
		~editor_widget_reflection_t()											 = default;
		editor_widget_reflection_t(const editor_widget_reflection_t&)			 = delete;
		editor_widget_reflection_t& operator=(const editor_widget_reflection_t&) = delete;

		void init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_reflection_config_t& config);
		void uninit();
		void set_reflection(const editor_widget_reflection_config_t& config);
		void save_fold_states();

		inline ui::widget_id_t get_root() const
		{
			return _root;
		}

		inline bool is_using_bone_references() const
		{
			return !_bone_references.empty();
		}

	private:
		struct container_user_data_t
		{
			const reflected_field_t*	field	   = nullptr;
			editor_widget_reflection_t* reflection = nullptr;
			editor_widget_fold_label_t* fold	   = nullptr;
			vector_t<void*>				containers;
			editor_world_handle_t		world		= {};
			sid_t						type_id		= 0;
			f32							indentation = 0.0f;
		};

		struct container_element_user_data_t
		{
			container_user_data_t* container_data = nullptr;
			ui::widget_id_t		   button		  = NULL_WIDGET;
			u32					   element_index  = 0;
		};

		struct path_picker_user_data_t
		{
			editor_input_field_t* input		  = nullptr;
			sid_t				  sub_type_id = 0;
			ui::widget_id_t		  button	  = NULL_WIDGET;
		};

		struct field_fold_t
		{
			editor_widget_fold_label_t* fold	 = nullptr;
			sid_t						type_id	 = 0;
			sid_t						field_id = 0;
		};

		struct dependent_field_t
		{
			vector_t<void*>			 objects;
			const reflected_type_t*	 type	= nullptr;
			const reflected_field_t* field	= nullptr;
			ui::widget_id_t			 widget = NULL_WIDGET;
		};

		struct field_divider_t
		{
			ui::widget_id_t widget	= NULL_WIDGET;
			ui::widget_id_t divider = NULL_WIDGET;
		};

		struct keyframe_field_t
		{
			editor_widget_reflection_t* owner									  = nullptr;
			sid_t						field_path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};
			sid_t						resource_sub_type_id					  = NULL_SID;
			ui::widget_id_t				button									  = NULL_WIDGET;
			ui::widget_id_t				icon									  = NULL_WIDGET;
			sequence_value_type_e		value_type								  = sequence_value_type_e::f32;
			u8							field_path_depth						  = 0;
		};

		void					  clear_widgets();
		void					  clear_field_overrides(ui::widget_id_t parent);
		void					  set_block_edits(bool block_edits);
		void					  fit_control(ui::widget_id_t widget);
		bool					  is_field_visible(const reflected_type_t& type, const reflected_field_t& field, span_t<void*> objects, u32 dependency_depth) const;
		void					  refresh_dependency_visibility();
		void					  refresh_keyframe_buttons();
		editor_widget_callbacks_t prepare_keyable_field(const reflected_field_t& field, bool is_resource_ref, keyframe_field_t*& out_entry);
		void					  attach_keyframe_button(ui::widget_id_t row_right, keyframe_field_t* entry);
		void					  create_fields(ui::widget_id_t parent, span_t<void*> objects, sid_t type_id, editor_world_handle_t world, bool track_rows, bool sub_item, f32 indentation, bool add_divider, u32 element_index = 0);
		void create_checkbox(ui::widget_id_t parent, const reflected_field_t* const field, span_t<u8*> fields, bool track_row, bool sub_item, bool removable_item, f32 indentation, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		bool create_dropdown(
			ui::widget_id_t parent, const reflected_field_t* const field, sid_t owner_field_id, span_t<u8*> fields, bool track_row, bool sub_item, bool removable_item, f32 indentation, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		void create_bitmask_dropdown(
			ui::widget_id_t parent, const reflected_type_t& type, const reflected_field_t& field, span_t<u8*> fields, bool track_row, bool sub_item, bool removable_item, f32 indentation, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		void create_input_field(ui::widget_id_t parent, const reflected_field_t* const field, span_t<u8*> fields, bool track_row, bool sub_item, bool removable_item, f32 indentation, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		bool create_reference(ui::widget_id_t				 parent,
							  const reflected_field_t* const field,
							  span_t<u64*>					 fields,
							  editor_world_handle_t			 world,
							  bool							 track_row,
							  bool							 sub_item,
							  bool							 removable_item,
							  f32							 indentation,
							  container_user_data_t*		 container_data = nullptr,
							  u32							 element_index	= 0);
		bool create_bone_reference(ui::widget_id_t				  parent,
								   const reflected_field_t* const field,
								   span_t<u64*>					  fields,
								   editor_world_handle_t		  world,
								   bool							  track_row,
								   bool							  sub_item,
								   bool							  removable_item,
								   f32							  indentation,
								   container_user_data_t*		  container_data = nullptr,
								   u32							  element_index	 = 0);
		bool create_quat_field(ui::widget_id_t parent, const reflected_field_t* const field, span_t<u8*> fields, bool track_row, bool sub_item, bool removable_item, f32 indentation, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		bool create_vector_field(ui::widget_id_t parent, const reflected_field_t* const field, span_t<u8*> fields, bool track_row, bool sub_item, bool removable_item, f32 indentation, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		bool create_color_field(ui::widget_id_t parent, const reflected_field_t* const field, span_t<u8*> fields, bool track_row, bool sub_item, bool removable_item, f32 indentation, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		void create_object(ui::widget_id_t				  parent,
						   sid_t						  type_id,
						   const reflected_field_t* const field,
						   span_t<void*>				  objects,
						   editor_world_handle_t		  world,
						   bool							  track_row,
						   bool							  sub_item,
						   bool							  removable_item,
						   f32							  indentation,
						   container_user_data_t*		  container_data = nullptr,
						   u32							  element_index	 = 0);
		void create_container(ui::widget_id_t parent, sid_t type_id, const reflected_field_t* const field, span_t<void*> containers, editor_world_handle_t world, bool track_row, bool sub_item, f32 indentation);
		void create_container_elements(ui::widget_id_t parent, container_user_data_t* container_data);
		bool get_fold_state(sid_t type_id, sid_t field_id, bool& out_folded) const;
		void set_fold_state(sid_t type_id, sid_t field_id, bool folded);
		container_user_data_t*		   create_container_user_data(const reflected_field_t* field, span_t<void*> containers, editor_world_handle_t world, sid_t type_id, f32 indentation, editor_widget_fold_label_t* fold);
		container_element_user_data_t* create_container_element_user_data(container_user_data_t* container_data, u32 element_index, ui::widget_id_t button);
		void						   refresh_container(container_user_data_t& data);
		void						   clear_container_widgets(ui::widget_id_t parent);
		void						   clear_child_tooltips(ui::widget_id_t parent);
		bool						   is_child_widget(ui::widget_id_t widget, ui::widget_id_t parent) const;
		ui::widget_id_t				   install_sub_item_button(ui::widget_id_t parent, ui::widget_id_t control = NULL_WIDGET, container_user_data_t* container_data = nullptr, u32 element_index = 0);
		void						   install_container_element_remove_listener(ui::widget_id_t button, container_user_data_t* container_data, u32 element_index);
		void						   install_path_picker_button(ui::widget_id_t parent, editor_input_field_t* input, sid_t sub_type_id);
		void						   install_tooltip(ui::widget_id_t owner, const char* text);
		void						   clear_tooltips();

		static void on_container_add(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_container_reset(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_container_element_remove(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_path_picker(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_field_edit_begin(void* user_data);
		static void on_field_edited(void* user_data);
		static void on_field_edit_submitted(void* user_data);
		static void on_keyable_field_edit_begin(void* user_data);
		static void on_keyable_field_edited(void* user_data);
		static void on_keyable_field_edit_submitted(void* user_data);
		static void on_keyframe_button_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data);

	private:
		editor_widget_callbacks_t							_callbacks		 = {};
		editor_widget_callbacks_t							_field_callbacks = {};
		vector_t<void*>										_objects;
		vector_t<entity_id_t>								_entities		 = {};
		vector_t<sid_t>										_excluded_fields = {};
		vector_t<editor_input_field_t*>						_inputs;
		vector_t<editor_checkbox_t*>						_checkboxes;
		vector_t<editor_dropdown_t*>						_dropdowns;
		vector_t<editor_color_field_t*>						_color_fields;
		vector_t<editor_quat_field_t*>						_quat_fields;
		vector_t<editor_vec2_field_t*>						_vec2_fields;
		vector_t<editor_vec2u16_field_t*>					_vec2u16_fields;
		vector_t<editor_vec3_field_t*>						_vec3_fields;
		vector_t<editor_vec4_field_t*>						_vec4_fields;
		vector_t<editor_widget_fold_label_t*>				_fold_labels;
		vector_t<editor_widget_bone_reference_t*>			_bone_references = {};
		vector_t<editor_widget_reference_t*>				_references;
		vector_t<container_user_data_t*>					_container_user_data;
		vector_t<container_element_user_data_t*>			_container_element_user_data;
		vector_t<path_picker_user_data_t*>					_path_picker_user_data;
		vector_t<keyframe_field_t*>							_keyframe_fields = {};
		vector_t<field_fold_t>								_field_folds;
		vector_t<dependent_field_t>							_dependent_fields;
		vector_t<field_divider_t>							_field_dividers;
		vector_t<editor_widget_reflection_field_override_t> _field_overrides = {};
		vector_t<ui::widget_id_t>							_dividers;
		vector_t<ui::widget_id_t>							_rows;
		vector_t<ui::widget_id_t>							_tooltip_owners;
		vector_t<editor_widget_reflection_fold_state_t>*	_fold_states									 = nullptr;
		editor_widget_reflection_dropdown_items_fn			_dropdown_items									 = nullptr;
		void*												_dropdown_items_user_data						 = nullptr;
		editor_widget_reflection_override_field_fn			_override_field									 = nullptr;
		void*												_override_field_user_data						 = nullptr;
		ui::ui_context_t*									_ui												 = nullptr;
		sid_t												_type_id										 = 0;
		sid_t												_build_field_path[SEQUENCE_MAX_FIELD_PATH_DEPTH] = {};
		u64													_last_sequencer_revision						 = 0;
		editor_world_handle_t								_world											 = {};
		ui::widget_id_t										_root											 = NULL_WIDGET;
		ui::widget_id_t										_blocker										 = NULL_WIDGET;
		u8													_build_field_path_depth							 = 0;
		bool												_last_sequencer_visible							 = false;
	};
}
