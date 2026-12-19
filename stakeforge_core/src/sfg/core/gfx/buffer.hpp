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

#include "core/common/size_definitions.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/data/bitmask.hpp"

namespace sfg
{
	struct resource_desc_t;

	/// <summary>
	/// Single persistently mapped CPU-visible GPU buffer with a bindless descriptor index.
	/// Caller must invoke <see cref="destroy"/> before discarding an initialized buffer.
	/// </summary>
	class SFG_API buffer_gpu_t
	{
	public:
		/// <summary>Creates the GPU resource, maps it for CPU writes, and caches its bindless index. Asserts <c>rf_cpu_visible</c> is set in <paramref name="desc"/>.</summary>
		void create(const resource_desc_t& desc);

		/// <summary>Destroys the underlying GPU resource and resets handles. Asserts the buffer was created.</summary>
		void destroy();

		/// <summary>Copies <paramref name="size"/> bytes from <paramref name="data"/> into the mapped buffer at byte offset <paramref name="padding"/>.</summary>
		void buffer_data(size_t padding, const void* data, size_t size);

		/// <summary>Returns the underlying GPU buffer handle.</summary>
		inline gfx_handle_t get_gpu() const
		{
			return _hw;
		}

		/// <summary>Returns the bindless descriptor heap index for shader access.</summary>
		inline gpu_index_t get_index() const
		{
			return _index;
		}

	private:
		u8*			_mapped = nullptr;
		gpu_index_t _index	= NULL_GPU_INDEX;

#ifdef SFG_DEBUG
		u32 _total_size = 0;
#endif

		gfx_handle_t _hw = {};
	};

	/// <summary>
	/// Paired CPU-visible staging buffer and device-local GPU buffer without bindless descriptor tracking (typical for vertex/index buffers).
	/// Caller must invoke <see cref="destroy"/> before discarding an initialized buffer.
	/// </summary>
	class SFG_API buffer_cpu_gpu_t
	{
	public:
		/// <summary>Creates the staging and device-local buffers and persistently maps the staging buffer. Asserts <c>desc_cpu.size == desc_gpu.size</c>.</summary>
		void create(const resource_desc_t& desc_cpu, const resource_desc_t& desc_gpu);

		/// <summary>Destroys both staging and device-local GPU buffers. Asserts both handles are valid.</summary>
		void destroy();

		/// <summary>Copies <paramref name="size"/> bytes from <paramref name="data"/> into the mapped staging buffer at byte offset <paramref name="padding"/>.</summary>
		void buffer_data(size_t padding, const void* data, size_t size);

		/// <summary>Records a full-buffer copy command from the staging buffer to the device-local GPU buffer on <paramref name="cmd_buffer"/>.</summary>
		void copy(gfx_handle_t cmd_buffer);

		/// <summary>Records a subrange copy of <paramref name="size"/> bytes at byte offset <paramref name="padding"/> from staging to GPU on <paramref name="cmd_buffer"/>.</summary>
		void copy_region(gfx_handle_t cmd_buffer, size_t padding, size_t size);

		/// <summary>Returns the CPU-visible staging buffer handle.</summary>
		inline gfx_handle_t get_staging() const
		{
			return _hw_staging;
		}

		/// <summary>Returns the device-local GPU buffer handle.</summary>
		inline gfx_handle_t get_gpu() const
		{
			return _hw_gpu;
		}

		/// <summary>Returns the persistently mapped CPU write pointer for the staging buffer.</summary>
		inline u8* get_mapped() const
		{
			return _mapped;
		}

	private:
		u8* _mapped = nullptr;

#ifdef SFG_DEBUG
		u32 _total_size = 0;
#endif
		gfx_handle_t _hw_staging = {};
		gfx_handle_t _hw_gpu	 = {};
	};

	/// <summary>
	/// Paired CPU-visible staging buffer and device-local GPU buffer with cached bindless SRV/CBV (and optional secondary UAV) descriptor indices.
	/// Caller must invoke <see cref="destroy"/> before discarding an initialized buffer.
	/// </summary>
	class SFG_API buffer_t
	{
	public:
		/// <summary>
		/// Creates the staging and device-local buffers, persistently maps the staging buffer, and caches primary (and secondary UAV when <c>rf_storage_buffer | rf_gpu_write</c> are both set) bindless indices.
		/// Asserts <c>staging.size == hw.size</c>.
		/// </summary>
		void create(const resource_desc_t& staging, const resource_desc_t& hw);

		/// <summary>Destroys both staging and device-local GPU buffers and resets cached indices. Asserts both handles are valid.</summary>
		void destroy();

		/// <summary>Copies <paramref name="size"/> bytes from <paramref name="data"/> into the mapped staging buffer at byte offset <paramref name="padding"/>.</summary>
		void buffer_data(size_t padding, const void* data, size_t size);

		/// <summary>Records a full-buffer copy command from the staging buffer to the device-local GPU buffer on <paramref name="cmd_buffer"/>.</summary>
		void copy(gfx_handle_t cmd_buffer);

		/// <summary>Records a non-empty subrange copy of <paramref name="size"/> bytes at byte offset <paramref name="padding"/> from staging to GPU on <paramref name="cmd_buffer"/>. Asserts <c>size != 0</c>.</summary>
		void copy_region(gfx_handle_t cmd_buffer, size_t padding, size_t size);

		/// <summary>Returns the CPU-visible staging buffer handle.</summary>
		inline gfx_handle_t get_staging() const
		{
			return _hw_staging;
		}

		/// <summary>Returns the device-local GPU buffer handle.</summary>
		inline gfx_handle_t get_gpu() const
		{
			return _hw_gpu;
		}

		/// <summary>Returns the primary bindless descriptor index (SRV or CBV) for the GPU buffer.</summary>
		inline gpu_index_t get_index() const
		{
			return _index;
		}

		/// <summary>Returns the secondary bindless UAV descriptor index when created with <c>rf_storage_buffer | rf_gpu_write</c>, or <c>NULL_GPU_INDEX</c> otherwise.</summary>
		inline gpu_index_t get_index_secondary() const
		{
			return _index_secondary;
		}

		/// <summary>Returns the persistently mapped CPU write pointer for the staging buffer.</summary>
		inline u8* get_mapped() const
		{
			return _mapped;
		}

	private:
		u8* _mapped = nullptr;

#ifdef SFG_DEBUG
		u32 _total_size = 0;
#endif

		gpu_index_t _index			 = NULL_GPU_INDEX;
		gpu_index_t _index_secondary = NULL_GPU_INDEX;

		gfx_handle_t _hw_staging = {};
		gfx_handle_t _hw_gpu	 = {};
	};

}
