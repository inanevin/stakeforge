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

#include "core/gfx/backend/dx12/dx12_backend_config.hpp"
#include "core/gfx/backend/dx12/dx12_heap.hpp"
#include "core/gfx/backend/dx12/sdk/d3dx12.h"
#include "core/common/size_definitions.hpp"
#include "core/gfx/common/gfx_constants.hpp"
#include "core/common/perf_metric.hpp"
#include "core/gfx/common/descriptor_handle.hpp"
#include "core/gfx/common/barrier_description.hpp"
#include "core/data/vector.hpp"
#include "core/data/frame_vector.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/data/span.hpp"
#include "core/data/string.hpp"
#include "core/data/bitmask.hpp"
#include "core/memory/dynamic_gen_pool.hpp"
#include <wrl/client.h>
#include <dxgi1_6.h>

namespace D3D12MA
{
	class Allocator;
	class Allocation;
} // namespace D3D12MA

struct IDxcLibrary;
struct IDXGISwapChain3;
struct IDXGIAdapter1;

namespace sfg
{
	struct resource_desc_t;
	struct texture_desc_t;
	struct sampler_desc_t;
	struct swapchain_desc_t;
	struct swapchain_recreate_desc_t;
	struct shader_desc_t;
	struct bind_group_desc_t;
	struct command_buffer_desc_t;
	struct indirect_signature_desc_t;
	struct queue_desc_t;
	struct bind_group_update_desc_t;
	struct bind_layout_desc_t;
	struct bind_layout_pointer_param_t;
	struct bind_group_pointer_t;
	struct shader_blob_t;
	struct command_begin_render_pass_t;
	struct command_begin_render_pass_depth_t;
	struct command_begin_render_pass_depth_only_t;
	struct command_begin_render_pass_swapchain_t;
	struct command_begin_render_pass_swapchain_depth_t;
	struct command_end_render_pass_t;
	struct command_set_scissors_t;
	struct command_set_viewport_t;
	struct command_bind_pipeline_t;
	struct command_bind_pipeline_compute_t;
	struct command_draw_instanced_t;
	struct command_draw_indexed_instanced_t;
	struct command_execute_indirect_t;
	struct command_bind_vertex_buffers_t;
	struct command_bind_index_buffers_t;
	struct command_copy_resource_t;
	struct command_copy_resource_region_t;
	struct command_copy_buffer_to_texture_t;
	struct command_copy_buffer_region_to_texture_t;
	struct command_copy_texture_to_buffer_t;
	struct command_copy_texture_to_texture_t;
	struct command_bind_constants_t;
	struct command_bind_layout_t;
	struct command_bind_layout_compute_t;
	struct command_bind_group_t;
	struct command_dispatch_t;
	struct command_barrier_t;

#ifdef SFG_PROFILE
#define BEGIN_DEBUG_EVENT(backend, CMD_BUF, LABEL) backend->cmd_begin_event(CMD_BUF, LABEL)
#define END_DEBUG_EVENT(backend, CMD_BUF)		   backend->cmd_end_event(CMD_BUF)
#else
#define BEGIN_DEBUG_EVENT(backend, CMD_BUF, LABEL)
#define END_DEBUG_EVENT(backend, CMD_BUF)
#endif

	/// <summary>
	/// Direct3D 12 graphics backend singleton owning the device, descriptor heaps, queues, command buffers, and GPU resource pools.
	/// Accessible cross-platform via the <see cref="gfx_backend"/> alias.
	/// </summary>
	class SFG_API dx12_backend_t final
	{
	private:
		struct resource_t
		{
			D3D12MA::Allocation* ptr						= nullptr;
			gfx_handle_t		 descriptor_index			= {};
			gfx_handle_t		 descriptor_index_secondary = {};
			u32					 size						= 0;
			bool				 is_vram					= false;
		};

		struct texture_view_t
		{
			gfx_handle_t handle = {};
			u8			 type	= 0;
		};

		struct texture_t
		{
			D3D12MA::Allocation* ptr = nullptr;
			texture_view_t		 views[TEXTURE_MAX_VIEWS];
			gfx_handle_t		 shared_handle = {};
			u32					 state		   = resource_state_common;
			u8					 format		   = 0;
			u8					 view_count	   = 0;
			u8					 mip_levels	   = 1;
			u8					 array_length  = 1;
		};

