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

#include "core/data/inplace_vector.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/gfx/common/texture_queue.hpp"
#include "core/memory/dynamic_gen_pool.hpp"
#include "core/runtime/render/render_resource_handle.hpp"
#include "core/runtime/render/render_resources_mesh_context.hpp"
#include "core/runtime/resources/material_limits.hpp"
#include "core/vendor/moodycamel/readerwriterqueue.h"

namespace sfg
{
	/// <summary>[Engine Internal] Startup capacities and staging budgets passed to <see cref="render_resources_t::init"/>.</summary>
	struct render_resources_config_t
	{
		u32 texture_region_upload_staging_budget_bytes = 6u << 20;
		u32 texture_upload_initial_capacity			   = 32;
		u32 pending_material_update_initial_capacity   = 64;
		u32 resource_initial_capacity				   = 0;
		u32 texture_initial_capacity				   = 0;
		u32 sampler_initial_capacity				   = 0;
		u32 shader_initial_capacity					   = 0;
	};

	/// <summary>Descriptor for enqueuing a full-texture mip chain upload via <see cref="render_resources_t::enqueue_texture_upload"/>.</summary>
	struct render_texture_upload_desc_t
	{
		span_t<const texture_buffer_t> mips	   = {};
		render_resource_handle_t	   texture = {};
		render_resource_handle_t	   staging = {};
		/// <summary>Post-upload <see cref="resource_state"/> bitmask to transition <see cref="texture"/> into.</summary>
		u32						 target_states	   = 0;
		u8						 destination_slice = 0;
		texture_data_ownership_e ownership		   = texture_data_ownership_e::none;
	};

	/// <summary>Descriptor for copying a 2D region from an existing staging buffer handle into a texture mip.</summary>
	struct render_texture_region_upload_desc_t
	{
		u64						 src_offset	   = 0;
		render_resource_handle_t dst_texture   = {};
		render_resource_handle_t src_buffer	   = {};
		u32						 src_row_pitch = 0;
		u32						 target_states = 0;
		u16						 dst_x		   = 0;
		u16						 dst_y		   = 0;
		u16						 width		   = 0;
		u16						 height		   = 0;
		u8						 bpp		   = 0;
		u8						 dst_mip	   = 0;
	};

	/// <summary>Descriptor for uploading raw CPU pixel bytes into a 2D texture region through the internal per-frame staging ring.</summary>
	struct render_texture_region_data_upload_desc_t
	{
		/// <summary>Source CPU pixel bytes (copied immediately by <see cref="render_resources_t::enqueue_texture_region_data_upload"/>).</summary>
		const void*				 data		 = nullptr;
		render_resource_handle_t dst_texture = {};
		/// <summary>Must equal <c>src_row_pitch * height</c>.</summary>
		u32 data_size	  = 0;
		u32 src_row_pitch = 0;
		u32 target_states = 0;
		u16 dst_x		  = 0;
		u16 dst_y		  = 0;
		u16 width		  = 0;
		u16 height		  = 0;
		u8	bpp			  = 0;
		u8	dst_mip		  = 0;
	};

	/// <summary>Descriptor for atomically recreating a texture's backing GPU resource under the same handle and uploading new mip data.</summary>
	struct render_texture_replace_desc_t
	{
		span_t<const texture_buffer_t> mips			 = {};
		render_resource_handle_t	   texture		 = {};
		render_resource_handle_t	   staging		 = {};
		texture_desc_t				   texture_desc	 = {};
		u32							   target_states = 0;
		texture_data_ownership_e	   ownership	 = texture_data_ownership_e::none;
	};

	/// <summary>Descriptor for uploading CPU bytes into a CPU-visible GPU buffer resource.</summary>
	struct render_data_upload_desc_t
	{
		/// <summary>Source bytes (copied immediately by <see cref="render_resources_t::enqueue_data_upload"/>).</summary>
		const void*				 data		= nullptr;
		render_resource_handle_t resource	= {};
		u64						 dst_offset = 0;
		u32						 data_size	= 0;
	};

	/// <summary>Descriptor for enqueuing a GPU-to-GPU buffer subrange copy.</summary>
	struct render_buffer_copy_desc_t
	{
		u64						 source_offset		= 0;
		u64						 destination_offset = 0;
		render_resource_handle_t source				= {};
		render_resource_handle_t destination		= {};
		u32						 size				= 0;
	};

