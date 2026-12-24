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

#include "editor/assets/thumbnail/editor_thumbnail_render_service.hpp"
#include "editor/assets/thumbnail/editor_asset_thumbnail_manager.hpp"
#include "editor/assets/thumbnail/editor_asset_thumbnailer.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_project.hpp"

#include <cstdio>

#include <sfg/core/gfx/backend/backend.hpp>
#include <sfg/core/gfx/common/barrier_description.hpp>
#include <sfg/core/gfx/common/commands.hpp>
#include <sfg/core/gfx/common/descriptions.hpp>
#include <sfg/core/gfx/util/gfx_util.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/runtime/engine/perf_metrics.hpp>
#include <sfg/core/runtime/world_renderer/world_renderer_view.hpp>
#include <sfg/core/runtime/render/render_globals.hpp>
#include <sfg/core/runtime/stock_world_renderer/stock_world_renderer.hpp>
#include <sfg/core/runtime/render/render_resources.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/texture.hpp>
#include <sfg/core/runtime/world/world_init_config.hpp>

namespace sfg
{
	namespace
	{
		struct global_buffer_data_t
		{
			f32 delta_time	 = 0.0f;
			f32 elapsed_time = 0.0f;
		};
	}

	editor_thumbnail_render_service_config_t editor_thumbnail_render_service_config_t::make_default()
	{
		const vec2u16_t thumb_size(editor_asset_thumbnailer_t::THUMBNAIL_WIDTH, editor_asset_thumbnailer_t::THUMBNAIL_HEIGHT);

		return {
			.render_context =
				{
					.size		   = thumb_size,
					.entity_max	   = 1024,
					.mesh_draw_max = 4096,
					.material_max  = 1024,
					.sprite_max	   = 16,
					.particle_max  = 0,
					.line_max	   = 16,
					.bone_max	   = 256,
					.light_max	   = 4,
				},
			.world =
				{
					.debug_draw =
						{
							.triangle_vertex_max_count = editor_thumbnail_render_util_t::DEBUG_TRIANGLE_VERTEX_MAX,
							.triangle_index_max_count  = editor_thumbnail_render_util_t::DEBUG_TRIANGLE_INDEX_MAX,
						},
					.particle_simulation =
						{
							.page_size = 4 * 1024,
						},
					.render_resolution = thumb_size,
				},
			.render_resolution				   = thumb_size,
			.world_pool_initial_capacity	   = 16,
			.world_pool_max_count			   = 64,
			.request_initial_capacity		   = 256,
			.texture_resource_initial_capacity = 32,
			.pixel_bytes					   = 4,
		};
	}

	void editor_thumbnail_render_service_t::init()
	{
		init(editor_thumbnail_render_service_config_t::make_default());
	}