		struct texture_shared_handle_t
		{
			HANDLE handle = 0;
		};

		struct sampler_t
		{
			gfx_handle_t descriptor_index = {};
		};

		struct swapchain_t
		{
			Microsoft::WRL::ComPtr<IDXGISwapChain3> ptr = NULL;
			Microsoft::WRL::ComPtr<ID3D12Resource>	textures[BACK_BUFFER_COUNT];
			u64										size						   = 0;
			gfx_handle_t							rtv_indices[BACK_BUFFER_COUNT] = {};
			u8										format						   = 0;
			u8										image_index					   = 0;
			u8										vsync						   = 0;
			u8										tearing						   = 0;
			HANDLE									frame_latency_waitable		   = NULL;
		};

		struct semaphore_t
		{
			Microsoft::WRL::ComPtr<ID3D12Fence> ptr = nullptr;
		};

		struct shader_t
		{
			Microsoft::WRL::ComPtr<ID3D12PipelineState> ptr			   = nullptr;
			Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature = nullptr;
			u8											topology	   = 0;
			u8											owns_root_sig  = 0;
		};

		struct indirect_signature_t
		{
			Microsoft::WRL::ComPtr<ID3D12CommandSignature> signature = nullptr;
		};

		struct group_binding_t
		{
			u8*			 constants		  = nullptr;
			gfx_handle_t descriptor_index = {};
			u32			 root_param_index = 0;
			u8			 binding_type	  = 0;
			u8			 count			  = 0;
		};

		struct bind_group_t
		{
			vector_t<group_binding_t> bindings;
		};

		struct command_buffer_t
		{
			Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList4> ptr;
			Microsoft::WRL::ComPtr<ID3D12QueryHeap>			   gpu_timing_heap		= nullptr;
			u64												   gpu_timing_frequency = 0;
			gfx_handle_t									   gpu_timing_readback	= {};
			gpu_timing_queue_e								   gpu_timing_queue		= gpu_timing_queue_e::none;
			bool											   timings_collected	= true;
			gfx_handle_t									   allocator			= {};
		};

		struct command_allocator_t
		{
			Microsoft::WRL::ComPtr<ID3D12CommandAllocator> ptr;
		};

		struct queue_t
		{
			Microsoft::WRL::ComPtr<ID3D12CommandQueue> ptr;
			u64										   timestamp_frequency = 0;
		};

		struct bind_layout_t
		{
			Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature = nullptr;
		};

	public:
		dx12_backend_t()								 = default;
		~dx12_backend_t()								 = default;
		dx12_backend_t(const dx12_backend_t&)			 = delete;
		dx12_backend_t& operator=(const dx12_backend_t&) = delete;

		/// <summary>Returns the process-wide <see cref="dx12_backend_t"/> singleton instance.</summary>
		inline static dx12_backend_t& get()
		{
			static dx12_backend_t instance;
			return instance;
		}

		/// <summary>[Engine Internal] Initializes the DXGI factory, D3D12 device, D3D12MA allocator, descriptor heaps, and default queues.</summary>
		bool init(const dx12_backend_config_t& config = {});

		/// <summary>[Engine Internal] Releases all queues, descriptor heaps, allocator, device, and pools. Caller must wait for GPU idle first.</summary>
		void uninit();

		/// <summary>Resets a graphics or compute command buffer and its backing allocator, and binds the global shader-visible descriptor heaps.</summary>
		void reset_command_buffer(gfx_handle_t cmd_buffer);

		/// <summary>Resets a transfer/copy command buffer and its backing allocator without binding descriptor heaps.</summary>
		void reset_command_buffer_transfer(gfx_handle_t cmd_buffer);

		/// <summary>Resolves any GPU timing queries and closes <paramref name="cmd_buffer"/> so it can be submitted via <see cref="submit_commands"/>.</summary>
		void close_command_buffer(gfx_handle_t cmd_buffer);

		/// <summary>Submits up to 32 closed command buffers for execution on <paramref name="queue_t"/>.</summary>
		void submit_commands(gfx_handle_t queue_t, const gfx_handle_t* commands, u8 commands_count);

		/// <summary>Enqueues GPU-side fence waits on <paramref name="queue_t"/> for each semaphore/value pair.</summary>
		void queue_wait(gfx_handle_t queue_t, const gfx_handle_t* semaphores, const u64* semaphore_values, u8 semaphore_count);

