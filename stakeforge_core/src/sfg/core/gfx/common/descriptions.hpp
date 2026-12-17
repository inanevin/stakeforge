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

#include "core/common/type_id.hpp"

#include "core/gfx/common/barrier_description.hpp"
#include "core/gfx/common/format.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/gfx/common/shader_description.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec2u.hpp"
#include "core/math/vec2u16.hpp"
#include "core/data/bitmask.hpp"
#include "core/data/vector.hpp"
#include "core/data/span.hpp"
#include "core/data/string.hpp"

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>Rasterization viewport bounds in pixels and normalized depth range.</summary>
	struct viewport_t
	{
		vec2f_t	  pos	   = vec2f_t::zero;
		vec2u16_t size	   = vec2u16_t::zero;
		f32		  minDepth = 0.0f;
		f32		  maxDepth = 1.0f;
	};

	/// <summary>Pixel-space scissor clipping rectangle.</summary>
	struct scissors_rect_t
	{
		vec2u16_t pos  = vec2u16_t::zero;
		vec2u16_t size = vec2u16_t::zero;
	};

	/// <summary>Selects the GPU command queue and command buffer family.</summary>
	enum class command_type : u8
	{
		graphics,
		transfer,
		compute,
	};

	/// <summary>Bitflags describing GPU buffer usage, memory residency, and access capabilities.</summary>
	enum resource_flags
	{
		rf_vertex_buffer   = 1 << 0,
		rf_index_buffer	   = 1 << 1,
		rf_constant_buffer = 1 << 2,
		rf_storage_buffer  = 1 << 3,
		rf_indirect_buffer = 1 << 4,
		rf_gpu_only		   = 1 << 5,
		rf_cpu_visible	   = 1 << 6,
		rf_gpu_write	   = 1 << 7,
		rf_readback		   = 1 << 8,
	};

	/// <summary>Bitflags controlling swapchain presentation mode and synchronization.</summary>
	enum swapchain_flags
	{
		sf_is_full_screen		= 1 << 0,
		sf_vsync_every_v_blank	= 1 << 1,
		sf_vsync_every_2v_blank = 1 << 2,
		sf_allow_tearing		= 1 << 3,
	};

	/// <summary>Kind of shader resource binding entry in a bind layout or bind group.</summary>
	enum binding_type_e : u8
	{
		constant,
		ubo,
		ssbo,
		uav,
		pointer,
		sampler_t,
		texture_binding,
	};

	/// <summary>Bitflags describing bind layout parameter kinds and descriptor-table options.</summary>
	enum binding_flags
	{
		bf_ubo		 = 1 << 0,
		bf_ssbo		 = 1 << 1,
		bf_uav		 = 1 << 2,
		bf_constant	 = 1 << 3,
		bf_table	 = 1 << 4,
		bf_unbounded = 1 << 5,
		bf_sampler	 = 1 << 6,
		bf_texture	 = 1 << 7,
	};

	/// <summary>Bitflags describing texture dimensionality, allowed views, transfer usage, and layout hints.</summary>
	enum texture_flags
	{
		tf_render_target			= 1 << 0,
		tf_depth_texture			= 1 << 1,
		tf_stencil_texture			= 1 << 2,
		tf_linear_tiling			= 1 << 3,
		tf_sampled					= 1 << 4,
		tf_sampled_outside_fragment = 1 << 5,
		tf_transfer_source			= 1 << 6,
		tf_transfer_dest			= 1 << 7,
		tf_cubemap					= 1 << 8,
		tf_readback					= 1 << 9,
		tf_is_2d					= 1 << 10,
		tf_is_3d					= 1 << 11,
		tf_is_1d					= 1 << 12,
		tf_shared					= 1 << 13,
		/// <summary>Allocates a typeless backing format so depth and SRV views can alias the same texture.</summary>
		tf_typeless	 = 1 << 14,
		tf_gpu_write = 1 << 15,
	};

	/// <summary>Texture filtering mode used by <see cref="sampler_desc_t"/>.</summary>
	enum class sampler_filter_e : u8
	{
		anisotropic,
		nearest,
		linear,
	};

	/// <summary>Static border color used when a sampler's <see cref="address_mode"/> is <c>border</c>.</summary>
	enum class sampler_border_e : u8
	{
		transparent,
		white,
	};

	/// <summary>Texture coordinate wrapping behavior outside the [0, 1] UV range.</summary>
	enum class address_mode : u8
	{
		repeat,
		border,
		clamp,
		mirrored_repeat,
		mirrored_clamp,
	};

	/// <summary>Parameters for creating a presentation swapchain bound to a native OS window.</summary>
	struct swapchain_desc_t
	{
		void*	  window_t	= nullptr;
		void*	  os_handle = nullptr;
		f32		  scaling	= 1.0f;
		format_e  format	= format_e::undefined;
		vec2u16_t pos		= vec2u16_t::zero;
		vec2u16_t size		= vec2u16_t::zero;
		/// <summary>Bitmask of <see cref="swapchain_flags"/>.</summary>
		bitmask_t<u8> flags = 0;
	};

	/// <summary>Parameters for resizing or reconfiguring an existing swapchain.</summary>
	struct swapchain_recreate_desc_t
	{
		vec2u16_t	 size		 = vec2u16_t::zero;
		gfx_handle_t swapchain_t = {};
		f32			 scaling	 = 1.0f;
		/// <summary>Bitmask of <see cref="swapchain_flags"/>.</summary>
		bitmask_t<u8> flags = 0;
	};

	/// <summary>Creation descriptor for a GPU buffer resource.</summary>
	struct SFG_API resource_desc_t
	{
		static constexpr size_t MAX_DEBUG_NAME = 64;

		/// <summary>Total buffer size in bytes.</summary>
		u32 size = 0;
		/// <summary>Element stride in bytes for structured storage/UAV buffers (0 for raw/constant/vertex/index buffers).</summary>
		u32 structure_size = 0;
		/// <summary>Number of elements for structured storage/UAV buffers.</summary>
		u32 structure_count = 0;
		/// <summary>Bitmask of <see cref="resource_flags"/>.</summary>
		bitmask_t<u16> flags					  = 0;
		char		   debug_name[MAX_DEBUG_NAME] = {"resource"};

		/// <summary>Copies <paramref name="name"/> into <see cref="debug_name"/>. Asserts non-null and length &lt; <see cref="MAX_DEBUG_NAME"/>.</summary>
		void set_name(const char* name);
	};

	/// <summary>Kind of GPU descriptor view to create for a texture subresource range.</summary>
	enum class view_type : u8
	{
		sampled,
		render_target,
		depth_stencil,
		gpu_write,
	};

	/// <summary>Describes a single descriptor view (SRV, RTV, DSV, or UAV) attached to a <see cref="texture_desc_t"/>.</summary>
	struct view_desc_t
	{
		view_type type			 = view_type::sampled;
		u8		  base_arr_level = 0;
		u8		  level_count	 = 1;
		u8		  base_mip_level = 0;
		u8		  mip_count		 = 1;
		u8		  is_cubemap	 = 0;
		/// <summary>Non-zero creates a read-only depth-stencil view (valid when <see cref="type"/> is <c>depth_stencil</c>).</summary>
		u8 read_only = 0;
	};

	/// <summary>Creation descriptor for a GPU texture and its attached descriptor views.</summary>
	struct SFG_API texture_desc_t
	{
		static constexpr size_t MAX_DEBUG_NAME = 256;
		static constexpr size_t MAX_VIEWS	   = TEXTURE_MAX_VIEWS;

		format_e texture_format = format_e::r8g8b8a8_srgb;
		/// <summary>Format used for DSV creation when <c>tf_depth_texture</c> is set (can differ from a typeless <see cref="texture_format"/>).</summary>
		format_e depth_stencil_format = format_e::d16_unorm;
		/// <summary>Initial <see cref="resource_state"/> bitmask the texture starts in upon creation.</summary>
		u32		  initial_states = resource_state_common;
		vec2u16_t size			 = vec2u16_t::zero;
		/// <summary>Bitmask of <see cref="texture_flags"/>.</summary>
		bitmask_t<u16> flags			= 0;
		view_desc_t	   views[MAX_VIEWS] = {{}};
		u8			   view_count		= 1;
		u8			   mip_levels		= 1;
		u8			   array_length		= 1;
		u8			   samples			= 1;
		/// <summary>Optimized clear value (RGBA for color targets; index 0 is depth and index 1 is stencil for depth-stencil targets).</summary>
		f32	 clear_values[4]			= {0.0f, 0.0f, 0.0f, 1.0f};
		char debug_name[MAX_DEBUG_NAME] = {"texture"};

		/// <summary>Copies <paramref name="name"/> into <see cref="debug_name"/>. Asserts non-null and length &lt; <see cref="MAX_DEBUG_NAME"/>.</summary>
		void set_name(const char* name);
	};

	/// <summary>Creation descriptor for a GPU texture sampler state.</summary>
	struct SFG_API sampler_desc_t
	{
		static constexpr size_t MAX_DEBUG_NAME = 64;

		char			 debug_name[MAX_DEBUG_NAME] = {"sampler"};
		u32				 anisotropy					= 0;
		f32				 min_lod					= 0.0f;
		f32				 max_lod					= 1.0f;
		f32				 lod_bias					= 0.0f;
		address_mode	 address_u					= address_mode::clamp;
		address_mode	 address_v					= address_mode::clamp;
		address_mode	 address_w					= address_mode::clamp;
		sampler_filter_e min_filter					= sampler_filter_e::anisotropic;
		sampler_filter_e mag_filter					= sampler_filter_e::anisotropic;
		sampler_filter_e mip_filter					= sampler_filter_e::linear;
		sampler_border_e border						= sampler_border_e::transparent;
		compare_op		 compare					= compare_op::less;
		bool			 use_compare				= false;

		/// <summary>Compares sampler state fields for equality (ignoring <see cref="debug_name"/>; uses approximate float comparison for LOD values).</summary>
		bool operator==(const sampler_desc_t& other) const;

		/// <summary>Copies <paramref name="name"/> into <see cref="debug_name"/>. Asserts non-null and length &lt; <see cref="MAX_DEBUG_NAME"/>.</summary>
		void set_name(const char* name);

		/// <summary>Serializes sampler state fields (excluding <see cref="debug_name"/>) to a binary stream.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Deserializes sampler state fields from a binary stream.</summary>
		void deserialize(istream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(sampler_filter_e);
	SFG_DEFINE_TYPE_ID(sampler_border_e);
	SFG_DEFINE_TYPE_ID(address_mode);
	SFG_DEFINE_TYPE_ID(sampler_desc_t);

	/// <summary>Single binding entry inside a <see cref="binding_t"/> descriptor table or root parameter list.</summary>
	struct layout_entry_t
	{
		binding_type_e type					  = binding_type_e::constant;
		u8			   count				  = 1;
		u8			   set					  = 0;
		u8			   binding_t			  = 0;
		sampler_desc_t immutable_sampler_desc = {};
	};

	/// <summary>Group of <see cref="layout_entry_t"/> descriptors sharing a shader stage visibility.</summary>
	struct binding_t
	{
		vector_t<layout_entry_t> entry_table;
		shader_stage_e			 visibility;
	};

	/// <summary>Root descriptor or constant parameter definition used when creating a bind layout.</summary>
	struct bind_layout_pointer_param_t
	{
		binding_type_e type		   = binding_type_e::ubo;
		u8			   set		   = 0;
		u8			   binding_t   = 0;
		u8			   count	   = 0;
		u8			   is_volatile = 0;
	};

	/// <summary>Binds a concrete GPU buffer, texture view, or sampler to a root pointer parameter in a bind group.</summary>
	struct bind_group_pointer_t
	{
		gfx_handle_t   resource_t	 = {};
		gfx_handle_t   texture_t	 = {};
		gfx_handle_t   sampler_t	 = {};
		u8			   view			 = 0;
		u8			   pointer_index = 0;
		binding_type_e type			 = binding_type_e::ubo;
	};

	/// <summary>Inline root constant payload entry attached to a bind group.</summary>
	struct bind_group_binding_t
	{
		u8*			   constants  = nullptr;
		u8			   root_index = 0;
		u8			   count	  = 0;
		binding_type_e type		  = binding_type_e::constant;
	};

	/// <summary>[Engine Internal] Legacy descriptor-table update payload (unused by current bindless backend).</summary>
	struct binding_update_t
	{
		u32						 binding_index	= 0;
		vector_t<binding_type_e> resource_types = {};
		vector_t<gfx_handle_t>	 resources		= {};
		vector_t<gfx_handle_t>	 textures		= {};
		vector_t<gfx_handle_t>	 samplers		= {};
		vector_t<u32>			 resource_views = {};
	};

	/// <summary>[Engine Internal] Legacy batch of <see cref="binding_update_t"/> entries (unused by current bindless backend).</summary>
	struct bind_group_update_desc_t
	{
		vector_t<binding_update_t> updates;
	};

	/// <summary>Creation descriptor for a GPU command queue.</summary>
	struct queue_desc_t
	{
		command_type type			= command_type::graphics;
		char		 debug_name[16] = {"Debug Name"};
	};

	/// <summary>Creation descriptor for a GPU command buffer.</summary>
	struct command_buffer_desc_t
	{
		command_type type			= command_type::graphics;
		char		 debug_name[32] = {"CmdBuffer"};
		/// <summary>When true, allocates timestamp queries so GPU pass durations can be profiled on this command buffer.</summary>
		bool record_timings = false;
	};

	/// <summary>Type of per-command argument encoded inside an indirect command buffer.</summary>
	enum class indirect_argument_type_e : u8
	{
		draw,
		draw_indexed,
		dispatch,
		constant,
	};

	/// <summary>Single argument slot inside an <see cref="indirect_signature_desc_t"/>.</summary>
	struct indirect_argument_desc_t
	{
		indirect_argument_type_e type				  = indirect_argument_type_e::draw_indexed;
		u8						 root_parameter_index = 0;
		u16						 dest_offset_in_32bit = 0;
		u16						 num_32bit_values	  = 0;
	};

	/// <summary>Creation descriptor for an indirect command signature used with <see cref="command_execute_indirect_t"/>.</summary>
	struct SFG_API indirect_signature_desc_t
	{
		static constexpr size_t MAX_DEBUG_NAME = 64;
		static constexpr u8		MAX_ARGUMENTS  = 4;

		/// <summary>Required when any argument has type <c>constant</c>; may be null for draw/dispatch-only signatures.</summary>
		gfx_handle_t			 bind_layout			  = {};
		indirect_argument_desc_t arguments[MAX_ARGUMENTS] = {};
		/// <summary>Byte stride of one command entry in the indirect argument buffer.</summary>
		u32	 byte_stride				= 0;
		u8	 argument_count				= 0;
		char debug_name[MAX_DEBUG_NAME] = {"indirect_signature"};

		/// <summary>Copies <paramref name="name"/> into <see cref="debug_name"/>. Asserts non-null and length &lt; <see cref="MAX_DEBUG_NAME"/>.</summary>
		void set_name(const char* name);
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="sampler_filter_e"/>.</summary>
	struct sampler_filter_reflection_t
	{
		sampler_filter_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="sampler_border_e"/>.</summary>
	struct sampler_border_reflection_t
	{
		sampler_border_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="address_mode"/>.</summary>
	struct address_mode_reflection_t
	{
		address_mode_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="sampler_desc_t"/>.</summary>
	struct sampler_desc_reflection_t
	{
		sampler_desc_reflection_t();
	};

}
