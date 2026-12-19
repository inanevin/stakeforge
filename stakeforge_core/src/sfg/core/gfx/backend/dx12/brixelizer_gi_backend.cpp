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

#include "../../common/brixelizer_gi_backend.hpp"
#include "dx12_backend.hpp"
#include "core/data/hash_map.hpp"
#include "core/gfx/common/commands.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/io/log.hpp"
#include "core/math/aabb.hpp"
#include "core/math/mat4x4.hpp"
#include "core/memory/memory.hpp"
#include "core/memory/memory_tracer.hpp"
#include "core/runtime/engine/perf_metrics.hpp"
#include "core/runtime/project/rendering_project_settings.hpp"

#include "sdk/D3D12MemAlloc.h"
#include <FidelityFX/host/ffx_assert.h>
#include <FidelityFX/host/ffx_brixelizer.h>
#include <FidelityFX/host/ffx_brixelizergi.h>
#include <FidelityFX/host/backends/dx12/ffx_dx12.h>
#include <tracy/Tracy.hpp>

float samplerBlueNoiseErrorDistribution_128x128_OptimizedFor_2d2d2d2d_1spp(int pixel_i, int pixel_j, int sample_index, int sample_dimension);

namespace sfg
{
#define GI_NOISE_FRAMES 16

	static_assert(brixelizer_gi_settings_t::MAX_CASCADES * 3 <= FFX_BRIXELIZER_MAX_CASCADES);

	namespace
	{
		struct brixelizer_memory_tracking_t
		{
			FfxCreateResourceFunc  create_resource	= nullptr;
			FfxDestroyResourceFunc destroy_resource = nullptr;

			static FfxErrorCode on_create_resource(FfxInterface* backend_interface, const FfxCreateResourceDescription* desc, FfxUInt32 context_id, FfxResourceInternal* out_resource)
			{
				const brixelizer_memory_tracking_t& trace  = *(static_cast<brixelizer_memory_tracking_t*>(backend_interface->scratchBuffer) - 1);
				const FfxErrorCode					result = trace.create_resource(backend_interface, desc, context_id, out_resource);

				if (result != FFX_OK)
					return result;

				const FfxResource		  resource		= backend_interface->fpGetResource(backend_interface, *out_resource);
				ID3D12Resource*			  native		= static_cast<ID3D12Resource*>(resource.resource);
				const D3D12_RESOURCE_DESC resource_desc = native->GetDesc();
				const u64				  size			= resource_desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ? resource_desc.Width : dx12_backend_t::get().get_device()->GetResourceAllocationInfo(0, 1, &resource_desc).SizeInBytes;
				SFG_MEMTRACE_ALLOC(native, size);

				if (desc->heapType == FFX_HEAP_TYPE_DEFAULT)
					perf_metrics_t::get().add_vram_usage_bytes(size);

				return result;
			}

			static FfxErrorCode on_destroy_resource(FfxInterface* backend_interface, FfxResourceInternal resource, FfxUInt32 context_id)
			{
				const brixelizer_memory_tracking_t& trace			= *(static_cast<brixelizer_memory_tracking_t*>(backend_interface->scratchBuffer) - 1);
				const FfxResource					native_resource = backend_interface->fpGetResource(backend_interface, resource);
				ID3D12Resource*						native			= static_cast<ID3D12Resource*>(native_resource.resource);

				if (native == nullptr)
					return trace.destroy_resource(backend_interface, resource, context_id);

				D3D12_HEAP_PROPERTIES heap_properties = {};
				D3D12_HEAP_FLAGS	  heap_flags	  = D3D12_HEAP_FLAG_NONE;
				const HRESULT		  heap_result	  = native->GetHeapProperties(&heap_properties, &heap_flags);

				if (FAILED(heap_result))
				{
					SFG_ERR("Brixelizer resource heap query failed: {0}", static_cast<u32>(heap_result));
					return FFX_ERROR_BACKEND_API_ERROR;
				}

				const D3D12_RESOURCE_DESC resource_desc = native->GetDesc();
				const u64				  size			= resource_desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ? resource_desc.Width : dx12_backend_t::get().get_device()->GetResourceAllocationInfo(0, 1, &resource_desc).SizeInBytes;
				const FfxErrorCode		  result		= trace.destroy_resource(backend_interface, resource, context_id);

				if (result == FFX_OK)
				{
					SFG_MEMTRACE_DEALLOC(native);

					if (heap_properties.Type == D3D12_HEAP_TYPE_DEFAULT)
						perf_metrics_t::get().subtract_vram_usage_bytes(size);
				}

				return result;
			}
		};