		/// <summary>Enqueues GPU-side fence signals on <paramref name="queue_t"/> for each semaphore/value pair once prior work completes.</summary>
		void queue_signal(gfx_handle_t queue_t, const gfx_handle_t* semaphores, const u64* semaphore_values, u8 semaphore_count);

		/// <summary>Presents each swapchain in <paramref name="swapchains"/> according to its configured VSync and tearing flags.</summary>
		void present(const gfx_handle_t* swapchains, u8 swapchain_count);

		/// <summary>Queries and updates the current back-buffer index (0 .. <c>BACK_BUFFER_COUNT - 1</c>) of <paramref name="swapchain_t"/>.</summary>
		u8 get_back_buffer_index(gfx_handle_t swapchain_t);

		/// <summary>Blocks the calling CPU thread until the swapchain's frame-latency waitable object signals (no-op unless waitable swapchains are enabled).</summary>
		void wait_for_swapchain_latency(gfx_handle_t swapchain_t);

		/// <summary>
		/// Compiles HLSL (SM 6.6, HLSL 2021) vertex or pixel shader source via DXC into <paramref name="out"/> (and optional embedded root signature into <paramref name="out_layout"/>).
		/// Allocates output buffers with <c>new u8[]</c>; caller must release them with <c>delete[]</c>.
		/// </summary>
		static bool compile_shader_vertex_pixel(u8 stage, const string_t& source, const vector_t<string_t>& defines, const vector_t<string_t>& source_paths, const char* entry_t, span_t<u8>& out, bool compile_layout, span_t<u8>& out_layout);

		/// <summary>
		/// Compiles HLSL (SM 6.6, HLSL 2021) compute shader source via DXC into <paramref name="out"/> (and optional embedded root signature into <paramref name="out_layout"/>).
		/// Allocates output buffers with <c>new u8[]</c>; caller must release them with <c>delete[]</c>.
		/// </summary>
		static bool compile_shader_compute(const string_t& source, const vector_t<string_t>& source_paths, const char* entry_t, span_t<u8>& out, bool compile_layout, span_t<u8>& out_layout);

		/// <summary>Returns the bindless descriptor heap index of a buffer resource (or its secondary UAV descriptor when <paramref name="use_secondary"/> is true).</summary>
		u32 get_resource_gpu_index(gfx_handle_t resource_t, bool use_secondary = false);

		/// <summary>Returns the bindless descriptor heap index of view <paramref name="view_index"/> on <paramref name="texture_t"/>.</summary>
		u32 get_texture_gpu_index(gfx_handle_t texture_t, u8 view_index);

		/// <summary>Returns the backend's currently tracked <see cref="resource_state"/> bitmask for <paramref name="texture_t"/>.</summary>
		u32 get_texture_state(gfx_handle_t texture_t) const;

		/// <summary>Overrides the backend's tracked <see cref="resource_state"/> for <paramref name="texture_t"/> without emitting a barrier (use after external/SDK state transitions).</summary>
		void set_texture_state(gfx_handle_t texture_t, u32 state);

		/// <summary>Returns the bindless sampler descriptor heap index for <paramref name="sampler_t"/>.</summary>
		u32 get_sampler_gpu_index(gfx_handle_t sampler_t);

		/// <summary>Creates a GPU buffer resource and its bindless descriptor(s). Caller must destroy it via <see cref="destroy_resource"/>.</summary>
		gfx_handle_t create_resource(const resource_desc_t& desc);

		/// <summary>Creates a GPU texture and its requested views. Caller must destroy it via <see cref="destroy_texture"/>.</summary>
		gfx_handle_t create_texture(const texture_desc_t& desc);

		/// <summary>Creates a bindless sampler descriptor. Caller must destroy it via <see cref="destroy_sampler"/>.</summary>
		gfx_handle_t create_sampler(const sampler_desc_t& desc);

		/// <summary>Creates a DXGI swapchain and its back-buffer RTVs. Caller must destroy it via <see cref="destroy_swapchain"/>.</summary>
		gfx_handle_t create_swapchain(const swapchain_desc_t&);

		/// <summary>Resizes/reconfigures an existing swapchain and recreates its back-buffer RTVs. Caller must ensure GPU idle on the swapchain first.</summary>
		gfx_handle_t recreate_swapchain(const swapchain_recreate_desc_t& desc);

