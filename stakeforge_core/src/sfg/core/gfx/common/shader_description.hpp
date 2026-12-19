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

#include "core/gfx/common/gfx_constants.hpp"
#include "core/gfx/common/format.hpp"
#include "core/data/bitmask.hpp"
#include "core/data/vector.hpp"
#include "core/data/span.hpp"
#include "core/data/string.hpp"

namespace sfg
{
	class ostream_t;
	class istream_t;

	/// <summary>Arithmetic operation combining source and destination blend terms.</summary>
	enum class blend_op_e : u8
	{
		add,
		subtract,
		reverse_subtract,
		min,
		max
	};

	/// <summary>Scaling factor applied to source or destination color/alpha during blending.</summary>
	enum class blend_factor_e : u16
	{
		zero,
		one,
		src_color,
		one_minus_src_color,
		dst_color,
		one_minus_dst_color,
		src_alpha,
		one_minus_src_alpha,
		dst_alpha,
		one_minus_dst_alpha,
	};

	/// <summary>Bitwise logical blend operation used when <c>shf_enable_blend_logic_op</c> is set.</summary>
	enum class logic_op_e : u16
	{
		clear,
		and_,
		and_reverse,
		copy,
		and_inverted,
		no_op,
		xor_,
		or_,
		nor,
		equivalent,
	};

	/// <summary>Input-assembler primitive topology for a graphics pipeline.</summary>
	enum class topology_e : u8
	{
		point_list,
		line_list,
		line_strip,
		triangle_list,
		triangle_strip,
		triangle_fan,
	};

	/// <summary>Rasterizer polygon fill mode.</summary>
	enum class fill_mode_e : u8
	{
		solid,
		wireframe
	};

	/// <summary>Polygon rasterization representation mode.</summary>
	enum class polygon_mode_e : u8
	{
		fill,
		line,
		point
	};

	/// <summary>Face-culling policy applied during rasterization.</summary>
	enum class cull_mode_e : u8
	{
		none,
		front,
		back,
	};

	/// <summary>Vertex winding order defining front-facing triangles.</summary>
	enum class front_face_e : u8
	{
		ccw,
		cw,
	};

	/// <summary>Action taken on the stencil buffer value after a stencil or depth test.</summary>
	enum class stencil_op_e : u8
	{
		keep,
		zero,
		replace,
		increment_clamp,
		decrement_clamp,
		invert,
		increment_wrap,
		decrement_wrap,
	};

	/// <summary>Action performed on a render-pass attachment at pass begin.</summary>
	enum class load_op_e : u8
	{
		load,
		clear,
		dont_care,
		none,
	};

	/// <summary>Comparison function used by depth tests, stencil tests, and comparison samplers.</summary>
	enum class compare_op_e : u8
	{
		never,
		less,
		equal,
		lequal,
		greater,
		nequal,
		gequal,
		always
	};

	/// <summary>Action performed on a render-pass attachment at pass end.</summary>
	enum class store_op_e : u8
	{
		store,
		dont_care,
		none,
	};

	/// <summary>Pipeline shader stage identifier.</summary>
	enum shader_stage_e : u8
	{
		vertex,
		fragment,
		compute,
		all
	};

	/// <summary>Bitflags enabling optional rasterizer and blend features on a <see cref="shader_desc_t"/>.</summary>
	enum shader_flags_e : u16
	{
		shf_enable_sample_shading = 1 << 0,
		shf_enable_depth_bias	  = 1 << 1,
		shf_enable_alpha_to_cov	  = 1 << 2,
		shf_enable_blend_logic_op = 1 << 3,
	};

	/// <summary>Describes a single vertex attribute element in a graphics pipeline input layout.</summary>
	struct SFG_API vertex_input_t
	{
		static constexpr size_t MAX_NAME = 32;

		/// <summary>HLSL semantic name (e.g., "POSITION", "NORMAL", "TEXCOORD").</summary>
		char name[MAX_NAME] = {"TEXCOORD"};

		/// <summary>Vertex buffer input slot index.</summary>
		u8 location = 0;

		/// <summary>HLSL semantic index (e.g., 0 for TEXCOORD0, 1 for TEXCOORD1).</summary>
		u8 index = 0;

		/// <summary>Byte offset from the start of the vertex struct.</summary>
		size_t offset = 0;

		/// <summary>Attribute size in bytes.</summary>
		size_t size = 0;

		format_e format = format_e::undefined;

		/// <summary>Copies <paramref name="name"/> into <see cref="name"/>. Asserts non-null and length &lt; <see cref="MAX_NAME"/>.</summary>
		void set_name(const char* name);
	};

	/// <summary>Compiled bytecode slice for a single shader stage.</summary>
	struct shader_blob_t
	{
		shader_stage_e stage = {};
		span_t<u8>	   data	 = {};
	};

