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

#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/common/barrier_description.hpp"
#include "core/common/size_definitions.hpp"
#include "core/math/vec4f.hpp"
#include "core/data/bitmask.hpp"

namespace sfg
{
	struct texture_buffer_t;

	/// <summary>[Engine Internal] Legacy render pass load/store flag bits (unused by current command API).</summary>
	enum render_pass_op_flags
	{
		rpa_load_op_clear	   = 1 << 0,
		rpa_load_op_load	   = 1 << 1,
		rpa_load_op_dont_care  = 1 << 2,
		rpa_store_op_clear	   = 1 << 3,
		rpa_store_op_load	   = 1 << 4,
		rpa_store_op_dont_care = 1 << 5,
	};

	/// <summary>[Engine Internal] Legacy render pass attachment flags (unused by current command API).</summary>
	enum render_pass_att_flags
	{
		rpt_is_swapchain = 1 << 0,
		rpt_use_depth	 = 1 << 1,
		rpt_use_stencil	 = 1 << 2,
	};

	/// <summary>[Engine Internal] Legacy transfer resource state flags (unused by current command API).</summary>
	enum resource_state_flags
	{
		rsf_transfer_read  = 1 << 0,
		rsf_transfer_write = 1 << 1,
	};

	/// <summary>[Engine Internal] Legacy texture state flags (unused by current command API).</summary>
	enum texture_state_flags
	{
		tsf_color_att	  = 1 << 0,
		tsf_depth_att	  = 1 << 1,
		tsf_shader_read	  = 1 << 2,
		tsf_depth_read	  = 1 << 3,
		tsf_stencil_read  = 1 << 4,
		tsf_present		  = 1 << 5,
		tsf_transfer_src  = 1 << 6,
		tsf_transfer_dest = 1 << 7,
	};

	/// <summary>[Engine Internal] Legacy render pass resolve mode flags (unused by current command API).</summary>
	enum render_pass_resolve_flags
	{
		rpa_resolve_mode_min = 1 << 0,
		rpa_resolve_mode_avg = 1 << 1,
	};

	/// <summary>Describes a texture render-target attachment bound when beginning a render pass.</summary>
	struct render_pass_color_attachment_t
	{
		vec4f_t		 clear_color = vec4f_t(0, 0, 0, 1);
		gfx_handle_t texture	 = {};
		load_op		 load_op	 = load_op::clear;
		store_op	 store_op	 = store_op::store;
		/// <summary>Index into the texture's created views array selecting the RTV to bind.</summary>
		u8 view_index = 0;
	};

	/// <summary>Describes a swapchain back-buffer attachment bound when beginning a swapchain render pass.</summary>
	struct render_pass_swapchain_attachment_t
	{
		vec4f_t		 clear_color = vec4f_t(0, 0, 0, 1);
		gfx_handle_t swapchain	 = {};
		load_op		 load_op	 = load_op::clear;
		store_op	 store_op	 = store_op::store;
		u8			 view_index	 = 0;
	};

	/// <summary>Describes a depth-stencil attachment bound when beginning a render pass.</summary>
	struct render_pass_depth_stencil_attachment_t
	{
		gfx_handle_t texture		  = {};
		u8			 clear_stencil	  = 0;
		f32			 clear_depth	  = 1.0f;
		load_op		 depth_load_op	  = load_op::clear;
		load_op		 stencil_load_op  = load_op::none;
		store_op	 depth_store_op	  = store_op::dont_care;
		store_op	 stencil_store_op = store_op::none;
		/// <summary>Index into the texture's created views array selecting the DSV to bind.</summary>
		u8 view_index = 0;
	};

	/// <summary>Command parameters for starting a color-only render pass backed by texture attachments.</summary>
	struct command_begin_render_pass_t
	{
		static constexpr u8 TID = 0;

		const render_pass_color_attachment_t* color_attachments		 = {};
		u8									  color_attachment_count = 0;
	};

	/// <summary>Command parameters for ending the currently active render pass.</summary>
	struct command_end_render_pass_t
	{
		static constexpr u8 TID = 1;
	};

	/// <summary>Command parameters for setting the active rasterization viewport in pixels and normalized depth range.</summary>
	struct command_set_viewport_t
	{
		static constexpr u8 TID = 2;

		f32 x		  = 0.0f;
		f32 y		  = 0.0f;
		f32 min_depth = 0.0f;
		/// <summary>Maximum normalized depth bound; note that this defaults to 0.0f and must be set explicitly (typically 1.0f).</summary>
		f32 max_depth = 0.0f;
		u16 width	  = 0;
		u16 height	  = 0;
	};