		/// <summary>Creates a timeline GPU fence/semaphore initialized to 0. Caller must destroy it via <see cref="destroy_semaphore"/>.</summary>
		gfx_handle_t create_semaphore();

		/// <summary>
		/// Creates a graphics or compute pipeline state object from <paramref name="desc"/> and compiled stage <paramref name="blobs"/>, optionally binding <paramref name="existing_layout"/>.
		/// Caller must destroy it via <see cref="destroy_shader"/>.
		/// </summary>
		gfx_handle_t create_shader(const shader_desc_t& desc, span_t<const shader_blob_t> blobs, gfx_handle_t existing_layout = {});

		/// <summary>Allocates an empty bind group handle to populate with <c>bind_group_add_*</c> helpers. Caller must destroy it via <see cref="destroy_bind_group"/>.</summary>
		gfx_handle_t create_empty_bind_group();

		/// <summary>Creates a command buffer and its paired internal command allocator. Caller must destroy it via <see cref="destroy_command_buffer"/>.</summary>
		gfx_handle_t create_command_buffer(const command_buffer_desc_t& desc);

		/// <summary>Creates a GPU command queue of the requested <see cref="command_type"/>. Caller must destroy it via <see cref="destroy_queue"/>.</summary>
		gfx_handle_t create_queue(const queue_desc_t& desc);

		/// <summary>Allocates an empty bind layout handle to configure via <c>bind_layout_add_*</c> and complete with <see cref="finalize_bind_layout"/>.</summary>
		gfx_handle_t create_empty_bind_layout();

		/// <summary>Creates an indirect command signature for <see cref="cmd_execute_indirect"/>. Caller must destroy it via <see cref="destroy_indirect_signature"/>.</summary>
		gfx_handle_t create_indirect_signature(const indirect_signature_desc_t& desc);

		/// <summary>Destroys an indirect command signature created by <see cref="create_indirect_signature"/>.</summary>
		void destroy_indirect_signature(gfx_handle_t sig);

		/// <summary>Appends a root descriptor binding slot to <paramref name="group"/>.</summary>
		void bind_group_add_descriptor(gfx_handle_t group, u8 root_param_index, u8 binding_type);

		/// <summary>Appends an inline root constant slot to <paramref name="group"/>.</summary>
		void bind_group_add_constant(gfx_handle_t group, u8 root_param_index, u8* data, u8 count);

		/// <summary>Appends a descriptor-table pointer slot of <paramref name="count"/> entries to <paramref name="group"/>.</summary>
		void bind_group_add_pointer(gfx_handle_t group, u8 root_param_index, u8 count, bool is_sampler);

		/// <summary>Appends an inline 32-bit root constant range to the pending bind layout <paramref name="layout"/>.</summary>
		void bind_layout_add_constant(gfx_handle_t layout, u32 count, u32 set, u32 binding_t, u8 shader_stage_visibility);

		/// <summary>Appends a root CBV/SRV/UAV descriptor parameter to the pending bind layout <paramref name="layout"/>.</summary>
		void bind_layout_add_descriptor(gfx_handle_t layout, u8 type, u32 set, u32 binding_t, u8 shader_stage_visibility);

		/// <summary>Appends a descriptor-table parameter described by <paramref name="pointer_params"/> to the pending bind layout <paramref name="layout"/>.</summary>
		void bind_layout_add_pointer(gfx_handle_t layout, const vector_t<bind_layout_pointer_param_t>& pointer_params, u8 shader_stage_visibility);

		/// <summary>Appends an immutable/static sampler to the pending bind layout <paramref name="layout"/>.</summary>
		void bind_layout_add_immutable_sampler(gfx_handle_t layout, u32 set, u32 binding_t, const sampler_desc_t& desc, u8 shader_stage_visibility);

		/// <summary>Serializes and creates the underlying D3D12 root signature from all parameters added since <see cref="create_empty_bind_layout"/>.</summary>
		void finalize_bind_layout(gfx_handle_t id, bool is_compute, bool is_dyn_index, const char* name);

		/// <summary>Updates the inline constant payload stored in slot <paramref name="binding_index"/> of <paramref name="group"/>.</summary>
		void bind_group_update_constants(gfx_handle_t group, u8 binding_index, u8* constants, u8 count);

		/// <summary>Updates the bound buffer handle stored in root descriptor slot <paramref name="binding_index"/> of <paramref name="group"/>.</summary>
		void bind_group_update_descriptor(gfx_handle_t group, u8 binding_index, gfx_handle_t resource_t);

