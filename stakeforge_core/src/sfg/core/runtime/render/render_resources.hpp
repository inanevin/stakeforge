// Copyright (c) 2025 Inan Evin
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
	struct render_resource_t
	{
		u32 reference_count = 1;
	};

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

	struct render_texture_upload_desc_t
	{
		span_t<const texture_buffer_t> mips				 = {};
		render_resource_handle_t	   texture			 = {};
		render_resource_handle_t	   staging			 = {};
		u32							   target_states	 = 0;
		u8							   destination_slice = 0;
		texture_data_ownership_e	   ownership		 = texture_data_ownership_e::none;
	};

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

	struct render_texture_region_data_upload_desc_t
	{
		const void*				 data		   = nullptr;
		render_resource_handle_t dst_texture   = {};
		u32						 data_size	   = 0;
		u32						 src_row_pitch = 0;
		u32						 target_states = 0;
		u16						 dst_x		   = 0;
		u16						 dst_y		   = 0;
		u16						 width		   = 0;
		u16						 height		   = 0;
		u8						 bpp		   = 0;
		u8						 dst_mip	   = 0;
	};

	struct render_texture_replace_desc_t
	{
		span_t<const texture_buffer_t> mips			 = {};
		render_resource_handle_t	   texture		 = {};
		render_resource_handle_t	   staging		 = {};
		texture_desc_t				   texture_desc	 = {};
		u32							   target_states = 0;
		texture_data_ownership_e	   ownership	 = texture_data_ownership_e::none;
	};

	struct render_data_upload_desc_t
	{
		const void*				 data		= nullptr;
		render_resource_handle_t resource	= {};
		u64						 dst_offset = 0;
		u32						 data_size	= 0;
	};

	struct render_buffer_copy_desc_t
	{
		u64						 source_offset		= 0;
		u64						 destination_offset = 0;
		render_resource_handle_t source				= {};
		render_resource_handle_t destination		= {};
		u32						 size				= 0;
	};

	struct render_mesh_upload_desc_t
	{
		const void* vertex_data		 = nullptr;
		const void* index_data		 = nullptr;
		u32			vertex_data_size = 0;
		u32			index_data_size	 = 0;
		bool		is_skinned		 = false;
	};

	struct render_material_parameter_update_desc_t
	{
		sid_t					 material							  = NULL_SID;
		const void*				 data								  = nullptr;
		render_resource_handle_t parameter_buffers[BACK_BUFFER_COUNT] = {};
		u16						 data_size							  = 0;
	};

	class SFG_API render_resources_t final
	{
	public:
		render_resources_t()										   = default;
		~render_resources_t()										   = default;
		render_resources_t(const render_resources_t& other)			   = delete;
		render_resources_t& operator=(const render_resources_t& other) = delete;

		static render_resources_t& get();

		void init(const render_resources_config_t& config = {});
		void uninit();

		// -----------------------------------------------------------------------------
		// creation
		// -----------------------------------------------------------------------------

		render_resource_handle_t enqueue_create_resource(const resource_desc_t& desc);
		render_resource_handle_t enqueue_create_texture(const texture_desc_t& desc);
		render_resource_handle_t enqueue_create_sampler(const sampler_desc_t& desc);
		render_resource_handle_t enqueue_create_shader(const shader_desc_t& desc, span_t<const shader_blob_t> blobs, gfx_handle_t existing_layout = {});

		// -----------------------------------------------------------------------------
		// destroy
		// -----------------------------------------------------------------------------

		void retain_resource(render_resource_handle_t handle);
		void retain_texture(render_resource_handle_t handle);
		void retain_sampler(render_resource_handle_t handle);
		void retain_shader(render_resource_handle_t handle);
		void retain_mesh(render_resource_handle_t handle);

		void release_resource(render_resource_handle_t handle);
		void release_texture(render_resource_handle_t handle);
		void release_sampler(render_resource_handle_t handle);
		void release_shader(render_resource_handle_t handle);
		void release_mesh(render_resource_handle_t handle);

		// -----------------------------------------------------------------------------
		// upload
		// -----------------------------------------------------------------------------

		void					 enqueue_texture_upload(const render_texture_upload_desc_t& desc);
		void					 enqueue_texture_region_upload(const render_texture_region_upload_desc_t& desc);
		void					 enqueue_texture_region_data_upload(const render_texture_region_data_upload_desc_t& desc);
		void					 enqueue_replace_texture(const render_texture_replace_desc_t& desc);
		void					 enqueue_data_upload(const render_data_upload_desc_t& desc);
		void					 enqueue_buffer_copy(const render_buffer_copy_desc_t& desc);
		render_resource_handle_t enqueue_mesh_upload(const render_mesh_upload_desc_t& desc);
		void					 enqueue_material_parameter_update(const render_material_parameter_update_desc_t& desc);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void recycle_handles();
		bool drain_requests(u8 frame_index, gfx_handle_t command = {});
		void drain_destroy_requests();

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		gfx_handle_t get_resource(render_resource_handle_t handle) const;
		gfx_handle_t get_texture(render_resource_handle_t handle) const;
		gfx_handle_t get_sampler_hw(render_resource_handle_t handle) const;
		gfx_handle_t get_shader_hw(render_resource_handle_t handle) const;
		gpu_index_t	 get_resource_gpu_index(render_resource_handle_t handle) const;
		gpu_index_t	 get_texture_gpu_index(render_resource_handle_t handle, u8 view_index) const;
		gpu_index_t	 get_optional_texture_gpu_index(render_resource_handle_t handle, u8 view_index) const;
		gpu_index_t	 get_sampler_gpu_index(render_resource_handle_t handle) const;

		inline render_resource_handle_t get_default_linear_sampler() const
		{
			return _default_linear_sampler;
		}

		inline render_resource_handle_t get_invalid_texture() const
		{
			return _invalid_texture;
		}

		inline render_resource_handle_t get_white_texture() const
		{
			return _white_texture;
		}

		inline render_resource_handle_t get_black_texture() const
		{
			return _black_texture;
		}

		inline render_resource_handle_t get_brdf_lut() const
		{
			return _brdf_lut;
		}

		inline texture_queue_t& get_texture_upload_queue()
		{
			return _texture_upload_queue;
		}

		inline const render_resources_mesh_context_t& get_mesh_context() const
		{
			return _mesh_context;
		}

		const render_mesh_allocation_t& get_mesh(render_resource_handle_t handle) const;

	private:
		static constexpr u8 MAX_SHADER_STAGES = 4;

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
