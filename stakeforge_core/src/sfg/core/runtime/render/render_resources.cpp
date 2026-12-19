// Copyright (c) 2025 Inan Evin

#include "render_resources.hpp"
#include "render_resources_util.hpp"
#include "core/gfx/backend/backend.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/util/gfx_util.hpp"
#include "core/io/assert.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include <tracy/Tracy.hpp>

namespace sfg
{
#define TEXTURE_REGION_UPLOAD_PITCH_ALIGNMENT	  256u
#define TEXTURE_REGION_UPLOAD_PLACEMENT_ALIGNMENT 512u

	render_resources_t& render_resources_t::get()
	{
		static render_resources_t instance = {};
		return instance;
	}

	void render_resources_t::init(const render_resources_config_t& config)
	{
		SFG_ASSERT(config.texture_region_upload_staging_budget_bytes != 0);

		get_texture_upload_queue().init(config.texture_upload_initial_capacity);
		_pending_texture_region_data_uploads.reserve(config.texture_upload_initial_capacity);
		_pending_material_parameter_updates.reserve(config.pending_material_update_initial_capacity);
		_texture_region_upload_staging_capacity = (config.texture_region_upload_staging_budget_bytes + TEXTURE_REGION_UPLOAD_PLACEMENT_ALIGNMENT - 1u) & ~(TEXTURE_REGION_UPLOAD_PLACEMENT_ALIGNMENT - 1u);

		gfx_backend_t& backend = gfx_backend_t::get();

		_retirement_semaphore.sem = backend.create_semaphore();
		_mesh_context.init();

		for (u8 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
		{
			resource_desc_t staging_desc = {};
			staging_desc.size			 = _texture_region_upload_staging_capacity;
			staging_desc.flags			 = resource_flags_e::rf_cpu_visible;
			staging_desc.set_name("texture_region_upload_staging");
			_texture_region_upload_staging[frame_index] = backend.create_resource(staging_desc);
		}

		if (config.resource_initial_capacity != 0)
			_resources.reserve(config.resource_initial_capacity);

		if (config.texture_initial_capacity != 0)
			_textures.reserve(config.texture_initial_capacity);

		if (config.sampler_initial_capacity != 0)
			_samplers.reserve(config.sampler_initial_capacity);

		if (config.shader_initial_capacity != 0)
			_shaders.reserve(config.shader_initial_capacity);

		_default_linear_sampler = enqueue_create_sampler(gfx_util_t::get_sampler_desc_linear());

		const u8 invalid_pixels[] = {0, 0, 0, 255, 255, 0, 255, 255, 255, 0, 255, 255, 0, 0, 0, 255};
		_invalid_texture		  = render_resources_util_t::create_uploaded_texture(*this, format_e::r8g8b8a8_srgb, {2, 2}, invalid_pixels, "invalid_texture", _invalid_texture_staging);

		const u8 white_pixel[] = {255, 255, 255, 255};
		const u8 black_pixel[] = {0, 0, 0, 255};
		_white_texture		   = render_resources_util_t::create_uploaded_texture(*this, format_e::r8g8b8a8_unorm, {1, 1}, white_pixel, "white_texture", _white_texture_staging);
		_black_texture		   = render_resources_util_t::create_uploaded_texture(*this, format_e::r8g8b8a8_unorm, {1, 1}, black_pixel, "black_texture", _black_texture_staging);
		_brdf_lut			   = render_resources_util_t::create_brdf_lut(*this, _brdf_lut_staging);
	}

	void render_resources_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		release_sampler(_default_linear_sampler);
		release_texture(_invalid_texture);
		release_resource(_invalid_texture_staging);
		release_texture(_white_texture);
		release_resource(_white_texture_staging);
		release_texture(_black_texture);
		release_resource(_black_texture_staging);
		release_texture(_brdf_lut);
		release_resource(_brdf_lut_staging);

		gfx_backend_t& backend = gfx_backend_t::get();
		drain_requests(0x80);

		for (request_t& request : _pending_texture_region_data_uploads)
			SFG_FREE(request.data);

		_pending_texture_region_data_uploads.resize(0);
		get_texture_upload_queue().uninit();

		++_retirement_semaphore.value;
		backend.queue_signal(backend.get_queue_gfx(), &_retirement_semaphore.sem, &_retirement_semaphore.value, 1);
		backend.wait_semaphore(_retirement_semaphore.sem, _retirement_semaphore.value);

		release_retired_resources(true);
		recycle_handles();
		_mesh_context.uninit();

		for (u8 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
		{
			backend.destroy_resource(_texture_region_upload_staging[frame_index]);
			_texture_region_upload_staging[frame_index] = {};
		}

		backend.destroy_semaphore(_retirement_semaphore.sem);
		_retirement_semaphore					= {};
		_texture_region_upload_staging_capacity = 0;
		_default_linear_sampler					= {};
		_invalid_texture						= {};
		_invalid_texture_staging				= {};
		_white_texture							= {};
		_white_texture_staging					= {};
		_black_texture							= {};
		_black_texture_staging					= {};
		_brdf_lut								= {};
		_brdf_lut_staging						= {};
		_pending_material_parameter_updates.resize(0);
	}

	void render_resources_t::recycle_handles()
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		recycled_handle_t recycled = {};

		while (_recycled_handles.try_dequeue(recycled))
		{
			switch (recycled.kind)
			{
			case request_kind_e::destroy_resource:
				_resources.remove(recycled.handle);
				break;
			case request_kind_e::destroy_texture:
				_textures.remove(recycled.handle);
				break;
			case request_kind_e::destroy_sampler:
				_samplers.remove(recycled.handle);
				break;
			case request_kind_e::destroy_shader:
				_shaders.remove(recycled.handle);
				break;
			case request_kind_e::destroy_mesh:
				_meshes.remove(recycled.handle);
				break;
			default:
				SFG_ASSERT(false);
				break;
			}
		}
	}

