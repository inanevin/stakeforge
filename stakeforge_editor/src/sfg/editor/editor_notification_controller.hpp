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

#include "editor/ui/notification/editor_notification_widget.hpp"
#include <sfg/core/data/vector.hpp>
#include <sfg/core/memory/dynamic_gen_pool.hpp>

namespace sfg
{
	class editor_notification_overlay_t;

	using editor_notification_destroy_fn = void (*)(editor_notification_widget_t* widget, void* user_data);

	struct editor_notification_desc_t
	{
		editor_notification_widget_t*  widget			= nullptr;
		editor_notification_destroy_fn on_destroy		= nullptr;
		void*						   user_data		= nullptr;
		f32							   duration_seconds = 5.0f;
		bool						   pause_on_hover	= true;
	};

	class SFG_EDITOR_API editor_notification_controller_t final
	{
	public:
		static constexpr u32 MAX_ACTIVE_NOTIFICATIONS	  = 8u;
		static constexpr f32 DEFAULT_LOG_DURATION_SECONDS = 5.0f;

		editor_notification_controller_t()													 = default;
		~editor_notification_controller_t()													 = default;
		editor_notification_controller_t(const editor_notification_controller_t&)			 = delete;
		editor_notification_controller_t& operator=(const editor_notification_controller_t&) = delete;

		static inline editor_notification_controller_t& get()
		{
			static editor_notification_controller_t s_instance = {};

			return s_instance;
		}

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void bind_overlay(editor_notification_overlay_t& overlay);
		void unbind_overlay(editor_notification_overlay_t& overlay);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		editor_notification_handle_t push_notification(const editor_notification_desc_t& desc);
		editor_notification_handle_t push_log_notification(const editor_notification_log_desc_t& desc, f32 duration_seconds = DEFAULT_LOG_DURATION_SECONDS);
		editor_notification_handle_t push_work_notification(const editor_notification_work_desc_t& desc);
		bool						 update_work_notification_title(editor_notification_handle_t handle, const char* title);
		bool						 update_work_notification_progress(editor_notification_handle_t handle, f32 progress, const char* subtitle = nullptr);
		void						 dismiss_notification(editor_notification_handle_t handle);
		void						 clear_all();

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		bool						  is_active(editor_notification_handle_t handle) const;
		editor_notification_widget_t* get_widget(editor_notification_handle_t handle) const;

	private:
		struct entry_t
		{
			editor_notification_widget_t*  widget			 = nullptr;
			editor_notification_destroy_fn on_destroy		 = nullptr;
			void*						   user_data		 = nullptr;
			f32							   duration_seconds	 = 0.0f;
			f32							   remaining_seconds = 0.0f;
			bool						   pause_on_hover	 = true;
			bool						   pending_dismiss	 = false;
			bool						   is_work_widget	 = false;
		};

		void tick(f32 dt_seconds);
		void flush_pending_dismissals();
		void clear_all_immediate();
		void destroy_entry(editor_notification_handle_t handle);
		void evict_if_full();

		static void on_overlay_tick(f32 dt_seconds, void* user_data);
		static void destroy_owned_widget(editor_notification_widget_t* widget, void* user_data);

	private:
		dynamic_gen_pool_t<entry_t, u32, editor_notification_handle_tag_t> _entries;
		vector_t<editor_notification_handle_t>							   _order;
		editor_notification_overlay_t*									   _overlay = nullptr;
	};
}