	/// <summary>Bitflags selecting which RGBA channels may be written to a color render target.</summary>
	enum color_comp_flags_e : u8
	{
		ccf_red	  = 1 << 0,
		ccf_green = 1 << 1,
		ccf_blue  = 1 << 2,
		ccf_alpha = 1 << 3,
		ccf_rgb	  = ccf_red | ccf_green | ccf_blue,
		ccf_rgba  = ccf_red | ccf_green | ccf_blue | ccf_alpha,
	};

	/// <summary>Per-render-target blend equations, factors, and channel write mask.</summary>
	struct color_blend_attachment_t
	{
		bool		   blend_enabled		  = false;
		blend_factor_e src_color_blend_factor = blend_factor_e::src_alpha;
		blend_factor_e dst_color_blend_factor = blend_factor_e::one_minus_src_alpha;
		blend_op_e	   color_blend_op		  = blend_op_e::add;
		blend_factor_e src_alpha_blend_factor = blend_factor_e::one;
		blend_factor_e dst_alpha_blend_factor = blend_factor_e::zero;
		blend_op_e	   alpha_blend_op		  = blend_op_e::add;
		/// <summary>Bitmask of <see cref="color_comp_flags_e"/>.</summary>
		bitmask_t<u8> color_comp_flags = ccf_red | ccf_green | ccf_blue | ccf_alpha;
	};

	/// <summary>Pairs a color render-target pixel format with its <see cref="color_blend_attachment_t"/> state.</summary>
	struct shader_color_attachment_t
	{
		format_e				 format			  = format_e::b8g8r8a8_srgb;
		color_blend_attachment_t blend_attachment = {};
	};

	/// <summary>Bitflags enabling depth testing, depth writes, and stencil testing on a <see cref="shader_depth_stencil_desc_t"/>.</summary>
	enum depth_stencil_flags_e : u8
	{
		dsf_depth_write	   = 1 << 0,
		dsf_depth_test	   = 1 << 1,
		dsf_enable_stencil = 1 << 2,
	};

	/// <summary>Stencil test function and buffer operations for a single triangle facing.</summary>
	struct stencil_state_t
	{
		stencil_op_e fail_op	   = stencil_op_e::keep;
		stencil_op_e pass_op	   = stencil_op_e::keep;
		stencil_op_e depth_fail_op = stencil_op_e::keep;
		compare_op_e compare_op	   = compare_op_e::always;
	};

	/// <summary>Depth-stencil format, comparison function, stencil states, masks, and enable flags for a graphics pipeline.</summary>
	struct shader_depth_stencil_desc_t
	{
		format_e		attachment_format	 = format_e::d32_sfloat;
		compare_op_e	depth_compare		 = compare_op_e::lequal;
		stencil_state_t back_stencil_state	 = {};
		stencil_state_t front_stencil_state	 = {};
		u32				stencil_compare_mask = 0xFF;
		u32				stencil_write_mask	 = 0xFF;
		/// <summary>Bitmask of <see cref="depth_stencil_flags_e"/>.</summary>
		bitmask_t<u8> flags = 0;
	};

	/// <summary>Full graphics/compute pipeline state descriptor (entry points, attachments, vertex layout, rasterizer, and depth-stencil state).</summary>
	struct SFG_API shader_desc_t
	{
		static constexpr size_t MAX_DEBUG_NAME	  = 64;
		static constexpr size_t MAX_ENTRY_NAME	  = 32;
		static constexpr size_t MAX_ATTACHMENTS	  = 6;
		static constexpr size_t MAX_VERTEX_INPUTS = 8;

		char vertex_entry[MAX_ENTRY_NAME]  = {"VSMain"};
		char pixel_entry[MAX_ENTRY_NAME]   = {"PSMain"};
		char compute_entry[MAX_ENTRY_NAME] = {"CSMain"};
		/// <summary>Bitmask of <see cref="shader_flags_e"/>.</summary>
		bitmask_t<u16>			  flags						   = 0;
		shader_color_attachment_t attachments[MAX_ATTACHMENTS] = {};
		vertex_input_t			  inputs[MAX_VERTEX_INPUTS]	   = {};
		u8						  attachment_count			   = 0;
		u8						  input_count				   = 0;

		shader_depth_stencil_desc_t depth_stencil_desc = {};
		logic_op_e					blend_logic_op	   = logic_op_e::and_;
		topology_e					topo			   = topology_e::triangle_list;
		fill_mode_e					fill			   = fill_mode_e::solid;
		cull_mode_e					cull			   = cull_mode_e::back;
		front_face_e				front			   = front_face_e::cw;
		polygon_mode_e				poly_mode		   = polygon_mode_e::fill;

		u32 samples				= 1;
		f32 depth_bias_constant = 0.0f;
		f32 depth_bias_clamp	= 0.0f;
		f32 depth_bias_slope	= 0.0f;