		/// <summary>Copies descriptor table entries into slot <paramref name="binding_index"/> of <paramref name="group"/>.</summary>
		void bind_group_update_pointer(gfx_handle_t group, u8 binding_index, const bind_group_pointer_t* updates, u16 update_count);

		/// <summary>Convenience overload of <see cref="bind_group_update_pointer"/> accepting a vector of updates.</summary>
		void bind_group_update_pointer(gfx_handle_t group, u8 binding_index, const vector_t<bind_group_pointer_t>& updates);

		/// <summary>Destroys a buffer resource and frees its bindless descriptor(s).</summary>
		void destroy_resource(gfx_handle_t id);

		/// <summary>Destroys a texture, all of its views, and any associated shared handle.</summary>
		void destroy_texture(gfx_handle_t id);

		/// <summary>Destroys a sampler and frees its bindless descriptor.</summary>
		void destroy_sampler(gfx_handle_t id);

		/// <summary>Destroys a swapchain and its back-buffer RTVs.</summary>
		void destroy_swapchain(gfx_handle_t id);

		/// <summary>Destroys a timeline semaphore.</summary>
		void destroy_semaphore(gfx_handle_t id);

		/// <summary>Destroys a graphics or compute pipeline state object.</summary>
		void destroy_shader(gfx_handle_t id);

		/// <summary>Destroys a bind group and releases its allocated descriptor blocks.</summary>
		void destroy_bind_group(gfx_handle_t id);

		/// <summary>Destroys a command buffer, its internal command allocator, and any GPU timing resources.</summary>
		void destroy_command_buffer(gfx_handle_t id);

		/// <summary>Destroys a command queue created via <see cref="create_queue"/>.</summary>
		void destroy_queue(gfx_handle_t id);

		/// <summary>Destroys a bind layout / root signature.</summary>
		void destroy_bind_layout(gfx_handle_t id);

		/// <summary>Blocks the calling CPU thread until timeline semaphore <paramref name="id"/> reaches at least <paramref name="value"/>.</summary>
		void wait_semaphore(gfx_handle_t id, u64 value) const;

		/// <summary>Returns the latest timeline value completed on the GPU for semaphore <paramref name="id"/>.</summary>
		u64 get_completed_semaphore_value(gfx_handle_t id) const;

		/// <summary>Maps a CPU-visible or readback buffer resource <paramref name="id"/> and writes its CPU pointer into <paramref name="ptr"/>.</summary>
		void map_resource(gfx_handle_t id, u8*& ptr) const;

		/// <summary>Unmaps a previously mapped buffer resource <paramref name="id"/>.</summary>
		void unmap_resource(gfx_handle_t id) const;

		/// <summary>[Engine Internal] Returns the native Win32 frame-latency waitable <c>HANDLE</c> for swapchain <paramref name="id"/>.</summary>
		inline HANDLE get_swapchain_latency_handle(gfx_handle_t id)
		{
			return _swapchains.get(id).frame_latency_waitable;
		}

		/// <summary>[Engine Internal] Returns the shared NT <c>HANDLE</c> for a texture created with <c>tf_shared</c>.</summary>
		HANDLE get_shared_handle_for_texture(gfx_handle_t id);

		/// <summary>Returns the D3D12 row-pitch-aligned staging byte size for a 2D texture of dimensions <paramref name="width"/> x <paramref name="height"/> and <paramref name="bpp"/> bytes per pixel.</summary>
		static u32 get_texture_size(u32 width, u32 height, u32 bpp);

		/// <summary>Rounds <paramref name="size"/> up to the D3D12 texture placement alignment (512 bytes).</summary>
		static u32 align_texture_size(u32 size);

		/// <summary>Rounds <paramref name="size"/> up to the D3D12 texture row-pitch alignment (256 bytes).</summary>
		static u32 align_texture_size_pitch(u32 size);

		/// <summary>
		/// Allocates a new row-pitch-aligned copy of tightly packed pixel data <paramref name="data"/> using <c>new u8[]</c> and writes its byte size to <paramref name="out_total_size"/>.
		/// Caller must free the returned pointer with <c>delete[]</c>.
		/// </summary>
		static void* adjust_buffer_pitch(void* data, u32 width, u32 height, u8 bpp, u32& out_total_size);

