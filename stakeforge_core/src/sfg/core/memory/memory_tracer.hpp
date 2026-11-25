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

#include "core/common/sfg_exports.hpp"

#ifdef SFG_DEBUG
#define SFG_USE_MEMORY_TRACER 1
#endif

#ifdef SFG_USE_MEMORY_TRACER

#include "core/memory/malloc_allocator_map.hpp"

#include "core/data/mutex.hpp"
#include "core/data/hash_map.hpp"
#include "core/common/size_definitions.hpp"

namespace sfg
{
#define MEMORY_STACK_TRACE_SIZE 50

	struct memory_track_t
	{
		void*		   ptr							  = nullptr;
		size_t		   size							  = 0;
		unsigned short stack_size					  = 0;
		void*		   stack[MEMORY_STACK_TRACE_SIZE] = {};
	};

	typedef phmap::flat_hash_map<void*, memory_track_t, phmap::priv::hash_default_hash<void*>, phmap::priv::hash_default_eq<void*>, malloc_allocator_map_t<void*>> alloc_map;

	class SFG_API memory_tracer_t final
	{
		memory_tracer_t() = default;
		~memory_tracer_t();
		memory_tracer_t(const memory_tracer_t& other)			 = delete;
		memory_tracer_t& operator=(const memory_tracer_t& other) = delete;

	public:
		static memory_tracer_t& get()
		{
			static memory_tracer_t instance = {};

			return instance;
		}

		void on_allocation(void* ptr, size_t sz);
		void on_free(void* ptr);

	private:
		void capture_trace(memory_track_t& track);
		void check_leaks();

	private:
		mutex_t	  _allocation_mtx;
		alloc_map _allocations;
	};

#define SFG_MEMTRACE_ALLOC(PTR, SIZE) sfg::memory_tracer_t::get().on_allocation(PTR, SIZE)
#define SFG_MEMTRACE_DEALLOC(PTR)	  sfg::memory_tracer_t::get().on_free(PTR)
}

#else

#define SFG_MEMTRACE_ALLOC(PTR, SIZE)
#define SFG_MEMTRACE_DEALLOC(PTR)
#endif