		char debug_name[MAX_DEBUG_NAME] = {"shader"};

		/// <summary>Copies <paramref name="name"/> into <see cref="debug_name"/>. Asserts non-null and length &lt; <see cref="MAX_DEBUG_NAME"/>.</summary>
		void set_name(const char* name);

		/// <summary>Copies <paramref name="name"/> into <see cref="vertex_entry"/>. Asserts non-null and length &lt; <see cref="MAX_ENTRY_NAME"/>.</summary>
		void set_vertex_entry(const char* name);

		/// <summary>Copies <paramref name="name"/> into <see cref="pixel_entry"/>. Asserts non-null and length &lt; <see cref="MAX_ENTRY_NAME"/>.</summary>
		void set_pixel_entry(const char* name);

		/// <summary>Copies <paramref name="name"/> into <see cref="compute_entry"/>. Asserts non-null and length &lt; <see cref="MAX_ENTRY_NAME"/>.</summary>
		void set_compute_entry(const char* name);

		/// <summary>Appends a color attachment descriptor. Asserts <c>attachment_count &lt; MAX_ATTACHMENTS</c>.</summary>
		void add_attachment(const shader_color_attachment_t& attachment);

		/// <summary>Appends a vertex input attribute descriptor. Asserts <c>input_count &lt; MAX_VERTEX_INPUTS</c>.</summary>
		void add_input(const vertex_input_t& input);

		/// <summary>Serializes the pipeline descriptor to a binary stream.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Deserializes the pipeline descriptor from a binary stream.</summary>
		void deserialize(istream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(vertex_input_t);
	SFG_DEFINE_TYPE_ID(cull_mode_e);
	SFG_DEFINE_TYPE_ID(fill_mode_e);
	SFG_DEFINE_TYPE_ID(front_face_e);
	SFG_DEFINE_TYPE_ID(blend_factor_e);
	SFG_DEFINE_TYPE_ID(blend_op_e);
	SFG_DEFINE_TYPE_ID(stencil_op_e);
	SFG_DEFINE_TYPE_ID(compare_op_e);
	SFG_DEFINE_TYPE_ID(store_op_e);
	SFG_DEFINE_TYPE_ID(load_op_e);
	SFG_DEFINE_TYPE_ID(stencil_state_t);

	/// <summary>Holds the compiled shader bytecode blobs for a single shader permutation.</summary>
	struct SFG_API compile_variant_t
	{
		vector_t<shader_blob_t> blobs;

		/// <summary>Frees every non-empty blob buffer via <c>delete[]</c> and clears <see cref="blobs"/>.</summary>
		void destroy();

		/// <summary>Serializes all stage blobs to <paramref name="stream"/>. When <paramref name="address_only"/> is true, writes raw pointer addresses instead of copying bytecode (for in-process IPC/staging only).</summary>
		void serialize(ostream_t& stream, bool address_only = false) const;

		/// <summary>Deserializes all stage blobs from <paramref name="stream"/>. When <paramref name="address_only"/> is false, allocates each blob with <c>new u8[]</c> (caller must call <see cref="destroy"/>).</summary>
		void deserialize(istream_t& stream, bool address_only = false);
	};

	/// <summary>Pairs a pipeline state <see cref="shader_desc_t"/> with its compiled shader variant index and permutation flags.</summary>
	struct SFG_API pso_variant_t
	{
		shader_desc_t desc;
		/// <summary>Index into the owning shader asset's compiled variants array.</summary>
		u32			   compile_variant = 0;
		bitmask_t<u32> variant_flags   = 0;

		/// <summary>Serializes the PSO variant descriptor to a binary stream.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>Deserializes the PSO variant descriptor from a binary stream.</summary>
		void deserialize(istream_t& stream);
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="vertex_input_t"/>.</summary>
	struct vertex_input_reflection_t
	{
		vertex_input_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="cull_mode"/>.</summary>
	struct cull_mode_reflection_t
	{
		cull_mode_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="fill_mode"/>.</summary>
	struct fill_mode_reflection_t
	{
		fill_mode_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="front_face"/>.</summary>
	struct front_face_reflection_t
	{
		front_face_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="blend_factor"/>.</summary>
	struct blend_factor_reflection_t
	{
		blend_factor_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="blend_op"/>.</summary>
	struct blend_op_reflection_t
	{
		blend_op_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="stencil_op"/>.</summary>
	struct stencil_op_reflection_t
	{
		stencil_op_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="compare_op"/>.</summary>
	struct compare_op_reflection_t
	{
		compare_op_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="store_op"/>.</summary>
	struct store_op_reflection_t
	{
		store_op_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="load_op"/>.</summary>
	struct load_op_reflection_t
	{
		load_op_reflection_t();
	};

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="stencil_state_t"/>.</summary>
	struct stencil_state_reflection_t
	{
		stencil_state_reflection_t();
	};

}