		/// <summary>
		/// Reads back the resolved GPU execution duration (in microseconds) of <paramref name="cmd_buffer"/> into <paramref name="metric"/>.
		/// Call only after the submitted command buffer has completed on the GPU. Returns false if timings are disabled, unavailable, or already collected.
		/// </summary>
		bool get_timing(gfx_handle_t cmd_buffer, perf_metric_t& metric);

		/// <summary>Begins a PIX/profiler GPU debug marker region on <paramref name="cmd_list"/> (active when <c>SFG_PROFILE</c> is defined).</summary>
		void cmd_begin_event(gfx_handle_t cmd_list, const char* label);

		/// <summary>Ends the most recently opened GPU debug marker region on <paramref name="cmd_list"/>.</summary>
		void cmd_end_event(gfx_handle_t cmd_list);

		/// <summary>Begins a color-only render pass backed by texture attachments.</summary>
		void cmd_begin_render_pass(gfx_handle_t cmd_list, const command_begin_render_pass_t& command);

		/// <summary>Begins a render pass with texture color attachments and a writable depth-stencil attachment.</summary>
		void cmd_begin_render_pass_depth(gfx_handle_t cmd_list, const command_begin_render_pass_depth_t& command);

		/// <summary>Begins a render pass with texture color attachments and a read-only depth-stencil attachment.</summary>
		void cmd_begin_render_pass_depth_read_only(gfx_handle_t cmd_list, const command_begin_render_pass_depth_t& command);

		/// <summary>Begins a depth-stencil-only render pass with no color attachments.</summary>
		void cmd_begin_render_pass_depth_only(gfx_handle_t cmd_list, const command_begin_render_pass_depth_only_t& command);

		/// <summary>Begins a color-only render pass targeting swapchain back buffers.</summary>
		void cmd_begin_render_pass_swapchain(gfx_handle_t cmd_list, const command_begin_render_pass_swapchain_t& command);

		/// <summary>Begins a render pass targeting swapchain back buffers with a depth-stencil attachment.</summary>
		void cmd_begin_render_pass_swapchain_depth(gfx_handle_t cmd_list, const command_begin_render_pass_swapchain_depth_t& command);

		/// <summary>Ends the active render pass on <paramref name="cmd_list"/>.</summary>
		void cmd_end_render_pass(gfx_handle_t cmd_list, const command_end_render_pass_t& command) const;

		/// <summary>Sets the active scissor rectangle on <paramref name="cmd_list"/>.</summary>
		void cmd_set_scissors(gfx_handle_t cmd_list, const command_set_scissors_t& command) const;

		/// <summary>Sets the active rasterization viewport on <paramref name="cmd_list"/>.</summary>
		void cmd_set_viewport(gfx_handle_t cmd_list, const command_set_viewport_t& command) const;

		/// <summary>Binds a graphics pipeline state object and sets its primitive topology on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_pipeline(gfx_handle_t cmd_list, const command_bind_pipeline_t& command) const;

		/// <summary>Binds a compute pipeline state object on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_pipeline_compute(gfx_handle_t cmd_list, const command_bind_pipeline_compute_t& command) const;

		/// <summary>Records a non-indexed instanced draw call on <paramref name="cmd_list"/>.</summary>
		void cmd_draw_instanced(gfx_handle_t cmd_list, const command_draw_instanced_t& command) const;

		/// <summary>Records an indexed instanced draw call on <paramref name="cmd_list"/>.</summary>
		void cmd_draw_indexed_instanced(gfx_handle_t cmd_list, const command_draw_indexed_instanced_t& command) const;

		/// <summary>Records an indirect draw or dispatch execution on <paramref name="cmd_list"/>.</summary>
		void cmd_execute_indirect(gfx_handle_t cmd_list, const command_execute_indirect_t& command) const;

		/// <summary>Binds a vertex buffer view to an input assembler slot on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_vertex_buffers(gfx_handle_t cmd_list, const command_bind_vertex_buffers_t& command) const;

		/// <summary>Binds an index buffer view on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_index_buffers(gfx_handle_t cmd_list, const command_bind_index_buffers_t& command) const;

		/// <summary>Records a full GPU-to-GPU buffer copy on <paramref name="cmd_list"/>.</summary>
		void cmd_copy_resource(gfx_handle_t cmd_list, const command_copy_resource_t& command) const;