	/// <summary>Descriptor for uploading mesh vertex and index streams into the unified GPU mesh buffers.</summary>
	struct render_mesh_upload_desc_t
	{
		/// <summary>Vertex array bytes (<c>vertex_static_gpu_t</c> or <c>vertex_skinned_gpu_t</c>; copied immediately).</summary>
		const void* vertex_data = nullptr;

		/// <summary>Index array bytes (<c>primitive_index_t</c>; copied immediately).</summary>
		const void* index_data = nullptr;

		u32	 vertex_data_size = 0;
		u32	 index_data_size  = 0;
		bool is_skinned		  = false;
	};

	/// <summary>Descriptor for updating a material's per-frame GPU parameter buffers across all <c>BACK_BUFFER_COUNT</c> slots.</summary>
	struct render_material_parameter_update_desc_t
	{
		sid_t material = NULL_SID;
		/// <summary>Material parameter block bytes (<c>&lt;= SFG_MATERIAL_MAX_PARAMETER_DATA_SIZE</c>; copied immediately).</summary>
		const void*				 data								  = nullptr;
		render_resource_handle_t parameter_buffers[BACK_BUFFER_COUNT] = {};
		u16						 data_size							  = 0;
	};

	/// <summary>
	/// Main-thread to render-thread asynchronous GPU resource manager.
	/// Enqueues creation, upload, and reference-counted deferred destruction on the main thread, and drains/resolves native handles and bindless indices on the render-access thread.
	/// </summary>
	class SFG_API render_resources_t final
	{
	public:
		render_resources_t()										   = default;
		~render_resources_t()										   = default;
		render_resources_t(const render_resources_t& other)			   = delete;
		render_resources_t& operator=(const render_resources_t& other) = delete;

		/// <summary>Returns the process-wide <see cref="render_resources_t"/> singleton instance.</summary>
		static render_resources_t& get();

		/// <summary>[Engine Internal] Initializes queues, staging rings, the mesh context, and default engine textures/samplers (linear sampler, invalid/white/black textures, BRDF LUT).</summary>
		void init(const render_resources_config_t& config = {});

		/// <summary>[Engine Internal] Flushes pending work, waits for GPU retirement, and destroys all managed resources. Render thread must be stopped.</summary>
		void uninit();

		// -----------------------------------------------------------------------------
		// creation
		// -----------------------------------------------------------------------------

		/// <summary>Allocates a handle (refcount 1) and enqueues GPU buffer creation. Main-thread only (or while render thread is stopped).</summary>
		render_resource_handle_t enqueue_create_resource(const resource_desc_t& desc);

		/// <summary>Allocates a handle (refcount 1) and enqueues GPU texture creation. Main-thread only (or while render thread is stopped).</summary>
		render_resource_handle_t enqueue_create_texture(const texture_desc_t& desc);

		/// <summary>Allocates a handle (refcount 1) and enqueues GPU sampler creation. Main-thread only (or while render thread is stopped).</summary>
		render_resource_handle_t enqueue_create_sampler(const sampler_desc_t& desc);

		/// <summary>Allocates a handle (refcount 1), copies bytecode <paramref name="blobs"/>, and enqueues pipeline state creation. Main-thread only.</summary>
		render_resource_handle_t enqueue_create_shader(const shader_desc_t& desc, span_t<const shader_blob_t> blobs, gfx_handle_t existing_layout = {});

		// -----------------------------------------------------------------------------
		// destroy
		// -----------------------------------------------------------------------------

		/// <summary>Increments the reference count of buffer resource <paramref name="handle"/>. Main-thread only.</summary>
		void retain_resource(render_resource_handle_t handle);

		/// <summary>Increments the reference count of texture <paramref name="handle"/>. Main-thread only.</summary>
		void retain_texture(render_resource_handle_t handle);

		/// <summary>Increments the reference count of sampler <paramref name="handle"/>. Main-thread only.</summary>
		void retain_sampler(render_resource_handle_t handle);

		/// <summary>Increments the reference count of shader <paramref name="handle"/>. Main-thread only.</summary>
		void retain_shader(render_resource_handle_t handle);

		/// <summary>Increments the reference count of mesh allocation <paramref name="handle"/>. Main-thread only.</summary>
		void retain_mesh(render_resource_handle_t handle);

