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

#include "editor/editor_notification_controller.hpp"
#include "editor/ui/notification/editor_notification_overlay.hpp"

#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		bool is_hovered_in_subtree(ui::ui_context_t& ui, ui::widget_id_t root)
		{
			if (root == NULL_WIDGET)
				return false;

			const ui::widget_id_t hovered = ui.get_input().get_hovered();
			if (hovered == NULL_WIDGET)
				return false;

			const ui::layout_tree_t& tree = ui.get_tree();
			ui::widget_id_t			 cur  = hovered;

			while (cur != NULL_WIDGET && tree.is_alive(cur))
			{
				if (cur == root)
					return true;

				cur = tree.node(cur).parent;
			}

			return false;
		}
	}

	void editor_notification_controller_t::bind_overlay(editor_notification_overlay_t& overlay)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());
		SFG_ASSERT(_overlay == nullptr);

		_overlay = &overlay;
		_overlay->set_tick_callback(on_overlay_tick, this);
	}

	void editor_notification_controller_t::unbind_overlay(editor_notification_overlay_t& overlay)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_overlay != &overlay)
			return;

		clear_all_immediate();
		_overlay->set_tick_callback(nullptr, nullptr);
		_overlay = nullptr;
	}

	editor_notification_handle_t editor_notification_controller_t::push_notification(const editor_notification_desc_t& desc)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_overlay == nullptr || desc.widget == nullptr)
			return {};

		evict_if_full();

		const editor_notification_handle_t handle = _entries.add();
		entry_t&						   entry  = _entries.get(handle);

		entry.widget			= desc.widget;
		entry.on_destroy		= desc.on_destroy;
		entry.user_data			= desc.user_data;
		entry.duration_seconds	= desc.duration_seconds;
		entry.remaining_seconds = desc.duration_seconds;
		entry.pause_on_hover	= desc.pause_on_hover;
		entry.pending_dismiss	= false;
		entry.is_work_widget	= false;

		_order.push_back(handle);
		desc.widget->init(*_overlay->get_ui(), _overlay->get_stack_root(), handle);

		return handle;
	}

	editor_notification_handle_t editor_notification_controller_t::push_log_notification(const editor_notification_log_desc_t& desc, f32 duration_seconds)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_overlay == nullptr)
			return {};

		editor_notification_log_widget_t* const widget = new editor_notification_log_widget_t(desc);
		const editor_notification_handle_t		handle = push_notification({
			.widget			  = widget,
			.on_destroy		  = destroy_owned_widget,
			.user_data		  = nullptr,
			.duration_seconds = duration_seconds,
			.pause_on_hover	  = true,
		});

		if (handle.is_null())
			delete widget;

		return handle;
	}

	editor_notification_handle_t editor_notification_controller_t::push_work_notification(const editor_notification_work_desc_t& desc)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (_overlay == nullptr)
			return {};

		editor_notification_work_widget_t* const widget = new editor_notification_work_widget_t(desc);
		const editor_notification_handle_t		 handle = push_notification({
			.widget			  = widget,
			.on_destroy		  = destroy_owned_widget,
			.user_data		  = nullptr,
			.duration_seconds = 0.0f,
			.pause_on_hover	  = false,
		});

		if (handle.is_null())
		{
			delete widget;
			return {};
		}

		_entries.get(handle).is_work_widget = true;
		return handle;
	}

	bool editor_notification_controller_t::update_work_notification_title(editor_notification_handle_t handle, const char* title)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (!_entries.is_valid(handle))
			return false;

		entry_t& entry = _entries.get(handle);
		if (entry.pending_dismiss || !entry.is_work_widget || entry.widget == nullptr)
			return false;

		static_cast<editor_notification_work_widget_t*>(entry.widget)->set_title(title);
		return true;
	}

	bool editor_notification_controller_t::update_work_notification_progress(editor_notification_handle_t handle, f32 progress, const char* subtitle)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (!_entries.is_valid(handle))
			return false;

		entry_t& entry = _entries.get(handle);

		if (entry.pending_dismiss || !entry.is_work_widget || entry.widget == nullptr)
			return false;

		editor_notification_work_widget_t* const widget = static_cast<editor_notification_work_widget_t*>(entry.widget);
		widget->set_progress(progress);

		if (subtitle != nullptr)
			widget->set_subtitle(subtitle);

		return true;
	}

	void editor_notification_controller_t::dismiss_notification(editor_notification_handle_t handle)
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		if (!_entries.is_valid(handle))
			return;

		_entries.get(handle).pending_dismiss = true;
	}

	void editor_notification_controller_t::clear_all()
	{
		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		for (const editor_notification_handle_t handle : _order)
		{
			if (_entries.is_valid(handle))
				_entries.get(handle).pending_dismiss = true;
		}
	}

	bool editor_notification_controller_t::is_active(editor_notification_handle_t handle) const
	{
		if (!_entries.is_valid(handle))
			return false;

		return !_entries.get(handle).pending_dismiss;
	}

	editor_notification_widget_t* editor_notification_controller_t::get_widget(editor_notification_handle_t handle) const
	{
		if (!_entries.is_valid(handle))
			return nullptr;

		const entry_t& entry = _entries.get(handle);
		if (entry.pending_dismiss)
			return nullptr;

		return entry.widget;
	}

	void editor_notification_controller_t::tick(f32 dt_seconds)
	{
		if (_overlay == nullptr)
			return;

		flush_pending_dismissals();

		frame_vector_t<editor_notification_handle_t> snapshot = {};
		snapshot.reserve(_order.size());

		for (const editor_notification_handle_t handle : _order)
			snapshot.push_back(handle);

		ui::ui_context_t& ui = *_overlay->get_ui();

		for (const editor_notification_handle_t handle : snapshot)
		{
			if (!_entries.is_valid(handle))
				continue;

			entry_t& entry = _entries.get(handle);
			if (entry.pending_dismiss || entry.widget == nullptr)
				continue;

			entry.widget->tick(dt_seconds);

			if (!_entries.is_valid(handle))
				continue;

			entry_t& updated = _entries.get(handle);
			if (updated.pending_dismiss || updated.widget == nullptr)
				continue;

			if (updated.duration_seconds > 0.0f)
			{
				if (updated.pause_on_hover && is_hovered_in_subtree(ui, updated.widget->get_root()))
					continue;

				updated.remaining_seconds -= dt_seconds;

				if (updated.remaining_seconds <= 0.0f)
					updated.pending_dismiss = true;
			}
		}

		flush_pending_dismissals();
	}

	void editor_notification_controller_t::flush_pending_dismissals()
	{
		frame_vector_t<editor_notification_handle_t> to_destroy = {};

		for (const editor_notification_handle_t handle : _order)
		{
			if (_entries.is_valid(handle) && _entries.get(handle).pending_dismiss)
				to_destroy.push_back(handle);
		}

		for (const editor_notification_handle_t handle : to_destroy)
			destroy_entry(handle);
	}

	void editor_notification_controller_t::clear_all_immediate()
	{
		while (!_order.empty())
		{
			const editor_notification_handle_t handle = _order.back();
			destroy_entry(handle);
		}

		_entries.resize_zero();
	}

	void editor_notification_controller_t::destroy_entry(editor_notification_handle_t handle)
	{
		if (!_entries.is_valid(handle))
			return;

		const entry_t				   entry	  = _entries.get(handle);
		editor_notification_widget_t*  widget	  = entry.widget;
		editor_notification_destroy_fn on_destroy = entry.on_destroy;
		void*						   user_data  = entry.user_data;

		_entries.remove(handle);

		for (auto it = _order.begin(); it != _order.end(); ++it)
		{
			if (*it == handle)
			{
				_order.erase(it);
				break;
			}
		}

		if (widget != nullptr)
			widget->uninit();

		if (on_destroy != nullptr)
			on_destroy(widget, user_data);
	}

	void editor_notification_controller_t::evict_if_full()
	{
		u32 active_count = 0;

		for (const editor_notification_handle_t handle : _order)
		{
			if (_entries.is_valid(handle) && !_entries.get(handle).pending_dismiss)
				++active_count;
		}

		while (active_count >= MAX_ACTIVE_NOTIFICATIONS)
		{
			editor_notification_handle_t oldest_timed = {};

			for (const editor_notification_handle_t handle : _order)
			{
				if (!_entries.is_valid(handle))
					continue;

				const entry_t& entry = _entries.get(handle);
				if (!entry.pending_dismiss && entry.duration_seconds > 0.0f)
				{
					oldest_timed = handle;
					break;
				}
			}

			if (oldest_timed.is_null())
				break;

			destroy_entry(oldest_timed);
			--active_count;
		}
	}

	void editor_notification_controller_t::on_overlay_tick(f32 dt_seconds, void* user_data)
	{
		static_cast<editor_notification_controller_t*>(user_data)->tick(dt_seconds);
	}

	void editor_notification_controller_t::destroy_owned_widget(editor_notification_widget_t* widget, void*)
	{
		delete widget;
	}
}