		/// <summary>Records a byte-subrange GPU buffer copy on <paramref name="cmd_list"/>.</summary>
		void cmd_copy_resource_region(gfx_handle_t cmd_list, const command_copy_resource_region_t& command) const;

		/// <summary>Uploads CPU mip buffers through an intermediate staging buffer into a destination texture on <paramref name="cmd_list"/>.</summary>
		void cmd_copy_buffer_to_texture(gfx_handle_t cmd_list, const command_copy_buffer_to_texture_t& command);

		/// <summary>Records a 2D rectangular copy from a staging buffer into a destination texture mip on <paramref name="cmd_list"/>.</summary>
		void cmd_copy_buffer_region_to_texture(gfx_handle_t cmd_list, const command_copy_buffer_region_to_texture_t& command) const;

		/// <summary>Records a texture-to-buffer copy (e.g., for GPU readback) on <paramref name="cmd_list"/>.</summary>
		void cmd_copy_texture_to_buffer(gfx_handle_t cmd_list, const command_copy_texture_to_buffer_t& command) const;

		/// <summary>Records a texture subresource copy between two textures on <paramref name="cmd_list"/>.</summary>
		void cmd_copy_texture_to_texture(gfx_handle_t cmd_list, const command_copy_texture_to_texture_t& command) const;

		/// <summary>Pushes 32-bit root constants to the active graphics root signature on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_constants(gfx_handle_t cmd_list, const command_bind_constants_t& command) const;

		/// <summary>Pushes 32-bit root constants to the active compute root signature on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_constants_compute(gfx_handle_t cmd_list, const command_bind_constants_t& command) const;

		/// <summary>Binds a graphics root signature / bind layout on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_layout(gfx_handle_t cmd_list, const command_bind_layout_t& command) const;

		/// <summary>Binds a compute root signature / bind layout on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_layout_compute(gfx_handle_t cmd_list, const command_bind_layout_compute_t& command) const;

		/// <summary>Binds a graphics bind group's descriptors and constants on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_group(gfx_handle_t cmd_list, const command_bind_group_t& command) const;

		/// <summary>Binds a compute bind group's descriptors and constants on <paramref name="cmd_list"/>.</summary>
		void cmd_bind_group_compute(gfx_handle_t cmd_list, const command_bind_group_t& command) const;

		/// <summary>Records a compute thread-group dispatch on <paramref name="cmd_list"/>.</summary>
		void cmd_dispatch(gfx_handle_t cmd_list, const command_dispatch_t& command) const;

		/// <summary>Records resource state transition and UAV barriers on <paramref name="cmd_list"/> and updates tracked texture states.</summary>
		void cmd_barrier(gfx_handle_t cmd_list, const command_barrier_t& command);

		/// <summary>Returns the handle of the engine's primary graphics command queue.</summary>
		inline gfx_handle_t get_queue_gfx() const
		{
			return _queue_graphics;
		}

		/// <summary>Returns the handle of the engine's copy/transfer command queue.</summary>
		inline gfx_handle_t get_queue_transfer() const
		{
			return _queue_transfer;
		}

		/// <summary>Returns the handle of the engine's async compute command queue.</summary>
		inline gfx_handle_t get_queue_compute() const
		{
			return _queue_compute;
		}

		/// <summary>[Engine Internal] Returns the native <c>ID3D12Device</c> pointer for low-level SDK interop (e.g., FidelityFX).</summary>
		inline ID3D12Device* get_device() const
		{
			return _device.Get();
		}

		/// <summary>[Engine Internal] Returns the native <c>D3D12MA::Allocator</c> pointer for low-level SDK interop.</summary>
		inline D3D12MA::Allocator* get_allocator() const
		{
			return _allocator;
		}

		/// <summary>[Engine Internal] Returns the underlying <c>D3D12MA::Allocation</c> for buffer resource <paramref name="handle"/>.</summary>
		inline D3D12MA::Allocation* get_resource_allocation(gfx_handle_t handle) const
		{
			return _resources.get(handle).ptr;
		}

		/// <summary>[Engine Internal] Returns the underlying <c>D3D12MA::Allocation</c> for texture <paramref name="handle"/>.</summary>
		inline D3D12MA::Allocation* get_texture_allocation(gfx_handle_t handle) const
		{
			return _textures.get(handle).ptr;
		}