	/// <summary>Command parameters for setting the active pixel scissor rectangle.</summary>
	struct command_set_scissors_t
	{
		static constexpr u8 TID = 3;

		u16 x	   = 0;
		u16 y	   = 0;
		u16 width  = 0;
		u16 height = 0;
	};

	/// <summary>Command parameters for binding a graphics shader pipeline state object.</summary>
	struct command_bind_pipeline_t
	{
		static constexpr u8 TID = 4;

		gfx_handle_t pipeline = {};
	};

	/// <summary>Command parameters for recording a non-indexed instanced draw call.</summary>
	struct command_draw_instanced_t
	{
		static constexpr u8 TID = 5;

		u32 vertex_count_per_instance = 0;
		u32 instance_count			  = 0;
		u32 start_vertex_location	  = 0;
		u32 start_instance_location	  = 0;
	};

	/// <summary>Command parameters for recording an indexed instanced draw call.</summary>
	struct command_draw_indexed_instanced_t
	{
		static constexpr u8 TID = 6;

		u32 index_count_per_instance = 0;
		u32 instance_count			 = 0;
		u32 start_index_location	 = 0;
		u32 base_vertex_location	 = 0;
		u32 start_instance_location	 = 0;
	};

	/// <summary>Command parameters for executing GPU-driven indirect draw or dispatch commands.</summary>
	struct command_execute_indirect_t
	{
		static constexpr u8 TID = 7;

		gfx_handle_t indirect_signature = {};
		gfx_handle_t indirect_buffer	= {};
		/// <summary>Optional GPU buffer containing the actual command count; leave null to execute <see cref="max_command_count"/> commands.</summary>
		gfx_handle_t count_buffer			= {};
		u64			 indirect_buffer_offset = 0;
		u64			 count_buffer_offset	= 0;
		u32			 max_command_count		= 0;
	};

	/// <summary>Command parameters for copying the full contents of one GPU buffer or resource to another.</summary>
	struct command_copy_resource_t
	{
		static constexpr u8 TID = 9;

		gfx_handle_t source		 = {};
		gfx_handle_t destination = {};
	};

	/// <summary>Command parameters for copying a texture subresource into a readback or staging buffer.</summary>
	struct command_copy_texture_to_buffer_t
	{
		static constexpr u8 TID = 10;

		gfx_handle_t dest_buffer = {};
		gfx_handle_t src_texture = {};
		u32			 src_layer	 = 0;
		u32			 src_mip	 = 0;
		vec2u_t		 size		 = vec2u_t::zero;
		/// <summary>Bytes per pixel of the source texture format.</summary>
		u8 bpp = 0;
	};

	/// <summary>Command parameters for uploading one or more mip levels from CPU pixel buffers through a staging buffer into a texture.</summary>
	struct command_copy_buffer_to_texture_t
	{
		static constexpr u8 TID = 11;

		/// <summary>Array of <see cref="mip_levels"/> CPU mip descriptors to copy into <see cref="intermediate_buffer"/> and upload.</summary>
		texture_buffer_t* textures			  = nullptr;
		gfx_handle_t	  destination_texture = {};
		gfx_handle_t	  intermediate_buffer = {};
		u8				  mip_levels		  = 0;
		u8				  destination_slice	  = 0;
	};

	/// <summary>Command parameters for copying a 2D rectangular region from a staging buffer into a destination texture mip.</summary>
	struct command_copy_buffer_region_to_texture_t
	{
		static constexpr u8 TID = 27;

		gfx_handle_t src_buffer	 = {};
		gfx_handle_t dst_texture = {};
		/// <summary>Byte offset within <see cref="src_buffer"/> where the source region starts.</summary>
		u64 src_offset = 0;
		/// <summary>Row pitch in bytes within <see cref="src_buffer"/> (must satisfy backend texture copy row alignment).</summary>
		u32 src_row_pitch = 0;
		u16 dst_x		  = 0;
		u16 dst_y		  = 0;
		u16 width		  = 0;
		u16 height		  = 0;
		u8	dst_mip		  = 0;
		/// <summary>Bytes per pixel of the destination texture format.</summary>
		u8 bpp = 0;
	};

	/// <summary>Command parameters for copying a specific mip level and array layer between two textures.</summary>
	struct command_copy_texture_to_texture_t
	{
		static constexpr u8 TID = 12;

		gfx_handle_t source					= {};
		gfx_handle_t destination			= {};
		u8			 source_layer			= 0;
		u8			 destination_layer		= 0;
		u8			 source_mip				= 0;
		u8			 source_total_mips		= 0;
		u8			 destination_mip		= 0;
		u8			 destination_total_mips = 0;
	};

	/// <summary>Command parameters for binding a vertex buffer to an input assembler slot.</summary>
	struct command_bind_vertex_buffers_t
	{
		static constexpr u8 TID = 13;

