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

#include "editor/ui/widgets/editor_widget_button.hpp"
#include "editor/ui/widgets/editor_widget_progress_bar.hpp"
#include "editor/ui/widgets/editor_widget_spinner.hpp"
#include <sfg/core/data/string.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/memory/pool_handle.hpp>
#include <sfg/core/runtime/ui/ui_common.hpp>

namespace sfg::ui
{
	class input_router_t;
	class ui_context_t;
	enum class mouse_button_e : u8;
}

namespace sfg
{
	struct editor_notification_handle_tag_t;
	using editor_notification_handle_t = pool_handle_t<u32, editor_notification_handle_tag_t>;

	enum class editor_notification_severity_e : u8
	{
		info,
		success,
		warning,
		error,
	};

	using editor_notification_action_fn = void (*)(editor_notification_handle_t handle, void* user_data);

	class SFG_EDITOR_API editor_notification_widget_t
	{
	public:
		editor_notification_widget_t()												 = default;
		virtual ~editor_notification_widget_t()										 = default;
		editor_notification_widget_t(const editor_notification_widget_t&)			 = delete;
		editor_notification_widget_t& operator=(const editor_notification_widget_t&) = delete;

		virtual void			init(ui::ui_context_t& ui, ui::widget_id_t parent, editor_notification_handle_t handle) = 0;
		virtual void			uninit()																				= 0;
		virtual ui::widget_id_t get_root() const																		= 0;
		virtual void			tick(f32 dt_seconds)
		{
			(void)dt_seconds;
		}
	};

	struct editor_notification_log_desc_t
	{
		const char*					   message			  = nullptr;
		const char*					   action_button_text = nullptr;
		editor_notification_action_fn  on_action		  = nullptr;
		void*						   action_user_data	  = nullptr;
		editor_notification_severity_e severity			  = editor_notification_severity_e::info;
		bool						   show_action_button = false;
		bool						   dismiss_on_action  = true;
		bool						   show_close_button  = true;
	};

	class SFG_EDITOR_API editor_notification_log_widget_t final : public editor_notification_widget_t
	{
	public:
		editor_notification_log_widget_t() = default;
		explicit editor_notification_log_widget_t(const editor_notification_log_desc_t& desc);
		~editor_notification_log_widget_t() override = default;

		void			init(ui::ui_context_t& ui, ui::widget_id_t parent, editor_notification_handle_t handle) override;
		void			uninit() override;
		ui::widget_id_t get_root() const override;

		void set_message(const char* message);

	private:
		static void on_action_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_close_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);

	private:
		string_t					   _message					  = {};
		string_t					   _action_button_text		  = {};
		editor_widget_button_t		   _action_button			  = {};
		editor_notification_action_fn  _on_action				  = nullptr;
		void*						   _action_user_data		  = nullptr;
		ui::ui_context_t*			   _ui						  = nullptr;
		editor_notification_handle_t   _handle					  = {};
		ui::widget_id_t				   _root					  = NULL_WIDGET;
		ui::widget_id_t				   _label					  = NULL_WIDGET;
		ui::widget_id_t				   _close_button			  = NULL_WIDGET;
		editor_notification_severity_e _severity				  = editor_notification_severity_e::info;
		bool						   _show_action_button		  = false;
		bool						   _action_button_initialized = false;
		bool						   _dismiss_on_action		  = true;
		bool						   _show_close_button		  = true;
	};

	struct editor_notification_work_desc_t
	{
		const char* title			  = nullptr;
		const char* subtitle		  = nullptr;
		vec4f_t		spinner_outer	  = {};
		vec4f_t		spinner_inner	  = {};
		f32			progress		  = 0.0f;
		bool		show_progress_bar = false;
		bool		show_close_button = false;
	};

	class SFG_EDITOR_API editor_notification_work_widget_t final : public editor_notification_widget_t
	{
	public:
		editor_notification_work_widget_t() = default;
		explicit editor_notification_work_widget_t(const editor_notification_work_desc_t& desc);
		~editor_notification_work_widget_t() override = default;

		void			init(ui::ui_context_t& ui, ui::widget_id_t parent, editor_notification_handle_t handle) override;
		void			uninit() override;
		ui::widget_id_t get_root() const override;

		void set_title(const char* title);
		void set_subtitle(const char* subtitle);
		void set_progress(f32 progress);

	private:
		static void on_close_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);

	private:
		string_t					 _title					   = {};
		string_t					 _subtitle				   = {};
		editor_widget_spinner_t		 _spinner				   = {};
		editor_widget_progress_bar_t _progress_bar			   = {};
		vec4f_t						 _spinner_outer			   = {};
		vec4f_t						 _spinner_inner			   = {};
		ui::ui_context_t*			 _ui					   = nullptr;
		editor_notification_handle_t _handle				   = {};
		ui::widget_id_t				 _root					   = NULL_WIDGET;
		ui::widget_id_t				 _label					   = NULL_WIDGET;
		ui::widget_id_t				 _close_button			   = NULL_WIDGET;
		f32							 _progress				   = 0.0f;
		bool						 _spinner_initialized	   = false;
		bool						 _progress_bar_initialized = false;
		bool						 _show_progress_bar		   = false;
		bool						 _show_close_button		   = false;
	};
}
