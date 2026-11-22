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

#ifdef SFG_PROFILE

#include "core/memory/malloc_allocator_map.hpp"

#include "core/data/mutex.hpp"
#include "core/data/atomic.hpp"
#include "core/data/hash_map.hpp"
#include "core/common/size_definitions.hpp"

namespace sfg
{
#define MEMORY_STACK_TRACE_SIZE 50

	struct memory_track_t
	{
		void*		   ptr							  = nullptr;
		size_t		   size							  = 0;
		bool		   is_vram						  = false;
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

		inline u64 get_ram_usage_bytes() const
		{
			return _ram_usage_bytes.load(std::memory_order_relaxed);
		}

		inline u64 get_vram_usage_bytes() const
		{
			return _vram_usage_bytes.load(std::memory_order_relaxed);
		}

		void on_allocation(void* ptr, size_t sz, bool is_vram = false);
		void on_free(void* ptr);

	private:
		void capture_trace(memory_track_t& track);
		void check_leaks();

	private:
		mutex_t	  _allocation_mtx;
		alloc_map _allocations;

		atomic_t<u64> _ram_usage_bytes	= 0;
		atomic_t<u64> _vram_usage_bytes = 0;
	};

#define SFG_MEMTRACE_RAM_USAGE_BYTES()	sfg::memory_tracer_t::get().get_ram_usage_bytes()
#define SFG_MEMTRACE_VRAM_USAGE_BYTES() sfg::memory_tracer_t::get().get_vram_usage_bytes()

#define SFG_MEMTRACE_ALLOC(PTR, SIZE)	   sfg::memory_tracer_t::get().on_allocation(PTR, SIZE)
#define SFG_MEMTRACE_ALLOC_VRAM(PTR, SIZE) sfg::memory_tracer_t::get().on_allocation(PTR, SIZE, true)
#define SFG_MEMTRACE_DEALLOC(PTR)		   sfg::memory_tracer_t::get().on_free(PTR)
}

#else

#define SFG_MEMTRACE_RAM_USAGE_BYTES()	0ULL
#define SFG_MEMTRACE_VRAM_USAGE_BYTES() 0ULL

#define CHECK_LEAKS()
#define SFG_MEMTRACE_ALLOC(PTR, SIZE)
#define SFG_MEMTRACE_ALLOC_VRAM(PTR, SIZE)
#define SFG_MEMTRACE_DEALLOC(PTR)
#endif