		bool check_brixelizer_result(FfxErrorCode error)
		{
			if (error == FFX_OK)
				return true;

			SFG_ERR("Brixelizer SDK failed with error {0}; GI disabled for this view", static_cast<u32>(error));
			return false;
		}

		FfxResource wrap_gi_texture(gfx_handle_t texture)
		{
			ID3D12Resource* native = dx12_backend_t::get().get_texture_allocation(texture)->GetResource();
			return ffxGetResourceDX12(native, ffxGetResourceDescriptionDX12(native), nullptr, FFX_RESOURCE_STATE_COMPUTE_READ);
		}

		struct brixelizer_resource_t
		{
			FfxResource			 resource	= {};
			D3D12MA::Allocation* allocation = nullptr;

			bool create(const D3D12_RESOURCE_DESC& desc, const wchar_t* name)
			{
				const D3D12MA::ALLOCATION_DESC allocation_desc{.HeapType = D3D12_HEAP_TYPE_DEFAULT};
				const bool					   buffer		 = desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER;
				const D3D12_RESOURCE_STATES	   initial_state = buffer ? D3D12_RESOURCE_STATE_COMMON : D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
				const HRESULT				   result		 = dx12_backend_t::get().get_allocator()->CreateResource(&allocation_desc, &desc, initial_state, nullptr, &allocation, IID_NULL, nullptr);

				if (FAILED(result))
				{
					SFG_ERR("Brixelizer resource allocation failed: {0}", static_cast<u32>(result));
					return false;
				}

				SFG_MEMTRACE_ALLOC(allocation, allocation->GetSize());
				perf_metrics_t::get().add_vram_usage_bytes(allocation->GetSize());

				resource = ffxGetResourceDX12(allocation->GetResource(), ffxGetResourceDescriptionDX12(allocation->GetResource()), name, buffer ? FFX_RESOURCE_STATE_COMMON : FFX_RESOURCE_STATE_COMPUTE_READ);

				if (buffer)
					resource.description.stride = sizeof(u32);

				return true;
			}

			void release()
			{
				if (allocation != nullptr)
				{
					SFG_MEMTRACE_DEALLOC(allocation);
					perf_metrics_t::get().subtract_vram_usage_bytes(allocation->GetSize());
					allocation->Release();
				}

				allocation = nullptr;
				resource   = {};
			}
		};

		struct brixelizer_buffer_t
		{
			D3D12MA::Allocation* allocation	   = nullptr;
			gpu_index_t			 index		   = FFX_BRIXELIZER_INVALID_ID;
			u32					 references	   = 0;
			u32					 retired_frame = 0;
		};
	}

	struct brixelizer_gi_backend_state_t
	{
		FfxBrixelizerContext				 brixelizer							= {};
		FfxBrixelizerGIContext				 gi									= {};
		FfxInterface						 backend_interface					= {};
		FfxBrixelizerBakedUpdateDescription	 baked_update						= {};
		brixelizer_resource_t				 atlas								= {};
		brixelizer_resource_t				 brick_aabbs						= {};
		brixelizer_resource_t				 trees[FFX_BRIXELIZER_MAX_CASCADES] = {};
		brixelizer_resource_t				 maps[FFX_BRIXELIZER_MAX_CASCADES]	= {};
		brixelizer_resource_t				 scratch							= {};
		brixelizer_resource_t				 environment						= {};
		hash_map_t<u32, brixelizer_buffer_t> buffers							= {};
		void*								 host_scratch						= nullptr;
		size_t								 scratch_capacity					= 0;
		brixelizer_gi_settings_t			 config								= {};
		gfx_handle_t						 noise								= {};
		gfx_handle_t						 noise_upload						= {};
		u32									 frame								= 0;
		bool								 brixelizer_created					= false;
		bool								 gi_created							= false;
		bool								 environment_uploaded				= false;