		/// <summary>Decrements the reference count of buffer resource <paramref name="handle"/> and enqueues GPU retirement when it reaches 0. Main-thread only.</summary>
		void release_resource(render_resource_handle_t handle);

		/// <summary>Decrements the reference count of texture <paramref name="handle"/> and enqueues GPU retirement when it reaches 0. Main-thread only.</summary>
		void release_texture(render_resource_handle_t handle);

		/// <summary>Decrements the reference count of sampler <paramref name="handle"/> and enqueues GPU retirement when it reaches 0. Main-thread only.</summary>
		void release_sampler(render_resource_handle_t handle);

		/// <summary>Decrements the reference count of shader <paramref name="handle"/> and enqueues GPU retirement when it reaches 0. Main-thread only.</summary>
		void release_shader(render_resource_handle_t handle);

		/// <summary>Decrements the reference count of mesh allocation <paramref name="handle"/> and enqueues range retirement when it reaches 0. Main-thread only.</summary>
		void release_mesh(render_resource_handle_t handle);

		// -----------------------------------------------------------------------------
		// upload
		// -----------------------------------------------------------------------------

		/// <summary>Enqueues a full-texture mip upload to be processed by the render thread's texture queue. Main-thread only.</summary>
		void enqueue_texture_upload(const render_texture_upload_desc_t& desc);

		/// <summary>Enqueues a 2D region upload from a pre-populated staging buffer into a texture mip. Main-thread only.</summary>
		void enqueue_texture_region_upload(const render_texture_region_upload_desc_t& desc);

		/// <summary>Copies raw CPU region bytes and enqueues a 2D partial texture upload using the internal staging ring. Main-thread only.</summary>
		void enqueue_texture_region_data_upload(const render_texture_region_data_upload_desc_t& desc);

		/// <summary>Enqueues replacement of an existing texture handle's backing GPU texture and uploads its new mips. Main-thread only.</summary>
		void enqueue_replace_texture(const render_texture_replace_desc_t& desc);

		/// <summary>Copies CPU data and enqueues a write into a CPU-visible GPU buffer resource. Main-thread only.</summary>
		void enqueue_data_upload(const render_data_upload_desc_t& desc);

		/// <summary>Enqueues a GPU-to-GPU buffer subrange copy command. Main-thread only.</summary>
		void enqueue_buffer_copy(const render_buffer_copy_desc_t& desc);

		/// <summary>Allocates a mesh handle (refcount 1), copies vertex/index data, and enqueues upload into the global mesh buffers. Main-thread only.</summary>
		render_resource_handle_t enqueue_mesh_upload(const render_mesh_upload_desc_t& desc);

		/// <summary>Copies material parameter data and marks all per-frame parameter buffers dirty for upload on the render thread. Main-thread only.</summary>
		void enqueue_material_parameter_update(const render_material_parameter_update_desc_t& desc);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Reclaims pool handles whose backing GPU resources have been destroyed on the render thread. Main-thread only.</summary>
		void recycle_handles();

		/// <summary>[Engine Internal] Processes queued creation, upload, copy, material-update, and retirement requests for <paramref name="frame_index"/> on the render-access thread.</summary>
		/// <returns>True if any GPU copy commands were recorded onto <paramref name="command"/>.</returns>
		bool drain_requests(u8 frame_index, gfx_handle_t command = {});

		/// <summary>[Engine Internal] Drains pending destroy requests and releases GPU-retired resources whose fence values have completed. Render-access thread only.</summary>
		void drain_destroy_requests();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Resolves <paramref name="handle"/> to its native GPU buffer handle. Render-access thread only.</summary>
		gfx_handle_t get_resource_hw(render_resource_handle_t handle) const;

		/// <summary>Resolves <paramref name="handle"/> to its native GPU texture handle. Render-access thread only.</summary>
		gfx_handle_t get_texture_hw(render_resource_handle_t handle) const;

		/// <summary>Resolves <paramref name="handle"/> to its native GPU sampler handle. Render-access thread only.</summary>
		gfx_handle_t get_sampler_hw(render_resource_handle_t handle) const;

		/// <summary>Resolves <paramref name="handle"/> to its native GPU shader pipeline handle. Render-access thread only.</summary>
		gfx_handle_t get_shader_hw(render_resource_handle_t handle) const;