	render_resource_handle_t render_resources_t::enqueue_create_resource(const resource_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		const render_resource_handle_t handle = _resources.add();
		_request_q.enqueue({.kind = request_kind_e::create_resource, .resource_desc = desc, .render_handle = handle});
		return handle;
	}

	render_resource_handle_t render_resources_t::enqueue_create_texture(const texture_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		const render_resource_handle_t handle = _textures.add();
		_request_q.enqueue({.kind = request_kind_e::create_texture, .texture_desc = desc, .render_handle = handle});
		return handle;
	}

	render_resource_handle_t render_resources_t::enqueue_create_sampler(const sampler_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		const render_resource_handle_t handle = _samplers.add();
		_request_q.enqueue({.kind = request_kind_e::create_sampler, .sampler_desc = desc, .render_handle = handle});
		return handle;
	}

	render_resource_handle_t render_resources_t::enqueue_create_shader(const shader_desc_t& desc, span_t<const shader_blob_t> blobs, gfx_handle_t existing_layout)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(blobs.size <= MAX_SHADER_STAGES);

		const render_resource_handle_t handle = _shaders.add();
		request_t					   req	  = {};
		req.kind							  = request_kind_e::create_shader;
		req.shader_desc						  = desc;
		req.existing_layout					  = existing_layout;
		req.render_handle					  = handle;

		for (size_t i = 0; i < blobs.size; ++i)
		{
			const shader_blob_t& blob = blobs.data[i];
			u8*					 copy = static_cast<u8*>(SFG_MALLOC(blob.data.size));
			SFG_MEMCPY(copy, blob.data.data, blob.data.size);
			req.blobs.push_back({
				.stage = blob.stage,
				.data  = {.data = copy, .size = blob.data.size},
			});
		}