		bool init(vec2u16_t resolution, const brixelizer_gi_settings_t& gi_config)
		{
			config = gi_config;
			ffxAssertSetPrintingCallback([](const char* message) { SFG_ERR("FidelityFX: {0}", message); });
			dx12_backend_t& backend = dx12_backend_t::get();

			// hook the sdk up to our device
			D3D12_FEATURE_DATA_SHADER_MODEL shader_model{D3D_SHADER_MODEL_6_6};
			const HRESULT					feature_result = backend.get_device()->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &shader_model, sizeof(shader_model));

			if (FAILED(feature_result))
			{
				SFG_ERR("Shader model query failed: {0}", static_cast<u32>(feature_result));
				return false;
			}

			if (shader_model.HighestShaderModel < D3D_SHADER_MODEL_6_6)
			{
				SFG_ERR("Brixelizer GI requires Shader Model 6.6");
				return false;
			}

			const size_t host_size	= ffxGetScratchMemorySizeDX12(2);
			const size_t trace_size = sizeof(brixelizer_memory_tracking_t);
			host_scratch			= SFG_MALLOC(trace_size + host_size);

			if (host_scratch == nullptr)
			{
				SFG_ERR("Brixelizer host allocation failed ({0} bytes)", host_size);
				return false;
			}

			void* backend_scratch = static_cast<u8*>(host_scratch) + trace_size;
			SFG_MEMSET(backend_scratch, 0, host_size);
			const bool interface_created = check_brixelizer_result(ffxGetInterfaceDX12(&backend_interface, ffxGetDeviceDX12(backend.get_device()), backend_scratch, host_size, 2));

			if (!interface_created)
				return false;

			std::construct_at(static_cast<brixelizer_memory_tracking_t*>(host_scratch),
							  brixelizer_memory_tracking_t{
								  .create_resource	= backend_interface.fpCreateResource,
								  .destroy_resource = backend_interface.fpDestroyResource,
							  });

			backend_interface.fpCreateResource	= brixelizer_memory_tracking_t::on_create_resource;
			backend_interface.fpDestroyResource = brixelizer_memory_tracking_t::on_destroy_resource;

			// build the geometry cascades, from fine to coarse
			FfxBrixelizerContextDescription desc{.numCascades = config.cascade_count};
			desc.backendInterface = backend_interface;
			f32 voxel_size		  = config.voxel_size;

			for (u32 i = 0; i < config.cascade_count; ++i)
			{
				desc.cascadeDescs[i] = {.flags = static_cast<FfxBrixelizerCascadeFlag>(FFX_BRIXELIZER_CASCADE_STATIC | FFX_BRIXELIZER_CASCADE_DYNAMIC), .voxelSize = voxel_size};
				voxel_size *= 2.0f;
			}

			brixelizer_created = check_brixelizer_result(ffxBrixelizerContextCreate(&desc, &brixelizer));

			if (!brixelizer_created)
				return false;

