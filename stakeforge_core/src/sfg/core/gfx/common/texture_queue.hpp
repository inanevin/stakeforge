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
#include "core/data/span.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/gfx/common/semaphore_data.hpp"
#include "core/gfx/common/texture_buffer.hpp"

namespace sfg
{
	/// <summary>Specifies how <see cref="texture_queue_t"/> releases CPU pixel buffers queued via <see cref="texture_upload_desc_t"/> once flushed or uninitialized.</summary>
	enum class texture_data_ownership_e : u8
	{
		none,
		/// <summary>Release each mip's <c>pixels</c> pointer via <c>SFG_FREE</c>.</summary>
		c_free,
		/// <summary>Release each mip's <c>pixels</c> pointer via <c>delete[]</c>.</summary>
		delete_array,
	};

	/// <summary>Describes a full-texture (or array-slice) mip chain upload queued into <see cref="texture_queue_t"/>.</summary>
	struct texture_upload_desc_t
	{
		gfx_handle_t				   texture = {};
		gfx_handle_t				   staging = {};
		span_t<const texture_buffer_t> mips	   = {};
		/// <summary>Post-upload <see cref="resource_state"/> bitmask to transition <see cref="texture"/> into during <see cref="texture_queue_t::transit"/>; 0 skips the post-upload barrier.</summary>
		u32						 target_states	   = 0;
		u8						 destination_slice = 0;
		texture_data_ownership_e ownership		   = texture_data_ownership_e::none;
	};

	/// <summary>Describes a partial 2D rectangular region upload from a pre-populated staging buffer into a destination texture.</summary>
	struct texture_region_upload_desc_t
	{
		/// <summary>Unused field; region uploads read from <see cref="src_buffer"/>.</summary>
		gfx_handle_t src_texture   = {};
		gfx_handle_t dst_texture   = {};
		gfx_handle_t src_buffer	   = {};
		u64			 src_offset	   = 0;
		u32			 src_row_pitch = 0;
		u16			 dst_x		   = 0;
		u16			 dst_y		   = 0;
		u16			 width		   = 0;
		u16			 height		   = 0;
		u8			 bpp		   = 0;
		u8			 dst_mip	   = 0;
		/// <summary>Post-upload <see cref="resource_state"/> bitmask to transition <see cref="dst_texture"/> into; 0 skips the post-upload barrier.</summary>
		u32 target_states = 0;
	};

	/// <summary>Queues, command buffers, and timeline semaphore used by <see cref="texture_queue_t::submit"/> to orchestrate prepare/transfer/transit passes.</summary>
	struct texture_queue_submit_desc_t
	{
		gfx_handle_t queue_gfx		= {};
		gfx_handle_t queue_transfer = {};
		gfx_handle_t cmd_prepare	= {};
		gfx_handle_t cmd_transfer	= {};
		gfx_handle_t cmd_transit	= {};
		/// <summary>Non-null timeline semaphore incremented and signaled/waited between the graphics and transfer queues.</summary>
		semaphore_data_t* semaphore = nullptr;
	};

	/// <summary>
	/// Batches CPU-to-GPU texture uploads and partial region copies across graphics and transfer queues.
	/// Callers must invoke <see cref="uninit"/> before destruction if owned CPU pixel buffers may still be queued.
	/// </summary>
	class SFG_API texture_queue_t
	{
	public:
		static constexpr u32 MAX_MIPS = 16;

		texture_queue_t()								   = default;
		texture_queue_t(const texture_queue_t&)			   = delete;
		texture_queue_t& operator=(const texture_queue_t&) = delete;
		~texture_queue_t();

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Reserves internal queue storage for up to <paramref name="reserve_count"/> pending uploads, regions, and transitions.</summary>
		void init(u32 reserve_count = 32);

		/// <summary>Releases any queued CPU pixel buffers according to their ownership mode and clears all pending queues.</summary>
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Enqueues a mip-chain upload. Asserts non-null handles and <c>1 &lt;= desc.mips.size &lt;= MAX_MIPS</c>.
		/// </summary>
		void add(const texture_upload_desc_t& desc);

		/// <summary>
		/// Enqueues a rectangular region copy from a staging buffer into a texture mip.
		/// Asserts non-null handles and non-zero <c>width</c>, <c>height</c>, and <c>bpp</c>.
		/// </summary>
		void add_region(const texture_region_upload_desc_t& desc);

		/// <summary>
		/// Records pre-upload barriers on the graphics command buffer <paramref name="cmd"/> to bring queued destination textures into <c>resource_state_common</c>.
		/// </summary>
		/// <returns>True if at least one barrier was recorded.</returns>
		bool prepare(gfx_handle_t cmd);

		/// <summary>
		/// Records copy commands on the transfer command buffer <paramref name="cmd"/>, moves targets with non-zero <c>target_states</c> to the transit list, releases owned CPU buffers, and clears pending uploads.
		/// All destination textures must currently be in <c>resource_state_common</c> (call <see cref="prepare"/> first).
		/// </summary>
		/// <returns>True if any upload or region copy was emitted.</returns>
		bool flush(gfx_handle_t cmd);

		/// <summary>Records post-upload transition barriers on the graphics command buffer <paramref name="cmd"/> and clears the pending transit list.</summary>
		void transit(gfx_handle_t cmd);

		/// <summary>
		/// Convenience helper that resets, records, synchronizes via <c>desc.semaphore</c>, and submits the <see cref="prepare"/>, <see cref="flush"/>, and <see cref="transit"/> command buffers across the graphics and transfer queues.
		/// </summary>
		/// <returns>True if any command buffer was submitted; false when no uploads were queued.</returns>
		bool submit(const texture_queue_submit_desc_t& desc);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns true if there are queued full-texture or region uploads awaiting <see cref="flush"/>.</summary>
		bool has_uploads() const;

		/// <summary>Returns true if there are completed uploads awaiting post-upload state transitions via <see cref="transit"/>.</summary>
		bool has_transits() const;

	private:
		struct entry_t
		{
			gfx_handle_t								 texture		   = {};
			gfx_handle_t								 staging		   = {};
			inplace_vector_t<texture_buffer_t, MAX_MIPS> mips			   = {};
			u32											 target_states	   = 0;
			u8											 destination_slice = 0;
			texture_data_ownership_e					 ownership		   = texture_data_ownership_e::none;
		};

		struct region_entry_t
		{
			gfx_handle_t dst_texture   = {};
			gfx_handle_t src_buffer	   = {};
			u64			 src_offset	   = 0;
			u32			 src_row_pitch = 0;
			u16			 dst_x		   = 0;
			u16			 dst_y		   = 0;
			u16			 width		   = 0;
			u16			 height		   = 0;
			u8			 bpp		   = 0;
			u8			 dst_mip	   = 0;
			u32			 target_states = 0;
		};

		struct transit_entry_t
		{
			gfx_handle_t texture	   = {};
			u32			 target_states = 0;
		};

		static void release_entry(entry_t& entry);

	private:
		vector_t<entry_t>		  _uploads	= {};
		vector_t<region_entry_t>  _regions	= {};
		vector_t<transit_entry_t> _transits = {};
	};
}
