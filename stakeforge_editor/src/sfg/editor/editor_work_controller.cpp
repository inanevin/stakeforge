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

#include "editor/editor_work_controller.hpp"

#include <sfg/core/io/assert.hpp>
#include <sfg/core/memory/frame_allocator.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <tracy/Tracy.hpp>

namespace sfg
{
#define EDITOR_WORK_BUCKET_CAPACITY 512
	constexpr size_t EDITOR_WORK_FRAME_BUDGET_BYTES = 4ull * 1024ull * 1024ull;

	editor_work_context_t::editor_work_context_t(editor_work_controller_t& controller, editor_work_handle_t handle, void* work) : _controller(&controller), _work(work), _handle(handle)
	{
	}

	void editor_work_context_t::set_progress(f32 progress, const char* text)
	{
		_controller->set_work_progress(_work, progress, text);
	}

	void editor_work_controller_t::init()
	{
		SFG_ASSERT(is_main_thread());

		_works.init(EDITOR_WORK_BUCKET_CAPACITY);
		_stop_requested.store(false, std::memory_order_relaxed);
		_wake_epoch.store(0, std::memory_order_relaxed);
		_last_submitted_work = {};
		_worker_thread		 = std::thread(&editor_work_controller_t::worker_loop, this);
	}

	void editor_work_controller_t::uninit()
	{
		SFG_ASSERT(is_main_thread());

		_stop_requested.store(true, std::memory_order_release);
		_wake_epoch.fetch_add(1, std::memory_order_release);
		_wake_epoch.notify_one();
		_worker_thread.join();

		tick();

		SFG_ASSERT(_works.begin() == _works.end());
		SFG_ASSERT(_last_submitted_work.is_null());

		_works.uninit();
		_stop_requested.store(false, std::memory_order_relaxed);
		_wake_epoch.store(0, std::memory_order_relaxed);
	}

	void editor_work_controller_t::tick()
	{
		SFG_ASSERT(is_main_thread());

		for (work_t& work : _works)
			drain_progress_text(work);

		completion_action_t action = {};

		while (_completion_actions.try_dequeue(action))
		{
			if (action.handle == _last_submitted_work)
				_last_submitted_work = {};

			if (action.fn != nullptr)
				action.fn(action.handle, action.state, action.user_data);

			_works.remove(action.handle);
		}
	}

	void editor_work_controller_t::wait_for_all()
	{
		SFG_ASSERT(is_main_thread());

		while (!_last_submitted_work.is_null())
		{
			const editor_work_handle_t work = _last_submitted_work;

			wait_for_work(work);
		}

		SFG_ASSERT(_works.begin() == _works.end());
	}

	editor_work_handle_t editor_work_controller_t::submit_work(const editor_work_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread());
		SFG_ASSERT(desc.fn != nullptr);
		SFG_ASSERT(!_stop_requested.load(std::memory_order_acquire));

		const editor_work_handle_t handle = _works.emplace();

		SFG_ASSERT(!handle.is_null());

		work_t& work = _works.get(handle);

		if (desc.initial_status != nullptr)
			work.visible_progress_text = desc.initial_status;

		work.fn		   = desc.fn;
		work.completed = desc.completed;
		work.user_data = desc.user_data;
		work.progress.store(0.0f, std::memory_order_relaxed);
		work.state.store(editor_work_state_e::queued, std::memory_order_relaxed);
		work.completion_queued.store(false, std::memory_order_relaxed);

		const bool enqueued = _pending_work.enqueue({
			.work	= &work,
			.handle = handle,
		});

		SFG_ASSERT(enqueued);

		_wake_epoch.fetch_add(1, std::memory_order_release);
		_wake_epoch.notify_one();
		_last_submitted_work = handle;

