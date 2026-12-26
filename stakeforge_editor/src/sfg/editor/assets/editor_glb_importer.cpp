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

#include "editor/assets/editor_glb_importer.hpp"
#include "editor/assets/editor_asset_builtin_types.hpp"
#include "editor/assets/editor_asset_importer.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/editor_asset_validator.hpp"
#include "editor/assets/editor_glb_import_util.hpp"
#include "editor/editor_directories.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/data/parallel_util.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/data/string_view.hpp>
#include <sfg/core/io/assert.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/mat4x3.hpp>
#include <sfg/core/math/mat4x4.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/animation_cook.hpp>
#include <sfg/core/runtime/resources/animation_def.hpp>
#include <sfg/core/runtime/resources/material_def.hpp>
#include <sfg/core/runtime/resources/mesh.hpp>
#include <sfg/core/runtime/resources/mesh_cook.hpp>
#include <sfg/core/runtime/resources/mesh_def.hpp>
#include <sfg/core/runtime/resources/mesh_util.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_cook.hpp>
#include <sfg/core/runtime/resources/physics_collision_mesh_def.hpp>
#include <sfg/core/runtime/resources/skeleton.hpp>
#include <sfg/core/runtime/resources/skeleton_def.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/resources/world_cook_entity_header.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>
#include <sfg/core/vendor/stb/stb_image.h>
#include <sfg/core/vendor/stb/stb_image_write.h>

#define TINYGLTF3_IMPLEMENTATION
#include <sfg/core/vendor/tinygltf/tiny_gltf_v3.h>

#include <algorithm>
#include <limits>
#include <memory>

namespace sfg
{
	glb_axis_reflection_t		 g_reflect_glb_axis		   = {};
	glb_cook_config_reflection_t g_reflect_glb_cook_config = {};
	namespace
	{
		constexpr u32 GLB_ORM_PIXELS_PER_CHUNK = 65536;

		struct glb_texture_transform_t
		{
			f32 tiling[2] = {1.0f, 1.0f};
			f32 offset[2] = {};
		};

		struct glb_texture_import_t
		{
			string_t asset_name	   = {};
			u32		 texture_index = 0;
			bool	 is_linear	   = false;
		};

		struct glb_decoded_texture_t
		{
			stbi_uc* pixels = nullptr;
			u32		 width	= 0;
			u32		 height = 0;
		};

		struct glb_name_registry_t
		{
			vector_t<string_t> names = {};
		};

		string_t normalize_dir(const char* directory)
		{
			string_t result = directory != nullptr ? directory : "";
			file_system_t::fix_path(result);

			if (!result.empty() && result.back() != '/')
				result += '/';

			return result;
		}

		string_t make_file_path(const char* directory, const char* name, const char* extension)
		{
			string_t result = normalize_dir(directory);
			result += name != nullptr ? name : "";
			result += '.';
			result += extension != nullptr ? extension : "";
			return result;
		}

		string_t make_relative_inside_assets(const string_t& assets_path, const char* full_path)
		{
			string_t norm_assets = file_system_t::get_absolute_path(assets_path.c_str());
			file_system_t::fix_path(norm_assets);
			if (!norm_assets.empty() && norm_assets.back() != '/')
				norm_assets += '/';

			string_t norm_full = file_system_t::get_absolute_path(full_path);
			file_system_t::fix_path(norm_full);

			string_t rel = file_system_t::get_relative(norm_assets.c_str(), norm_full.c_str());
			file_system_t::fix_path(rel);

			while (!rel.empty() && rel.front() == '/')
				rel.erase(rel.begin());

			while (!rel.empty() && rel.back() == '/')
				rel.pop_back();

			return rel;
		}

		sid_t compute_parent_folder_guid(const string_t& relative_path)
		{
			const size_t slash = relative_path.rfind('/');

			if (slash == string_t::npos || slash == 0)
				return NULL_SID;

			return TO_SID(string_view_t(relative_path.data(), slash));
		}

		string_t get_tg3_asset_name(const tg3_str& name)
		{
			string_t result = {};

			if (name.data != nullptr && name.len != 0)
			{
				result.assign(name.data, name.len);

				if (!editor_directories_t::is_valid_asset_name(result.c_str()))
					result.clear();
			}

			return result;
		}

		string_t reserve_name(glb_name_registry_t& registry, const string_t& requested_name)
		{
			string_t candidate = requested_name;
			u32		 suffix	   = 1;

			for (;;)
			{
				string_t candidate_lower = candidate;
				string_util::to_lower(candidate_lower);

				bool used = false;

				for (const string_t& name : registry.names)
				{
					string_t name_lower = name;
					string_util::to_lower(name_lower);

					if (name_lower == candidate_lower)
					{
						used = true;
						break;
					}
				}

				if (!used)
				{
					registry.names.push_back(candidate);
					return candidate;
				}

				candidate = requested_name;
				candidate += "_";
				candidate += std::to_string(suffix++);
			}
		}

		const tg3_value* find_object_value(const tg3_value& value, const char* key)
		{
			if (value.type != TG3_VALUE_OBJECT)
				return nullptr;

			for (u32 i = 0; i < value.object_count; ++i)
			{
				const tg3_kv_pair& pair = value.object_data[i];

				if (pair.key.data != nullptr && string_view_t(pair.key.data, pair.key.len) == key)
					return &pair.value;
			}

			return nullptr;
		}

		bool get_vec2_value(const tg3_value& value, f32& out_x, f32& out_y)
		{
			if (value.type != TG3_VALUE_ARRAY || value.array_count < 2)
				return false;

			if (value.array_data[0].type != TG3_VALUE_REAL && value.array_data[0].type != TG3_VALUE_INT)
				return false;

			if (value.array_data[1].type != TG3_VALUE_REAL && value.array_data[1].type != TG3_VALUE_INT)
				return false;

			out_x = value.array_data[0].type == TG3_VALUE_REAL ? static_cast<f32>(value.array_data[0].real_val) : static_cast<f32>(value.array_data[0].int_val);
			out_y = value.array_data[1].type == TG3_VALUE_REAL ? static_cast<f32>(value.array_data[1].real_val) : static_cast<f32>(value.array_data[1].int_val);
			return true;
		}

		glb_texture_transform_t get_texture_transform(const tg3_extras_ext& ext)
		{
			glb_texture_transform_t transform = {};

			for (u32 i = 0; i < ext.extensions_count; ++i)
			{
				const tg3_extension& extension = ext.extensions[i];

				if (extension.name.data == nullptr || string_view_t(extension.name.data, extension.name.len) != "KHR_texture_transform")
					continue;

				if (const tg3_value* offset = find_object_value(extension.value, "offset"))
				{
					f32 x = 0.0f;
					f32 y = 0.0f;

					if (get_vec2_value(*offset, x, y))
					{
						transform.offset[0] = x;
						transform.offset[1] = y;
					}
				}

				if (const tg3_value* scale = find_object_value(extension.value, "scale"))
				{
					f32 x = 1.0f;
					f32 y = 1.0f;

					if (get_vec2_value(*scale, x, y))
					{
						transform.tiling[0] = x;
						transform.tiling[1] = y;
					}
				}
			}

			return transform;
		}

		u64 get_texture_import_key(u32 texture_index, bool is_linear)
		{
			return (static_cast<u64>(texture_index) << 1) | (is_linear ? 1llu : 0llu);
		}

		u64 get_texture_dedupe_key(const tg3_texture& texture, bool is_linear)
		{
			return (static_cast<u64>(static_cast<u32>(texture.source)) << 33) | (static_cast<u64>(static_cast<u32>(texture.sampler + 1)) << 1) | (is_linear ? 1llu : 0llu);
		}

		sid_t get_texture_guid(const hash_map_t<u64, sid_t>& texture_guid_map, i32 texture_index, bool is_linear, sid_t default_guid)
		{
			if (texture_index < 0)
				return default_guid;

			const auto it = texture_guid_map.find(get_texture_import_key(static_cast<u32>(texture_index), is_linear));
			return it != texture_guid_map.end() ? it->second : default_guid;
		}

		string_t get_texture_asset_name(const char* source_full_path, const tg3_model& model, const tg3_texture& texture, u32 texture_index, bool is_linear, bool force_index)
		{
			string_t asset_name = get_tg3_asset_name(texture.name);

			if (asset_name.empty())
			{
				const tg3_image& image = model.images[texture.source];
				asset_name			   = get_tg3_asset_name(image.name);

				if (asset_name.empty() && image.uri.data != nullptr && image.uri.len != 0)
				{
					const string_t image_uri(image.uri.data, image.uri.len);
					asset_name = file_system_t::get_filename_from_path(image_uri);

					if (!editor_directories_t::is_valid_asset_name(asset_name.c_str()))
						asset_name.clear();
				}
			}

			if (asset_name.empty())
				asset_name = file_system_t::get_filename_from_path(source_full_path);

			if (is_linear)
				asset_name += "_linear";

			if (force_index)
			{
				asset_name += "_";
				asset_name += std::to_string(texture_index);
			}

			return asset_name;
		}

		bool write_compressed_blob(const char* path, const ostream_t& stream)
		{
			if (!serializer_t::save_to_file_compressed(path, stream))
			{
				SFG_ERR("failed to write compressed GLB raw blob {0}", path);
				return false;
			}

			return true;
		}

		void free_decoded_texture(glb_decoded_texture_t& texture)
		{
			if (texture.pixels != nullptr)
				stbi_image_free(texture.pixels);

			texture = {};
		}

		bool decode_glb_texture(const tg3_model& model, u32 texture_index, glb_decoded_texture_t& out)
		{
			if (texture_index >= model.textures_count)
				return false;

			const tg3_texture& texture = model.textures[texture_index];

			if (texture.source < 0 || static_cast<u32>(texture.source) >= model.images_count)
				return false;

			const tg3_image& image = model.images[texture.source];

			if (image.buffer_view < 0 || static_cast<u32>(image.buffer_view) >= model.buffer_views_count)
				return false;

			const tg3_buffer_view& buffer_view = model.buffer_views[image.buffer_view];

			if (buffer_view.buffer < 0 || static_cast<u32>(buffer_view.buffer) >= model.buffers_count)
				return false;

			const tg3_buffer& buffer = model.buffers[buffer_view.buffer];

			if (buffer.data.data == nullptr || buffer_view.byte_offset > buffer.data.count || buffer_view.byte_length > buffer.data.count - buffer_view.byte_offset || buffer_view.byte_length > static_cast<u64>(std::numeric_limits<int>::max()))
				return false;

			int		 decoded_width	  = 0;
			int		 decoded_height	  = 0;
			int		 decoded_channels = 0;
			stbi_uc* decoded		  = stbi_load_from_memory(buffer.data.data + buffer_view.byte_offset, static_cast<int>(buffer_view.byte_length), &decoded_width, &decoded_height, &decoded_channels, 4);

			if (decoded == nullptr || decoded_width <= 0 || decoded_height <= 0 || decoded_width > UINT16_MAX || decoded_height > UINT16_MAX)
			{
				if (decoded != nullptr)
					stbi_image_free(decoded);

				return false;
			}

			out.pixels = decoded;
			out.width  = static_cast<u32>(decoded_width);
			out.height = static_cast<u32>(decoded_height);
			return true;
		}

		u8 sample_channel(const glb_decoded_texture_t& texture, u32 x, u32 y, u32 target_width, u32 target_height, u32 channel, u8 fallback)
		{
			if (texture.pixels == nullptr)
				return fallback;

			u32 sx = target_width > 0 ? static_cast<u32>((static_cast<u64>(x) * texture.width) / target_width) : 0;
			u32 sy = target_height > 0 ? static_cast<u32>((static_cast<u64>(y) * texture.height) / target_height) : 0;

			if (sx >= texture.width)
				sx = texture.width - 1;
			if (sy >= texture.height)
				sy = texture.height - 1;

			return texture.pixels[(sy * texture.width + sx) * 4 + channel];
		}

		template <typename T> bool serialize_reflected_to_json(const T& value, nlohmann::json& out)
		{
			return reflection_registry_t::get().type_to_json(type_id_t<T>::value, const_cast<T*>(&value), nullptr, out);
		}