		/// <summary>[Engine Internal] Returns the native <c>ID3D12GraphicsCommandList4</c> pointer for command buffer <paramref name="list"/>.</summary>
		inline ID3D12GraphicsCommandList4* get_gfx_cmd_list(gfx_handle_t list)
		{
			return _command_buffers.get(list).ptr.Get();
		}

		/// <summary>[Engine Internal] Returns the native <c>ID3D12CommandQueue</c> pointer for the primary graphics queue.</summary>
		inline ID3D12CommandQueue* get_queue_gfx_impl() const
		{
			return _queues.get(_queue_graphics).ptr.Get();
		}

	private:
		gfx_handle_t create_command_allocator(u8 ctype);
		void		 destroy_command_allocator(gfx_handle_t id);
		void		 wait_for_fence(ID3D12Fence* fence, u64 value) const;

	private:
		dynamic_gen_pool_t<resource_t, gfx_id_t, gfx_handle_tag>			  _resources;
		dynamic_gen_pool_t<texture_t, gfx_id_t, gfx_handle_tag>				  _textures;
		dynamic_gen_pool_t<texture_shared_handle_t, gfx_id_t, gfx_handle_tag> _texture_shared_handles;
		dynamic_gen_pool_t<sampler_t, gfx_id_t, gfx_handle_tag>				  _samplers;
		dynamic_gen_pool_t<swapchain_t, gfx_id_t, gfx_handle_tag>			  _swapchains;
		dynamic_gen_pool_t<semaphore_t, gfx_id_t, gfx_handle_tag>			  _semaphores;
		dynamic_gen_pool_t<shader_t, gfx_id_t, gfx_handle_tag>				  _shaders;
		dynamic_gen_pool_t<bind_group_t, gfx_id_t, gfx_handle_tag>			  _bind_groups;
		dynamic_gen_pool_t<command_buffer_t, gfx_id_t, gfx_handle_tag>		  _command_buffers;
		dynamic_gen_pool_t<command_allocator_t, gfx_id_t, gfx_handle_tag>	  _command_allocators;
		dynamic_gen_pool_t<queue_t, gfx_id_t, gfx_handle_tag>				  _queues;
		dynamic_gen_pool_t<indirect_signature_t, gfx_id_t, gfx_handle_tag>	  _indirect_signatures;
		dynamic_gen_pool_t<descriptor_handle_t, gfx_id_t, gfx_handle_tag>	  _descriptors;
		dynamic_gen_pool_t<bind_layout_t, gfx_id_t, gfx_handle_tag>			  _bind_layouts;

		dx12_heap_t _heap_rtv		  = {};
		dx12_heap_t _heap_dsv		  = {};
		dx12_heap_t _heap_gpu_buffer  = {};
		dx12_heap_t _heap_gpu_sampler = {};

		D3D12MA::Allocator*						   _allocator = nullptr;
		Microsoft::WRL::ComPtr<IDXGIAdapter1>	   _adapter	  = nullptr;
		Microsoft::WRL::ComPtr<ID3D12Device>	   _device	  = nullptr;
		Microsoft::WRL::ComPtr<IDXGIFactory4>	   _factory	  = nullptr;
		static Microsoft::WRL::ComPtr<IDxcLibrary> s_idxcLib;

		static bool ensure_idxc_lib();

		gfx_handle_t _queue_graphics	= {};
		gfx_handle_t _queue_transfer	= {};
		gfx_handle_t _queue_compute		= {};
		bool		 _tearing_supported = false;

		vector_t<D3D12_CPU_DESCRIPTOR_HANDLE> _reuse_dest_descriptors_buffer  = {};
		vector_t<D3D12_CPU_DESCRIPTOR_HANDLE> _reuse_dest_descriptors_sampler = {};
		vector_t<D3D12_CPU_DESCRIPTOR_HANDLE> _reuse_src_descriptors_buffer	  = {};
		vector_t<D3D12_CPU_DESCRIPTOR_HANDLE> _reuse_src_descriptors_sampler  = {};
		vector_t<CD3DX12_ROOT_PARAMETER1>	  _reuse_root_params			  = {};
		vector_t<CD3DX12_DESCRIPTOR_RANGE1>	  _reuse_root_ranges			  = {};
		vector_t<D3D12_STATIC_SAMPLER_DESC>	  _reuse_static_samplers		  = {};

		friend class app;
		friend class renderer_t;
	};
}