	void editor_thumbnail_render_service_t::init(const editor_thumbnail_render_service_config_t& config)
	{
		SFG_ASSERT(config.world_pool_initial_capacity != 0);
		SFG_ASSERT(config.world_pool_initial_capacity <= config.world_pool_max_count);
		SFG_ASSERT(config.render_resolution == config.world.render_resolution);
		SFG_ASSERT(config.render_resolution == config.render_context.size);
		SFG_ASSERT(config.pixel_bytes != 0);

		_config			 = config;
		_last_work_frame = perf_metrics_t::get().get_render_frame_count();

		gfx_backend_t& backend = gfx_backend_t::get();

		_semaphore_frame.sem	= backend.create_semaphore();
		_semaphore_transfer.sem = backend.create_semaphore();
		_semaphore_readback.sem = backend.create_semaphore();

		_cmd_resources = backend.create_command_buffer({
			.type		= command_type_e::graphics,
			.debug_name = "thumb_resource_copies",
		});

		_cmd_prepare = backend.create_command_buffer({
			.type		= command_type_e::graphics,
			.debug_name = "thumb_prep",
		});

		_cmd_transit = backend.create_command_buffer({
			.type		= command_type_e::graphics,
			.debug_name = "thumb_transit",
		});

		_cmd_transfer = backend.create_command_buffer({
			.type		= command_type_e::transfer,
			.debug_name = "thumb_xfer",
		});

		_cmd_resolve = backend.create_command_buffer({
			.type		= command_type_e::graphics,
			.debug_name = "thumb_resolve",
		});

		resource_desc_t global_desc = {};

		global_desc.size  = sizeof(global_buffer_data_t);
		global_desc.flags = resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
		global_desc.set_name("thumbnail_global");

		_global_buffer = backend.create_resource(global_desc);
		_global_index  = backend.get_resource_gpu_index(_global_buffer);
		backend.map_resource(_global_buffer, _mapped_global);

		texture_desc_t thumbnail_texture_desc = {};

		thumbnail_texture_desc.texture_format = format_e::r8g8b8a8_srgb;
		thumbnail_texture_desc.initial_states = resource_state_copy_source;
		thumbnail_texture_desc.size			  = config.render_resolution;
		thumbnail_texture_desc.flags		  = texture_flags_e::tf_render_target | texture_flags_e::tf_transfer_source | texture_flags_e::tf_is_2d;
		thumbnail_texture_desc.view_count	  = 1;
		thumbnail_texture_desc.views[0]		  = {.type = view_type_e::render_target};
		thumbnail_texture_desc.set_name("thumbnail_output");
		_thumbnail_texture = backend.create_texture(thumbnail_texture_desc);

		resource_desc_t readback_desc = {};

		readback_desc.size	= static_cast<u32>(config.render_resolution.x) * config.render_resolution.y * config.pixel_bytes;
		readback_desc.flags = resource_flags_e::rf_readback;
		readback_desc.set_name("thumbnail_readback");
		_thumbnail_readback = backend.create_resource(readback_desc);
		_readback_pixels.reserve(readback_desc.size);
		backend.map_resource(_thumbnail_readback, _mapped_readback);

		_world_renderer = new stock_world_renderer_t();
		_world_renderer->init(config.render_context, config.world.debug_draw);

		const shader_internals_t* shader = resource_manager_t::get().find_internals<shader_internals_t>("shaders/editor/thumbnail_capture_copy.hlsl"_hs);

		_thumbnail_shader = render_resources_t::get().get_shader_hw(shader->psos[0]);
		_worlds.reserve(config.world_pool_max_count);
		_available_worlds.reserve(config.world_pool_max_count);
		_pending_renders.reserve(config.world_pool_max_count);
		_requests.reserve(config.request_initial_capacity);

		grow_world_pool(config.world_pool_initial_capacity);
	}

	void editor_thumbnail_render_service_t::uninit()
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		backend.wait_semaphore(_semaphore_frame.sem, _semaphore_frame.value);
		backend.wait_semaphore(_semaphore_transfer.sem, _semaphore_transfer.value);
		backend.wait_semaphore(_semaphore_readback.sem, _semaphore_readback.value);

		for (pending_render_t& pending_render : _pending_renders)
			release_world(pending_render.world_index);

		_pending_renders.resize(0);
		_available_worlds.resize(0);

		for (editor_thumbnail_world_t& thumbnail_world : _worlds)
		{
			thumbnail_world.world->unload_all_used_resources();
			thumbnail_world.world->uninit();
			delete thumbnail_world.world;
			thumbnail_world.world = nullptr;
		}

		_worlds.resize(0);
		_world_renderer->uninit();
		delete _world_renderer;
		_world_renderer = nullptr;