		sid_t get_sampler_guid(const tg3_model& model, const tg3_material& material)
		{
			i32 texture_index = material.pbr_metallic_roughness.base_color_texture.index;

			if (texture_index < 0)
				texture_index = material.normal_texture.index;
			if (texture_index < 0)
				texture_index = material.pbr_metallic_roughness.metallic_roughness_texture.index;
			if (texture_index < 0)
				texture_index = material.emissive_texture.index;

			if (texture_index < 0 || static_cast<u32>(texture_index) >= model.textures_count)
				return DEFAULT_LINEAR_SAMPLER_REPEAT_ASSET_GUID;

			const tg3_texture& texture = model.textures[texture_index];

			if (texture.sampler < 0 || static_cast<u32>(texture.sampler) >= model.samplers_count)
				return DEFAULT_LINEAR_SAMPLER_REPEAT_ASSET_GUID;

			const tg3_sampler& sampler	   = model.samplers[texture.sampler];
			const bool		   min_nearest = sampler.min_filter == TG3_TEXTURE_FILTER_NEAREST || sampler.min_filter == TG3_TEXTURE_FILTER_NEAREST_MIPMAP_NEAREST || sampler.min_filter == TG3_TEXTURE_FILTER_NEAREST_MIPMAP_LINEAR;
			const bool		   mag_nearest = sampler.mag_filter == TG3_TEXTURE_FILTER_NEAREST;
			const bool		   repeat	   = sampler.wrap_s != TG3_TEXTURE_WRAP_CLAMP_TO_EDGE || sampler.wrap_t != TG3_TEXTURE_WRAP_CLAMP_TO_EDGE;

			if (min_nearest || mag_nearest)
				return repeat ? DEFAULT_NEAREST_SAMPLER_REPEAT_ASSET_GUID : DEFAULT_NEAREST_SAMPLER_ASSET_GUID;

			return repeat ? DEFAULT_LINEAR_SAMPLER_REPEAT_ASSET_GUID : DEFAULT_LINEAR_SAMPLER_ASSET_GUID;
		}

		material_texture_value_t make_texture_value(const char* name, resource_handle_t texture)
		{
			return {.name = name, .texture = texture};
		}

		material_sampler_value_t make_sampler_value(const char* name, resource_handle_t sampler)
		{
			return {.name = name, .sampler = sampler};
		}

		material_param_value_t make_vec4_parameter(const char* name, f32 x, f32 y, f32 z, f32 w, shader_param_hint_e hint = shader_param_hint_e::none)
		{
			return {.name = name, .value = {x, y, z, w}, .type = shader_param_type_e::vec4, .hint = hint};
		}

		material_param_value_t make_f32_parameter(const char* name, f32 value)
		{
			return {.name = name, .value = {value, 0.0f, 0.0f, 0.0f}, .type = shader_param_type_e::f32};
		}

		void get_node_transform(const tg3_node& node, const glb_basis_conversion_t& basis, vec3f_t& out_pos, quat_t& out_rot, vec3f_t& out_scale)
		{
			if (node.has_matrix)
			{
				const mat4x4_t matrix(static_cast<f32>(node.matrix[0]),
									  static_cast<f32>(node.matrix[1]),
									  static_cast<f32>(node.matrix[2]),
									  static_cast<f32>(node.matrix[3]),
									  static_cast<f32>(node.matrix[4]),
									  static_cast<f32>(node.matrix[5]),
									  static_cast<f32>(node.matrix[6]),
									  static_cast<f32>(node.matrix[7]),
									  static_cast<f32>(node.matrix[8]),
									  static_cast<f32>(node.matrix[9]),
									  static_cast<f32>(node.matrix[10]),
									  static_cast<f32>(node.matrix[11]),
									  static_cast<f32>(node.matrix[12]),
									  static_cast<f32>(node.matrix[13]),
									  static_cast<f32>(node.matrix[14]),
									  static_cast<f32>(node.matrix[15]));
				editor_glb_import_util_t::convert_transform(basis, mat4x3_t::from_matrix4x4(matrix)).decompose(out_pos, out_rot, out_scale);
				return;
			}

			out_pos	  = editor_glb_import_util_t::convert_vector(basis, vec3f_t(static_cast<f32>(node.translation[0]), static_cast<f32>(node.translation[1]), static_cast<f32>(node.translation[2])));
			out_rot	  = editor_glb_import_util_t::convert_rotation(basis, quat_t(static_cast<f32>(node.rotation[0]), static_cast<f32>(node.rotation[1]), static_cast<f32>(node.rotation[2]), static_cast<f32>(node.rotation[3])));
			out_scale = editor_glb_import_util_t::convert_scale(basis, vec3f_t(static_cast<f32>(node.scale[0]), static_cast<f32>(node.scale[1]), static_cast<f32>(node.scale[2])));
		}

		void collect_mesh_materials(
			const tg3_model& model, const tg3_mesh* meshes, u32 mesh_count, const hash_map_t<u32, sid_t>& material_guid_map, vector_t<resource_handle_t>& out_materials, vector_t<u32>* out_local_material_indices, u32* out_default_material_index)
		{
			bool		 has_default_material = false;
			vector_t<u8> referenced_materials = {};
			referenced_materials.resize(model.materials_count);

			if (out_local_material_indices != nullptr)
				out_local_material_indices->resize(model.materials_count, UINT32_MAX);

			for (u32 mesh_i = 0; mesh_i < mesh_count; ++mesh_i)
			{
				const tg3_mesh& mesh = meshes[mesh_i];

				for (u32 primitive_i = 0; primitive_i < mesh.primitives_count; ++primitive_i)
				{
					const tg3_primitive& primitive = mesh.primitives[primitive_i];

					if (primitive.material >= 0 && static_cast<u32>(primitive.material) < model.materials_count)
						referenced_materials[static_cast<u32>(primitive.material)] = 1;
					else
						has_default_material = true;
				}
			}

			for (u32 i = 0; i < model.materials_count; ++i)
			{
				if (referenced_materials[i] == 0)
					continue;

				const auto it = material_guid_map.find(i);

				if (out_local_material_indices != nullptr)
					(*out_local_material_indices)[i] = static_cast<u32>(out_materials.size());

				out_materials.push_back(it != material_guid_map.end() ? it->second : DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);
			}

			if (has_default_material)
			{
				if (out_default_material_index != nullptr)
					*out_default_material_index = static_cast<u32>(out_materials.size());

				out_materials.push_back(DEFAULT_OPAQUE_MATERIAL_ASSET_GUID);
			}
		}

		bool import_texture(const string_t&						   assets_path,
							const char*							   target_directory,
							const tg3_model&					   model,
							const texture_cook_config_t&		   texture_config_base,
							const string_t&						   asset_name,
							u32									   texture_index,
							bool								   is_linear,
							const editor_asset_import_callbacks_t& callbacks,
							sid_t&								   out_guid)
		{
			glb_decoded_texture_t decoded = {};

			if (!decode_glb_texture(model, texture_index, decoded))
			{
				SFG_ERR("failed to decode GLB texture {0}", texture_index);
				return false;
			}

			texture_cook_config_t texture_config = texture_config_base;
			texture_config.size					 = {static_cast<u16>(decoded.width), static_cast<u16>(decoded.height)};
			texture_config.is_linear			 = is_linear;
			texture_config.force_4_channels		 = true;

			nlohmann::json cook_options = {};

			if (!serialize_reflected_to_json(texture_config, cook_options))
			{
				free_decoded_texture(decoded);
				return false;
			}

			const string_t png_path = make_file_path(target_directory, asset_name.c_str(), "png");
			const int	   written	= stbi_write_png(png_path.c_str(), static_cast<int>(decoded.width), static_cast<int>(decoded.height), 4, decoded.pixels, static_cast<int>(decoded.width * 4));
			free_decoded_texture(decoded);

			if (written == 0)
			{
				SFG_ERR("failed to write extracted GLB texture PNG {0}", png_path.c_str());
				return false;
			}

			const string_t source_rel		  = make_relative_inside_assets(assets_path, png_path.c_str());
			const sid_t	   source_guid		  = TO_SID(source_rel);
			const sid_t	   source_parent_guid = compute_parent_folder_guid(source_rel);

			return editor_asset_importer_t::write_asset_and_emit(
				assets_path, target_directory, asset_name.c_str(), "texture"_hs, source_guid, source_rel, source_parent_guid, {.options = editor_asset_value_t::take_json(cook_options)}, true, callbacks, &out_guid);
		}

		bool import_orm_texture(const string_t&						   assets_path,
								const char*							   target_directory,
								const tg3_model&					   model,
								const tg3_material&					   material,
								const texture_cook_config_t&		   texture_config_base,
								const char*							   material_name,
								glb_name_registry_t&				   asset_names,
								const editor_asset_import_callbacks_t& callbacks,
								sid_t&								   out_guid)
		{
			const i32 occlusion_index		   = material.occlusion_texture.index;
			const i32 metallic_roughness_index = material.pbr_metallic_roughness.metallic_roughness_texture.index;

			glb_decoded_texture_t occlusion_tex = {};
			glb_decoded_texture_t mr_tex		= {};

			if (occlusion_index >= 0 && !decode_glb_texture(model, static_cast<u32>(occlusion_index), occlusion_tex))
				return false;

			if (metallic_roughness_index >= 0 && !decode_glb_texture(model, static_cast<u32>(metallic_roughness_index), mr_tex))
			{
				free_decoded_texture(occlusion_tex);
				return false;
			}

			const u32 width	 = math::max(occlusion_tex.width, mr_tex.width);
			const u32 height = math::max(occlusion_tex.height, mr_tex.height);

			if (width == 0 || height == 0 || width > UINT16_MAX || height > UINT16_MAX)
			{
				free_decoded_texture(occlusion_tex);
				free_decoded_texture(mr_tex);
				return false;
			}

			const f32	 ao_strength = occlusion_index >= 0 ? math::clamp(static_cast<f32>(material.occlusion_texture.strength), 0.0f, 1.0f) : 1.0f;
			const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height);
			vector_t<u8> pixels		 = {};
			pixels.resize(pixel_count * 4);

			parallel_util::for_each_range(static_cast<u32>(pixel_count), GLB_ORM_PIXELS_PER_CHUNK, [&](u32 begin, u32 end) {
				for (u32 idx = begin; idx < end; ++idx)
				{
					const u32	 x	   = idx % width;
					const u32	 y	   = idx / width;
					const u8	 raw_o = sample_channel(occlusion_tex, x, y, width, height, 0, 255);
					const f32	 o_val = 1.0f + ao_strength * (static_cast<f32>(raw_o) / 255.0f - 1.0f);
					const u8	 ao	   = static_cast<u8>(math::clamp(o_val * 255.0f + 0.5f, 0.0f, 255.0f));
					const u8	 rough = sample_channel(mr_tex, x, y, width, height, 1, 255);
					const u8	 metal = sample_channel(mr_tex, x, y, width, height, 2, 255);
					const size_t off   = static_cast<size_t>(idx) * 4;

					pixels[off + 0] = ao;
					pixels[off + 1] = rough;
					pixels[off + 2] = metal;
					pixels[off + 3] = 255;
				}
			});

			free_decoded_texture(occlusion_tex);
			free_decoded_texture(mr_tex);

			string_t asset_name = material_name;
			asset_name += "_orm";
			asset_name = reserve_name(asset_names, asset_name);

			texture_cook_config_t texture_config = texture_config_base;
			texture_config.size					 = {static_cast<u16>(width), static_cast<u16>(height)};
			texture_config.is_linear			 = true;
			texture_config.force_4_channels		 = true;

			nlohmann::json cook_options = {};

			if (!serialize_reflected_to_json(texture_config, cook_options))
				return false;

			const string_t png_path = make_file_path(target_directory, asset_name.c_str(), "png");

			if (stbi_write_png(png_path.c_str(), static_cast<int>(width), static_cast<int>(height), 4, pixels.data(), static_cast<int>(width * 4)) == 0)
			{
				SFG_ERR("failed to write GLB ORM PNG {0}", png_path.c_str());
				return false;
			}

			const string_t source_rel		  = make_relative_inside_assets(assets_path, png_path.c_str());
			const sid_t	   source_guid		  = TO_SID(source_rel);
			const sid_t	   source_parent_guid = compute_parent_folder_guid(source_rel);

			return editor_asset_importer_t::write_asset_and_emit(
				assets_path, target_directory, asset_name.c_str(), "texture"_hs, source_guid, source_rel, source_parent_guid, {.options = editor_asset_value_t::take_json(cook_options)}, true, callbacks, &out_guid);
		}

