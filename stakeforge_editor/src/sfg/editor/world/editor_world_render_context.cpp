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

#include "editor/world/editor_world_render_context.hpp"
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/gfx/backend/backend.hpp>
#include <sfg/core/gfx/common/descriptions.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/runtime/engine/engine_threads.hpp>
#include <sfg/core/runtime/render/render_resources.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/shader.hpp>
#include <sfg/core/runtime/resources/shader_types.hpp>

namespace sfg
{
	namespace
	{
		editor_world_gizmo_mesh_t load_gizmo_mesh_render_data(sid_t guid)
		{
			const mesh_internals_t* mesh = resource_manager_t::get().find_internals<mesh_internals_t>(guid);
			SFG_ASSERT(mesh != nullptr);
			return {
				.mesh_handle   = mesh->mesh_handle,
				.index_count   = mesh->index_count,
				.vertex_stride = static_cast<u16>(mesh->vertex_stride),
				.index_stride  = static_cast<u8>(sizeof(primitive_index_t)),
			};
		}
	}

	void editor_world_render_context_t::init(vec2u16_t size)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(size.x > 0 && size.y > 0);

		resource_desc_t view_data_desc{
			.size  = static_cast<u32>(sizeof(editor_world_view_data_t)),
			.flags = resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible,
		};

		view_data_desc.set_name("editor_world_view_data");

		resource_desc_t composite_data_desc = {};
		composite_data_desc.size			= static_cast<u32>(sizeof(editor_world_composite_data_t));
		composite_data_desc.flags			= resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
		composite_data_desc.set_name("editor_world_composite_data");

		resource_desc_t gizmo_data_desc = {};
		gizmo_data_desc.size			= static_cast<u32>(sizeof(editor_world_gizmo_gpu_data_t));
		gizmo_data_desc.flags			= resource_flags_e::rf_constant_buffer | resource_flags_e::rf_cpu_visible;
		gizmo_data_desc.set_name("editor_world_gizmo_data");

		resource_desc_t icon_buffer_desc{
			.size			 = ICON_MAX_COUNT * static_cast<u32>(sizeof(editor_world_icon_gpu_t)),
			.structure_size	 = static_cast<u32>(sizeof(editor_world_icon_gpu_t)),
			.structure_count = ICON_MAX_COUNT,
			.flags			 = resource_flags_e::rf_storage_buffer | resource_flags_e::rf_cpu_visible,
		};

		icon_buffer_desc.set_name("editor_world_icons");

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			_pfd[i].cmd_gfx = backend.create_command_buffer({
				.type		= command_type_e::graphics,
				.debug_name = "editor_world",
			});

			_pfd[i].view_data = backend.create_resource(view_data_desc);
			backend.map_resource(_pfd[i].view_data, _pfd[i].mapped_view_data);
			_pfd[i].view_data_index = backend.get_resource_gpu_index(_pfd[i].view_data);

			_pfd[i].composite_data = backend.create_resource(composite_data_desc);
			backend.map_resource(_pfd[i].composite_data, _pfd[i].mapped_composite_data);
			_pfd[i].composite_data_index = backend.get_resource_gpu_index(_pfd[i].composite_data);

			_pfd[i].gizmo_data = backend.create_resource(gizmo_data_desc);
			backend.map_resource(_pfd[i].gizmo_data, _pfd[i].mapped_gizmo_data);
			_pfd[i].gizmo_data_index = backend.get_resource_gpu_index(_pfd[i].gizmo_data);