		/// <summary>Returns the bindless descriptor index of buffer resource <paramref name="handle"/>. Render-access thread only.</summary>
		gpu_index_t get_resource_gpu_index(render_resource_handle_t handle) const;

		/// <summary>Returns the bindless descriptor index of view <paramref name="view_index"/> on texture <paramref name="handle"/> (asserts valid). Render-access thread only.</summary>
		gpu_index_t get_texture_gpu_index(render_resource_handle_t handle, u8 view_index) const;

		/// <summary>Returns the bindless descriptor index of view <paramref name="view_index"/> on texture <paramref name="handle"/>, or <c>NULL_GPU_INDEX</c> if null/unready. Render-access thread only.</summary>
		gpu_index_t get_optional_texture_gpu_index(render_resource_handle_t handle, u8 view_index) const;

		/// <summary>Returns the bindless descriptor index of sampler <paramref name="handle"/>. Render-access thread only.</summary>
		gpu_index_t get_sampler_gpu_index(render_resource_handle_t handle) const;

		/// <summary>Returns the handle of the engine's built-in clamped linear sampler.</summary>
		inline render_resource_handle_t get_default_linear_sampler() const
		{
			return _default_linear_sampler;
		}

		/// <summary>Returns the handle of the built-in 2x2 magenta/black fallback checkerboard texture.</summary>
		inline render_resource_handle_t get_invalid_texture() const
		{
			return _invalid_texture;
		}

		/// <summary>Returns the handle of the built-in 1x1 opaque white texture.</summary>
		inline render_resource_handle_t get_white_texture() const
		{
			return _white_texture;
		}

		/// <summary>Returns the handle of the built-in 1x1 opaque black texture.</summary>
		inline render_resource_handle_t get_black_texture() const
		{
			return _black_texture;
		}

		/// <summary>Returns the handle of the built-in 128x128 RG16F GGX BRDF integration lookup texture.</summary>
		inline render_resource_handle_t get_brdf_lut() const
		{
			return _brdf_lut;
		}

		/// <summary>Returns the shared <see cref="texture_queue_t"/> used to batch texture uploads on the render thread.</summary>
		inline texture_queue_t& get_texture_upload_queue()
		{
			return _texture_upload_queue;
		}

		/// <summary>Returns the unified GPU vertex/index mesh buffer context.</summary>
		inline const render_resources_mesh_context_t& get_mesh_context() const
		{
			return _mesh_context;
		}

		/// <summary>Returns the vertex/index buffer allocation metadata for mesh <paramref name="handle"/>. Render-access thread only.</summary>
		const render_mesh_allocation_t& get_mesh(render_resource_handle_t handle) const;

	private:
		static constexpr u8 MAX_SHADER_STAGES = 4;

		struct render_resource_t
		{
			u32 reference_count = 1;
		};

		enum class request_kind_e : u8
		{
			create_resource,
			create_texture,
			create_sampler,
			create_shader,
			texture_upload,
			texture_region_upload,
			texture_region_data_upload,
			replace_texture,
			data_upload,
			buffer_copy,
			mesh_upload,
			destroy_resource,
			destroy_texture,
			destroy_sampler,
			destroy_shader,
			destroy_mesh,
		};

		struct request_t
		{
			request_kind_e												  kind				= request_kind_e::create_resource;
			resource_desc_t												  resource_desc		= {};
			texture_desc_t												  texture_desc		= {};
			sampler_desc_t												  sampler_desc		= {};
			shader_desc_t												  shader_desc		= {};
			inplace_vector_t<shader_blob_t, MAX_SHADER_STAGES>			  blobs				= {};
			gfx_handle_t												  existing_layout	= {};
			render_resource_handle_t									  render_handle		= {};
			render_resource_handle_t									  texture			= {};
			render_resource_handle_t									  staging			= {};
			render_resource_handle_t									  dst_texture		= {};
			render_resource_handle_t									  src_buffer		= {};
			render_resource_handle_t									  resource			= {};
			inplace_vector_t<texture_buffer_t, texture_queue_t::MAX_MIPS> mips				= {};
			u8*															  data				= nullptr;
			u8*															  index_data		= nullptr;
			u64															  src_offset		= 0;
			u64															  dst_offset		= 0;
			u32															  src_row_pitch		= 0;
			u32															  target_states		= 0;
			u32															  data_size			= 0;
			u32															  index_data_size	= 0;
			u16															  dst_x				= 0;
			u16															  dst_y				= 0;
			u16															  width				= 0;
			u16															  height			= 0;
			u8															  bpp				= 0;
			u8															  dst_mip			= 0;
			u8															  destination_slice = 0;
			u8															  is_skinned		= 0;
			texture_data_ownership_e									  ownership			= texture_data_ownership_e::none;
		};