		bool import_material(const string_t&						assets_path,
							 const char*							target_directory,
							 const char*							source_full_path,
							 const char*							default_lit_shader_source_path,
							 const tg3_model&						model,
							 const tg3_material&					material,
							 u32									material_index,
							 const texture_cook_config_t&			texture_config,
							 bool									import_textures,
							 bool									force_double_sided_off,
							 const hash_map_t<u64, sid_t>&			texture_guid_map,
							 hash_map_t<u32, sid_t>&				material_guid_map,
							 glb_name_registry_t&					asset_names,
							 const editor_asset_import_callbacks_t& callbacks)
		{
			string_t asset_name = get_tg3_asset_name(material.name);

			if (asset_name.empty())
			{
				asset_name = file_system_t::get_filename_from_path(source_full_path);
				asset_name += "_material_";
				asset_name += std::to_string(material_index);
			}

			asset_name = reserve_name(asset_names, asset_name);

			const i32 base_index	  = material.pbr_metallic_roughness.base_color_texture.index;
			const i32 normal_index	  = material.normal_texture.index;
			const i32 orm_index		  = material.pbr_metallic_roughness.metallic_roughness_texture.index;
			const i32 emissive_index  = material.emissive_texture.index;
			const i32 occlusion_index = material.occlusion_texture.index;

			const glb_texture_transform_t base_transform	 = get_texture_transform(material.pbr_metallic_roughness.base_color_texture.ext);
			const glb_texture_transform_t normal_transform	 = get_texture_transform(material.normal_texture.ext);
			const glb_texture_transform_t orm_transform		 = orm_index >= 0 ? get_texture_transform(material.pbr_metallic_roughness.metallic_roughness_texture.ext) : get_texture_transform(material.occlusion_texture.ext);
			const glb_texture_transform_t emissive_transform = get_texture_transform(material.emissive_texture.ext);

			const bool is_transparent = material.alpha_mode.data != nullptr && string_view_t(material.alpha_mode.data, material.alpha_mode.len) == "BLEND";
			const bool is_cutoff	  = material.alpha_mode.data != nullptr && string_view_t(material.alpha_mode.data, material.alpha_mode.len) == "MASK";
			const f32  ao_multiplier  = import_textures && orm_index >= 0 && orm_index == occlusion_index ? math::clamp(static_cast<f32>(material.occlusion_texture.strength), 0.0f, 1.0f) : 1.0f;

			resource_handle_t orm_guid = DEFAULT_ORM_TEXTURE_ASSET_GUID;

			if (import_textures && orm_index >= 0 && orm_index == occlusion_index)
				orm_guid = get_texture_guid(texture_guid_map, orm_index, true, DEFAULT_ORM_TEXTURE_ASSET_GUID);
			else if (import_textures && (orm_index >= 0 || occlusion_index >= 0))
			{
				sid_t synthesized_orm_guid = NULL_SID;

				if (!import_orm_texture(assets_path, target_directory, model, material, texture_config, asset_name.c_str(), asset_names, callbacks, synthesized_orm_guid))
					return false;

				orm_guid = synthesized_orm_guid;
			}
			else
				orm_guid = get_texture_guid(texture_guid_map, orm_index, true, DEFAULT_ORM_TEXTURE_ASSET_GUID);

			const resource_handle_t sampler_guid = get_sampler_guid(model, material);

			material_def_t material_def = {
				.textures =
					{
						make_texture_value("albedo", get_texture_guid(texture_guid_map, base_index, false, DEFAULT_ALBEDO_TEXTURE_ASSET_GUID)),
						make_texture_value("normal", get_texture_guid(texture_guid_map, normal_index, true, DEFAULT_NORMAL_TEXTURE_ASSET_GUID)),
						make_texture_value("orm", orm_guid),
						make_texture_value("emissive", get_texture_guid(texture_guid_map, emissive_index, false, DEFAULT_EMISSIVE_TEXTURE_ASSET_GUID)),
					},
				.samplers =
					{
						make_sampler_value("albedo", sampler_guid),
						make_sampler_value("normal", sampler_guid),
						make_sampler_value("orm", sampler_guid),
						make_sampler_value("emissive", sampler_guid),
					},
				.parameters =
					{
						make_vec4_parameter("base_color_factor",
											static_cast<f32>(material.pbr_metallic_roughness.base_color_factor[0]),
											static_cast<f32>(material.pbr_metallic_roughness.base_color_factor[1]),
											static_cast<f32>(material.pbr_metallic_roughness.base_color_factor[2]),
											static_cast<f32>(material.pbr_metallic_roughness.base_color_factor[3]),
											shader_param_hint_e::color),
						make_vec4_parameter("emissive_factor", static_cast<f32>(material.emissive_factor[0]), static_cast<f32>(material.emissive_factor[1]), static_cast<f32>(material.emissive_factor[2]), 1.0f, shader_param_hint_e::color_hdr),
						make_f32_parameter("ao_multiplier", ao_multiplier),
						make_f32_parameter("roughness_multiplier", static_cast<f32>(material.pbr_metallic_roughness.roughness_factor)),
						make_f32_parameter("metallic_multiplier", static_cast<f32>(material.pbr_metallic_roughness.metallic_factor)),
						make_f32_parameter("normal_strength", static_cast<f32>(material.normal_texture.scale)),
						make_f32_parameter("alpha_cutoff", static_cast<f32>(material.alpha_cutoff)),
						make_vec4_parameter("albedo_tiling_offset", base_transform.tiling[0], base_transform.tiling[1], base_transform.offset[0], base_transform.offset[1], shader_param_hint_e::pack_uint2),
						make_vec4_parameter("normal_tiling_offset", normal_transform.tiling[0], normal_transform.tiling[1], normal_transform.offset[0], normal_transform.offset[1], shader_param_hint_e::pack_uint2),
						make_vec4_parameter("orm_tiling_offset", orm_transform.tiling[0], orm_transform.tiling[1], orm_transform.offset[0], orm_transform.offset[1], shader_param_hint_e::pack_uint2),
						make_vec4_parameter("emissive_tiling_offset", emissive_transform.tiling[0], emissive_transform.tiling[1], emissive_transform.offset[0], emissive_transform.offset[1], shader_param_hint_e::pack_uint2),
					},
				.shader			   = DEFAULT_LIT_SHADER_ASSET_GUID,
				.blend_mode		   = is_transparent ? material_blend_mode_e::alpha : material_blend_mode_e::opaque,
				.write_shadows	   = !is_transparent,
				.write_reflections = true,
				.double_sided	   = !force_double_sided_off && material.double_sided != 0,
				.use_alpha_cutoff  = is_cutoff,
			};

			if (!editor_asset_validator_t::validate_material_def_with_shader_path(default_lit_shader_source_path, material_def))
				return false;

			nlohmann::json embedded_source = material_def;
			embedded_source["schema"]	   = "sfg.schema.material";
			sid_t guid					   = NULL_SID;

			if (!editor_asset_importer_t::write_asset_and_emit(assets_path, target_directory, asset_name.c_str(), "material"_hs, NULL_SID, {}, NULL_SID, {.source = editor_asset_value_t::take_json(embedded_source)}, true, callbacks, &guid))
				return false;

			material_guid_map[material_index] = guid;
			return true;
		}

		struct glb_rig_t
		{
			vector_t<i32>	   joints		= {};
			vector_t<mat4x3_t> inverse_bind = {};
		};

		struct glb_skin_binding_t
		{
			vector_t<u32> remap		  = {};
			mat4x3_t	  to_rig	  = mat4x3_t::identity;
			u32			  rig		  = UINT32_MAX;
			u32			  rigid_joint = UINT32_MAX;
		};

		struct glb_rigs_t
		{
			vector_t<glb_rig_t>			 rigs		   = {};
			vector_t<glb_skin_binding_t> bindings	   = {};
			vector_t<u32>				 mesh_bindings = {};
			vector_t<tg3_node>			 nodes		   = {};
			vector_t<tg3_mesh>			 meshes		   = {};
			vector_t<tg3_skin>			 skins		   = {};
			vector_t<u32>				 parents	   = {};
		};

		bool same_transform(const mat4x3_t& a, const mat4x3_t& b)
		{
			for (u32 i = 0; i < 12; ++i)
			{
				if (math::abs(a[i] - b[i]) > 0.0001f * math::max(1.0f, math::abs(b[i])))
					return false;
			}

			return true;
		}

		// Shared joint nodes must agree on one mesh-to-rig transform across the entire skin.
		bool match_skin(const tg3_skin& skin, const vector_t<mat4x3_t>& inverse_bind, const glb_rig_t& rig, glb_skin_binding_t& binding)
		{
			u32 shared = 0;

			for (u32 i = 0; i < skin.joints_count; ++i)
			{
				const auto it = std::find(rig.joints.begin(), rig.joints.end(), skin.joints[i]);

				if (it == rig.joints.end())
					continue;

				const mat4x3_t& reference = rig.inverse_bind[it - rig.joints.begin()];

				if (shared == 0)
					binding.to_rig = same_transform(reference, inverse_bind[i]) ? mat4x3_t::identity : reference.inverse() * inverse_bind[i];

				if (!same_transform(reference * binding.to_rig, inverse_bind[i]))
					return false;

				++shared;
			}

			return shared != 0 && rig.joints.size() + skin.joints_count - shared <= MAX_SKELETON_BONES;
		}

		mat4x3_t node_local(const tg3_node& node, const glb_basis_conversion_t& basis)
		{
			vec3f_t position = vec3f_t::zero;
			quat_t	rotation = quat_t::identity;
			vec3f_t scale	 = vec3f_t::one;
			get_node_transform(node, basis, position, rotation, scale);
			return mat4x3_t::transform(position, rotation, scale);
		}

		bool build_rigs(tg3_model& model, const glb_basis_conversion_t& basis, glb_rigs_t& data)
		{
			data.bindings.resize(model.skins_count);
			data.parents.resize(model.nodes_count, UINT32_MAX);
			data.nodes.assign(model.nodes, model.nodes + model.nodes_count);

			if (model.meshes_count != 0)
				data.meshes.assign(model.meshes, model.meshes + model.meshes_count);

			for (u32 i = 0; i < model.nodes_count; ++i)
			{
				const tg3_node& node = model.nodes[i];

				for (u32 j = 0; j < node.children_count; ++j)
				{
					const i32 child = node.children[j];

					if (child < 0 || static_cast<u32>(child) >= model.nodes_count || data.parents[child] != UINT32_MAX)
						return false;

					data.parents[child] = i;
				}
			}

			// Start with complete skins so subsets can reuse their joint order regardless of file order.
			vector_t<u32> skin_order = {};
			skin_order.reserve(model.skins_count);

			for (u32 i = 0; i < model.skins_count; ++i)
				skin_order.push_back(i);

			std::sort(skin_order.begin(), skin_order.end(), [&model](u32 a, u32 b) {
				const u32 count_a = model.skins[a].joints_count;
				const u32 count_b = model.skins[b].joints_count;
				return count_a == count_b ? a < b : count_a > count_b;
			});

			vector_t<mat4x3_t> inverse_bind = {};

			for (u32 i : skin_order)
			{
				const tg3_skin& skin = model.skins[i];

				if (skin.joints_count == 0 || skin.joints_count > MAX_SKELETON_BONES)
					return false;

				inverse_bind.resize(skin.joints_count);

				for (u32 j = 0; j < skin.joints_count; ++j)
				{
					if (skin.joints[j] < 0 || static_cast<u32>(skin.joints[j]) >= model.nodes_count || std::find(skin.joints, skin.joints + j, skin.joints[j]) != skin.joints + j)
						return false;

					if (!editor_glb_import_util_t::read_inverse_bind_matrix(model, skin, basis, j, inverse_bind[j]))
						return false;
				}

				glb_skin_binding_t& binding = data.bindings[i];
				u32					index	= 0;

				while (index < data.rigs.size() && !match_skin(skin, inverse_bind, data.rigs[index], binding))
					++index;

				if (index == data.rigs.size())
				{
					binding.to_rig = mat4x3_t::identity;
					data.rigs.emplace_back();
					data.skins.push_back(skin);
				}

				binding.rig				= index;
				glb_rig_t&	   rig		= data.rigs[index];
				const mat4x3_t from_rig = binding.to_rig.inverse();

				for (u32 j = 0; j < skin.joints_count; ++j)
				{
					const auto it = std::find(rig.joints.begin(), rig.joints.end(), skin.joints[j]);
					binding.remap.push_back(static_cast<u32>(it - rig.joints.begin()));

					if (it == rig.joints.end())
					{
						rig.joints.push_back(skin.joints[j]);
						rig.inverse_bind.push_back(inverse_bind[j] * from_rig);
					}
				}
			}

			for (u32 i = 0; i < data.rigs.size(); ++i)
			{
				auto&		 rig			  = data.rigs[i];
				const size_t skin_joint_count = rig.joints.size();

				// Preserve transform nodes between skin joints without shifting any vertex indices.
				for (size_t j = 0; j < skin_joint_count; ++j)
				{
					const u32 node	   = static_cast<u32>(rig.joints[j]);
					u32		  ancestor = data.parents[node];
					u32		  depth	   = 0;

					while (ancestor != UINT32_MAX && std::find(rig.joints.begin(), rig.joints.end(), static_cast<i32>(ancestor)) == rig.joints.end())
					{
						if (++depth > model.nodes_count)
							return false;

						ancestor = data.parents[ancestor];
					}

					if (ancestor == UINT32_MAX)
						continue;

					mat4x3_t inverse = rig.inverse_bind[j];

					for (u32 child = node; data.parents[child] != ancestor; child = data.parents[child])
					{
						if (rig.joints.size() == MAX_SKELETON_BONES)
						{
							SFG_ERR("GLB skeleton exceeds joint capacity including intermediate nodes");
							return false;
						}

						inverse = node_local(model.nodes[child], basis) * inverse;
						rig.joints.push_back(static_cast<i32>(data.parents[child]));
						rig.inverse_bind.push_back(inverse);
					}
				}

				data.skins[i].joints	   = rig.joints.data();
				data.skins[i].joints_count = static_cast<u32>(rig.joints.size());
			}

			data.mesh_bindings.resize(model.meshes_count, UINT32_MAX);
			vector_t<u8> used = {};
			used.resize(model.meshes_count);

			for (u32 i = 0; i < model.nodes_count; ++i)
			{
				tg3_node& node = data.nodes[i];

				if (node.mesh < 0)
					continue;

				if (static_cast<u32>(node.mesh) >= model.meshes_count || (node.skin >= 0 && static_cast<u32>(node.skin) >= model.skins_count))
					return false;

				u32 binding = node.skin < 0 ? UINT32_MAX : static_cast<u32>(node.skin);

				// Bake rigid accessories parented to a joint as single-influence meshes.
				if (binding == UINT32_MAX)
				{
					mat4x3_t local = mat4x3_t::identity;
					u32		 depth = 0;

					for (u32 ancestor = i; ancestor != UINT32_MAX && binding == UINT32_MAX; ancestor = data.parents[ancestor])
					{
						if (++depth > model.nodes_count)
							return false;

						for (u32 j = 0; j < data.rigs.size(); ++j)
						{
							const glb_rig_t& rig = data.rigs[j];
							const auto		 it	 = std::find(rig.joints.begin(), rig.joints.end(), static_cast<i32>(ancestor));

							if (it == rig.joints.end())
								continue;

							const u32 joint = static_cast<u32>(it - rig.joints.begin());
							binding			= static_cast<u32>(data.bindings.size());
							data.bindings.push_back({.to_rig = rig.inverse_bind[joint].inverse() * local, .rig = j, .rigid_joint = joint});
							break;
						}

						local = node_local(model.nodes[ancestor], basis) * local;
					}
				}

				const u32 mesh = static_cast<u32>(node.mesh);

				if (used[mesh] && data.mesh_bindings[mesh] != binding)
				{
					node.mesh = static_cast<i32>(data.meshes.size());
					data.meshes.push_back(model.meshes[mesh]);
					data.mesh_bindings.push_back(binding);
				}
				else
				{
					used[mesh]				 = 1;
					data.mesh_bindings[mesh] = binding;
				}

				if (binding != UINT32_MAX)
					node.skin = static_cast<i32>(data.bindings[binding].rig);
			}

			model.meshes	   = data.meshes.data();
			model.meshes_count = static_cast<u32>(data.meshes.size());
			model.skins		   = data.skins.data();
			model.skins_count  = static_cast<u32>(data.skins.size());
			model.nodes		   = data.nodes.data();
			return true;
		}

