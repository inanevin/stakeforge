// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/atomic.hpp"

#include <functional>
#include <thread>

namespace sfg
{
	/// <summary>[Engine Internal] Stores hashed thread IDs identifying the active main and render threads (0 when unassigned).</summary>
	struct engine_thread_ids_t
	{
		atomic_t<u64> main_thread_id   = 0;
		atomic_t<u64> render_thread_id = 0;
	};

	/// <summary>[Engine Internal] Global thread ID registry populated by engine/editor bootstrap and render thread startup.</summary>
	extern SFG_API engine_thread_ids_t g_engine_thread_ids;

	/// <summary>[Engine Internal] RAII scope that temporarily grants the current thread render-access privileges for assertions when the render thread is paused/synchronized.</summary>
	class SFG_API render_access_scope_t final
	{
	public:
		render_access_scope_t();
		~render_access_scope_t();
		render_access_scope_t(const render_access_scope_t&)			   = delete;
		render_access_scope_t& operator=(const render_access_scope_t&) = delete;
	};

	/// <summary>[Engine Internal] RAII scope that temporarily marks the current thread as satisfying <see cref="is_main_thread"/> checks (e.g., during synchronized handoffs or tests).</summary>
	class SFG_API main_thread_scope_t final
	{
	public:
		main_thread_scope_t();
		~main_thread_scope_t();
		main_thread_scope_t(const main_thread_scope_t&)			   = delete;
		main_thread_scope_t& operator=(const main_thread_scope_t&) = delete;
	};

	/// <summary>Returns true if the calling thread is the registered main thread or inside an active <see cref="main_thread_scope_t"/>.</summary>
	SFG_API bool is_main_thread();

	/// <summary>Returns true if the calling thread is the registered render thread.</summary>
	SFG_API bool is_render_thread();

	/// <summary>Returns true if the calling thread may safely read render-thread state (render thread is not running, calling thread is the render thread, or inside a <see cref="render_access_scope_t"/>).</summary>
	SFG_API bool is_render_access_thread();
}

#define SFG_THIS_THREAD_ID()	static_cast<u64>(std::hash<std::thread::id>{}(std::this_thread::get_id()))
#define SFG_IS_RENDER_RUNNING() (sfg::g_engine_thread_ids.render_thread_id.load() != 0)
#define SFG_IS_MAIN_THREAD()	(sfg::is_main_thread())
#define SFG_IS_RENDER_THREAD()	(sfg::is_render_thread())