			// these stay alive for the whole gi context
			const D3D12_RESOURCE_DESC atlas_desc =
				CD3DX12_RESOURCE_DESC::Tex3D(DXGI_FORMAT_R8_UNORM, FFX_BRIXELIZER_STATIC_CONFIG_SDF_ATLAS_SIZE, FFX_BRIXELIZER_STATIC_CONFIG_SDF_ATLAS_SIZE, FFX_BRIXELIZER_STATIC_CONFIG_SDF_ATLAS_SIZE, 1, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

			if (!atlas.create(atlas_desc, L"GI distance atlas"))
				return false;

			if (!brick_aabbs.create(CD3DX12_RESOURCE_DESC::Buffer(FFX_BRIXELIZER_BRICK_AABBS_SIZE, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS), L"GI brick AABBs"))
				return false;

			for (u32 i = 0; i < config.cascade_count * 3u; ++i)
			{
				if (!trees[i].create(CD3DX12_RESOURCE_DESC::Buffer(FFX_BRIXELIZER_CASCADE_AABB_TREE_SIZE, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS), L"GI cascade tree"))
					return false;

				if (!maps[i].create(CD3DX12_RESOURCE_DESC::Buffer(FFX_BRIXELIZER_CASCADE_BRICK_MAP_SIZE, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS), L"GI cascade map"))
					return false;
			}

			// budget for the sdk's maximum jobs and instances before geometry is registered
			FfxBrixelizerRawContext* raw_context   = nullptr;
			const bool				 context_ready = check_brixelizer_result(ffxBrixelizerGetRawContext(&brixelizer, &raw_context));

			if (!context_ready)
				return false;

			const FfxBrixelizerRawCascadeUpdateDescription scratch_desc{
				.maxReferences	  = config.max_triangle_references,
				.triangleSwapSize = config.triangle_swap_size_mb << 20,
				.maxBricksPerBake = config.max_bricks_per_bake,
				.numJobs		  = 4u * FFX_BRIXELIZER_MAX_INSTANCES,
			};

			const bool scratch_sized = check_brixelizer_result(ffxBrixelizerRawContextGetScratchMemorySize(raw_context, &scratch_desc, &scratch_capacity));

			if (!scratch_sized)
				return false;

			if (!scratch.create(CD3DX12_RESOURCE_DESC::Buffer(scratch_capacity, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS), L"GI bake scratch"))
				return false;

			if (!environment.create(CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R32G32_FLOAT, 1, 1, 6, 1), L"GI black environment"))
				return false;

			environment.resource.description.type = FFX_RESOURCE_TYPE_TEXTURE_CUBE;

			buffers.reserve(1024);

			// prepare the noise frames once, then upload one each frame
			texture_desc_t noise_desc{
				.texture_format = format_e::r32g32_sfloat,
				.initial_states = resource_state_non_ps_resource,
				.size			= {128, 128},
				.flags			= tf_is_2d | tf_sampled,
				.views			= {{.type = view_type_e::sampled}},
				.view_count		= 1,
			};

			noise_desc.set_name("gi_blue_noise");
			noise = backend.create_texture(noise_desc);

			if (noise.is_null())
			{
				SFG_ERR("Failed to create GI noise texture");
				return false;
			}

			noise_upload = backend.create_resource({.size = GI_NOISE_FRAMES * 128 * 128 * 8 + 6 * 512, .flags = rf_cpu_visible, .debug_name = "gi_noise_upload"});

			if (noise_upload.is_null())
			{
				SFG_ERR("Failed to create GI noise upload buffer");
				return false;
			}

			u8* noise_data = nullptr;
			backend.map_resource(noise_upload, noise_data);
			f32* noise_samples = reinterpret_cast<f32*>(noise_data);

			for (u32 n = 0; n < GI_NOISE_FRAMES; ++n)
				for (u32 y = 0; y < 128; ++y)
					for (u32 x = 0; x < 128; ++x)
						for (u32 c = 0; c < 2; ++c)
							noise_samples[((n * 128 + y) * 128 + x) * 2 + c] = samplerBlueNoiseErrorDistribution_128x128_OptimizedFor_2d2d2d2d_1spp(x, y, n, c);

			SFG_MEMSET(noise_data + GI_NOISE_FRAMES * 128 * 128 * 8, 0, 6 * 512);

			const FfxBrixelizerGIInternalResolution resolutions[] = {
				FFX_BRIXELIZER_GI_INTERNAL_RESOLUTION_NATIVE,
				FFX_BRIXELIZER_GI_INTERNAL_RESOLUTION_75_PERCENT,
				FFX_BRIXELIZER_GI_INTERNAL_RESOLUTION_50_PERCENT,
				FFX_BRIXELIZER_GI_INTERNAL_RESOLUTION_25_PERCENT,
			};

			const FfxBrixelizerGIContextDescription gi_desc{
				.flags				= FFX_BRIXELIZER_GI_FLAG_DEPTH_INVERTED,
				.internalResolution = resolutions[static_cast<u8>(config.resolution)],
				.displaySize		= {resolution.x, resolution.y},
				.backendInterface	= backend_interface,
			};