		bool bind_primitive(primitive_skinned_def_t& primitive, const glb_skin_binding_t& binding)
		{
			for (auto& vertex : primitive.vertices)
			{
				if (binding.rigid_joint != UINT32_MAX)
				{
					vertex.bone_indices = {binding.rigid_joint, 0, 0, 0};
					vertex.bone_weights = {1.0f, 0.0f, 0.0f, 0.0f};
					continue;
				}

				const auto remap = [&binding](u32& joint, f32 weight) {
					if (weight == 0.0f)
						joint = 0;
					else if (joint >= binding.remap.size())
						return false;
					else
						joint = binding.remap[joint];

					return true;
				};

				auto&		indices = vertex.bone_indices;
				const auto& weights = vertex.bone_weights;

				if (!remap(indices.x, weights.x) || !remap(indices.y, weights.y) || !remap(indices.z, weights.z) || !remap(indices.w, weights.w))
					return false;
			}

			if (!same_transform(binding.to_rig, mat4x3_t::identity))
				mesh_util_t::transform(primitive, binding.to_rig);

			return true;
		}

		bool build_raw_mesh_def(
			const tg3_model& model, const tg3_mesh* meshes, const glb_basis_conversion_t& basis, u32 mesh_count, const hash_map_t<u32, sid_t>& material_guid_map, const char* name, const glb_rigs_t& rigs, bool combine_meshes, mesh_def_t& out)
		{
			out.name = name;

			vector_t<resource_handle_t> materials			   = {};
			vector_t<u32>				local_material_indices = {};
			u32							default_material_index = UINT32_MAX;
			collect_mesh_materials(model, meshes, mesh_count, material_guid_map, materials, &local_material_indices, &default_material_index);

			if (materials.size() > SFG_MESH_RENDERER_MAX_MATERIALS)
			{
				SFG_ERR("GLB mesh {0} requires {1} material slots, exceeding the limit of {2}", name, materials.size(), SFG_MESH_RENDERER_MAX_MATERIALS);
				return false;
			}

			out.preview_materials = std::move(materials);

			const u32  first_mesh = static_cast<u32>(meshes - model.meshes);
			const bool is_skinned = !rigs.mesh_bindings.empty() && rigs.mesh_bindings[first_mesh] != UINT32_MAX;

			const bool					  bake_node_transforms = combine_meshes && !is_skinned;
			vector_t<glb_mesh_instance_t> instances			   = {};

			if (bake_node_transforms && !editor_glb_import_util_t::collect_mesh_instances(model, basis, instances))
				return false;

			const size_t instance_count	 = bake_node_transforms ? instances.size() : mesh_count;
			size_t		 primitive_count = 0;

			for (size_t mesh_i = 0; mesh_i < instance_count; ++mesh_i)
			{
				const tg3_mesh& mesh = bake_node_transforms ? model.meshes[instances[mesh_i].mesh_index] : meshes[mesh_i];
				primitive_count += mesh.primitives_count;
			}

			if (is_skinned)
				out.skinned_primitives.reserve(primitive_count);
			else
				out.static_primitives.reserve(primitive_count);

			for (size_t mesh_i = 0; mesh_i < instance_count; ++mesh_i)
			{
				const tg3_mesh& mesh = bake_node_transforms ? model.meshes[instances[mesh_i].mesh_index] : meshes[mesh_i];

				for (u32 primitive_i = 0; primitive_i < mesh.primitives_count; ++primitive_i)
				{
					const tg3_primitive& primitive		= mesh.primitives[primitive_i];
					const u32			 material_index = primitive.material >= 0 && static_cast<u32>(primitive.material) < model.materials_count ? local_material_indices[static_cast<u32>(primitive.material)] : default_material_index;
					SFG_ASSERT(material_index != UINT32_MAX);

					if (is_skinned)
					{
						primitive_skinned_def_t primitive_def = {};

						if (!editor_glb_import_util_t::import_skinned_primitive(model, primitive, basis, material_index, primitive_def))
							return false;

						const u32 binding = rigs.mesh_bindings[first_mesh + mesh_i];

						if (binding == UINT32_MAX || !bind_primitive(primitive_def, rigs.bindings[binding]))
							return false;

						out.skinned_primitives.push_back(std::move(primitive_def));
					}
					else
					{
						primitive_static_def_t primitive_def = {};

						if (!editor_glb_import_util_t::import_static_primitive(model, primitive, basis, material_index, primitive_def))
							return false;

						if (bake_node_transforms)
							mesh_util_t::transform(primitive_def, instances[mesh_i].transform);

						out.static_primitives.push_back(std::move(primitive_def));
					}
				}
			}

			vec3f_t bounds_min = {std::numeric_limits<f32>::max(), std::numeric_limits<f32>::max(), std::numeric_limits<f32>::max()};
			vec3f_t bounds_max = {std::numeric_limits<f32>::lowest(), std::numeric_limits<f32>::lowest(), std::numeric_limits<f32>::lowest()};
			bool	has_bounds = false;

			for (const primitive_static_def_t& primitive : out.static_primitives)
			{
				for (const vertex_static_t& vertex : primitive.vertices)
				{
					bounds_min = vec3f_t::min(bounds_min, vertex.pos);
					bounds_max = vec3f_t::max(bounds_max, vertex.pos);
					has_bounds = true;
				}
			}

			for (const primitive_skinned_def_t& primitive : out.skinned_primitives)
			{
				for (const vertex_skinned_t& vertex : primitive.vertices)
				{
					bounds_min = vec3f_t::min(bounds_min, vertex.pos);
					bounds_max = vec3f_t::max(bounds_max, vertex.pos);
					has_bounds = true;
				}
			}

			if (!has_bounds)
				return false;

			out.local_bounds = aabb_t(bounds_min, bounds_max);
			return true;
		}

		string_t make_mesh_base_name(const char* source_full_path, const tg3_model& model, const tg3_mesh* meshes, u32 mesh_count)
		{
			string_t asset_name = {};

			if (mesh_count == 1)
				asset_name = get_tg3_asset_name(meshes[0].name);

			if (asset_name.empty())
			{
				asset_name = file_system_t::get_filename_from_path(source_full_path);
				asset_name += "_mesh";

				if (mesh_count == 1)
				{
					const u32 mesh_index = static_cast<u32>(meshes - model.meshes);
					asset_name += "_";
					asset_name += std::to_string(mesh_index);
				}
			}

			return asset_name;
		}

		bool build_raw_collision_def(const tg3_model& model, const tg3_mesh* meshes, const glb_basis_conversion_t& basis, u32 mesh_count, bool combine_meshes, physics_collision_mesh_def_t& out)
		{
			vector_t<glb_mesh_instance_t> instances = {};

			if (combine_meshes && !editor_glb_import_util_t::collect_mesh_instances(model, basis, instances))
				return false;

			const size_t instance_count = combine_meshes ? instances.size() : mesh_count;

			for (size_t mesh_i = 0; mesh_i < instance_count; ++mesh_i)
			{
				const tg3_mesh& mesh		 = combine_meshes ? model.meshes[instances[mesh_i].mesh_index] : meshes[mesh_i];
				const size_t	vertex_begin = out.vertices.size();
				const size_t	index_begin	 = out.indices.size();

				for (u32 primitive_i = 0; primitive_i < mesh.primitives_count; ++primitive_i)
				{
					if (!editor_glb_import_util_t::import_collision_primitive(model, mesh.primitives[primitive_i], basis, out))
						return false;
				}

				if (combine_meshes)
				{
					const mat4x3_t& transform = instances[mesh_i].transform;

					for (size_t i = vertex_begin; i < out.vertices.size(); ++i)
						out.vertices[i] = transform * out.vertices[i];

					if (transform.to_linear3x3().determinant() < 0.0f)
					{
						for (size_t i = index_begin; i < out.indices.size(); i += 3)
							std::swap(out.indices[i + 1], out.indices[i + 2]);
					}
				}
			}

			return !out.vertices.empty() && !out.indices.empty();
		}

		sid_t find_preview_skeleton_guid(const tg3_model& model, const tg3_mesh* meshes, u32 mesh_count, const hash_map_t<u32, sid_t>& skeleton_guid_map)
		{
			if (skeleton_guid_map.empty() || meshes == nullptr || mesh_count == 0)
				return NULL_SID;

			const u32 first_mesh_index = static_cast<u32>(meshes - model.meshes);
			const u32 last_mesh_index  = first_mesh_index + mesh_count;

			for (u32 i = 0; i < model.nodes_count; ++i)
			{
				const tg3_node& node = model.nodes[i];

				if (node.mesh < 0 || node.skin < 0)
					continue;

				const u32 node_mesh = static_cast<u32>(node.mesh);

				if (node_mesh < first_mesh_index || node_mesh >= last_mesh_index)
					continue;

				const auto skel_it = skeleton_guid_map.find(static_cast<u32>(node.skin));

				if (skel_it != skeleton_guid_map.end())
					return skel_it->second;
			}

			return skeleton_guid_map.size() == 1 ? skeleton_guid_map.begin()->second : NULL_SID;
		}