			_pfd[i].icon_buffer = backend.create_resource(icon_buffer_desc);
			backend.map_resource(_pfd[i].icon_buffer, _pfd[i].mapped_icon_buffer);
			_pfd[i].icon_buffer_index = backend.get_resource_gpu_index(_pfd[i].icon_buffer);
		}

		const shader_internals_t* icon_shader = resource_manager_t::get().find_internals<shader_internals_t>("shaders/editor/editor_world_icon.hlsl"_hs);
		_icon_shader						  = render_resources_t::get().get_shader_hw(icon_shader->find_pso(0));
		_icon_id_shader						  = render_resources_t::get().get_shader_hw(icon_shader->find_pso(shader_variant_flags_id_write));

		const shader_internals_t* composite_shader = resource_manager_t::get().find_internals<shader_internals_t>("shaders/editor/editor_world_render_texture.hlsl"_hs);
		const shader_internals_t* gizmo_shader	   = resource_manager_t::get().find_internals<shader_internals_t>("shaders/editor/editor_world_gizmo.hlsl"_hs);
		_composite_shader						   = render_resources_t::get().get_shader_hw(composite_shader->psos[0]);
		_gizmo_shader							   = render_resources_t::get().get_shader_hw(gizmo_shader->psos[0]);
		_gizmo_meshes[0]						   = load_gizmo_mesh_render_data(GIZMO_MESH_TRANSLATION);
		_gizmo_meshes[1]						   = load_gizmo_mesh_render_data(GIZMO_MESH_ROTATION);
		_gizmo_meshes[2]						   = load_gizmo_mesh_render_data(GIZMO_MESH_SCALE);
		_gizmo_central_meshes[0]				   = load_gizmo_mesh_render_data(DEFAULT_MESH_SPHERE_GUID);
		_gizmo_central_meshes[1]				   = load_gizmo_mesh_render_data(DEFAULT_MESH_CUBE_GUID);

		create_texture(size);
	}

	void editor_world_render_context_t::uninit()
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());

		destroy_texture();

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			backend.destroy_resource(_pfd[i].view_data);
			backend.destroy_resource(_pfd[i].composite_data);
			backend.destroy_resource(_pfd[i].gizmo_data);
			backend.destroy_resource(_pfd[i].icon_buffer);
			backend.destroy_command_buffer(_pfd[i].cmd_gfx);

			_pfd[i].view_data			  = {};
			_pfd[i].mapped_view_data	  = nullptr;
			_pfd[i].view_data_index		  = NULL_GPU_INDEX;
			_pfd[i].icon_buffer			  = {};
			_pfd[i].mapped_icon_buffer	  = nullptr;
			_pfd[i].icon_buffer_index	  = NULL_GPU_INDEX;
			_pfd[i].cmd_gfx				  = {};
			_pfd[i].composite_data		  = {};
			_pfd[i].gizmo_data			  = {};
			_pfd[i].mapped_composite_data = nullptr;
			_pfd[i].mapped_gizmo_data	  = nullptr;
			_pfd[i].composite_data_index  = NULL_GPU_INDEX;
			_pfd[i].gizmo_data_index	  = NULL_GPU_INDEX;
		}

		for (editor_world_gizmo_mesh_t& mesh : _gizmo_meshes)
			mesh = {};

		for (editor_world_gizmo_mesh_t& mesh : _gizmo_central_meshes)
			mesh = {};

		_icon_shader	  = {};
		_icon_id_shader	  = {};
		_composite_shader = {};
		_gizmo_shader	  = {};
	}

	void editor_world_render_context_t::resize(vec2u16_t size)
	{
		SFG_ASSERT(!SFG_IS_RENDER_RUNNING());
		SFG_ASSERT(size.x > 0 && size.y > 0);

		destroy_texture();
		create_texture(size);
	}

	entity_id_t editor_world_render_context_t::get_object_id(u8 frame_index, vec2u16_t pixel) const
	{
		entity_id_t entity		  = NULL_ENTITY_ID;
		u8			material_slot = 0;

		get_object_id_and_slot(frame_index, pixel, entity, material_slot);
		return entity;
	}

	void editor_world_render_context_t::get_object_id_and_slot(u8 frame_index, vec2u16_t pixel, entity_id_t& out_entity, u8& out_material_slot) const
	{
		SFG_ASSERT(pixel.x < _size.x && pixel.y < _size.y);

		const u8* pixel_data = _pfd[frame_index].mapped_object_id_readback + _object_id_readback_row_pitch * pixel.y + sizeof(u32) * pixel.x;
		const u32 raw		 = *reinterpret_cast<const u32*>(pixel_data);

		if (raw == NULL_ENTITY_ID)
		{
			out_entity		  = NULL_ENTITY_ID;
			out_material_slot = 0;
			return;
		}

		out_entity		  = static_cast<entity_id_t>(raw & 0x00FFFFFFu);
		out_material_slot = static_cast<u8>((raw >> 24u) & 0xFFu);
	}

	f32 editor_world_render_context_t::get_depth(u8 frame_index, vec2u16_t pixel) const
	{
		SFG_ASSERT(pixel.x < _size.x && pixel.y < _size.y);

		const u8* pixel_data = _pfd[frame_index].mapped_depth_readback + _depth_readback_row_pitch * pixel.y + sizeof(f32) * pixel.x;
		return *reinterpret_cast<const f32*>(pixel_data);
	}

	void editor_world_render_context_t::create_texture(vec2u16_t size)
	{
		texture_desc_t desc = {};
		desc.texture_format = format_e::r8g8b8a8_srgb;
		desc.initial_states = resource_state_ps_resource;
		desc.size			= size;
		desc.flags			= texture_flags_e::tf_render_target | texture_flags_e::tf_sampled | texture_flags_e::tf_transfer_source | texture_flags_e::tf_is_2d;
		desc.view_count		= 2;
		desc.views[0]		= {.type = view_type_e::render_target};
		desc.views[1]		= {.type = view_type_e::sampled};
		desc.set_name("editor_world_texture");

		texture_desc_t selection_desc  = desc;
		selection_desc.texture_format  = format_e::r8g8b8a8_unorm;
		selection_desc.clear_values[0] = 0.0f;
		selection_desc.clear_values[1] = 0.0f;
		selection_desc.clear_values[2] = 0.0f;
		selection_desc.clear_values[3] = 0.0f;
		selection_desc.set_name("editor_world_selection");

		texture_desc_t object_id_desc  = {};
		object_id_desc.clear_values[0] = NULL_ENTITY_ID;
		object_id_desc.clear_values[1] = 0.0f;
		object_id_desc.clear_values[2] = 0.0f;
		object_id_desc.clear_values[3] = 0.0f;
		object_id_desc.texture_format  = format_e::r32_uint;
		object_id_desc.initial_states  = resource_state_copy_source;
		object_id_desc.size			   = size;
		object_id_desc.flags		   = texture_flags_e::tf_render_target | texture_flags_e::tf_transfer_source | texture_flags_e::tf_is_2d;
		object_id_desc.view_count	   = 1;
		object_id_desc.views[0]		   = {.type = view_type_e::render_target};
		object_id_desc.set_name("editor_world_object_id");

		_object_id_readback_row_pitch = gfx_backend_t::align_texture_size_pitch(static_cast<u32>(size.x) * sizeof(entity_id_t));
		_depth_readback_row_pitch	  = gfx_backend_t::align_texture_size_pitch(static_cast<u32>(size.x) * sizeof(f32));

		resource_desc_t object_id_readback_desc = {};
		object_id_readback_desc.size			= _object_id_readback_row_pitch * static_cast<u32>(size.y);
		object_id_readback_desc.flags			= resource_flags_e::rf_readback;
		object_id_readback_desc.set_name("editor_world_object_id_readback");

		resource_desc_t depth_readback_desc = {};
		depth_readback_desc.size			= _depth_readback_row_pitch * static_cast<u32>(size.y);
		depth_readback_desc.flags			= resource_flags_e::rf_readback;
		depth_readback_desc.set_name("editor_world_depth_readback");

		gfx_backend_t& backend = gfx_backend_t::get();

		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			SFG_ASSERT(_pfd[i].world_texture.is_null());
			SFG_ASSERT(_pfd[i].selection_texture.is_null());
			SFG_ASSERT(_pfd[i].object_id_texture.is_null());
			SFG_ASSERT(_pfd[i].object_id_readback.is_null());
			SFG_ASSERT(_pfd[i].depth_readback.is_null());

			_pfd[i].world_texture	   = backend.create_texture(desc);
			_pfd[i].selection_texture  = backend.create_texture(selection_desc);
			_pfd[i].object_id_texture  = backend.create_texture(object_id_desc);
			_pfd[i].object_id_readback = backend.create_resource(object_id_readback_desc);
			_pfd[i].depth_readback	   = backend.create_resource(depth_readback_desc);
			backend.map_resource(_pfd[i].object_id_readback, _pfd[i].mapped_object_id_readback);
			backend.map_resource(_pfd[i].depth_readback, _pfd[i].mapped_depth_readback);
			_pfd[i].world_texture_index		= backend.get_texture_gpu_index(_pfd[i].world_texture, 1);
			_pfd[i].selection_texture_index = backend.get_texture_gpu_index(_pfd[i].selection_texture, 1);
		}

		_size = size;
	}

	void editor_world_render_context_t::destroy_texture()
	{
		gfx_backend_t& backend = gfx_backend_t::get();
		for (u32 i = 0; i < BACK_BUFFER_COUNT; ++i)
		{
			SFG_ASSERT(!_pfd[i].world_texture.is_null());
			SFG_ASSERT(!_pfd[i].selection_texture.is_null());
			SFG_ASSERT(!_pfd[i].object_id_texture.is_null());
			SFG_ASSERT(!_pfd[i].object_id_readback.is_null());
			SFG_ASSERT(!_pfd[i].depth_readback.is_null());

			backend.destroy_texture(_pfd[i].world_texture);
			backend.destroy_texture(_pfd[i].selection_texture);
			backend.destroy_texture(_pfd[i].object_id_texture);
			backend.destroy_resource(_pfd[i].object_id_readback);
			backend.destroy_resource(_pfd[i].depth_readback);
			_pfd[i].world_texture			  = {};
			_pfd[i].selection_texture		  = {};
			_pfd[i].object_id_texture		  = {};
			_pfd[i].object_id_readback		  = {};
			_pfd[i].depth_readback			  = {};
			_pfd[i].mapped_object_id_readback = nullptr;
			_pfd[i].mapped_depth_readback	  = nullptr;
			_pfd[i].world_texture_index		  = NULL_GPU_INDEX;
			_pfd[i].selection_texture_index	  = NULL_GPU_INDEX;
		}

		_object_id_readback_row_pitch = 0;
		_depth_readback_row_pitch	  = 0;
		_size						  = vec2u16_t::zero;
	}
}
