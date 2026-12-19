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

#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/material_limits.hpp"
#include "core/runtime/resources/shader_data_definition.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::material"/> assets.
	/// </summary>
	class SFG_API material_loader_t final
	{
	public:
		material_loader_t() = delete;

		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('M', 'A', 'T', 'L');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads a cooked material payload and creates per-frame GPU parameter constant buffers.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Queues destruction of GPU parameter buffers owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>
	/// Runtime value and GPU constant-buffer offset for a single parameter slot on a <see cref="material_runtime_t"/>.
	/// </summary>
	struct material_runtime_parameter_t
	{
		union {
			f32 values[4] = {};
			u32 values_u32[4];
		};

		/// <summary>Byte offset within the packed GPU material parameter buffer.</summary>
		u16 data_offset = 0;

		shader_param_type_e type = shader_param_type_e::invalid;
		shader_param_hint_e hint = shader_param_hint_e::none;
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::material"/> asset holding shader, texture, sampler, and parameter bindings.
	/// </summary>
	struct material_runtime_t
	{
		material_runtime_parameter_t parameters[SFG_MATERIAL_MAX_PARAMS]			= {};
		sid_t						 parameter_name_hashes[SFG_MATERIAL_MAX_PARAMS] = {};
		sid_t						 texture_name_hashes[SFG_MATERIAL_MAX_TEXTURES] = {};
		sid_t						 sampler_name_hashes[SFG_MATERIAL_MAX_TEXTURES] = {};
		sid_t						 texture_guids[SFG_MATERIAL_MAX_TEXTURES]		= {};
		sid_t						 sampler_guids[SFG_MATERIAL_MAX_TEXTURES]		= {};
		sid_t						 shader_guid									= NULL_SID;
		shader_texture_type_e		 texture_types[SFG_MATERIAL_MAX_TEXTURES]		= {};
		u32							 parameter_data_size							= 0;
		u32							 parameter_count								= 0;
		u32							 texture_count									= 0;
		u32							 sampler_count									= 0;
		material_blend_mode_e		 blend_mode										= material_blend_mode_e::opaque;
		u8							 write_shadows									= 0;
		u8							 write_reflections								= 0;
		u8							 double_sided									= 0;
		u8							 use_alpha_cutoff								= 0;
		u8							 parameters_dirty								= 0;
	};

	/// <summary>
	/// [Engine Internal] Per-frame GPU parameter buffer handles owned by a loaded material resource.
	/// </summary>
	struct material_internals_t
	{
		render_resource_handle_t parameter_buffers[BACK_BUFFER_COUNT] = {};
	};

	/// <summary>[Engine Internal] Packs all runtime parameter values of <paramref name="material"/> into the raw constant-buffer byte buffer <paramref name="data"/>.</summary>
	SFG_API void pack_material_parameters(const material_runtime_t& material, u8* data);

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for material resources.</summary>
	extern SFG_API const resource_type_desc_t material_resource_desc;
}