		bool import_mesh(const string_t&						assets_path,
						 const char*							target_directory,
						 const char*							source_full_path,
						 const tg3_model&						model,
						 const tg3_mesh*						meshes,
						 const glb_basis_conversion_t&			basis,
						 u32									mesh_count,
						 const hash_map_t<u32, sid_t>&			material_guid_map,
						 const hash_map_t<u32, sid_t>&			skeleton_guid_map,
						 const glb_rigs_t&						rigs,
						 bool									optimize_mesh,
						 bool									combine_meshes,
						 hash_map_t<u32, sid_t>*				mesh_guid_map,
						 glb_name_registry_t&					asset_names,
						 const editor_asset_import_callbacks_t& callbacks,
						 sid_t*									out_mesh_guid)
		{
			string_t asset_name = make_mesh_base_name(source_full_path, model, meshes, mesh_count);
			asset_name			= reserve_name(asset_names, asset_name);

			mesh_def_t mesh_def = {};

			if (!build_raw_mesh_def(model, meshes, basis, mesh_count, material_guid_map, asset_name.c_str(), rigs, combine_meshes, mesh_def))
			{
				SFG_ERR("failed to build raw GLB mesh {0}", asset_name.c_str());
				return false;
			}

			// Note: mesh optimization runs during cooking, not import — raw .sfg_mesh stays unoptimized.
			ostream_t raw_stream = {};

			if (!mesh_cooker_t::serialize_raw_blob(mesh_def, raw_stream))
				return false;

			const string_t blob_path = make_file_path(target_directory, asset_name.c_str(), "sfg_mesh");

			if (!write_compressed_blob(blob_path.c_str(), raw_stream))
				return false;

			const mesh_cook_config_t mesh_cook_config = {.optimize_mesh = optimize_mesh};
			nlohmann::json			 cook_options	  = {};

			if (!serialize_reflected_to_json(mesh_cook_config, cook_options))
				return false;

			nlohmann::json editor_metadata		 = nlohmann::json::object();
			editor_metadata["preview_materials"] = mesh_def.preview_materials;

			if (!mesh_def.skinned_primitives.empty())
			{
				const sid_t preview_skeleton = find_preview_skeleton_guid(model, meshes, mesh_count, skeleton_guid_map);

				if (preview_skeleton != NULL_SID)
					editor_metadata["preview_skeleton"] = preview_skeleton;
			}

			const string_t source_rel		  = make_relative_inside_assets(assets_path, blob_path.c_str());
			const sid_t	   source_guid		  = TO_SID(source_rel);
			const sid_t	   source_parent_guid = compute_parent_folder_guid(source_rel);
			sid_t		   guid				  = NULL_SID;

			if (!editor_asset_importer_t::write_asset_and_emit(assets_path,
															   target_directory,
															   asset_name.c_str(),
															   "mesh"_hs,
															   source_guid,
															   source_rel,
															   source_parent_guid,
															   {.options = editor_asset_value_t::take_json(cook_options), .metadata = editor_asset_value_t::take_json(editor_metadata)},
															   true,
															   callbacks,
															   &guid))
				return false;

			if (mesh_guid_map != nullptr && mesh_count == 1)
			{
				const u32 mesh_index		 = static_cast<u32>(meshes - model.meshes);
				(*mesh_guid_map)[mesh_index] = guid;
			}

			if (out_mesh_guid != nullptr)
				*out_mesh_guid = guid;

			return true;
		}

		bool import_collision(const string_t&						 assets_path,
							  const char*							 target_directory,
							  const char*							 source_full_path,
							  const tg3_model&						 model,
							  const tg3_mesh*						 meshes,
							  const glb_basis_conversion_t&			 basis,
							  u32									 mesh_count,
							  bool									 optimize_mesh,
							  bool									 combine_meshes,
							  hash_map_t<u32, sid_t>*				 collision_guid_map,
							  glb_name_registry_t&					 asset_names,
							  const editor_asset_import_callbacks_t& callbacks,
							  sid_t*								 out_collision_guid)
		{
			string_t asset_name = make_mesh_base_name(source_full_path, model, meshes, mesh_count);
			asset_name += "_collision";
			asset_name = reserve_name(asset_names, asset_name);

			physics_collision_mesh_def_t collision_def = {};

			if (!build_raw_collision_def(model, meshes, basis, mesh_count, combine_meshes, collision_def))
			{
				SFG_ERR("failed to build raw GLB collision mesh {0}", asset_name.c_str());
				return false;
			}

			ostream_t raw_stream = {};

			if (!physics_collision_mesh_cooker_t::serialize_raw_blob(collision_def, raw_stream))
				return false;

			const string_t blob_path = make_file_path(target_directory, asset_name.c_str(), "sfg_col");

			if (!write_compressed_blob(blob_path.c_str(), raw_stream))
				return false;

			const physics_collision_mesh_cook_config_t collision_cook_config = {.optimize_mesh = optimize_mesh};
			nlohmann::json							   cook_options			 = {};

			if (!serialize_reflected_to_json(collision_cook_config, cook_options))
				return false;

			const string_t source_rel		  = make_relative_inside_assets(assets_path, blob_path.c_str());
			const sid_t	   source_guid		  = TO_SID(source_rel);
			const sid_t	   source_parent_guid = compute_parent_folder_guid(source_rel);
			sid_t		   guid				  = NULL_SID;

			if (!editor_asset_importer_t::write_asset_and_emit(
					assets_path, target_directory, asset_name.c_str(), "physics_collision_mesh"_hs, source_guid, source_rel, source_parent_guid, {.options = editor_asset_value_t::take_json(cook_options)}, true, callbacks, &guid))
				return false;

			if (collision_guid_map != nullptr && mesh_count == 1)
			{
				const u32 mesh_index			  = static_cast<u32>(meshes - model.meshes);
				(*collision_guid_map)[mesh_index] = guid;
			}

			if (out_collision_guid != nullptr)
				*out_collision_guid = guid;

			return true;
		}

		sid_t find_preview_mesh_guid(const tg3_model& model, u32 skin_index, const hash_map_t<u32, sid_t>& mesh_guid_map, sid_t combined_mesh_guid)
		{
			if (combined_mesh_guid != NULL_SID)
				return combined_mesh_guid;

			for (u32 node_index = 0; node_index < model.nodes_count; ++node_index)
			{
				const tg3_node& node = model.nodes[node_index];

				if (node.skin != static_cast<i32>(skin_index) || node.mesh < 0 || static_cast<u32>(node.mesh) >= model.meshes_count)
					continue;

				const auto mesh_it = mesh_guid_map.find(static_cast<u32>(node.mesh));

				if (mesh_it != mesh_guid_map.end())
					return mesh_it->second;
			}

			return NULL_SID;
		}

		bool import_skeleton(const string_t&						assets_path,
							 const char*							target_directory,
							 const string_t&						asset_name,
							 sid_t									preset_guid,
							 const tg3_model&						model,
							 const tg3_skin&						skin,
							 const glb_rigs_t&						rigs,
							 const glb_basis_conversion_t&			basis,
							 u32									skin_index,
							 const hash_map_t<u32, sid_t>&			mesh_guid_map,
							 sid_t									combined_mesh_guid,
							 mat4x3_t&								out_bind_correction,
							 hash_map_t<u32, sid_t>&				skeleton_guid_map,
							 const editor_asset_import_callbacks_t& callbacks)
		{
			out_bind_correction = mat4x3_t::identity;

			if (skin.joints_count > MAX_SKELETON_BONES)
			{
				SFG_ERR("glb skeleton has too many bones: {0} (maximum is {1})", skin.joints_count, MAX_SKELETON_BONES);
				return false;
			}

			vector_t<u32> node_to_joint_index = {};
			node_to_joint_index.resize(model.nodes_count, SKELETON_JOINT_NO_PARENT);

			skeleton_def_t skeleton = {
				.name		  = asset_name,
				.preview_mesh = find_preview_mesh_guid(model, skin_index, mesh_guid_map, combined_mesh_guid),
			};
			skeleton.joints.resize(skin.joints_count);

			for (u32 i = 0; i < skin.joints_count; ++i)
			{
				const i32 node_index = skin.joints[i];

				if (node_index < 0 || static_cast<u32>(node_index) >= model.nodes_count)
					return false;

				const u32 node_index_u32 = static_cast<u32>(node_index);

				if (node_to_joint_index[node_index_u32] != SKELETON_JOINT_NO_PARENT)
					return false;

				node_to_joint_index[node_index_u32] = i;

				const tg3_node& node = model.nodes[node_index_u32];
				string_t		name = node.name.data != nullptr && node.name.len != 0 ? string_t(node.name.data, node.name.len) : string_t();

				if (name.empty())
				{
					name = "joint_";
					name += std::to_string(i);
				}

				skeleton_joint_def_t& joint = skeleton.joints[i];
				joint.name					= name;
				joint.name_hash				= hashing_t::to_sid(name);
				joint.local					= node_local(node, basis);
				joint.inverse_bind			= rigs.rigs[skin_index].inverse_bind[i];
			}

			for (u32 i = 0; i < skin.joints_count; ++i)
			{
				const tg3_node& node = model.nodes[skin.joints[i]];

				for (u32 child_i = 0; child_i < node.children_count; ++child_i)
				{
					const i32 child_node_index = node.children[child_i];

					if (child_node_index < 0 || static_cast<u32>(child_node_index) >= model.nodes_count)
						return false;

					const u32 child_joint_index = node_to_joint_index[child_node_index];

					if (child_joint_index != SKELETON_JOINT_NO_PARENT)
						skeleton.joints[child_joint_index].parent_index = i;
				}
			}

			if (skin.skeleton >= 0 && static_cast<u32>(skin.skeleton) < model.nodes_count)
				skeleton.root_joint_index = node_to_joint_index[skin.skeleton];

			if (skeleton.root_joint_index != SKELETON_JOINT_NO_PARENT && skeleton.joints[skeleton.root_joint_index].parent_index != SKELETON_JOINT_NO_PARENT)
				skeleton.root_joint_index = SKELETON_JOINT_NO_PARENT;

			if (skeleton.root_joint_index == SKELETON_JOINT_NO_PARENT)
			{
				for (u32 i = 0; i < skin.joints_count; ++i)
				{
					if (skeleton.joints[i].parent_index == SKELETON_JOINT_NO_PARENT)
					{
						skeleton.root_joint_index = i;
						break;
					}
				}
			}

			if (skin.joints_count != 0 && skeleton.root_joint_index == SKELETON_JOINT_NO_PARENT)
				return false;

			if (!skeleton.build_evaluation_order())
				return false;

			if (!skeleton.joints.empty())
			{
				vector_t<mat4x3_t> bind_globals = {};
				bind_globals.resize(skeleton.joints.size());

				for (u32 joint_index : skeleton.evaluation_order)
				{
					const skeleton_joint_def_t& joint = skeleton.joints[joint_index];
					bind_globals[joint_index]		  = joint.parent_index == SKELETON_JOINT_NO_PARENT ? joint.local : bind_globals[joint.parent_index] * joint.local;
				}

				const u32 correction_joint_index = skeleton.root_joint_index != SKELETON_JOINT_NO_PARENT ? skeleton.root_joint_index : skeleton.evaluation_order.front();
				out_bind_correction				 = bind_globals[correction_joint_index] * skeleton.joints[correction_joint_index].inverse_bind;
				skeleton.skinning_transform		 = out_bind_correction.inverse();

				u32 depth = 0;

				for (u32 parent = rigs.parents[skin.joints[correction_joint_index]]; parent != UINT32_MAX; parent = rigs.parents[parent])
				{
					if (++depth > model.nodes_count)
						return false;

					out_bind_correction = node_local(model.nodes[parent], basis) * out_bind_correction;
				}

				vec3f_t bounds_min = skeleton.skinning_transform * bind_globals[skeleton.root_joint_index].get_translation();
				vec3f_t bounds_max = bounds_min;

				for (const mat4x3_t& bind_global : bind_globals)
				{
					const vec3f_t position = skeleton.skinning_transform * bind_global.get_translation();
					bounds_min			   = vec3f_t::min(bounds_min, position);
					bounds_max			   = vec3f_t::max(bounds_max, position);
				}

				skeleton.local_bounds = aabb_t(bounds_min, bounds_max);
			}

			nlohmann::json embedded_source = nlohmann::json::object();

			if (!serialize_reflected_to_json(skeleton, embedded_source))
				return false;

			embedded_source.erase("preview_mesh");
			embedded_source.erase("preview_animation");

			nlohmann::json editor_metadata		 = nlohmann::json::object();
			editor_metadata["preview_mesh"]		 = skeleton.preview_mesh;
			editor_metadata["preview_animation"] = skeleton.preview_animation;

			sid_t guid = NULL_SID;

			if (!editor_asset_importer_t::write_asset_and_emit(assets_path,
															   target_directory,
															   asset_name.c_str(),
															   "skeleton"_hs,
															   NULL_SID,
															   {},
															   NULL_SID,
															   {.guid = preset_guid, .source = editor_asset_value_t::take_json(embedded_source), .metadata = editor_asset_value_t::take_json(editor_metadata)},
															   true,
															   callbacks,
															   &guid))
				return false;

			skeleton_guid_map[skin_index] = guid;
			return true;
		}