		struct render_thread_resource_t
		{
			gpu_index_t				 texture_gpu_indices[TEXTURE_MAX_VIEWS] = {};
			render_resource_handle_t render_handle							= {};
			gfx_handle_t			 hw_handle								= {};
			gpu_index_t				 gpu_index								= NULL_GPU_INDEX;
		};

		struct retired_resource_t
		{
			u64						 completion_value = 0;
			render_resource_handle_t render_handle	  = {};
			gfx_handle_t			 hw_handle		  = {};
			request_kind_e			 kind			  = request_kind_e::destroy_resource;
		};

		struct recycled_handle_t
		{
			render_resource_handle_t handle = {};
			request_kind_e			 kind	= request_kind_e::destroy_resource;
		};

		struct material_parameter_update_t
		{
			sid_t					 material									= NULL_SID;
			render_resource_handle_t parameter_buffers[BACK_BUFFER_COUNT]		= {};
			u8						 data[SFG_MATERIAL_MAX_PARAMETER_DATA_SIZE] = {};
			u16						 data_size									= 0;
			u8						 dirty_slots								= 0;
		};

		static void							   set_render_thread_resource(vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle, gfx_handle_t hw_handle, gpu_index_t gpu_index = NULL_GPU_INDEX);
		static void							   set_render_thread_texture(vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle, gfx_handle_t hw_handle, const texture_desc_t& desc);
		static const render_thread_resource_t& get_render_thread_resource_entry(const vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle);
		static gfx_handle_t					   remove_render_thread_resource(vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle);

		void release_retired_resources(bool force);

		semaphore_data_t								 _retirement_semaphore = {};
		moodycamel::ReaderWriterQueue<recycled_handle_t> _recycled_handles;

		moodycamel::ReaderWriterQueue<request_t>				   _request_q;
		moodycamel::ReaderWriterQueue<material_parameter_update_t> _material_parameter_update_q;
		texture_queue_t											   _texture_upload_queue = {};
		vector_t<request_t>										   _pending_texture_region_data_uploads;
		vector_t<material_parameter_update_t>					   _pending_material_parameter_updates;
		gfx_handle_t											   _texture_region_upload_staging[BACK_BUFFER_COUNT] = {};
		u32														   _texture_region_upload_staging_capacity			 = 0;
		render_resource_handle_t								   _default_linear_sampler							 = {};
		render_resource_handle_t								   _invalid_texture									 = {};
		render_resource_handle_t								   _invalid_texture_staging							 = {};
		render_resource_handle_t								   _white_texture									 = {};
		render_resource_handle_t								   _white_texture_staging							 = {};
		render_resource_handle_t								   _black_texture									 = {};
		render_resource_handle_t								   _black_texture_staging							 = {};
		render_resource_handle_t								   _brdf_lut										 = {};
		render_resource_handle_t								   _brdf_lut_staging								 = {};

		dynamic_gen_pool_t<render_resource_t, u32, render_resource_tag_t> _resources;
		dynamic_gen_pool_t<render_resource_t, u32, render_resource_tag_t> _textures;
		dynamic_gen_pool_t<render_resource_t, u32, render_resource_tag_t> _samplers;
		dynamic_gen_pool_t<render_resource_t, u32, render_resource_tag_t> _shaders;
		dynamic_gen_pool_t<render_resource_t, u32, render_resource_tag_t> _meshes;

		render_resources_mesh_context_t _mesh_context = {};

		vector_t<render_thread_resource_t> _rt_resources;
		vector_t<render_thread_resource_t> _rt_textures;
		vector_t<render_thread_resource_t> _rt_samplers;
		vector_t<render_thread_resource_t> _rt_shaders;
		vector_t<retired_resource_t>	   _retired_resources;
	};
}
