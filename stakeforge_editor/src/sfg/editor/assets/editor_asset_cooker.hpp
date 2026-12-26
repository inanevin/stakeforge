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

#include "editor/editor_exports.hpp"

#include "editor/assets/editor_asset_descriptions.hpp"

namespace sfg
{
	class SFG_EDITOR_API editor_asset_cooker_t final
	{
	public:
		editor_asset_cooker_t() = delete;

		static u64	payload_fingerprint(u32 wire_version, u32 raw_blob_version, const nlohmann::json& embedded_source, const nlohmann::json& cook_options);
		static u64	compute_cook_fingerprint(const editor_asset_descriptor_t& descriptor, const char* source_full_path, const editor_asset_t& asset);
		static u64	compute_cook_fingerprint(const editor_asset_descriptor_t& descriptor, const char* source_full_path, u64 payload, const nlohmann::json& options);
		static u64	shader_fingerprint_extra(const char* source_full_path, const nlohmann::json& cook_options, void* user_data);
		static bool cook_to_cache(editor_asset_cook_fn cook_fn, const editor_asset_cook_context_t& context, u64 fingerprint, const char* cache_dir, const char* cache_path);

		static bool cook_audio(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_font(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_mesh(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_skeleton(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_animation(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_material(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_shader(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_texture(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_texture_sampler(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_physical_material(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_prefab(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_animation_library(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_cubemap(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_physics_collision_mesh(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_curve(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_ragdoll(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_data_table(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_widget(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
		static bool cook_sequence(const editor_asset_cook_context_t& context, resource_header_t& out_header, ostream_t& out_payload);
	};
}