		bool import_animation(const string_t&						 assets_path,
							  const char*							 target_directory,
							  const char*							 source_full_path,
							  const tg3_model&						 model,
							  const tg3_animation&					 animation,
							  const glb_basis_conversion_t&			 basis,
							  u32									 animation_index,
							  const hash_map_t<u32, sid_t>&			 skeleton_guid_map,
							  glb_name_registry_t&					 asset_names,
							  const editor_asset_import_callbacks_t& callbacks)
		{
			string_t asset_name = get_tg3_asset_name(animation.name);

			if (asset_name.empty())
			{
				asset_name = file_system_t::get_filename_from_path(source_full_path);
				asset_name += "_animation_";
				asset_name += std::to_string(animation_index);
			}

			asset_name = reserve_name(asset_names, asset_name);

			animation_def_t animation_def = {
				.name	   = asset_name,
				.name_hash = hashing_t::to_sid(asset_name),
			};

			u32 preview_skin_index = UINT32_MAX;

			if (!editor_glb_import_util_t::import_animation(model, animation, basis, animation_def, preview_skin_index))
				return false;

			const auto skeleton_it = skeleton_guid_map.find(preview_skin_index);

			if (skeleton_it == skeleton_guid_map.end())
				return false;

			const sid_t preview_skeleton = skeleton_it->second;

			ostream_t raw_stream = {};

			if (!animation_cooker_t::serialize_raw_blob(animation_def, raw_stream))
				return false;

			const string_t blob_path = make_file_path(target_directory, asset_name.c_str(), "sfg_anim");

			if (!write_compressed_blob(blob_path.c_str(), raw_stream))
				return false;

			const animation_cook_config_t anim_cook_config = {};
			nlohmann::json				  cook_options	   = {};

			if (!serialize_reflected_to_json(anim_cook_config, cook_options))
				return false;

			nlohmann::json embedded = nlohmann::json::object();
			embedded["events"]		= nlohmann::json::array();

			nlohmann::json editor_metadata		= nlohmann::json::object();
			editor_metadata["preview_skeleton"] = preview_skeleton;

			const string_t source_rel		  = make_relative_inside_assets(assets_path, blob_path.c_str());
			const sid_t	   source_guid		  = TO_SID(source_rel);
			const sid_t	   source_parent_guid = compute_parent_folder_guid(source_rel);

			return editor_asset_importer_t::write_asset_and_emit(assets_path,
																 target_directory,
																 asset_name.c_str(),
																 "animation"_hs,
																 source_guid,
																 source_rel,
																 source_parent_guid,
																 {.source = editor_asset_value_t::take_json(embedded), .options = editor_asset_value_t::take_json(cook_options), .metadata = editor_asset_value_t::take_json(editor_metadata)},
																 true,
																 callbacks);
		}