			gi_created = check_brixelizer_result(ffxBrixelizerGIContextCreate(&gi, &gi_desc));

			if (!gi_created)
				return false;

			const u32 resolution_percent[] = {100, 75, 50, 25};

			SFG_INFO("Brixelizer GI enabled: {0}x{1}, {2}% resolution, {3} cascades, {4} MiB bake scratch",
					 resolution.x,
					 resolution.y,
					 resolution_percent[static_cast<u8>(config.resolution)],
					 static_cast<u32>(config.cascade_count),
					 (scratch_capacity + (1u << 20) - 1) >> 20);

			return true;
		}

		bool register_buffer(gfx_handle_t handle, gpu_index_t& index)
		{
			const u32 key				= (static_cast<u32>(handle.generation) << 16) | handle.index;
			auto [it, inserted]			= buffers.try_emplace(key);
			brixelizer_buffer_t& buffer = it->second;
			if (inserted)
			{
				buffer.allocation = dx12_backend_t::get().get_resource_allocation(handle);
				buffer.allocation->AddRef();

				ID3D12Resource* native		= buffer.allocation->GetResource();
				FfxResource		resource	= ffxGetResourceDX12(native, ffxGetResourceDescriptionDX12(native), nullptr, FFX_RESOURCE_STATE_GENERIC_READ);
				resource.description.stride = sizeof(u32);
				const FfxBrixelizerBufferDescription desc{.buffer = resource, .outIndex = &buffer.index};
				const bool							 registered = check_brixelizer_result(ffxBrixelizerRegisterBuffers(&brixelizer, &desc, 1));
				if (!registered)
				{
					buffer.allocation->Release();
					buffers.erase(it);
					return false;
				}
			}

			++buffer.references;
			index = buffer.index;
			return true;
		}

		void release_buffer(gfx_handle_t handle)
		{
			const u32			 key	= (static_cast<u32>(handle.generation) << 16) | handle.index;
			brixelizer_buffer_t& buffer = buffers.at(key);
			SFG_ASSERT(buffer.references != 0);
			--buffer.references;

			if (buffer.references == 0)
				buffer.retired_frame = frame;
		}