		backend.destroy_texture(_thumbnail_texture);
		backend.destroy_resource(_thumbnail_readback);
		backend.destroy_resource(_global_buffer);
		backend.destroy_command_buffer(_cmd_resources);
		_cmd_resources = {};
		backend.destroy_command_buffer(_cmd_prepare);
		backend.destroy_command_buffer(_cmd_transfer);
		backend.destroy_command_buffer(_cmd_transit);
		backend.destroy_command_buffer(_cmd_resolve);
		backend.destroy_semaphore(_semaphore_frame.sem);
		backend.destroy_semaphore(_semaphore_transfer.sem);
		backend.destroy_semaphore(_semaphore_readback.sem);
		_semaphore_frame	= {};
		_semaphore_transfer = {};
		_semaphore_readback = {};
		_cmd_prepare		= {};
		_cmd_transfer		= {};
		_cmd_transit		= {};
		_cmd_resolve		= {};
		_global_buffer		= {};
		_thumbnail_texture	= {};
		_thumbnail_readback = {};
		_thumbnail_shader	= {};
		_readback_pixels.resize(0);
		_requests.resize(0);
		_config			 = {};
		_global_index	 = NULL_GPU_INDEX;
		_mapped_global	 = nullptr;
		_mapped_readback = nullptr;
	}

	void editor_thumbnail_render_service_t::request_thumbnail(sid_t asset_guid, sid_t thumbnail_guid, sid_t descriptor, u64 fingerprint, const char* display_name)
	{
		if (asset_guid == NULL_SID || thumbnail_guid == NULL_SID || descriptor == NULL_SID)
			return;

		const auto pending_it =
			std::find_if(_pending_renders.begin(), _pending_renders.end(), [&](const pending_render_t& pending_render) { return pending_render.request.thumbnail_guid == thumbnail_guid && pending_render.request.fingerprint == fingerprint; });

		if (pending_it != _pending_renders.end())
			return;

		thumbnail_request_t request = {};
		request.asset_guid			= asset_guid;
		request.thumbnail_guid		= thumbnail_guid;
		request.descriptor			= descriptor;
		request.fingerprint			= fingerprint;

		if (display_name != nullptr && display_name[0] != '\0')
			std::snprintf(request.display_name, sizeof(request.display_name), "%s", display_name);

		auto it = std::find_if(_requests.begin(), _requests.end(), [&](const thumbnail_request_t& existing) { return existing.thumbnail_guid == thumbnail_guid; });

		if (it != _requests.end())
		{
			*it = request;
			return;
		}

		it = std::find_if(_requests.begin(), _requests.end(), [&](const thumbnail_request_t& existing) { return existing.asset_guid == asset_guid; });

		if (it != _requests.end())
		{
			*it = request;
			return;
		}

		_requests.push_back(request);
	}

	void editor_thumbnail_render_service_t::cancel_asset(sid_t asset_guid)
	{
		const auto request_end = std::remove_if(_requests.begin(), _requests.end(), [&](const thumbnail_request_t& request) { return request.asset_guid == asset_guid; });
		_requests.erase(request_end, _requests.end());

		for (pending_render_t& pending_render : _pending_renders)
		{
			const bool is_cancelled = pending_render.request.asset_guid == asset_guid;

			if (!is_cancelled)
			{
				const auto duplicate =
					std::find_if(_requests.begin(), _requests.end(), [&](const thumbnail_request_t& request) { return request.asset_guid == pending_render.request.asset_guid || request.thumbnail_guid == pending_render.request.thumbnail_guid; });

				if (duplicate == _requests.end())
					_requests.push_back(pending_render.request);
			}

			release_world(pending_render.world_index);
		}

		_pending_renders.resize(0);
	}

	void editor_thumbnail_render_service_t::tick()
	{
		if (_requests.empty() && _pending_renders.empty())
			return;

		const u64 frame = perf_metrics_t::get().get_render_frame_count();

		if (_last_work_frame == frame)
			return;

		_last_work_frame				   = frame;
		const size_t available_world_count = _config.world_pool_max_count - _pending_renders.size();
		const size_t prepare_count		   = math::min(_requests.size(), math::min(available_world_count, THUMBNAILS_PER_FRAME));

		for (size_t request_index = 0; request_index < prepare_count; ++request_index)
			prepare_request(_requests[request_index]);

		if (prepare_count != 0)
			_requests.erase(_requests.begin(), _requests.begin() + prepare_count);

		u32 rendered = 0;

		for (size_t i = 0; i < _pending_renders.size() && rendered < THUMBNAILS_PER_FRAME;)
		{
			pending_render_t&		  pending_render  = _pending_renders[i];
			editor_thumbnail_world_t& thumbnail_world = _worlds[pending_render.world_index];
			const texture_residency_e residency		  = editor_thumbnail_render_util_t::get_texture_residency(thumbnail_world);

			if (residency == texture_residency_e::resident)
			{
				if (rendered == 0)
				{
					editor_app_t::get().stop_render();
					_last_work_frame = perf_metrics_t::get().get_render_frame_count();
					resource_manager_t::get().flush_material_updates();
				}

				produce_snapshot(thumbnail_world);
				render_world();
				resolve_world_to_thumbnail_texture();
				readback_thumbnail_texture();
				save_rendered_thumbnail(pending_render.request);
				++rendered;
			}
			else if (residency != texture_residency_e::failed)
			{
				i++;
				continue;
			}

			release_world(pending_render.world_index);
			_pending_renders[i] = _pending_renders.back();
			_pending_renders.pop_back();
		}
	}

	u32 editor_thumbnail_render_service_t::acquire_world()
	{
		if (_available_worlds.empty())
		{
			SFG_ASSERT(_worlds.size() < _config.world_pool_max_count);

			const u32 remaining = _config.world_pool_max_count - static_cast<u32>(_worlds.size());
			const u32 count		= math::min(static_cast<u32>(_worlds.size()), remaining);
			grow_world_pool(count);
		}

		const u32 world_index = _available_worlds.back();
		_available_worlds.pop_back();
		return world_index;
	}

	void editor_thumbnail_render_service_t::release_world(u32 world_index)
	{
		editor_thumbnail_world_t& thumbnail_world = _worlds[world_index];

		thumbnail_world.world->unload_all_used_resources();
		thumbnail_world.world->uninit();
		thumbnail_world.world->init(_config.world);

		thumbnail_world.texture_resources.resize(0);
		thumbnail_world.collision_mesh		  = NULL_RESOURCE_HANDLE;
		thumbnail_world.collision_mesh_center = vec3f_t::zero;
		thumbnail_world.environment_entity	  = NULL_ENTITY_ID;
		thumbnail_world.camera_entity		  = NULL_ENTITY_ID;
		thumbnail_world.display_entity		  = NULL_ENTITY_ID;
		_available_worlds.push_back(world_index);
	}

	void editor_thumbnail_render_service_t::grow_world_pool(u32 count)
	{
		const u32 start = static_cast<u32>(_worlds.size());

		_worlds.resize(_worlds.size() + count);
		_available_worlds.reserve(_available_worlds.size() + count);

		for (u32 i = 0; i < count; ++i)
		{
			const u32				  world_index	  = start + i;
			editor_thumbnail_world_t& thumbnail_world = _worlds[world_index];

			thumbnail_world.world = new world_t();
			thumbnail_world.world->init(_config.world);
			thumbnail_world.texture_resources.reserve(_config.texture_resource_initial_capacity);
			_available_worlds.push_back(world_index);
		}
	}

	void editor_thumbnail_render_service_t::prepare_request(const thumbnail_request_t& request)
	{
		const u32				  world_index	  = acquire_world();
		editor_thumbnail_world_t& thumbnail_world = _worlds[world_index];
		editor_thumbnail_render_util_t::setup_world_for_asset(thumbnail_world, request.descriptor, request.asset_guid);
		thumbnail_world.world->load_all_used_resources();

		pending_render_t& pending_render = _pending_renders.emplace_back();
		pending_render.request			 = request;
		pending_render.world_index		 = world_index;
		editor_thumbnail_render_util_t::collect_texture_resources(thumbnail_world);
	}

	void editor_thumbnail_render_service_t::produce_snapshot(editor_thumbnail_world_t& thumbnail_world)
	{
		thumbnail_world.world->update_world_transforms();
		thumbnail_world.world->tick_animation_logic(0.0f);
		thumbnail_world.world->update();

		editor_thumbnail_render_util_t::write_collision_mesh_debug_draw(thumbnail_world);

		world_renderer_camera_t camera = {};
		const camera_override_t request{.to = thumbnail_world.camera_entity, .mode = camera_override_mode_e::cut};
		thumbnail_world.world->get_camera_controller().resolve_view(request, camera);
		_world_renderer->produce_snapshot(*thumbnail_world.world, engine_runtime_t::get().get_project_settings(), {}, camera);
		_world_renderer->publish_snapshot();
		_world_renderer->acquire_snapshot();
	}

	void editor_thumbnail_render_service_t::render_world()
	{
		gfx_backend_t& backend = gfx_backend_t::get();

		backend.wait_semaphore(_semaphore_frame.sem, _semaphore_frame.value);

		render_resources_t& render_resources = render_resources_t::get();

		backend.reset_command_buffer(_cmd_resources);
		const bool resources_submitted = render_resources.drain_requests(0, _cmd_resources);
		backend.close_command_buffer(_cmd_resources);

		if (resources_submitted)
			backend.submit_commands(backend.get_queue_gfx(), &_cmd_resources, 1);

		texture_queue_t& texture_queue = render_resources.get_texture_upload_queue();

		texture_queue.submit({
			.queue_gfx		= backend.get_queue_gfx(),
			.queue_transfer = backend.get_queue_transfer(),
			.cmd_prepare	= _cmd_prepare,
			.cmd_transfer	= _cmd_transfer,
			.cmd_transit	= _cmd_transit,
			.semaphore		= &_semaphore_transfer,
		});

		const global_buffer_data_t global_data = {};

		SFG_MEMCPY(_mapped_global, &global_data, sizeof(global_buffer_data_t));

		_world_renderer->render_scene(1.0f, 0, _global_index, render_globals_t::get_global_bind_layout());

		_world_renderer->render_post_process(0, _global_index, render_globals_t::get_global_bind_layout());

		_world_renderer->render_finalize(0, _global_index, render_globals_t::get_global_bind_layout());

		_semaphore_frame.value++;
		const gfx_handle_t queue_gfx = backend.get_queue_gfx();

		backend.queue_signal(queue_gfx, &_semaphore_frame.sem, &_semaphore_frame.value, 1);

		render_resources.drain_destroy_requests();
	}

	void editor_thumbnail_render_service_t::resolve_world_to_thumbnail_texture()
	{
		gfx_backend_t&	   backend	 = gfx_backend_t::get();
		const gfx_handle_t cmd		 = _cmd_resolve;
		const gfx_handle_t queue_gfx = backend.get_queue_gfx();

		backend.queue_wait(queue_gfx, &_semaphore_frame.sem, &_semaphore_frame.value, 1);
		backend.reset_command_buffer(cmd);

		const barrier_t begin_barrier = {
			.from_states = resource_state_copy_source,
			.to_states	 = resource_state_render_target,
			.texture	 = _thumbnail_texture,
			.flags		 = barrier_flags_e::baf_is_texture,
		};
		backend.cmd_barrier(cmd, {.barriers = &begin_barrier, .barrier_count = 1});

		const render_pass_color_attachment_t color_attachment = {
			.clear_color = vec4f_t(0.0f, 0.0f, 0.0f, 1.0f),
			.texture	 = _thumbnail_texture,
			.load_op	 = load_op_e::clear,
			.store_op	 = store_op_e::store,
			.view_index	 = 0,
		};
		backend.cmd_begin_render_pass(cmd, {.color_attachments = &color_attachment, .color_attachment_count = 1});
		backend.cmd_set_viewport(cmd, {.x = 0.0f, .y = 0.0f, .min_depth = 0.0f, .max_depth = 1.0f, .width = _config.render_resolution.x, .height = _config.render_resolution.y});
		backend.cmd_set_scissors(cmd, {.x = 0, .y = 0, .width = _config.render_resolution.x, .height = _config.render_resolution.y});
		backend.cmd_bind_layout(cmd, {.layout = render_globals_t::get_global_bind_layout()});

		const gpu_index_t source_texture = _world_renderer->get_world_texture_final(0);

		if (source_texture != NULL_GPU_INDEX)
		{
			backend.cmd_bind_constants(cmd, {.data = &source_texture, .offset = constant_rp0, .count = 1, .param_index = 0});
			backend.cmd_bind_pipeline(cmd, {.pipeline = _thumbnail_shader});
			backend.cmd_draw_instanced(cmd, {.vertex_count_per_instance = 3, .instance_count = 1, .start_vertex_location = 0, .start_instance_location = 0});
		}

		backend.cmd_end_render_pass(cmd, {});

		const barrier_t readback_barrier = {
			.from_states = resource_state_render_target,
			.to_states	 = resource_state_copy_source,
			.texture	 = _thumbnail_texture,
			.flags		 = barrier_flags_e::baf_is_texture,
		};
		backend.cmd_barrier(cmd, {.barriers = &readback_barrier, .barrier_count = 1});
		backend.cmd_copy_texture_to_buffer(cmd,
										   {
											   .dest_buffer = _thumbnail_readback,
											   .src_texture = _thumbnail_texture,
											   .size		= vec2u_t(_config.render_resolution.x, _config.render_resolution.y),
											   .bpp			= _config.pixel_bytes,
										   });
		backend.close_command_buffer(cmd);
		backend.submit_commands(queue_gfx, &cmd, 1);
		_semaphore_readback.value++;
		backend.queue_signal(queue_gfx, &_semaphore_readback.sem, &_semaphore_readback.value, 1);
	}

	void editor_thumbnail_render_service_t::readback_thumbnail_texture()
	{
		gfx_backend_t& backend = gfx_backend_t::get();
		backend.wait_semaphore(_semaphore_readback.sem, _semaphore_readback.value);
		_readback_pixels.resize(static_cast<size_t>(_config.render_resolution.x) * _config.render_resolution.y * _config.pixel_bytes);
		SFG_MEMCPY(_readback_pixels.data(), _mapped_readback, _readback_pixels.size());
	}

	bool editor_thumbnail_render_service_t::save_rendered_thumbnail(const thumbnail_request_t& request)
	{
		const bool saved = editor_asset_thumbnailer_t::save_thumbnail(request.thumbnail_guid, request.fingerprint, {.data = _readback_pixels.data(), .size = _readback_pixels.size()}, request.display_name, editor_project_t::get()._runtime.cache_path.c_str());

		if (saved)
			editor_asset_thumbnail_manager_t::get().on_thumbnail_regenerated(request.thumbnail_guid);

		return saved;
	}

}