		gfx_handle_t buffer = {};
		u8			 slot	= 0;
		/// <summary>Byte stride of a single vertex element.</summary>
		u16 vertex_size = 0;
		/// <summary>Byte offset from the start of <see cref="buffer"/>.</summary>
		u64 offset = 0;
	};

	/// <summary>Command parameters for binding an index buffer to the input assembler.</summary>
	struct command_bind_index_buffers_t
	{
		static constexpr u8 TID = 14;

		gfx_handle_t buffer = {};
		/// <summary>Byte offset from the start of <see cref="buffer"/>.</summary>
		u64 offset = 0;
		/// <summary>Size of a single index in bytes (2 for 16-bit, 4 for 32-bit).</summary>
		u8 index_size = 0;
	};

	/// <summary>Command parameters for binding a resource bind group to the active pipeline.</summary>
	struct command_bind_group_t
	{
		static constexpr u8 TID = 15;

		gfx_handle_t group = {};
	};

	/// <summary>Command parameters for pushing inline 32-bit root constants to the active graphics or compute layout.</summary>
	struct command_bind_constants_t
	{
		static constexpr u8 TID = 16;

		/// <summary>Pointer to <see cref="count"/> contiguous 32-bit constant values.</summary>
		const void* data = nullptr;
		/// <summary>Destination offset in 32-bit values within the root constant parameter.</summary>
		u16 offset = 0;
		/// <summary>Number of 32-bit values to push.</summary>
		u8 count = 0;
		/// <summary>Root parameter index defined by the currently bound bind layout.</summary>
		u8 param_index = 0;
	};

	/// <summary>Command parameters for dispatching a compute shader thread-group grid.</summary>
	struct command_dispatch_t
	{
		static constexpr u8 TID = 17;

		u32 group_size_x = 0;
		u32 group_size_y = 0;
		u32 group_size_z = 0;
	};

	/// <summary>Command parameters for submitting a batch of resource state transition or UAV barriers.</summary>
	struct command_barrier_t
	{
		static constexpr u8 TID = 18;

		const barrier_t* barriers	   = nullptr;
		u16				 barrier_count = 0;
	};

	/// <summary>Command parameters for starting a render pass with texture color attachments and a depth-stencil attachment.</summary>
	struct command_begin_render_pass_depth_t
	{
		static constexpr u8 TID = 19;

		const render_pass_color_attachment_t*  color_attachments		= {};
		render_pass_depth_stencil_attachment_t depth_stencil_attachment = {};
		u8									   color_attachment_count	= 0;
	};

	/// <summary>Command parameters for starting a color-only render pass targeting swapchain back buffers.</summary>
	struct command_begin_render_pass_swapchain_t
	{
		static constexpr u8 TID = 20;

		render_pass_swapchain_attachment_t* color_attachments	   = {};
		u8									color_attachment_count = 0;
	};

	/// <summary>Command parameters for starting a render pass targeting swapchain back buffers with a depth-stencil attachment.</summary>
	struct command_begin_render_pass_swapchain_depth_t
	{
		static constexpr u8 TID = 21;

		render_pass_swapchain_attachment_t*	   color_attachments		= {};
		render_pass_depth_stencil_attachment_t depth_stencil_attachment = {};
		u8									   color_attachment_count	= 0;
	};

	/// <summary>Command parameters for binding a compute pipeline state object.</summary>
	struct command_bind_pipeline_compute_t
	{
		static constexpr u8 TID = 22;

		gfx_handle_t pipeline = {};
	};

	/// <summary>Command parameters for binding a graphics root signature / bind layout.</summary>
	struct command_bind_layout_t
	{
		static constexpr u8 TID = 23;

		gfx_handle_t layout = {};
	};

	/// <summary>Command parameters for binding a compute root signature / bind layout.</summary>
	struct command_bind_layout_compute_t
	{
		static constexpr u8 TID = 24;

		gfx_handle_t layout = {};
	};

	/// <summary>Command parameters for copying a byte subrange from one GPU buffer to another.</summary>
	struct command_copy_resource_region_t
	{
		static constexpr u8 TID = 25;

		gfx_handle_t source		 = {};
		gfx_handle_t destination = {};
		size_t		 dst_offset	 = 0;
		size_t		 src_offset	 = 0;
		size_t		 size		 = 0;
	};

	/// <summary>Command parameters for starting a depth-stencil-only render pass without color attachments.</summary>
	struct command_begin_render_pass_depth_only_t
	{
		static constexpr u8 TID = 26;

		render_pass_depth_stencil_attachment_t depth_stencil_attachment = {};
	};

}
