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

#include "core/data/vector.hpp"
#include "core/gfx/common/descriptor_handle.hpp"

struct ID3D12DescriptorHeap;
struct ID3D12Device;

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Linear + free-list allocator over a single <c>ID3D12DescriptorHeap</c> owned by <see cref="dx12_backend_t"/>.
	/// </summary>
	class SFG_API dx12_heap_t final
	{
	private:
		struct block_t
		{
			u32 start = 0;
			u32 count = 0;
		};

	public:
		dx12_heap_t()							   = default;
		~dx12_heap_t()							   = default;
		dx12_heap_t(const dx12_heap_t&)			   = delete;
		dx12_heap_t& operator=(const dx12_heap_t&) = delete;

		/// <summary>[Engine Internal] Creates the underlying <c>ID3D12DescriptorHeap</c> with <paramref name="num_descriptors"/> slots.</summary>
		void init(ID3D12Device* device, u32 heap_type, u32 num_descriptors, u32 descriptor_size, u32 free_block_initial_capacity, bool shader_access);

		/// <summary>[Engine Internal] Releases the underlying <c>ID3D12DescriptorHeap</c> and updates VRAM metrics.</summary>
		void uninit();

		/// <summary>[Engine Internal] Resets the linear bump cursor to index 0 (does not clear the free-block list).</summary>
		void reset();

		/// <summary>[Engine Internal] Resets the linear bump cursor to <paramref name="newStart"/>.</summary>
		void reset(u32 newStart);

		/// <summary>[Engine Internal] Returns a previously allocated descriptor range <paramref name="handle"/> to the free-block list.</summary>
		void remove_handle(const descriptor_handle_t& handle);

		/// <summary>[Engine Internal] Allocates a contiguous block of <paramref name="count"/> descriptors from the free list or bump cursor.</summary>
		descriptor_handle_t get_heap_handle_block(u32 count);

		/// <summary>[Engine Internal] Computes CPU/GPU addresses at descriptor index <paramref name="count"/> without allocating.</summary>
		descriptor_handle_t get_offsetted_handle(u32 count);

		/// <summary>[Engine Internal] Returns the native <c>ID3D12DescriptorHeap</c> pointer.</summary>
		inline ID3D12DescriptorHeap* get_heap()
		{
			return _heap;
		}

		/// <summary>[Engine Internal] Returns the <c>D3D12_DESCRIPTOR_HEAP_TYPE</c> cast to <c>u32</c>.</summary>
		inline u32 get_type() const
		{
			return _type;
		}

		/// <summary>[Engine Internal] Returns the base CPU descriptor address of the heap.</summary>
		inline u64 get_cpu_start() const
		{
			return _cpu_start;
		}

		/// <summary>[Engine Internal] Returns the base GPU descriptor address of the heap (0 if not shader-visible).</summary>
		inline u64 get_gpu_start() const
		{
			return _gpu_start;
		}

		/// <summary>[Engine Internal] Returns the total descriptor capacity of the heap.</summary>
		inline u32 get_max_descriptors() const
		{
			return _max_descriptors;
		}

		/// <summary>[Engine Internal] Returns the byte increment between adjacent descriptors in this heap.</summary>
		inline u32 get_descriptor_size() const
		{
			return _descriptor_size;
		}

		/// <summary>[Engine Internal] Returns the current linear allocation cursor index.</summary>
		inline u32 get_current_index()
		{
			return _current_index;
		};

	private:
		ID3D12DescriptorHeap* _heap		 = nullptr;
		u32					  _type		 = 0;
		u64					  _cpu_start = {};
		u64					  _gpu_start = {};
		vector_t<block_t>	  _available_blocks;
		u32					  _max_descriptors = 0;
		u32					  _descriptor_size = 0;
		u32					  _current_index   = 0;
		bool				  _shader_access   = false;
	};
}