		_request_q.enqueue(std::move(req));
		return handle;
	}

	void render_resources_t::retain_resource(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _resources.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		SFG_ASSERT(resource.reference_count != UINT32_MAX);
		++resource.reference_count;
	}

	void render_resources_t::retain_texture(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _textures.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		SFG_ASSERT(resource.reference_count != UINT32_MAX);
		++resource.reference_count;
	}

	void render_resources_t::retain_sampler(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _samplers.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		SFG_ASSERT(resource.reference_count != UINT32_MAX);
		++resource.reference_count;
	}

	void render_resources_t::retain_shader(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _shaders.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		SFG_ASSERT(resource.reference_count != UINT32_MAX);
		++resource.reference_count;
	}

	void render_resources_t::retain_mesh(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _meshes.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		SFG_ASSERT(resource.reference_count != UINT32_MAX);
		++resource.reference_count;
	}

	void render_resources_t::release_resource(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _resources.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		--resource.reference_count;

		if (resource.reference_count == 0)
			_request_q.enqueue({.kind = request_kind_e::destroy_resource, .render_handle = handle});
	}

	void render_resources_t::release_texture(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _textures.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		--resource.reference_count;

		if (resource.reference_count == 0)
			_request_q.enqueue({.kind = request_kind_e::destroy_texture, .render_handle = handle});
	}

	void render_resources_t::release_sampler(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _samplers.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		--resource.reference_count;

		if (resource.reference_count == 0)
			_request_q.enqueue({.kind = request_kind_e::destroy_sampler, .render_handle = handle});
	}

	void render_resources_t::release_shader(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _shaders.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		--resource.reference_count;

		if (resource.reference_count == 0)
			_request_q.enqueue({.kind = request_kind_e::destroy_shader, .render_handle = handle});
	}

	void render_resources_t::release_mesh(render_resource_handle_t handle)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());

		render_resource_t& resource = _meshes.get(handle);
		SFG_ASSERT(resource.reference_count != 0);
		--resource.reference_count;

		if (resource.reference_count == 0)
			_request_q.enqueue({.kind = request_kind_e::destroy_mesh, .render_handle = handle});
	}

	void render_resources_t::enqueue_texture_upload(const render_texture_upload_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(!desc.texture.is_null());
		SFG_ASSERT(!desc.staging.is_null());
		SFG_ASSERT(desc.mips.size > 0);
		SFG_ASSERT(desc.mips.size <= texture_queue_t::MAX_MIPS);

		request_t req		  = {};
		req.kind			  = request_kind_e::texture_upload;
		req.texture			  = desc.texture;
		req.staging			  = desc.staging;
		req.target_states	  = desc.target_states;
		req.destination_slice = desc.destination_slice;
		req.ownership		  = desc.ownership;
		for (size_t i = 0; i < desc.mips.size; ++i)
			req.mips.push_back(desc.mips.data[i]);

		_request_q.enqueue(std::move(req));
	}

	void render_resources_t::enqueue_texture_region_upload(const render_texture_region_upload_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(!desc.dst_texture.is_null());
		SFG_ASSERT(!desc.src_buffer.is_null());
		SFG_ASSERT(desc.width > 0 && desc.height > 0);
		SFG_ASSERT(desc.bpp > 0);
		_request_q.enqueue({
			.kind		   = request_kind_e::texture_region_upload,
			.dst_texture   = desc.dst_texture,
			.src_buffer	   = desc.src_buffer,
			.src_offset	   = desc.src_offset,
			.src_row_pitch = desc.src_row_pitch,
			.target_states = desc.target_states,
			.dst_x		   = desc.dst_x,
			.dst_y		   = desc.dst_y,
			.width		   = desc.width,
			.height		   = desc.height,
			.bpp		   = desc.bpp,
			.dst_mip	   = desc.dst_mip,
		});
	}

	void render_resources_t::enqueue_texture_region_data_upload(const render_texture_region_data_upload_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(desc.data != nullptr);
		SFG_ASSERT(!desc.dst_texture.is_null());
		SFG_ASSERT(desc.width > 0 && desc.height > 0);
		SFG_ASSERT(desc.bpp > 0);
		SFG_ASSERT(desc.src_row_pitch >= static_cast<u32>(desc.width) * desc.bpp);
		SFG_ASSERT(desc.data_size == desc.src_row_pitch * static_cast<u32>(desc.height));

		u8* data = static_cast<u8*>(SFG_MALLOC(desc.data_size));
		SFG_ASSERT(data != nullptr);
		SFG_MEMCPY(data, desc.data, desc.data_size);

		_request_q.enqueue({
			.kind		   = request_kind_e::texture_region_data_upload,
			.dst_texture   = desc.dst_texture,
			.data		   = data,
			.src_row_pitch = desc.src_row_pitch,
			.target_states = desc.target_states,
			.data_size	   = desc.data_size,
			.dst_x		   = desc.dst_x,
			.dst_y		   = desc.dst_y,
			.width		   = desc.width,
			.height		   = desc.height,
			.bpp		   = desc.bpp,
			.dst_mip	   = desc.dst_mip,
		});
	}

	void render_resources_t::enqueue_replace_texture(const render_texture_replace_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(!desc.texture.is_null());
		SFG_ASSERT(!desc.staging.is_null());
		SFG_ASSERT(desc.mips.size > 0);
		SFG_ASSERT(desc.mips.size <= texture_queue_t::MAX_MIPS);

		request_t req	  = {};
		req.kind		  = request_kind_e::replace_texture;
		req.texture		  = desc.texture;
		req.staging		  = desc.staging;
		req.texture_desc  = desc.texture_desc;
		req.target_states = desc.target_states;
		req.ownership	  = desc.ownership;

		for (size_t i = 0; i < desc.mips.size; ++i)
			req.mips.push_back(desc.mips.data[i]);

		_request_q.enqueue(std::move(req));
	}

	void render_resources_t::enqueue_data_upload(const render_data_upload_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(!desc.resource.is_null());
		SFG_ASSERT(desc.data != nullptr);
		SFG_ASSERT(desc.data_size != 0);

		u8* copy = static_cast<u8*>(SFG_MALLOC(desc.data_size));
		SFG_MEMCPY(copy, desc.data, desc.data_size);
		_request_q.enqueue({.kind = request_kind_e::data_upload, .resource = desc.resource, .data = copy, .dst_offset = desc.dst_offset, .data_size = desc.data_size});
	}

	void render_resources_t::enqueue_buffer_copy(const render_buffer_copy_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(!desc.source.is_null());
		SFG_ASSERT(!desc.destination.is_null());
		SFG_ASSERT(desc.size != 0);

		_request_q.enqueue({
			.kind		= request_kind_e::buffer_copy,
			.src_buffer = desc.source,
			.resource	= desc.destination,
			.src_offset = desc.source_offset,
			.dst_offset = desc.destination_offset,
			.data_size	= desc.size,
		});
	}

	render_resource_handle_t render_resources_t::enqueue_mesh_upload(const render_mesh_upload_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(desc.vertex_data != nullptr && desc.vertex_data_size != 0);
		SFG_ASSERT(desc.index_data != nullptr && desc.index_data_size != 0);

		const render_resource_handle_t handle	   = _meshes.add();
		u8*							   vertex_copy = static_cast<u8*>(SFG_MALLOC(desc.vertex_data_size));
		u8*							   index_copy  = static_cast<u8*>(SFG_MALLOC(desc.index_data_size));

		SFG_MEMCPY(vertex_copy, desc.vertex_data, desc.vertex_data_size);
		SFG_MEMCPY(index_copy, desc.index_data, desc.index_data_size);

		_request_q.enqueue({
			.kind			 = request_kind_e::mesh_upload,
			.render_handle	 = handle,
			.data			 = vertex_copy,
			.index_data		 = index_copy,
			.data_size		 = desc.vertex_data_size,
			.index_data_size = desc.index_data_size,
			.is_skinned		 = desc.is_skinned ? static_cast<u8>(1) : static_cast<u8>(0),
		});

		return handle;
	}

	void render_resources_t::enqueue_material_parameter_update(const render_material_parameter_update_desc_t& desc)
	{
		SFG_ASSERT(is_main_thread() || !SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(desc.material != NULL_SID);
		SFG_ASSERT(desc.data != nullptr);
		SFG_ASSERT(desc.data_size != 0);
		SFG_ASSERT(desc.data_size <= SFG_MATERIAL_MAX_PARAMETER_DATA_SIZE);

		material_parameter_update_t update = {};
		update.material					   = desc.material;
		update.data_size				   = desc.data_size;

		for (u8 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
		{
			SFG_ASSERT(!desc.parameter_buffers[frame_index].is_null());
			update.parameter_buffers[frame_index] = desc.parameter_buffers[frame_index];
		}

		SFG_MEMCPY(update.data, desc.data, desc.data_size);
		_material_parameter_update_q.enqueue(std::move(update));
	}

	gfx_handle_t render_resources_t::get_resource_hw(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		return get_render_thread_resource_entry(_rt_resources, handle).hw_handle;
	}

	gfx_handle_t render_resources_t::get_texture_hw(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		return get_render_thread_resource_entry(_rt_textures, handle).hw_handle;
	}

	gfx_handle_t render_resources_t::get_sampler_hw(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		return get_render_thread_resource_entry(_rt_samplers, handle).hw_handle;
	}

	gfx_handle_t render_resources_t::get_shader_hw(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		return get_render_thread_resource_entry(_rt_shaders, handle).hw_handle;
	}

	gpu_index_t render_resources_t::get_resource_gpu_index(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		return get_render_thread_resource_entry(_rt_resources, handle).gpu_index;
	}

	gpu_index_t render_resources_t::get_texture_gpu_index(render_resource_handle_t handle, u8 view_index) const
	{
		SFG_ASSERT(is_render_access_thread());
		SFG_ASSERT(view_index < TEXTURE_MAX_VIEWS);
		const render_thread_resource_t& resource = get_render_thread_resource_entry(_rt_textures, handle);
		const gpu_index_t				idx		 = resource.texture_gpu_indices[view_index];
		SFG_ASSERT(idx != NULL_GPU_INDEX);
		return idx;
	}

	gpu_index_t render_resources_t::get_optional_texture_gpu_index(render_resource_handle_t handle, u8 view_index) const
	{
		SFG_ASSERT(is_render_access_thread());
		SFG_ASSERT(view_index < TEXTURE_MAX_VIEWS);

		if (handle.is_null() || handle.index >= _rt_textures.size())
			return NULL_GPU_INDEX;

		const render_thread_resource_t& resource = _rt_textures[handle.index];

		if (resource.render_handle != handle || resource.hw_handle.is_null())
			return NULL_GPU_INDEX;

		return resource.texture_gpu_indices[view_index];
	}

	gpu_index_t render_resources_t::get_sampler_gpu_index(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		return get_render_thread_resource_entry(_rt_samplers, handle).gpu_index;
	}

	const render_mesh_allocation_t& render_resources_t::get_mesh(render_resource_handle_t handle) const
	{
		SFG_ASSERT(is_render_access_thread());
		return _mesh_context.get_mesh(handle);
	}

	bool render_resources_t::drain_requests(u8 frame_index, gfx_handle_t command)
	{
		ZoneScoped;

		SFG_ASSERT(is_render_access_thread());

		// material parameter updates
		{
			material_parameter_update_t update = {};

			while (_material_parameter_update_q.try_dequeue(update))
			{
				auto it = std::find_if(_pending_material_parameter_updates.begin(), _pending_material_parameter_updates.end(), [&](const material_parameter_update_t& pending) { return pending.material == update.material; });

				if (it == _pending_material_parameter_updates.end())
				{
					_pending_material_parameter_updates.push_back(std::move(update));
					it = _pending_material_parameter_updates.end() - 1;
				}
				else
				{
					it->data_size = update.data_size;

					for (u8 frame_index = 0; frame_index < BACK_BUFFER_COUNT; ++frame_index)
						it->parameter_buffers[frame_index] = update.parameter_buffers[frame_index];

					SFG_MEMCPY(it->data, update.data, update.data_size);
				}

				it->dirty_slots = static_cast<u8>((1u << BACK_BUFFER_COUNT) - 1u);
				update			= {};
			}
		}

		gfx_backend_t& backend = gfx_backend_t::get();

		bool copies_recorded = false;

		release_retired_resources(false);

		request_t req = {};

		while (_request_q.try_dequeue(req))
		{
			switch (req.kind)
			{
			case request_kind_e::create_resource: {
				const gfx_handle_t handle = backend.create_resource(req.resource_desc);
				set_render_thread_resource(_rt_resources, req.render_handle, handle, backend.get_resource_gpu_index(handle));
				break;
			}
			case request_kind_e::create_texture: {
				const gfx_handle_t handle = backend.create_texture(req.texture_desc);
				set_render_thread_texture(_rt_textures, req.render_handle, handle, req.texture_desc);
				break;
			}
			case request_kind_e::create_sampler: {
				const gfx_handle_t handle = backend.create_sampler(req.sampler_desc);
				set_render_thread_resource(_rt_samplers, req.render_handle, handle, backend.get_sampler_gpu_index(handle));
				break;
			}
			case request_kind_e::create_shader: {
				const span_t<const shader_blob_t> blobs	 = {.data = req.blobs.data(), .size = req.blobs.size()};
				const gfx_handle_t				  handle = backend.create_shader(req.shader_desc, blobs, req.existing_layout);

				for (shader_blob_t& blob : req.blobs)
					SFG_FREE(blob.data.data);

				set_render_thread_resource(_rt_shaders, req.render_handle, handle);
				break;
			}
			case request_kind_e::texture_upload: {
				const texture_upload_desc_t desc = {
					.texture		   = get_render_thread_resource_entry(_rt_textures, req.texture).hw_handle,
					.staging		   = get_render_thread_resource_entry(_rt_resources, req.staging).hw_handle,
					.mips			   = {.data = req.mips.data(), .size = req.mips.size()},
					.target_states	   = req.target_states,
					.destination_slice = req.destination_slice,
					.ownership		   = req.ownership,
				};
				_texture_upload_queue.add(desc);
				break;
			}
			case request_kind_e::texture_region_upload: {
				const texture_region_upload_desc_t desc = {
					.dst_texture   = get_render_thread_resource_entry(_rt_textures, req.dst_texture).hw_handle,
					.src_buffer	   = get_render_thread_resource_entry(_rt_resources, req.src_buffer).hw_handle,
					.src_offset	   = req.src_offset,
					.src_row_pitch = req.src_row_pitch,
					.dst_x		   = req.dst_x,
					.dst_y		   = req.dst_y,
					.width		   = req.width,
					.height		   = req.height,
					.bpp		   = req.bpp,
					.dst_mip	   = req.dst_mip,
					.target_states = req.target_states,
				};
				_texture_upload_queue.add_region(desc);
				break;
			}
			case request_kind_e::texture_region_data_upload: {
				_pending_texture_region_data_uploads.push_back(std::move(req));
				break;
			}
			case request_kind_e::replace_texture: {
				const render_thread_resource_t& old_resource = get_render_thread_resource_entry(_rt_textures, req.texture);
				const gfx_handle_t				old_texture	 = old_resource.hw_handle;
				const gfx_handle_t				new_texture	 = backend.create_texture(req.texture_desc);

				set_render_thread_texture(_rt_textures, req.texture, new_texture, req.texture_desc);
				_retired_resources.push_back({.hw_handle = old_texture, .kind = request_kind_e::destroy_texture});

				const texture_upload_desc_t desc = {
					.texture		   = new_texture,
					.staging		   = get_render_thread_resource_entry(_rt_resources, req.staging).hw_handle,
					.mips			   = {.data = req.mips.data(), .size = req.mips.size()},
					.target_states	   = req.target_states,
					.destination_slice = 0,
					.ownership		   = req.ownership,
				};
				_texture_upload_queue.add(desc);
				break;
			}
			case request_kind_e::data_upload: {
				u8*				   mapped	= nullptr;
				const gfx_handle_t resource = get_render_thread_resource_entry(_rt_resources, req.resource).hw_handle;
				backend.map_resource(resource, mapped);
				SFG_MEMCPY(mapped + req.dst_offset, req.data, req.data_size);
				backend.unmap_resource(resource);
				SFG_FREE(req.data);
				break;
			}
			case request_kind_e::buffer_copy: {

				// drain requests during init and uninit.
				if (!command.is_null())
				{
					backend.cmd_copy_resource_region(command,
													 {
														 .source	  = get_render_thread_resource_entry(_rt_resources, req.src_buffer).hw_handle,
														 .destination = get_render_thread_resource_entry(_rt_resources, req.resource).hw_handle,
														 .dst_offset  = req.dst_offset,
														 .src_offset  = req.src_offset,
														 .size		  = req.data_size,
													 });
				}

				copies_recorded = true;
				break;
			}
			case request_kind_e::mesh_upload: {
				_mesh_context.upload_mesh(req.render_handle, req.data, req.data_size, req.index_data, req.index_data_size, req.is_skinned != 0);
				SFG_FREE(req.data);
				SFG_FREE(req.index_data);
				break;
			}
			case request_kind_e::destroy_mesh: {
				_retired_resources.push_back({.render_handle = req.render_handle, .kind = request_kind_e::destroy_mesh});
				break;
			}
			case request_kind_e::destroy_resource:
			case request_kind_e::destroy_texture:
			case request_kind_e::destroy_sampler:
			case request_kind_e::destroy_shader: {
				const vector_t<render_thread_resource_t>* entries = &_rt_resources;

				switch (req.kind)
				{
				case request_kind_e::destroy_texture:
					entries = &_rt_textures;
					break;
				case request_kind_e::destroy_sampler:
					entries = &_rt_samplers;
					break;
				case request_kind_e::destroy_shader:
					entries = &_rt_shaders;
					break;
				default:
					break;
				}

				const gfx_handle_t handle = get_render_thread_resource_entry(*entries, req.render_handle).hw_handle;
				_retired_resources.push_back({.render_handle = req.render_handle, .hw_handle = handle, .kind = req.kind});
				break;
			}
			}
		}

		if (!command.is_null() && _mesh_context.flush_uploads(command))
			copies_recorded = true;

		if (frame_index == 0x80)
			return copies_recorded;

		SFG_ASSERT(frame_index < BACK_BUFFER_COUNT);

		if (!_pending_texture_region_data_uploads.empty())
		{
			u8* mapped = nullptr;
			u32 cursor = 0;

			backend.map_resource(_texture_region_upload_staging[frame_index], mapped);

			for (request_t& request : _pending_texture_region_data_uploads)
			{
				const u32 source_row_size = static_cast<u32>(request.width) * request.bpp;
				const u32 row_pitch		  = (source_row_size + TEXTURE_REGION_UPLOAD_PITCH_ALIGNMENT - 1u) & ~(TEXTURE_REGION_UPLOAD_PITCH_ALIGNMENT - 1u);
				const u32 offset		  = (cursor + TEXTURE_REGION_UPLOAD_PLACEMENT_ALIGNMENT - 1u) & ~(TEXTURE_REGION_UPLOAD_PLACEMENT_ALIGNMENT - 1u);
				const u32 size			  = row_pitch * static_cast<u32>(request.height);

				SFG_ASSERT(offset + size <= _texture_region_upload_staging_capacity);

				SFG_MEMSET(mapped + offset, 0, size);

				for (u16 row = 0; row < request.height; ++row)
				{
					const u8* source = request.data + static_cast<size_t>(row) * request.src_row_pitch;
					u8*		  target = mapped + offset + static_cast<size_t>(row) * row_pitch;
					if (target != nullptr && source != nullptr)
						SFG_MEMCPY(target, source, source_row_size);
				}

				_texture_upload_queue.add_region({
					.dst_texture   = get_render_thread_resource_entry(_rt_textures, request.dst_texture).hw_handle,
					.src_buffer	   = _texture_region_upload_staging[frame_index],
					.src_offset	   = offset,
					.src_row_pitch = row_pitch,
					.dst_x		   = request.dst_x,
					.dst_y		   = request.dst_y,
					.width		   = request.width,
					.height		   = request.height,
					.bpp		   = request.bpp,
					.dst_mip	   = request.dst_mip,
					.target_states = request.target_states,
				});

				SFG_FREE(request.data);
				request.data = nullptr;
				cursor		 = offset + size;
			}

			backend.unmap_resource(_texture_region_upload_staging[frame_index]);
			_pending_texture_region_data_uploads.resize(0);
		}

		{
			const u8 frame_bit = static_cast<u8>(1u << frame_index);

			for (size_t i = 0; i < _pending_material_parameter_updates.size();)
			{
				material_parameter_update_t& update = _pending_material_parameter_updates[i];

				if ((update.dirty_slots & frame_bit) != 0)
				{
					const gfx_handle_t resource = get_render_thread_resource_entry(_rt_resources, update.parameter_buffers[frame_index]).hw_handle;
					u8*				   mapped	= nullptr;

					backend.map_resource(resource, mapped);
					SFG_MEMCPY(mapped, update.data, update.data_size);
					backend.unmap_resource(resource);

					update.dirty_slots &= static_cast<u8>(~frame_bit);
				}

				if (update.dirty_slots == 0)
				{
					update = _pending_material_parameter_updates.back();
					_pending_material_parameter_updates.pop_back();
					continue;
				}

				++i;
			}
		}

		return copies_recorded;
	}

	void render_resources_t::drain_destroy_requests()
	{
		ZoneScoped;

		SFG_ASSERT(is_render_access_thread());
		SFG_ASSERT(!_texture_upload_queue.has_uploads());
		SFG_ASSERT(!_texture_upload_queue.has_transits());
		SFG_ASSERT(_pending_texture_region_data_uploads.empty());

		const u64 completion_value = _retirement_semaphore.value + 1;
		bool	  signal		   = false;

		for (retired_resource_t& retired : _retired_resources)
		{
			if (retired.completion_value != 0)
				continue;

			retired.completion_value = completion_value;
			signal					 = true;
		}

		if (signal)
		{
			gfx_backend_t& backend		= gfx_backend_t::get();
			_retirement_semaphore.value = completion_value;
			backend.queue_signal(backend.get_queue_gfx(), &_retirement_semaphore.sem, &_retirement_semaphore.value, 1);
		}

		release_retired_resources(false);
	}

	void render_resources_t::release_retired_resources(bool force)
	{
		gfx_backend_t& backend	 = gfx_backend_t::get();
		const u64	   completed = force ? UINT64_MAX : backend.get_completed_semaphore_value(_retirement_semaphore.sem);

		for (size_t i = 0; i < _retired_resources.size();)
		{
			const retired_resource_t retired = _retired_resources[i];

			if (!force)
			{
				if (retired.completion_value == 0 || retired.completion_value > completed)
				{
					++i;
					continue;
				}
			}

			vector_t<render_thread_resource_t>* entries = &_rt_resources;

			switch (retired.kind)
			{
			case request_kind_e::destroy_resource: {
				const auto pending_end = std::remove_if(_pending_material_parameter_updates.begin(), _pending_material_parameter_updates.end(), [&](const material_parameter_update_t& update) {
					return std::find(std::begin(update.parameter_buffers), std::end(update.parameter_buffers), retired.render_handle) != std::end(update.parameter_buffers);
				});

				_pending_material_parameter_updates.erase(pending_end, _pending_material_parameter_updates.end());
				backend.destroy_resource(retired.hw_handle);
				break;
			}
			case request_kind_e::destroy_texture:
				entries = &_rt_textures;
				backend.destroy_texture(retired.hw_handle);
				break;
			case request_kind_e::destroy_sampler:
				entries = &_rt_samplers;
				backend.destroy_sampler(retired.hw_handle);
				break;
			case request_kind_e::destroy_shader:
				entries = &_rt_shaders;
				backend.destroy_shader(retired.hw_handle);
				break;
			case request_kind_e::destroy_mesh:
				_mesh_context.free_mesh(retired.render_handle);
				if (!retired.render_handle.is_null())
					_recycled_handles.enqueue({.handle = retired.render_handle, .kind = retired.kind});
				break;
			default:
				SFG_ASSERT(false);
				break;
			}

			if (retired.kind != request_kind_e::destroy_mesh && !retired.render_handle.is_null())
			{
				const gfx_handle_t handle = remove_render_thread_resource(*entries, retired.render_handle);
				SFG_ASSERT(handle == retired.hw_handle);
				_recycled_handles.enqueue({.handle = retired.render_handle, .kind = retired.kind});
			}

			_retired_resources[i] = _retired_resources.back();
			_retired_resources.pop_back();
		}
	}

	void render_resources_t::set_render_thread_resource(vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle, gfx_handle_t hw_handle, gpu_index_t gpu_index)
	{
		if (resources.size() <= render_handle.index)
			resources.resize(static_cast<size_t>(render_handle.index) + 1);

		render_thread_resource_t& resource = resources[render_handle.index];
		resource						   = {};
		for (gpu_index_t& idx : resource.texture_gpu_indices)
			idx = NULL_GPU_INDEX;
		resource.render_handle = render_handle;
		resource.hw_handle	   = hw_handle;
		resource.gpu_index	   = gpu_index;
	}

	void render_resources_t::set_render_thread_texture(vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle, gfx_handle_t hw_handle, const texture_desc_t& desc)
	{
		set_render_thread_resource(resources, render_handle, hw_handle);

		render_thread_resource_t& resource = resources[render_handle.index];
		SFG_ASSERT(desc.view_count <= TEXTURE_MAX_VIEWS);
		for (u8 i = 0; i < desc.view_count; ++i)
			resource.texture_gpu_indices[i] = gfx_backend_t::get().get_texture_gpu_index(hw_handle, i);
		resource.gpu_index = resource.texture_gpu_indices[0];
	}

	const render_resources_t::render_thread_resource_t& render_resources_t::get_render_thread_resource_entry(const vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle)
	{
		SFG_ASSERT(render_handle.index < resources.size());
		const render_thread_resource_t& resource = resources[render_handle.index];
		SFG_ASSERT(resource.render_handle == render_handle);
		SFG_ASSERT(!resource.hw_handle.is_null());
		return resource;
	}

	gfx_handle_t render_resources_t::remove_render_thread_resource(vector_t<render_thread_resource_t>& resources, render_resource_handle_t render_handle)
	{
		SFG_ASSERT(render_handle.index < resources.size());
		render_thread_resource_t& resource = resources[render_handle.index];
		SFG_ASSERT(resource.render_handle == render_handle);
		const gfx_handle_t hw_handle = resource.hw_handle;
		resource					 = {};
		return hw_handle;
	}

}