		void uninit()
		{
			// init can fail partway through, so only release what was created
			if (gi_created)
				check_brixelizer_result(ffxBrixelizerGIContextDestroy(&gi));

			if (brixelizer_created)
				check_brixelizer_result(ffxBrixelizerContextDestroy(&brixelizer));

			for (const auto& entry : buffers)
				entry.second.allocation->Release();

			atlas.release();
			brick_aabbs.release();
			scratch.release();
			environment.release();

			for (u32 i = 0; i < config.cascade_count * 3u; ++i)
			{
				trees[i].release();
				maps[i].release();
			}

			dx12_backend_t& backend = dx12_backend_t::get();

			if (!noise.is_null())
				backend.destroy_texture(noise);

			if (!noise_upload.is_null())
				backend.destroy_resource(noise_upload);

			SFG_FREE(host_scratch);
		}
	};

	brixelizer_gi_backend_t::~brixelizer_gi_backend_t()
	{
		if (_state != nullptr)
			uninit();
	}

	bool brixelizer_gi_backend_t::init(vec2u16_t resolution, const brixelizer_gi_settings_t& config)
	{
		_state				   = new brixelizer_gi_backend_state_t{};
		const bool initialized = _state->init(resolution, config);
		if (!initialized)
			uninit();

		return initialized;
	}

	void brixelizer_gi_backend_t::uninit()
	{
		_state->uninit();
		delete _state;
		_state = nullptr;
	}

	bool brixelizer_gi_backend_t::begin_frame(u32 frame)
	{
		ZoneScoped;

		brixelizer_gi_backend_state_t& state = *_state;
		state.frame							 = frame;

		// don't recycle sdk buffer slots while older frames can still use them
		for (auto it = state.buffers.begin(); it != state.buffers.end();)
		{
			const brixelizer_buffer_t& buffer = it->second;
			if (buffer.references != 0 || frame - buffer.retired_frame < BACK_BUFFER_COUNT)
			{
				++it;
				continue;
			}

			const bool unregistered = check_brixelizer_result(ffxBrixelizerUnregisterBuffers(&state.brixelizer, &buffer.index, 1));
			if (!unregistered)
				return false;

			buffer.allocation->Release();
			state.buffers.erase(it++);
		}

		return true;
	}

	bool brixelizer_gi_backend_t::create_instance(const brixelizer_gi_instance_desc_t& desc, brixelizer_gi_instance_t& instance)
	{
		ZoneScoped;

		brixelizer_gi_backend_state_t&	 state = *_state;
		FfxBrixelizerInstanceDescription sdk_desc{};
		sdk_desc.maxCascade = state.config.cascade_count - 1;
		sdk_desc.flags		= desc.dynamic ? FFX_BRIXELIZER_INSTANCE_FLAG_DYNAMIC : FFX_BRIXELIZER_INSTANCE_FLAG_NONE;

		// keep the native mesh buffers alive until the sdk is finished with them
		const bool vertex_registered = state.register_buffer(desc.vertex_buffer, sdk_desc.vertexBuffer);

		if (!vertex_registered)
			return false;

		const bool index_registered = state.register_buffer(desc.index_buffer, sdk_desc.indexBuffer);

		if (!index_registered)
		{
			state.release_buffer(desc.vertex_buffer);
			return false;
		}

		sdk_desc.vertexBufferOffset = desc.start_vertex * desc.vertex_stride;
		sdk_desc.indexBufferOffset	= desc.start_index * desc.index_stride;
		const u64 vertex_bytes		= dx12_backend_t::get().get_resource_allocation(desc.vertex_buffer)->GetResource()->GetDesc().Width;
		sdk_desc.vertexCount		= static_cast<u32>(vertex_bytes / desc.vertex_stride) - desc.start_vertex;
		sdk_desc.vertexStride		= desc.vertex_stride;
		sdk_desc.vertexFormat		= FFX_SURFACE_FORMAT_R32G32B32_FLOAT;
		sdk_desc.indexFormat		= desc.index_stride == 2 ? FFX_INDEX_TYPE_UINT16 : FFX_INDEX_TYPE_UINT32;
		sdk_desc.triangleCount		= desc.index_count / 3;
		u32 id						= brixelizer_gi_instance_t::INVALID_ID;
		sdk_desc.outInstanceID		= desc.dynamic ? nullptr : &id;

		for (u32 row = 0; row < 3; ++row)
			for (u32 col = 0; col < 4; ++col)
				sdk_desc.transform[row * 4 + col] = desc.transform.m[col * 4 + row];

		// the sdk needs bounds after the instance transform
		const vec3f_t center			  = (desc.bounds.bounds_min + desc.bounds.bounds_max) * 0.5f;
		const vec3f_t extent			  = desc.bounds.bounds_half_extent;
		const vec3f_t world_center		  = desc.transform * center;
		const f32	  center_components[] = {world_center.x, world_center.y, world_center.z};

		for (u32 axis = 0; axis < 3; ++axis)
		{
			const f32 radius		= std::abs(desc.transform.m[axis]) * extent.x + std::abs(desc.transform.m[axis + 4]) * extent.y + std::abs(desc.transform.m[axis + 8]) * extent.z;
			sdk_desc.aabb.min[axis] = center_components[axis] - radius;
			sdk_desc.aabb.max[axis] = center_components[axis] + radius;
		}

		const bool created = check_brixelizer_result(ffxBrixelizerCreateInstances(&state.brixelizer, &sdk_desc, 1));

		if (!created)
		{
			state.release_buffer(desc.vertex_buffer);
			state.release_buffer(desc.index_buffer);
			return false;
		}

		if (desc.dynamic)
		{
			state.release_buffer(desc.vertex_buffer);
			state.release_buffer(desc.index_buffer);
			instance = {};
		}
		else
			instance = {.vertex_buffer = desc.vertex_buffer, .index_buffer = desc.index_buffer, .id = id};

		return true;
	}

	bool brixelizer_gi_backend_t::destroy_instance(brixelizer_gi_instance_t& instance)
	{
		ZoneScoped;

		brixelizer_gi_backend_state_t& state	 = *_state;
		const bool					   destroyed = check_brixelizer_result(ffxBrixelizerDeleteInstances(&state.brixelizer, &instance.id, 1));
		if (!destroyed)
			return false;

		state.release_buffer(instance.vertex_buffer);
		state.release_buffer(instance.index_buffer);
		instance = {};
		return true;
	}

	bool brixelizer_gi_backend_t::dispatch(gfx_handle_t command, const brixelizer_gi_dispatch_t& desc)
	{
		ZoneScoped;

		brixelizer_gi_backend_state_t& state   = *_state;
		dx12_backend_t&				   backend = dx12_backend_t::get();
		ID3D12GraphicsCommandList4*	   native  = backend.get_gfx_cmd_list(command);

		// upload this frame's noise through the normal backend commands
		const barrier_t noise_write{.from_states = resource_state_non_ps_resource, .to_states = resource_state_copy_dest, .texture = state.noise, .flags = baf_is_texture};
		backend.cmd_barrier(command, {.barriers = &noise_write, .barrier_count = 1});

		backend.cmd_copy_buffer_region_to_texture(command,
												  {
													  .src_buffer	 = state.noise_upload,
													  .dst_texture	 = state.noise,
													  .src_offset	 = static_cast<u64>(state.frame % GI_NOISE_FRAMES) * 128 * 128 * 8,
													  .src_row_pitch = 1024,
													  .width		 = 128,
													  .height		 = 128,
													  .bpp			 = 8,
												  });

		const barrier_t noise_read{.from_states = resource_state_copy_dest, .to_states = resource_state_non_ps_resource, .texture = state.noise, .flags = baf_is_texture};
		backend.cmd_barrier(command, {.barriers = &noise_read, .barrier_count = 1});

		// the sdk-only cubemap stays black until we add sky input
		if (!state.environment_uploaded)
		{
			D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(state.environment.allocation->GetResource(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
			native->ResourceBarrier(1, &barrier);

			for (u32 face = 0; face < 6; ++face)
			{
				const D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{.Offset = GI_NOISE_FRAMES * 128 * 128 * 8 + face * 512, .Footprint = {DXGI_FORMAT_R32G32_FLOAT, 1, 1, 1, 256}};
				const CD3DX12_TEXTURE_COPY_LOCATION		 source(backend.get_resource_allocation(state.noise_upload)->GetResource(), footprint);
				const CD3DX12_TEXTURE_COPY_LOCATION		 destination(state.environment.allocation->GetResource(), face);
				native->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
			}

			std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
			native->ResourceBarrier(1, &barrier);
			state.environment_uploaded = true;
		}

		// update the distance field around the camera
		FfxBrixelizerUpdateDescription update{};
		update.resources.sdfAtlas	= state.atlas.resource;
		update.resources.brickAABBs = state.brick_aabbs.resource;

		for (u32 i = 0; i < state.config.cascade_count * 3u; ++i)
			update.resources.cascadeResources[i] = {.aabbTree = state.trees[i].resource, .brickMap = state.maps[i].resource};

		update.frameIndex		= state.frame;
		update.sdfCenter[0]		= desc.camera_position.x;
		update.sdfCenter[1]		= desc.camera_position.y;
		update.sdfCenter[2]		= desc.camera_position.z;
		update.maxReferences	= state.config.max_triangle_references;
		update.triangleSwapSize = state.config.triangle_swap_size_mb << 20;
		update.maxBricksPerBake = state.config.max_bricks_per_bake;

		size_t scratch_size			= 0;
		update.outScratchBufferSize = &scratch_size;

		{
			ZoneScopedN("ffxBrixelizerBakeUpdate");

			const bool baked = check_brixelizer_result(ffxBrixelizerBakeUpdate(&state.brixelizer, &update, &state.baked_update));

			if (!baked)
				return false;
		}

		if (scratch_size > state.scratch_capacity)
		{
			SFG_ERR("Brixelizer bake requires {0} bytes, exceeding its {1} byte budget", scratch_size, state.scratch_capacity);
			return false;
		}

		{
			ZoneScopedN("ffxBrixelizerUpdate");

			BEGIN_DEBUG_EVENT((&backend), command, "brixelizer_sdf_update");
			const bool updated = check_brixelizer_result(ffxBrixelizerUpdate(&state.brixelizer, &state.baked_update, state.scratch.resource, ffxGetCommandListDX12(native)));
			END_DEBUG_EVENT((&backend), command);

			if (!updated)
				return false;
		}

		// feed the gbuffer and last frame's lighting into amd's gi passes
		FfxBrixelizerGIDispatchDescription dispatch{};
		SFG_MEMCPY(dispatch.view, desc.view.m, sizeof(dispatch.view));
		SFG_MEMCPY(dispatch.projection, desc.projection.m, sizeof(dispatch.projection));
		SFG_MEMCPY(dispatch.prevView, desc.previous_view.m, sizeof(dispatch.prevView));
		SFG_MEMCPY(dispatch.prevProjection, desc.previous_projection.m, sizeof(dispatch.prevProjection));
		dispatch.cameraPosition[0] = desc.camera_position.x;
		dispatch.cameraPosition[1] = desc.camera_position.y;
		dispatch.cameraPosition[2] = desc.camera_position.z;

		dispatch.startCascade		   = state.config.cascade_count * 2u;
		dispatch.endCascade			   = state.config.cascade_count * 3u - 1;
		dispatch.rayPushoff			   = desc.diffuse_ray_pushoff;
		dispatch.sdfSolveEps		   = 0.5f;
		dispatch.specularRayPushoff	   = desc.specular_ray_pushoff;
		dispatch.specularSDFSolveEps   = 0.5f;
		dispatch.tMin				   = 0.0f;
		dispatch.tMax				   = desc.max_ray_distance;
		dispatch.normalsUnpackMul	   = 1.0f;
		dispatch.isRoughnessPerceptual = true;
		dispatch.roughnessChannel	   = 1;
		dispatch.roughnessThreshold	   = desc.specular_roughness_threshold;
		dispatch.motionVectorScale	   = {1.0f, 1.0f};

		dispatch.depth							 = wrap_gi_texture(desc.depth);
		dispatch.normal							 = wrap_gi_texture(desc.normals);
		dispatch.roughness						 = wrap_gi_texture(desc.roughness);
		dispatch.motionVectors					 = wrap_gi_texture(desc.motion);
		dispatch.historyDepth					 = wrap_gi_texture(desc.history_depth);
		dispatch.historyNormal					 = wrap_gi_texture(desc.history_normals);
		dispatch.prevLitOutput					 = wrap_gi_texture(desc.history_light);
		dispatch.noiseTexture					 = wrap_gi_texture(state.noise);
		dispatch.environmentMap					 = desc.environment.is_null() ? state.environment.resource : wrap_gi_texture(desc.environment);
		dispatch.environmentMap.description.type = FFX_RESOURCE_TYPE_TEXTURE_CUBE;
		dispatch.environmentMapIntensity		 = desc.environment.is_null() ? 0.0f : desc.environment_map_intensity;

		dispatch.sdfAtlas	 = state.atlas.resource;
		dispatch.bricksAABBs = state.brick_aabbs.resource;

		for (u32 i = 0; i < state.config.cascade_count * 3u; ++i)
		{
			dispatch.cascadeAABBTrees[i] = state.trees[i].resource;
			dispatch.cascadeBrickMaps[i] = state.maps[i].resource;
		}

		dispatch.outputDiffuseGI  = wrap_gi_texture(desc.diffuse);
		dispatch.outputSpecularGI = wrap_gi_texture(desc.specular);

		const bool context_ready = check_brixelizer_result(ffxBrixelizerGetRawContext(&state.brixelizer, &dispatch.brixelizerContext));

		if (!context_ready)
			return false;

		{
			ZoneScopedN("ffxBrixelizerGIContextDispatch");

			BEGIN_DEBUG_EVENT((&backend), command, "brixelizer_gi_dispatch");
			const bool dispatched = check_brixelizer_result(ffxBrixelizerGIContextDispatch(&state.gi, &dispatch, ffxGetCommandListDX12(native)));
			END_DEBUG_EVENT((&backend), command);
			return dispatched;
		}
	}
}