		bool import_prefab(const string_t&						  assets_path,
						   const char*							  target_directory,
						   const char*							  source_full_path,
						   const tg3_model&						  model,
						   const glb_basis_conversion_t&		  basis,
						   bool									  import_skinning,
						   bool									  import_lights,
						   const hash_map_t<u32, sid_t>&		  mesh_guid_map,
						   const hash_map_t<u32, sid_t>&		  skeleton_guid_map,
						   const vector_t<mat4x3_t>&			  skin_bind_corrections,
						   const hash_map_t<u32, sid_t>&		  material_guid_map,
						   glb_name_registry_t&					  asset_names,
						   sid_t								  combined_mesh_guid,
						   sid_t								  combined_collision_guid,
						   const editor_asset_import_callbacks_t& callbacks)
		{
			string_t asset_name = file_system_t::get_filename_from_path(source_full_path);
			asset_name += "_prefab";
			asset_name = reserve_name(asset_names, asset_name);

			nlohmann::json prefab_json	  = nlohmann::json::object();
			prefab_json["local_entities"] = nlohmann::json::array();
			prefab_json["components"]	  = nlohmann::json::array();

			entity_guid_t		next_guid = 1;
			const entity_guid_t root_guid = next_guid++;
			string_t			root_name = file_system_t::get_filename_from_path(source_full_path);

			prefab_json["local_entities"].push_back(world_cook_entity_header_t{
				.guid		 = root_guid,
				.parent_guid = NULL_ENTITY_GUID,
				.name		 = root_name,
				.local_pos	 = vec3f_t::zero,
				.local_rot	 = quat_t::identity,
				.local_scale = vec3f_t::one,
				.prefab		 = NULL_RESOURCE_HANDLE,
			});

			vector_t<entity_guid_t> node_guids = {};
			node_guids.resize(model.nodes_count, NULL_ENTITY_GUID);

			vector_t<u32> node_parents = {};
			node_parents.resize(model.nodes_count, UINT32_MAX);

			for (u32 node_index = 0; node_index < model.nodes_count; ++node_index)
			{
				const tg3_node& node = model.nodes[node_index];

				for (u32 child_i = 0; child_i < node.children_count; ++child_i)
				{
					const i32 child_index = node.children[child_i];

					if (child_index >= 0 && static_cast<u32>(child_index) < model.nodes_count)
						node_parents[static_cast<u32>(child_index)] = node_index;
				}
			}

			vector_t<entity_guid_t> owners = {};
			owners.resize(model.skins_count, NULL_ENTITY_GUID);

			for (u32 i = 0; import_skinning && i < model.skins_count; ++i)
			{
				entity_guid_t owner = root_guid;

				if (model.skins_count > 1 || !same_transform(skin_bind_corrections[i], mat4x3_t::identity))
				{
					owner			 = next_guid++;
					vec3f_t position = vec3f_t::zero;
					quat_t	rotation = quat_t::identity;
					vec3f_t scale	 = vec3f_t::one;
					skin_bind_corrections[i].decompose(position, rotation, scale);
					string_t name = get_tg3_asset_name(model.skins[i].name);

					if (name.empty())
						name = "Skeleton " + std::to_string(i + 1);

					prefab_json["local_entities"].push_back(world_cook_entity_header_t{
						.guid		 = owner,
						.parent_guid = root_guid,
						.name		 = name,
						.local_pos	 = position,
						.local_rot	 = rotation,
						.local_scale = scale,
						.prefab		 = NULL_RESOURCE_HANDLE,
					});
				}

				owners[i] = owner;
				prefab_json["components"].push_back({
					{"type", type_id_t<component_skeleton_t>::value},
					{"entity", owner},
					{"data", {{"skeleton", skeleton_guid_map.at(i)}}},
				});
			}

			vector_t<u8> omitted_skin_nodes = {};
			omitted_skin_nodes.resize(model.nodes_count);

			if (import_skinning)
			{
				for (u32 skin_index = 0; skin_index < model.skins_count; ++skin_index)
				{
					const tg3_skin& skin = model.skins[skin_index];

					for (u32 joint_index = 0; joint_index < skin.joints_count; ++joint_index)
					{
						const i32 joint_node_index = skin.joints[joint_index];

						if (joint_node_index < 0 || static_cast<u32>(joint_node_index) >= model.nodes_count)
							continue;

						const u32 joint_node_index_u32			 = static_cast<u32>(joint_node_index);
						omitted_skin_nodes[joint_node_index_u32] = 1;

						const u32 parent_index = node_parents[joint_node_index_u32];

						if (parent_index != UINT32_MAX)
						{
							const tg3_node& parent = model.nodes[parent_index];

							if (parent.mesh < 0 && parent.camera < 0 && parent.light < 0 && parent.emitter < 0)
								omitted_skin_nodes[parent_index] = 1;
						}
					}
				}
			}

			bool prefab_valid = true;

			const auto add_mesh_renderer = [&](entity_guid_t entity_guid, sid_t mesh_guid, const vector_t<resource_handle_t>& materials) {
				prefab_json["components"].push_back({
					{"type", type_id_t<component_mesh_renderer_t>::value},
					{"entity", entity_guid},
					{"data", {{"mesh", mesh_guid}, {"materials", materials}}},
				});
			};

			const auto add_skinned_mesh_renderer = [&](entity_guid_t entity_guid, sid_t mesh_guid, const vector_t<resource_handle_t>& materials) {
				prefab_json["components"].push_back({
					{"type", type_id_t<component_skinned_mesh_renderer_t>::value},
					{"entity", entity_guid},
					{"data", {{"mesh", mesh_guid}, {"materials", materials}}},
				});
			};

			const quat_t light_basis_rotation = quat_t::look_at(vec3f_t::zero, editor_glb_import_util_t::convert_vector(basis, vec3f_t::forward), editor_glb_import_util_t::convert_vector(basis, vec3f_t::up));

			const auto add_light = [&](const tg3_node& node, entity_guid_t parent_guid, const mat4x3_t& local_matrix) {
				if (!import_lights || node.light < 0)
					return;

				const u32 light_index = static_cast<u32>(node.light);

				if (light_index >= model.lights_count)
				{
					prefab_valid = false;
					return;
				}

				const tg3_light&	source		= model.lights[light_index];
				const string_view_t source_type = source.type.data != nullptr ? string_view_t(source.type.data, source.type.len) : string_view_t{};
				component_light_t	light		= {};

				if (source_type == "directional")
					light.type = light_type_e::directional;
				else if (source_type == "point")
					light.type = light_type_e::point;
				else if (source_type == "spot")
					light.type = light_type_e::spot;
				else
				{
					prefab_valid = false;
					return;
				}

				light.color		= {static_cast<f32>(source.color[0]), static_cast<f32>(source.color[1]), static_cast<f32>(source.color[2]), 1.0f};
				light.intensity = static_cast<f32>(source.intensity);
				light.range		= static_cast<f32>(source.range);

				if (light.type == light_type_e::spot)
				{
					light.inner_cone_degrees = math::radians_to_degrees(static_cast<f32>(source.spot.inner_cone_angle));
					light.outer_cone_degrees = math::radians_to_degrees(static_cast<f32>(source.spot.outer_cone_angle));
				}

				nlohmann::json light_json = {};

				if (!serialize_reflected_to_json(light, light_json))
				{
					prefab_valid = false;
					return;
				}

				string_t light_name = get_tg3_asset_name(source.name);

				if (light_name.empty())
					light_name = get_tg3_asset_name(node.name);

				if (light_name.empty())
					light_name = "light_" + std::to_string(light_index);

				vec3f_t local_pos	= vec3f_t::zero;
				quat_t	local_rot	= quat_t::identity;
				vec3f_t local_scale = vec3f_t::one;
				local_matrix.decompose(local_pos, local_rot, local_scale);

				const entity_guid_t light_guid = next_guid++;

				prefab_json["local_entities"].push_back(world_cook_entity_header_t{
					.guid		 = light_guid,
					.parent_guid = parent_guid,
					.name		 = light_name,
					.local_pos	 = local_pos,
					.local_rot	 = local_rot * light_basis_rotation,
					.local_scale = vec3f_t::one,
					.prefab		 = NULL_RESOURCE_HANDLE,
				});

				prefab_json["components"].push_back({
					{"type", type_id_t<component_light_t>::value},
					{"entity", light_guid},
					{"data", std::move(light_json)},
				});
			};

			const auto traverse_node = [&](const auto& self, u32 node_index, entity_guid_t parent_guid, const mat4x3_t& omitted_parent_matrix, bool lights_only) -> void {
				if (!prefab_valid || node_index >= model.nodes_count || node_guids[node_index] != NULL_ENTITY_GUID)
					return;

				const tg3_node& node   = model.nodes[node_index];
				node_guids[node_index] = root_guid;

				const bool skinned = import_skinning && node.mesh >= 0 && node.skin >= 0;

				vec3f_t node_pos   = vec3f_t::zero;
				quat_t	node_rot   = quat_t::identity;
				vec3f_t node_scale = vec3f_t::one;
				get_node_transform(node, basis, node_pos, node_rot, node_scale);

				const mat4x3_t node_matrix = omitted_parent_matrix * mat4x3_t::transform(node_pos, node_rot, node_scale);

				if (lights_only || (!skinned && omitted_skin_nodes[node_index] != 0))
				{
					add_light(node, parent_guid, node_matrix);

					for (u32 child_i = 0; child_i < node.children_count; ++child_i)
					{
						if (node.children[child_i] >= 0)
							self(self, static_cast<u32>(node.children[child_i]), parent_guid, node_matrix, lights_only);
					}

					return;
				}

				const entity_guid_t guid = next_guid++;
				node_guids[node_index]	 = guid;

				string_t node_name = get_tg3_asset_name(node.name);

				if (node_name.empty())
				{
					node_name = "node_";
					node_name += std::to_string(node_index);
				}

				// Skinning is already expressed in the owner space. A glTF mesh node's transform does not transform its skin.
				const mat4x3_t render_matrix = skinned ? mat4x3_t::identity : node_matrix;

				if (skinned)
					parent_guid = owners[node.skin];

				vec3f_t local_pos	= vec3f_t::zero;
				quat_t	local_rot	= quat_t::identity;
				vec3f_t local_scale = vec3f_t::one;
				render_matrix.decompose(local_pos, local_rot, local_scale);

				prefab_json["local_entities"].push_back(world_cook_entity_header_t{
					.guid		 = guid,
					.parent_guid = parent_guid,
					.name		 = node_name,
					.local_pos	 = local_pos,
					.local_rot	 = local_rot,
					.local_scale = local_scale,
					.prefab		 = NULL_RESOURCE_HANDLE,
				});

				if (node.mesh >= 0 && static_cast<u32>(node.mesh) < model.meshes_count && !mesh_guid_map.empty())
				{
					const u32  mesh_index = static_cast<u32>(node.mesh);
					const auto mesh_it	  = mesh_guid_map.find(mesh_index);

					if (mesh_it == mesh_guid_map.end())
					{
						prefab_valid = false;
						return;
					}

					vector_t<resource_handle_t> materials = {};
					collect_mesh_materials(model, model.meshes + mesh_index, 1, material_guid_map, materials, nullptr, nullptr);

					if (materials.size() > SFG_MESH_RENDERER_MAX_MATERIALS)
					{
						prefab_valid = false;
						return;
					}

					if (import_skinning && node.skin >= 0)
						add_skinned_mesh_renderer(guid, mesh_it->second, materials);
					else
						add_mesh_renderer(guid, mesh_it->second, materials);
				}

				if (import_lights && node.light >= 0)
				{
					mat4x3_t light_matrix = mat4x3_t::identity;

					if (import_skinning && node.skin >= 0 && static_cast<u32>(node.skin) < skin_bind_corrections.size())
						light_matrix = skin_bind_corrections[static_cast<u32>(node.skin)].inverse();

					add_light(node, guid, light_matrix);
				}

				for (u32 child_i = 0; child_i < node.children_count; ++child_i)
				{
					if (node.children[child_i] >= 0)
						self(self, static_cast<u32>(node.children[child_i]), guid, mat4x3_t::identity, lights_only);
				}
			};

			const bool combined_mesh = combined_mesh_guid != NULL_SID || combined_collision_guid != NULL_SID;

			if (combined_mesh)
			{
				vector_t<resource_handle_t> materials = {};

				if (combined_mesh_guid != NULL_SID)
					collect_mesh_materials(model, model.meshes, model.meshes_count, material_guid_map, materials, nullptr, nullptr);

				if (combined_mesh_guid != NULL_SID && materials.size() > SFG_MESH_RENDERER_MAX_MATERIALS)
					prefab_valid = false;
				else
				{
					u32	 mesh_node_count		 = 0;
					u32	 render_node_index		 = UINT32_MAX;
					i32	 combined_skin_index	 = -1;
					bool has_skinned_mesh_node	 = false;
					bool has_unskinned_mesh_node = false;
					bool has_multiple_skins		 = false;

					const auto scan_render_node = [&](const auto& self, u32 node_index) -> void {
						if (node_index >= model.nodes_count || node_guids[node_index] != NULL_ENTITY_GUID)
							return;

						node_guids[node_index] = root_guid;
						const tg3_node& node   = model.nodes[node_index];

						if (node.mesh >= 0 && static_cast<u32>(node.mesh) < model.meshes_count)
						{
							++mesh_node_count;
							render_node_index = node_index;

							if (import_skinning && node.skin >= 0)
							{
								has_skinned_mesh_node = true;

								if (combined_skin_index < 0)
									combined_skin_index = node.skin;
								else if (combined_skin_index != node.skin)
									has_multiple_skins = true;
							}
							else
								has_unskinned_mesh_node = true;
						}

						for (u32 child_i = 0; child_i < node.children_count; ++child_i)
						{
							if (node.children[child_i] >= 0)
								self(self, static_cast<u32>(node.children[child_i]));
						}
					};

					const tg3_scene* scene = (model.default_scene >= 0 && static_cast<u32>(model.default_scene) < model.scenes_count) ? (model.scenes + model.default_scene) : (model.scenes_count != 0 ? model.scenes : nullptr);

					if (scene != nullptr)
					{
						for (u32 i = 0; i < scene->nodes_count; ++i)
						{
							if (scene->nodes[i] >= 0)
								scan_render_node(scan_render_node, static_cast<u32>(scene->nodes[i]));
						}
					}
					else
					{
						for (u32 i = 0; i < model.nodes_count; ++i)
						{
							if (node_parents[i] == UINT32_MAX)
								scan_render_node(scan_render_node, i);
						}
					}

					if (combined_mesh_guid != NULL_SID && ((has_skinned_mesh_node && has_unskinned_mesh_node) || has_multiple_skins))
						return false;

					node_guids.assign(model.nodes_count, NULL_ENTITY_GUID);

					string_t mesh_name = root_name;
					mesh_name += "_mesh";

					if (mesh_node_count == 1)
					{
						mesh_name = get_tg3_asset_name(model.nodes[render_node_index].name);

						if (mesh_name.empty())
							mesh_name = "node_" + std::to_string(render_node_index);
					}

					const entity_guid_t owner = combined_skin_index < 0 ? root_guid : owners[combined_skin_index];

					const entity_guid_t mesh_entity_guid = next_guid++;

					prefab_json["local_entities"].push_back(world_cook_entity_header_t{
						.guid		 = mesh_entity_guid,
						.parent_guid = owner,
						.name		 = mesh_name,
						.local_pos	 = vec3f_t::zero,
						.local_rot	 = quat_t::identity,
						.local_scale = vec3f_t::one,
						.prefab		 = NULL_RESOURCE_HANDLE,
					});

					if (combined_mesh_guid != NULL_SID && combined_skin_index >= 0)
						add_skinned_mesh_renderer(mesh_entity_guid, combined_mesh_guid, materials);
					else if (combined_mesh_guid != NULL_SID)
						add_mesh_renderer(mesh_entity_guid, combined_mesh_guid, materials);
				}
			}

			if (!combined_mesh || import_lights)
			{
				const tg3_scene* scene = (model.default_scene >= 0 && static_cast<u32>(model.default_scene) < model.scenes_count) ? (model.scenes + model.default_scene) : (model.scenes_count != 0 ? model.scenes : nullptr);

				if (scene != nullptr)
				{
					for (u32 i = 0; i < scene->nodes_count; ++i)
					{
						if (scene->nodes[i] >= 0)
							traverse_node(traverse_node, static_cast<u32>(scene->nodes[i]), root_guid, mat4x3_t::identity, combined_mesh);
					}
				}
				else
				{
					for (u32 i = 0; i < model.nodes_count; ++i)
					{
						if (node_parents[i] == UINT32_MAX)
							traverse_node(traverse_node, i, root_guid, mat4x3_t::identity, combined_mesh);
					}
				}
			}

			if (!prefab_valid)
				return false;

			return editor_asset_importer_t::write_asset_and_emit(assets_path, target_directory, asset_name.c_str(), "prefab"_hs, NULL_SID, {}, NULL_SID, {.source = editor_asset_value_t::take_json(prefab_json)}, true, callbacks);
		}
	}

	bool editor_glb_importer_t::import_glb(
		const string_t& assets_path, const char* target_directory, const char* source_full_path, const char* default_lit_shader_source_path, const glb_cook_config_t& cook_config, const editor_asset_import_callbacks_t& callbacks)
	{
		if (!cook_config.is_basis_valid())
		{
			SFG_ERR("GLB source up and forward axes must use different dimensions");
			return false;
		}

		const glb_basis_conversion_t basis		   = editor_glb_import_util_t::make_basis(cook_config.source_up_axis, cook_config.source_forward_axis);
		const string_t				 glb_base_name = file_system_t::get_filename_from_path(source_full_path);

		string_t status = "Parsing GLB: ";
		status += glb_base_name;
		callbacks.report_progress(0.05f, status.c_str());

		vector_t<u8> glb_data = {};
		const bool	 read_ok  = file_system_t::read_file(source_full_path, glb_data);

		if (!read_ok || glb_data.empty())
		{
			SFG_ERR("failed to read GLB file {0}", source_full_path);
			return false;
		}

		tg3_model		  source_model	= {};
		tg3_error_stack	  errors		= {};
		tg3_parse_options parse_options = {};
		tg3_error_stack_init(&errors);
		tg3_parse_options_init(&parse_options);

		const string_t		 base_dir	  = file_system_t::get_directory_of_file(source_full_path);
		const tg3_error_code parse_result = tg3_parse_glb(&source_model, &errors, glb_data.data(), static_cast<u64>(glb_data.size()), base_dir.c_str(), static_cast<u32>(base_dir.size()), &parse_options);

		bool result = parse_result == TG3_OK;

		if (!result)
			SFG_ERR("failed to parse GLB file {0}: {1}", source_full_path, static_cast<u32>(parse_result));

		tg3_model  model		  = source_model;
		glb_rigs_t rigs			  = {};
		bool	   combine_meshes = cook_config.combine_meshes;

		if (result && cook_config.import_animations && model.skins_count != 0)
		{
			result = build_rigs(model, basis, rigs);

			if (!result)
				SFG_ERR("invalid GLB skin or joint data in {0}", source_full_path);

			// A draw can only reference one palette. Keep mixed static and skinned assets separate.
			for (u32 binding : rigs.mesh_bindings)
			{
				if (binding == UINT32_MAX || rigs.rigs.size() != 1)
					combine_meshes = false;
			}
		}

		if (result)
		{
			const texture_cook_config_t texture_config = {
				.compression	  = cook_config.texture_compression,
				.generate_mipmaps = cook_config.generate_mipmaps,
			};

			const bool import_skinning = cook_config.import_animations && model.skins_count != 0;
			const bool import_lights   = cook_config.import_lights && model.lights_count != 0;

			hash_map_t<u64, sid_t>		   texture_guid_map			= {};
			hash_map_t<u64, u32>		   imported_texture_indices = {};
			hash_map_t<u64, u32>		   texture_import_indices	= {};
			vector_t<glb_texture_import_t> texture_imports			= {};
			glb_name_registry_t			   asset_names				= {};

			if (cook_config.import_textures)
			{
				auto push_texture_import = [&](i32 texture_index, bool is_linear) {
					if (texture_index < 0)
						return;

					const u32 tex_u32 = static_cast<u32>(texture_index);

					if (tex_u32 >= model.textures_count)
					{
						result = false;
						return;
					}

					const tg3_texture& tex = model.textures[tex_u32];

					if (tex.source < 0 || static_cast<u32>(tex.source) >= model.images_count)
					{
						result = false;
						return;
					}

					const u64 logical_key = get_texture_import_key(tex_u32, is_linear);

					if (texture_import_indices.find(logical_key) != texture_import_indices.end())
						return;

					const u64  dedupe_key = get_texture_dedupe_key(tex, is_linear);
					const auto existing	  = imported_texture_indices.find(dedupe_key);

					if (existing != imported_texture_indices.end())
					{
						texture_import_indices[logical_key] = existing->second;
						return;
					}

					const u32 idx						 = static_cast<u32>(texture_imports.size());
					imported_texture_indices[dedupe_key] = idx;
					texture_import_indices[logical_key]	 = idx;
					texture_imports.push_back({.texture_index = tex_u32, .is_linear = is_linear});
				};

				for (u32 i = 0; i < model.materials_count && result; ++i)
				{
					const tg3_material& mat = model.materials[i];
					push_texture_import(mat.pbr_metallic_roughness.base_color_texture.index, false);
					push_texture_import(mat.normal_texture.index, true);
					push_texture_import(mat.emissive_texture.index, false);

					if (mat.pbr_metallic_roughness.metallic_roughness_texture.index >= 0 && mat.pbr_metallic_roughness.metallic_roughness_texture.index == mat.occlusion_texture.index)
						push_texture_import(mat.pbr_metallic_roughness.metallic_roughness_texture.index, true);
				}

				if (result && !cook_config.import_materials)
				{
					for (u32 i = 0; i < model.textures_count && result; ++i)
						push_texture_import(static_cast<i32>(i), false);
				}
			}

			// Compute total steps for smooth progress bar updates.
			const u32  total_textures	= static_cast<u32>(texture_imports.size());
			const u32  total_materials	= cook_config.import_materials ? model.materials_count : 0;
			const u32  total_meshes		= model.meshes_count != 0 ? (combine_meshes ? 1 : model.meshes_count) : 0;
			const u32  total_collisions = (model.meshes_count != 0 && cook_config.import_collisions) ? (combine_meshes ? 1 : model.meshes_count) : 0;
			const u32  total_skeletons	= import_skinning ? model.skins_count : 0;
			const bool has_prefab		= (model.meshes_count != 0 && (combine_meshes || model.nodes_count != 0)) || import_skinning || (import_lights && model.nodes_count != 0);
			const u32  total_anims		= cook_config.import_animations ? model.animations_count : 0;
			const u32  total_steps		= math::max(1u, total_textures + total_materials + total_meshes + total_collisions + total_skeletons + (has_prefab ? 1u : 0u) + total_anims);
			u32		   completed_steps	= 0;

			auto report_step = [&](const char* label) {
				const f32 p = 0.08f + 0.92f * (static_cast<f32>(completed_steps) / static_cast<f32>(total_steps));
				callbacks.report_progress(p, label);
			};

			// 1. Textures
			if (result && !texture_imports.empty())
			{
				vector_t<string_t> base_names = {};
				base_names.reserve(texture_imports.size());

				for (const glb_texture_import_t& ti : texture_imports)
					base_names.push_back(get_texture_asset_name(source_full_path, model, model.textures[ti.texture_index], ti.texture_index, ti.is_linear, false));

				for (u32 i = 0; i < texture_imports.size(); ++i)
				{
					bool dup = false;

					for (u32 j = 0; j < base_names.size(); ++j)
					{
						if (i != j && base_names[i] == base_names[j])
						{
							dup = true;
							break;
						}
					}

					const string_t req			  = dup ? get_texture_asset_name(source_full_path, model, model.textures[texture_imports[i].texture_index], texture_imports[i].texture_index, texture_imports[i].is_linear, true) : base_names[i];
					texture_imports[i].asset_name = reserve_name(asset_names, req);
				}

				vector_t<sid_t> imported_guids = {};
				imported_guids.resize(texture_imports.size(), NULL_SID);

				for (u32 i = 0; i < texture_imports.size() && result; ++i)
				{
					string_t msg = "Extracting texture: ";
					msg += texture_imports[i].asset_name;
					report_step(msg.c_str());

					result = import_texture(assets_path, target_directory, model, texture_config, texture_imports[i].asset_name, texture_imports[i].texture_index, texture_imports[i].is_linear, callbacks, imported_guids[i]);
					++completed_steps;
				}

				if (result)
				{
					for (const auto& kv : texture_import_indices)
						texture_guid_map[kv.first] = imported_guids[kv.second];
				}
			}

			// 2. Materials
			hash_map_t<u32, sid_t> material_guid_map = {};

			if (result && cook_config.import_materials)
			{
				for (u32 i = 0; i < model.materials_count && result; ++i)
				{
					string_t msg = "Importing material ";
					msg += std::to_string(i + 1);
					msg += "/";
					msg += std::to_string(model.materials_count);
					report_step(msg.c_str());

					result = import_material(assets_path,
											 target_directory,
											 source_full_path,
											 default_lit_shader_source_path,
											 model,
											 model.materials[i],
											 i,
											 texture_config,
											 cook_config.import_textures,
											 cook_config.force_double_sided_off,
											 texture_guid_map,
											 material_guid_map,
											 asset_names,
											 callbacks);
					++completed_steps;
				}
			}

			// 3. Pre-reserve skeleton names and GUIDs so skinned meshes can reference preview_skeleton.
			hash_map_t<u32, sid_t> skeleton_guid_map	 = {};
			vector_t<string_t>	   skeleton_asset_names	 = {};
			vector_t<mat4x3_t>	   skin_bind_corrections = {};
			skin_bind_corrections.resize(model.skins_count, mat4x3_t::identity);

			if (result && import_skinning)
			{
				skeleton_asset_names.resize(model.skins_count);

				for (u32 i = 0; i < model.skins_count; ++i)
				{
					string_t skel_name = get_tg3_asset_name(model.skins[i].name);

					if (skel_name.empty())
					{
						skel_name = file_system_t::get_filename_from_path(source_full_path);
						skel_name += "_skeleton_";
						skel_name += std::to_string(i);
					}

					skeleton_asset_names[i] = reserve_name(asset_names, skel_name);
					skeleton_guid_map[i]	= editor_asset_importer_t::resolve_or_generate_asset_guid(target_directory, skeleton_asset_names[i].c_str(), true);
				}
			}

			// 4. Meshes & Collision Meshes (raw .sfg_mesh / .sfg_col)
			hash_map_t<u32, sid_t> mesh_guid_map		   = {};
			hash_map_t<u32, sid_t> collision_guid_map	   = {};
			sid_t				   combined_mesh_guid	   = NULL_SID;
			sid_t				   combined_collision_guid = NULL_SID;

			if (result && model.meshes_count != 0)
			{
				if (combine_meshes)
				{
					report_step("Extracting combined mesh...");
					result = import_mesh(
						assets_path, target_directory, source_full_path, model, model.meshes, basis, model.meshes_count, material_guid_map, skeleton_guid_map, rigs, cook_config.optimize_mesh, true, nullptr, asset_names, callbacks, &combined_mesh_guid);
					++completed_steps;

					if (result && cook_config.import_collisions)
					{
						report_step("Extracting combined collision mesh...");
						result = import_collision(assets_path, target_directory, source_full_path, model, model.meshes, basis, model.meshes_count, cook_config.optimize_mesh, !import_skinning, nullptr, asset_names, callbacks, &combined_collision_guid);
						++completed_steps;
					}
				}
				else
				{
					for (u32 i = 0; i < model.meshes_count && result; ++i)
					{
						string_t msg = "Extracting mesh ";
						msg += std::to_string(i + 1);
						msg += "/";
						msg += std::to_string(model.meshes_count);
						report_step(msg.c_str());

						result = import_mesh(assets_path, target_directory, source_full_path, model, model.meshes + i, basis, 1, material_guid_map, skeleton_guid_map, rigs, cook_config.optimize_mesh, false, &mesh_guid_map, asset_names, callbacks, nullptr);
						++completed_steps;

						if (result && cook_config.import_collisions)
						{
							string_t cmsg = "Extracting collision ";
							cmsg += std::to_string(i + 1);
							cmsg += "/";
							cmsg += std::to_string(model.meshes_count);
							report_step(cmsg.c_str());

							result = import_collision(assets_path, target_directory, source_full_path, model, model.meshes + i, basis, 1, cook_config.optimize_mesh, false, &collision_guid_map, asset_names, callbacks, nullptr);
							++completed_steps;
						}
					}
				}
			}

			// 5. Skeletons
			if (result && import_skinning)
			{
				for (u32 i = 0; i < model.skins_count && result; ++i)
				{
					string_t msg = "Extracting skeleton ";
					msg += std::to_string(i + 1);
					msg += "/";
					msg += std::to_string(model.skins_count);
					report_step(msg.c_str());

					result = import_skeleton(assets_path, target_directory, skeleton_asset_names[i], skeleton_guid_map[i], model, model.skins[i], rigs, basis, i, mesh_guid_map, combined_mesh_guid, skin_bind_corrections[i], skeleton_guid_map, callbacks);
					++completed_steps;
				}
			}

			// 5. Prefab
			if (result && has_prefab)
			{
				report_step("Creating prefab...");
				const sid_t prefab_mesh_guid	  = combine_meshes ? combined_mesh_guid : NULL_SID;
				const sid_t prefab_collision_guid = combine_meshes ? combined_collision_guid : NULL_SID;

				result = import_prefab(
					assets_path, target_directory, source_full_path, model, basis, import_skinning, import_lights, mesh_guid_map, skeleton_guid_map, skin_bind_corrections, material_guid_map, asset_names, prefab_mesh_guid, prefab_collision_guid, callbacks);
				++completed_steps;
			}

			// 6. Animations (raw .sfg_anim)
			if (result && cook_config.import_animations)
			{
				for (u32 i = 0; i < model.animations_count && result; ++i)
				{
					string_t msg = "Extracting animation ";
					msg += std::to_string(i + 1);
					msg += "/";
					msg += std::to_string(model.animations_count);
					report_step(msg.c_str());

					result = import_animation(assets_path, target_directory, source_full_path, model, model.animations[i], basis, i, skeleton_guid_map, asset_names, callbacks);
					++completed_steps;
				}
			}
		}

		tg3_model_free(&source_model);
		tg3_error_stack_free(&errors);

		if (result)
			callbacks.report_progress(1.0f, "GLB import complete");

		return result;
	}

	bool editor_glb_importer_t::validate_import_options(const void* options, string_t& out_error_title, string_t& out_error_message, void*)
	{
		if (options == nullptr)
			return false;

		const glb_cook_config_t& config = *static_cast<const glb_cook_config_t*>(options);

		if (!config.is_basis_valid())
		{
			out_error_title	  = "Invalid Model Axes";
			out_error_message = "Source Up Axis and Source Forward Axis must use different X, Y, or Z axes.";
			return false;
		}

		return true;
	}

	bool editor_glb_importer_t::custom_import(const editor_asset_import_context_t& context)
	{
		if (context.assets_path == nullptr || context.target_directory == nullptr || context.source_full_path == nullptr || context.callbacks == nullptr)
			return false;

		glb_cook_config_t cook_config = {};

		if (context.options_json != nullptr && !context.options_json->empty())
		{
			const nlohmann::json parsed = nlohmann::json::parse(*context.options_json, nullptr, false);

			if (!parsed.is_discarded() && parsed.is_object())
				reflection_registry_t::get().type_from_json(type_id_t<glb_cook_config_t>::value, &cook_config, nullptr, parsed);
		}

		return import_glb(*context.assets_path, context.target_directory, context.source_full_path, context.default_lit_shader_source_path, cook_config, *context.callbacks);
	}

	bool glb_cook_config_t::is_basis_valid() const
	{
		const u8 up_axis	  = static_cast<u8>(source_up_axis);
		const u8 forward_axis = static_cast<u8>(source_forward_axis);
		const u8 max_axis	  = static_cast<u8>(glb_axis_e::negative_z);

		if (up_axis > max_axis || forward_axis > max_axis)
			return false;

		return up_axis / 2 != forward_axis / 2;
	}

	glb_axis_reflection_t::glb_axis_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name = "glb_axis_e",
			.fields =
				{
					{.name = "positive_x", .display_name = "+X"},
					{.name = "negative_x", .display_name = "-X"},
					{.name = "positive_y", .display_name = "+Y"},
					{.name = "negative_y", .display_name = "-Y"},
					{.name = "positive_z", .display_name = "+Z"},
					{.name = "negative_z", .display_name = "-Z"},
				},
			.type_id   = type_id_t<glb_axis_e>::value,
			.size	   = sizeof(glb_axis_e),
			.alignment = alignof(glb_axis_e),
			.flags	   = reflected_type_flag_enum,
		});
	}

	glb_cook_config_reflection_t::glb_cook_config_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name			 = "glb_cook_config_t",
			.default_init_fn = [](void* ptr) { std::construct_at(static_cast<glb_cook_config_t*>(ptr), glb_cook_config_t{}); },
			.fields =
				{
					{.name = "source_up_axis", .display_name = "Source Up Axis", .sub_type_id = type_id_t<glb_axis_e>::value, .offset = offsetof(glb_cook_config_t, source_up_axis), .size = sizeof(glb_axis_e), .type = reflected_value_type_e::u8},
					{.name = "source_forward_axis", .display_name = "Source Forward Axis", .sub_type_id = type_id_t<glb_axis_e>::value, .offset = offsetof(glb_cook_config_t, source_forward_axis), .size = sizeof(glb_axis_e), .type = reflected_value_type_e::u8},
					{.name = "import_textures", .display_name = "Import Textures", .offset = offsetof(glb_cook_config_t, import_textures), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
					{.name = "import_materials", .display_name = "Import Materials", .offset = offsetof(glb_cook_config_t, import_materials), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
					{
						.name		  = "force_double_sided_off",
						.display_name = "Force Double Sided Off",
						.tooltip	  = "Some glTF exports mark all materials as double-sided. This forces double-sided off for all imported materials.",
						.offset		  = offsetof(glb_cook_config_t, force_double_sided_off),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{.name = "import_animations", .display_name = "Import Animations", .offset = offsetof(glb_cook_config_t, import_animations), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
					{.name = "import_collisions", .display_name = "Import Collisions", .offset = offsetof(glb_cook_config_t, import_collisions), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
					{
						.name		  = "import_lights",
						.display_name = "Import Lights",
						.offset		  = offsetof(glb_cook_config_t, import_lights),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "texture_compression",
						.display_name = "Compression",
						.sub_type_id  = type_id_t<texture_compression_e>::value,
						.offset		  = offsetof(glb_cook_config_t, texture_compression),
						.size		  = sizeof(texture_compression_e),
						.type		  = reflected_value_type_e::u8,
					},
					{.name = "generate_mipmaps", .display_name = "Generate Mipmaps", .offset = offsetof(glb_cook_config_t, generate_mipmaps), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
					{
						.name		  = "optimize_mesh",
						.display_name = "Optimize Mesh",
						.tooltip = "Merges identical vertices and reorders triangles and vertices to improve GPU vertex reuse, overdraw, and memory access. Disable for meshes that depend on triangle order. Normals and tangents are always packed when cooked.",
						.offset	 = offsetof(glb_cook_config_t, optimize_mesh),
						.size	 = sizeof(bool),
						.type	 = reflected_value_type_e::boolean,
					},
					{.name = "combine_meshes", .display_name = "Combine Meshes", .offset = offsetof(glb_cook_config_t, combine_meshes), .size = sizeof(bool), .type = reflected_value_type_e::boolean},
				},
			.type_id   = type_id_t<glb_cook_config_t>::value,
			.size	   = sizeof(glb_cook_config_t),
			.alignment = alignof(glb_cook_config_t),
		});
	}
}