		return handle;
	}

	void editor_work_controller_t::wait_for_work(editor_work_handle_t handle)
	{
		SFG_ASSERT(is_main_thread());
		SFG_ASSERT(std::this_thread::get_id() != _worker_thread.get_id());

		work_t& work			  = _works.get(handle);
		bool	completion_queued = work.completion_queued.load(std::memory_order_acquire);

		while (!completion_queued)
		{
			work.completion_queued.wait(false, std::memory_order_acquire);
			completion_queued = work.completion_queued.load(std::memory_order_acquire);
		}

		tick();
	}

	void editor_work_controller_t::get_work_status(editor_work_handle_t handle, editor_work_status_t& out_status) const
	{
		SFG_ASSERT(is_main_thread());

		const work_t& work = _works.get(handle);

		out_status.text		= work.visible_progress_text;
		out_status.progress = work.progress.load(std::memory_order_acquire);
		out_status.state	= work.state.load(std::memory_order_acquire);
	}

	void editor_work_controller_t::get_work_status(editor_work_handle_t handle, f32& out_progress, string_t& out_text) const
	{
		SFG_ASSERT(is_main_thread());

		const work_t& work = _works.get(handle);

		out_progress = work.progress.load(std::memory_order_acquire);
		out_text	 = work.visible_progress_text;
	}

	bool editor_work_controller_t::is_work_completed(editor_work_handle_t handle) const
	{
		SFG_ASSERT(is_main_thread());

		const editor_work_state_e state = _works.get(handle).state.load(std::memory_order_acquire);

		return state == editor_work_state_e::succeeded || state == editor_work_state_e::failed;
	}

	void editor_work_controller_t::worker_loop()
	{
#ifdef TRACY_ENABLE
		tracy::SetThreadName("editor work");
#endif

		frame_allocator_tls_t::init(EDITOR_WORK_FRAME_BUDGET_BYTES);

		while (true)
		{
			const u32	   wake_epoch = _wake_epoch.load(std::memory_order_acquire);
			work_request_t request	  = {};

			if (!_pending_work.try_dequeue(request))
			{
				if (_stop_requested.load(std::memory_order_acquire))
					break;

				_wake_epoch.wait(wake_epoch, std::memory_order_acquire);
				continue;
			}

			SFG_ASSERT(request.work);

			work_t& work = *request.work;

			work.state.store(editor_work_state_e::running, std::memory_order_release);

			editor_work_context_t context{*this, request.handle, &work};
			const bool			  succeeded = work.fn(context, work.user_data);
			frame_allocator_tls_t::reset();
			const editor_work_state_e state = succeeded ? editor_work_state_e::succeeded : editor_work_state_e::failed;

			if (succeeded)
				work.progress.store(1.0f, std::memory_order_relaxed);

			work.state.store(state, std::memory_order_release);
			work.state.notify_all();

			const bool enqueued = _completion_actions.enqueue({
				.fn		   = work.completed,
				.user_data = work.user_data,
				.handle	   = request.handle,
				.state	   = state,
			});

			SFG_ASSERT(enqueued);

			work.completion_queued.store(true, std::memory_order_release);
			work.completion_queued.notify_all();
		}

		frame_allocator_tls_t::uninit();
	}

	void editor_work_controller_t::set_work_progress(void* work_ptr, f32 progress, const char* text)
	{
		SFG_ASSERT(progress >= 0.0f && progress <= 1.0f);

		work_t& work = *static_cast<work_t*>(work_ptr);

		SFG_ASSERT(work.state.load(std::memory_order_acquire) == editor_work_state_e::running);

		work.progress.store(progress, std::memory_order_release);

		if (text != nullptr)
		{
			progress_text_slot_t* target_slot = nullptr;

			for (progress_text_slot_t& slot : work.progress_text_slots)
			{
				progress_text_slot_state_e expected = progress_text_slot_state_e::free;

				if (slot.state.compare_exchange_strong(expected, progress_text_slot_state_e::writing, std::memory_order_acq_rel, std::memory_order_relaxed))
				{
					target_slot = &slot;
					break;
				}
			}

			if (target_slot == nullptr)
			{
				for (progress_text_slot_t& slot : work.progress_text_slots)
				{
					progress_text_slot_state_e expected = progress_text_slot_state_e::ready;

					if (slot.state.compare_exchange_strong(expected, progress_text_slot_state_e::writing, std::memory_order_acq_rel, std::memory_order_relaxed))
					{
						target_slot = &slot;
						break;
					}
				}
			}

			if (target_slot != nullptr)
			{
				std::snprintf(target_slot->text, sizeof(target_slot->text), "%s", text);
				target_slot->sequence.store(work.next_progress_text_sequence.fetch_add(1, std::memory_order_relaxed), std::memory_order_relaxed);
				target_slot->state.store(progress_text_slot_state_e::ready, std::memory_order_release);
			}
		}
	}

	void editor_work_controller_t::drain_progress_text(work_t& work)
	{
		for (progress_text_slot_t& slot : work.progress_text_slots)
		{
			progress_text_slot_state_e expected = progress_text_slot_state_e::ready;

			if (!slot.state.compare_exchange_strong(expected, progress_text_slot_state_e::reading, std::memory_order_acquire, std::memory_order_relaxed))
				continue;

			const u64 sequence = slot.sequence.load(std::memory_order_relaxed);

			if (sequence > work.visible_progress_text_sequence)
			{
				work.visible_progress_text			= slot.text;
				work.visible_progress_text_sequence = sequence;
			}

			slot.state.store(progress_text_slot_state_e::free, std::memory_order_release);
		}
	}
}
