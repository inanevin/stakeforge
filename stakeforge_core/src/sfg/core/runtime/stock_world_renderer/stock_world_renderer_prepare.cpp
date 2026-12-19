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

#include "stock_world_renderer_prepare.hpp"
#include "stock_world_renderer_core_context.hpp"

#include "core/data/bitmask.hpp"
#include "core/data/frame_vector.hpp"
#include "core/data/inplace_vector.hpp"
#include "core/gfx/util/shadow_util.hpp"
#include "core/io/assert.hpp"
#include "core/math/frustum.hpp"
#include "core/math/mat3x3.hpp"
#include "core/math/math.hpp"
#include "core/math/quat.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec3f.hpp"
#include "core/math/vec4f.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/render/render_resources.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include "core/runtime/resources/vertex.hpp"
#include "core/runtime/world_renderer/world_render_config.hpp"
#include "core/runtime/world_renderer/world_renderer_view.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <tracy/Tracy.hpp>

namespace sfg
{
	namespace
	{
		static constexpr u32 DEPTH_BUCKET_MAX = 63u;

		static const vec3f_t CUBEMAP_FACE_DIRECTIONS[6] = {
			vec3f_t::right,
			-vec3f_t::right,
			vec3f_t::up,
			-vec3f_t::up,
			vec3f_t::forward,
			-vec3f_t::forward,
		};

		static const vec3f_t CUBEMAP_FACE_UPS[6] = {
			vec3f_t::up,
			vec3f_t::up,
			-vec3f_t::forward,
			vec3f_t::forward,
			vec3f_t::up,
			vec3f_t::up,
		};

		struct mesh_sort_item_t
		{
			u64			 sort_key	   = 0;
			gfx_handle_t pipeline	   = {};
			u32			 start_index   = 0;
			u32			 vertex_offset = 0;
			u32			 index_count   = 0;
			u32			 draw_index	   = 0;
		};

		struct shadow_sort_item_t
		{
			u64			 sort_key	   = 0;
			gfx_handle_t pipeline	   = {};
			u32			 start_index   = 0;
			u32			 vertex_offset = 0;
			u32			 index_count   = 0;
			u32			 draw_index	   = 0;
			u16			 shadow_view   = 0;
		};

		struct primitive_sort_item_t
		{
			u64			 sort_key	  = 0;
			gfx_handle_t pipeline	  = {};
			u32			 vertex_count = 0;
			u32			 draw_index	  = 0;
			u16			 view_slot	  = 0;
		};

		struct forward_sort_item_t
		{
			f32									  view_depth	= 0.0f;
			gfx_handle_t						  pipeline		= {};
			u32									  element_count = 0;
			u32									  start_index	= 0;
			u32									  vertex_offset = 0;
			u32									  draw_index	= 0;
			u32									  emitter_index = UINT32_MAX;
			u16									  view_slot		= 0;
			stock_world_renderer_primitive_kind_e kind			= stock_world_renderer_primitive_kind_e::mesh;
			u8									  transparent	= 0;
			u8									  alpha_cutoff	= 0;
		};

		struct particle_sort_entry_t
		{
			f32 depth = 0.0f;
			u32 index = 0;
		};

		u32 quantize_depth_bucket(f32 view_depth, f32 safe_near, f32 safe_far, u32 near_bits)
		{
			const f32 clamped	 = math::clamp(view_depth, safe_near, safe_far);
			const u32 depth_bits = std::bit_cast<u32>(clamped);
			return math::min((depth_bits - near_bits) >> 21u, DEPTH_BUCKET_MAX);
		}

		u64 make_depth_sort_key(bool is_alpha_cutoff, u32 depth_bucket, gfx_handle_t pipeline, u32 start_index)
		{
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 63) : 0ull;
			const u64 depth_bits = is_alpha_cutoff ? 0ull : (static_cast<u64>(depth_bucket & DEPTH_BUCKET_MAX) << 57);
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 41;
			const u64 index_bits = static_cast<u64>(start_index);
			return alpha_bits | depth_bits | pso_bits | index_bits;
		}

		u64 make_gbuffer_sort_key(bool is_alpha_cutoff, gfx_handle_t pipeline, u32 start_index)
		{
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 63) : 0ull;
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 47;
			const u64 index_bits = static_cast<u64>(start_index);
			return alpha_bits | pso_bits | index_bits;
		}

		u64 make_shadow_sort_key(u32 shadow_view_index, bool is_alpha_cutoff, gfx_handle_t pipeline, u32 start_index)
		{
			const u64 view_bits	 = static_cast<u64>(shadow_view_index & 0x3Fu) << 58;
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 57) : 0ull;
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 41;
			const u64 index_bits = static_cast<u64>(start_index);
			return view_bits | alpha_bits | pso_bits | index_bits;
		}

		u64 make_reflection_depth_sort_key(u32 face, bool is_alpha_cutoff, gfx_handle_t pipeline, u32 start_index)
		{
			const u64 face_bits	 = static_cast<u64>(face & 0x7u) << 61;
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 60) : 0ull;
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 41;
			const u64 index_bits = static_cast<u64>(start_index);
			return face_bits | alpha_bits | pso_bits | index_bits;
		}

		u64 make_primitive_sort_key(u32 view_slot, bool is_alpha_cutoff, gfx_handle_t pipeline, u32 vertex_count)
		{
			const u64 view_bits	 = static_cast<u64>(view_slot & 0x3Fu) << 58;
			const u64 alpha_bits = is_alpha_cutoff ? (1ull << 57) : 0ull;
			const u64 pso_bits	 = static_cast<u64>(pipeline.index) << 41;
			const u64 count_bits = static_cast<u64>(vertex_count);
			return view_bits | alpha_bits | pso_bits | count_bits;
		}

		void resolve_mesh_editor_pipelines(const stock_world_renderer_shader_t& shader, bitmask_t<u32> surface_flags, const render_resources_t& render_resources, gfx_handle_t& out_id, gfx_handle_t& out_sel)
		{
			const render_resource_handle_t id_handle  = shader.find_pso(surface_flags.value() | shader_variant_flags_id_write);
			const render_resource_handle_t sel_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_selection_outline);
			out_id									  = id_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(id_handle);
			out_sel									  = sel_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(sel_handle);
		}

		void resolve_simple_editor_pipelines(const stock_world_renderer_shader_t& shader, const render_resources_t& render_resources, bool want_selection, gfx_handle_t& out_id, gfx_handle_t& out_sel)
		{
			const render_resource_handle_t id_handle = shader.find_pso(shader_variant_flags_id_write);
			out_id									 = id_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(id_handle);

			if (want_selection)
			{
				const render_resource_handle_t sel_handle = shader.find_pso(shader_variant_flags_selection_outline);
				out_sel									  = sel_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(sel_handle);
			}
			else
			{
				out_sel = {};
			}
		}

		void write_sprite_gpu_instance(const stock_world_renderer_snapshot_t& snapshot, u32 draw_index, const render_resources_t& render_resources, stock_world_renderer_gpu_sprite_instance_t& out_instance)
		{
			const stock_world_renderer_sprite_draw_t& draw = snapshot.sprite_draws[draw_index];

			out_instance = {
				.uv_start		  = draw.uv_start,
				.uv_size		  = draw.uv_size,
				.size			  = draw.size,
				.texture_index	  = render_resources.get_texture_gpu_index(draw.texture, 0),
				.entity_index	  = draw.entity_index,
				.material_index	  = draw.material_index,
				.entity_id		  = snapshot.entities[draw.entity_index].entity_id,
				.is_linear_sample = draw.is_linear_sample,
			};
		}

		void build_sprite_batches(frame_vector_t<primitive_sort_item_t>&			items,
								  const stock_world_renderer_snapshot_t&			snapshot,
								  const render_resources_t&							render_resources,
								  stock_world_renderer_gpu_sprite_instance_t*		gpu_instances,
								  u32&												instance_cursor,
								  vector_t<stock_world_renderer_primitive_batch_t>& out_batches,
								  vector_t<stock_world_renderer_editor_item_t>*		out_editor_items)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const primitive_sort_item_t& a, const primitive_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			for (const primitive_sort_item_t& item : items)
			{
				write_sprite_gpu_instance(snapshot, item.draw_index, render_resources, gpu_instances[instance_cursor]);

				if (out_editor_items != nullptr)
				{
					const stock_world_renderer_sprite_draw_t& draw	  = snapshot.sprite_draws[item.draw_index];
					gfx_handle_t							  id_pso  = {};
					gfx_handle_t							  sel_pso = {};
					resolve_simple_editor_pipelines(snapshot.shaders[draw.shader_index], render_resources, true, id_pso, sel_pso);

					out_editor_items->push_back({
						.id_pipeline		= id_pso,
						.selection_pipeline = sel_pso,
						.entity_id			= snapshot.entities[draw.entity_index].entity_id,
						.element_count		= 6,
						.start_index		= 0,
						.draw_id			= instance_cursor,
						.instance_count		= 1,
						.kind				= stock_world_renderer_primitive_kind_e::sprite,
						.has_id_pass		= static_cast<u8>((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::id)) != 0 ? 1 : 0),
					});
				}

				const bool can_merge = !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().vertex_count == item.vertex_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.vertex_count	= item.vertex_count,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}
		}

		void build_line_batches(frame_vector_t<primitive_sort_item_t>&			  items,
								const stock_world_renderer_snapshot_t&			  snapshot,
								const render_resources_t&						  render_resources,
								stock_world_renderer_gpu_line_instance_t*		  gpu_instances,
								u32&											  instance_cursor,
								vector_t<stock_world_renderer_primitive_batch_t>& out_batches,
								vector_t<stock_world_renderer_editor_item_t>*	  out_editor_items)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const primitive_sort_item_t& a, const primitive_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			for (const primitive_sort_item_t& item : items)
			{
				const stock_world_renderer_line_draw_t& draw = snapshot.line_draws[item.draw_index];

				gpu_instances[instance_cursor] = {
					.line_index		= item.draw_index,
					.material_index = draw.material_index,
				};

				if (out_editor_items != nullptr)
				{
					gfx_handle_t id_pso	 = {};
					gfx_handle_t sel_pso = {};
					resolve_simple_editor_pipelines(snapshot.shaders[draw.shader_index], render_resources, true, id_pso, sel_pso);

					out_editor_items->push_back({
						.id_pipeline		= id_pso,
						.selection_pipeline = sel_pso,
						.entity_id			= snapshot.entities[draw.entity_index].entity_id,
						.element_count		= item.vertex_count,
						.start_index		= 0,
						.draw_id			= instance_cursor,
						.instance_count		= 1,
						.kind				= stock_world_renderer_primitive_kind_e::line,
						.has_id_pass		= static_cast<u8>((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::id)) != 0 ? 1 : 0),
					});
				}

				const bool can_merge = !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().vertex_count == item.vertex_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.vertex_count	= item.vertex_count,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}
		}

		void build_shadow_sprite_batches(frame_vector_t<primitive_sort_item_t>&			   items,
										 const stock_world_renderer_snapshot_t&			   snapshot,
										 const render_resources_t&						   render_resources,
										 stock_world_renderer_gpu_sprite_instance_t*	   gpu_instances,
										 u32&											   instance_cursor,
										 vector_t<stock_world_renderer_primitive_batch_t>& out_batches,
										 vector_t<stock_world_renderer_shadow_view_t>&	   shadow_views)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const primitive_sort_item_t& a, const primitive_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			u32 active_view = UINT32_MAX;

			for (const primitive_sort_item_t& item : items)
			{
				const bool same_view = item.view_slot == active_view;

				if (!same_view)
				{
					if (active_view != UINT32_MAX)
						shadow_views[active_view].sprite_batch_count = static_cast<u32>(out_batches.size()) - shadow_views[active_view].sprite_batch_offset;

					active_view									  = item.view_slot;
					shadow_views[active_view].sprite_batch_offset = static_cast<u32>(out_batches.size());
				}

				write_sprite_gpu_instance(snapshot, item.draw_index, render_resources, gpu_instances[instance_cursor]);

				const bool can_merge = same_view && !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().vertex_count == item.vertex_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.vertex_count	= item.vertex_count,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}

			if (active_view != UINT32_MAX)
				shadow_views[active_view].sprite_batch_count = static_cast<u32>(out_batches.size()) - shadow_views[active_view].sprite_batch_offset;
		}

		void build_reflection_depth_primitive_batches(frame_vector_t<primitive_sort_item_t>&			items,
													  const stock_world_renderer_snapshot_t&			snapshot,
													  const render_resources_t&							render_resources,
													  stock_world_renderer_gpu_sprite_instance_t*		gpu_sprites,
													  u32&												sprite_cursor,
													  stock_world_renderer_gpu_line_instance_t*			gpu_lines,
													  u32&												line_cursor,
													  vector_t<stock_world_renderer_primitive_batch_t>& out_batches,
													  stock_world_renderer_reflection_capture_t&		capture,
													  bool												is_sprite)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const primitive_sort_item_t& a, const primitive_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			u32 active_face = UINT32_MAX;

			for (const primitive_sort_item_t& item : items)
			{
				const bool same_face = item.view_slot == active_face;

				if (!same_face)
				{
					if (active_face != UINT32_MAX)
					{
						stock_world_renderer_reflection_capture_face_t& prev = capture.faces[active_face];
						if (is_sprite)
							prev.sprite_depth_batch_count = static_cast<u32>(out_batches.size()) - prev.sprite_depth_batch_offset;
						else
							prev.line_depth_batch_count = static_cast<u32>(out_batches.size()) - prev.line_depth_batch_offset;
					}

					active_face											 = item.view_slot;
					stock_world_renderer_reflection_capture_face_t& face = capture.faces[active_face];
					if (is_sprite)
						face.sprite_depth_batch_offset = static_cast<u32>(out_batches.size());
					else
						face.line_depth_batch_offset = static_cast<u32>(out_batches.size());
				}

				u32 draw_id = 0;

				if (is_sprite)
				{
					draw_id = sprite_cursor++;
					write_sprite_gpu_instance(snapshot, item.draw_index, render_resources, gpu_sprites[draw_id]);
				}
				else
				{
					draw_id			   = line_cursor++;
					const auto& draw   = snapshot.line_draws[item.draw_index];
					gpu_lines[draw_id] = {.line_index = item.draw_index, .material_index = draw.material_index};
				}

				const bool can_merge = same_face && !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().vertex_count == item.vertex_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.vertex_count	= item.vertex_count,
						.draw_id		= draw_id,
						.instance_count = 1,
					});
				}
			}

			if (active_face != UINT32_MAX)
			{
				stock_world_renderer_reflection_capture_face_t& last = capture.faces[active_face];
				if (is_sprite)
					last.sprite_depth_batch_count = static_cast<u32>(out_batches.size()) - last.sprite_depth_batch_offset;
				else
					last.line_depth_batch_count = static_cast<u32>(out_batches.size()) - last.line_depth_batch_offset;
			}
		}

		u32 emit_particle_emitter(const stock_world_renderer_snapshot_t&		snapshot,
								  const render_resources_t&						render_resources,
								  u32											draw_index,
								  const mat4x4_t&								view_matrix,
								  f32											interpolation_alpha,
								  bool											force_sort,
								  stock_world_renderer_gpu_particle_emitter_t*	gpu_emitters,
								  u32&											emitter_cursor,
								  u32											emitter_max,
								  stock_world_renderer_gpu_particle_instance_t* gpu_particles,
								  u32&											particle_cursor,
								  u32											particle_max,
								  frame_vector_t<particle_sort_entry_t>&		scratch_sort)
		{
			const stock_world_renderer_particle_draw_t& draw = snapshot.particle_draws[draw_index];
			const stock_world_renderer_material_t&		mat	 = snapshot.materials[draw.material_index];

			if (draw.particle_count == 0)
				return UINT32_MAX;

			SFG_ASSERT(emitter_cursor < emitter_max);
			SFG_ASSERT(particle_cursor + draw.particle_count <= particle_max);

			const u32  particle_offset = particle_cursor;
			const bool sort_particles  = force_sort || mat.particle_variant_flags != shader_variant_flags_particle_additive;

			if (sort_particles)
			{
				scratch_sort.resize(0);
				scratch_sort.reserve(draw.particle_count);

				for (u32 p = 0; p < draw.particle_count; ++p)
				{
					const stock_world_renderer_particle_t& src = snapshot.particles[draw.particle_start + p];
					const vec3f_t						   pos = vec3f_t::lerp(src.previous_position, src.position, interpolation_alpha);
					const f32							   z   = -(view_matrix[2] * pos.x + view_matrix[6] * pos.y + view_matrix[10] * pos.z + view_matrix[14]);
					scratch_sort.push_back({.depth = z, .index = p});
				}

				std::sort(scratch_sort.begin(), scratch_sort.end(), [](const particle_sort_entry_t& a, const particle_sort_entry_t& b) -> bool { return a.depth > b.depth; });

				for (u32 p = 0; p < draw.particle_count; ++p)
				{
					const stock_world_renderer_particle_t& src = snapshot.particles[draw.particle_start + scratch_sort[p].index];

					gpu_particles[particle_cursor++] = {
						.position = vec3f_t::lerp(src.previous_position, src.position, interpolation_alpha),
						.rotation = src.rotation,
						.velocity = src.velocity,
						.size	  = src.size,
						.color	  = src.color,
					};
				}
			}
			else
			{
				for (u32 p = 0; p < draw.particle_count; ++p)
				{
					const stock_world_renderer_particle_t& src = snapshot.particles[draw.particle_start + p];

					gpu_particles[particle_cursor++] = {
						.position = vec3f_t::lerp(src.previous_position, src.position, interpolation_alpha),
						.rotation = src.rotation,
						.velocity = src.velocity,
						.size	  = src.size,
						.color	  = src.color,
					};
				}
			}

			const u32 emitter_index = emitter_cursor++;

			gpu_emitters[emitter_index] = {
				.uv_start		  = draw.uv_start,
				.uv_size		  = draw.uv_size,
				.aspect			  = draw.aspect,
				.velocity_stretch = draw.velocity_stretch,
				.particle_offset  = particle_offset,
				.alignment		  = draw.alignment,
				.entity_id		  = snapshot.entities[draw.entity_index].entity_id,
				.material_index	  = draw.material_index,
				.texture_index	  = render_resources.get_texture_gpu_index(draw.texture, 0),
				.is_linear_sample = draw.is_linear_sample,
			};

			return emitter_index;
		}

		void build_draw_batches(frame_vector_t<mesh_sort_item_t>&			  items,
								const stock_world_renderer_snapshot_t&		  snapshot,
								const render_resources_t&					  render_resources,
								stock_world_renderer_gpu_mesh_instance_t*	  gpu_instances,
								u32&										  instance_cursor,
								vector_t<stock_world_renderer_draw_batch_t>&  out_batches,
								vector_t<stock_world_renderer_editor_item_t>* out_editor_items)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const mesh_sort_item_t& a, const mesh_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			for (const mesh_sort_item_t& item : items)
			{
				const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[item.draw_index];

				gpu_instances[instance_cursor] = {
					.entity_index	= (static_cast<u32>(draw.material_slot) << 24u) | (draw.entity_index & 0x00FFFFFFu),
					.material_index = draw.material_index,
					.vertex_offset	= item.vertex_offset,
					.skinning_index = draw.skinning_index,
				};

				if (out_editor_items != nullptr)
				{
					const stock_world_renderer_material_t& mat = snapshot.materials[draw.material_index];
					bitmask_t<u32>						   sf  = 0;
					sf.set(shader_variant_flags_alpha_cutoff, mat.use_alpha_cutoff != 0);
					sf.set(shader_variant_flags_double_sided, mat.double_sided != 0);
					sf.set(shader_variant_flags_skinned, draw.skinning_index != UINT32_MAX);

					gfx_handle_t id_pso	 = {};
					gfx_handle_t sel_pso = {};
					resolve_mesh_editor_pipelines(snapshot.shaders[draw.shader_index], sf, render_resources, id_pso, sel_pso);

					out_editor_items->push_back({
						.id_pipeline		= id_pso,
						.selection_pipeline = sel_pso,
						.entity_id			= snapshot.entities[draw.entity_index].entity_id,
						.element_count		= item.index_count,
						.start_index		= item.start_index,
						.draw_id			= instance_cursor,
						.instance_count		= 1,
						.kind				= stock_world_renderer_primitive_kind_e::mesh,
						.has_id_pass		= static_cast<u8>((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::id)) != 0 ? 1 : 0),
					});
				}

				const bool can_merge = !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().start_index == item.start_index && out_batches.back().index_count == item.index_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.index_count	= item.index_count,
						.start_index	= item.start_index,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}
		}

		void build_shadow_batches(frame_vector_t<shadow_sort_item_t>&			items,
								  const stock_world_renderer_snapshot_t&		snapshot,
								  stock_world_renderer_gpu_mesh_instance_t*		gpu_instances,
								  u32&											instance_cursor,
								  vector_t<stock_world_renderer_draw_batch_t>&	out_batches,
								  vector_t<stock_world_renderer_shadow_view_t>& shadow_views)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const shadow_sort_item_t& a, const shadow_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			u32 active_view = UINT32_MAX;

			for (const shadow_sort_item_t& item : items)
			{
				const bool same_view = item.shadow_view == active_view;

				if (!same_view)
				{
					if (active_view != UINT32_MAX)
						shadow_views[active_view].batch_count = static_cast<u32>(out_batches.size()) - shadow_views[active_view].batch_offset;

					active_view							   = item.shadow_view;
					shadow_views[active_view].batch_offset = static_cast<u32>(out_batches.size());
				}

				const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[item.draw_index];

				gpu_instances[instance_cursor] = {
					.entity_index	= draw.entity_index,
					.material_index = draw.material_index,
					.vertex_offset	= item.vertex_offset,
					.skinning_index = draw.skinning_index,
				};

				const bool can_merge = same_view && !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().start_index == item.start_index && out_batches.back().index_count == item.index_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.index_count	= item.index_count,
						.start_index	= item.start_index,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}

			if (active_view != UINT32_MAX)
				shadow_views[active_view].batch_count = static_cast<u32>(out_batches.size()) - shadow_views[active_view].batch_offset;
		}

		void build_reflection_face_batches(frame_vector_t<shadow_sort_item_t>&			items,
										   const stock_world_renderer_snapshot_t&		snapshot,
										   stock_world_renderer_gpu_mesh_instance_t*	gpu_instances,
										   u32&											instance_cursor,
										   vector_t<stock_world_renderer_draw_batch_t>& out_batches,
										   stock_world_renderer_reflection_capture_t&	capture,
										   bool											is_depth)
		{
			if (items.empty())
				return;

			std::sort(items.begin(), items.end(), [](const shadow_sort_item_t& a, const shadow_sort_item_t& b) -> bool { return a.sort_key < b.sort_key; });

			u32 active_face = UINT32_MAX;

			for (const shadow_sort_item_t& item : items)
			{
				const bool same_face = item.shadow_view == active_face;

				if (!same_face)
				{
					if (active_face != UINT32_MAX)
					{
						stock_world_renderer_reflection_capture_face_t& prev = capture.faces[active_face];
						if (is_depth)
							prev.depth_batch_count = static_cast<u32>(out_batches.size()) - prev.depth_batch_offset;
						else
							prev.forward_batch_count = static_cast<u32>(out_batches.size()) - prev.forward_batch_offset;
					}

					active_face											 = item.shadow_view;
					stock_world_renderer_reflection_capture_face_t& face = capture.faces[active_face];
					if (is_depth)
						face.depth_batch_offset = static_cast<u32>(out_batches.size());
					else
						face.forward_batch_offset = static_cast<u32>(out_batches.size());
				}

				const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[item.draw_index];

				gpu_instances[instance_cursor] = {
					.entity_index	= draw.entity_index,
					.material_index = draw.material_index,
					.vertex_offset	= item.vertex_offset,
					.skinning_index = draw.skinning_index,
				};

				const bool can_merge = same_face && !out_batches.empty() && out_batches.back().pipeline == item.pipeline && out_batches.back().start_index == item.start_index && out_batches.back().index_count == item.index_count;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.index_count	= item.index_count,
						.start_index	= item.start_index,
						.draw_id		= instance_cursor,
						.instance_count = 1,
					});
				}

				++instance_cursor;
			}

			if (active_face != UINT32_MAX)
			{
				stock_world_renderer_reflection_capture_face_t& last = capture.faces[active_face];
				if (is_depth)
					last.depth_batch_count = static_cast<u32>(out_batches.size()) - last.depth_batch_offset;
				else
					last.forward_batch_count = static_cast<u32>(out_batches.size()) - last.forward_batch_offset;
			}
		}
		void build_forward_batches(frame_vector_t<forward_sort_item_t>&			   items,
								   const stock_world_renderer_snapshot_t&		   snapshot,
								   const render_resources_t&					   render_resources,
								   stock_world_renderer_gpu_mesh_instance_t*	   gpu_meshes,
								   u32&											   mesh_cursor,
								   stock_world_renderer_gpu_sprite_instance_t*	   gpu_sprites,
								   u32&											   sprite_cursor,
								   stock_world_renderer_gpu_line_instance_t*	   gpu_lines,
								   u32&											   line_cursor,
								   vector_t<stock_world_renderer_forward_batch_t>& out_batches,
								   stock_world_renderer_reflection_capture_t*	   capture,
								   vector_t<stock_world_renderer_editor_item_t>*   out_editor_items)
		{
			if (items.empty())
				return;

			if (capture != nullptr)
			{
				std::sort(items.begin(), items.end(), [](const forward_sort_item_t& a, const forward_sort_item_t& b) -> bool {
					if (a.view_slot != b.view_slot)
						return a.view_slot < b.view_slot;
					if (a.transparent != b.transparent)
						return a.transparent < b.transparent;
					if (a.transparent != 0)
					{
						if (a.view_depth != b.view_depth)
							return a.view_depth > b.view_depth;
					}
					else
					{
						if (a.alpha_cutoff != b.alpha_cutoff)
							return a.alpha_cutoff < b.alpha_cutoff;
					}
					if (a.kind != b.kind)
						return a.kind < b.kind;
					if (a.pipeline.index != b.pipeline.index)
						return a.pipeline.index < b.pipeline.index;
					return a.start_index < b.start_index;
				});
			}
			else
			{
				std::sort(items.begin(), items.end(), [](const forward_sort_item_t& a, const forward_sort_item_t& b) -> bool {
					if (a.view_depth != b.view_depth)
						return a.view_depth > b.view_depth;
					if (a.kind != b.kind)
						return a.kind < b.kind;
					if (a.pipeline.index != b.pipeline.index)
						return a.pipeline.index < b.pipeline.index;
					return a.start_index < b.start_index;
				});
			}

			u32 active_face = UINT32_MAX;

			for (const forward_sort_item_t& item : items)
			{
				bool same_face = true;

				if (capture != nullptr)
				{
					same_face = item.view_slot == active_face;

					if (!same_face)
					{
						if (active_face != UINT32_MAX)
							capture->faces[active_face].forward_batch_count = static_cast<u32>(out_batches.size()) - capture->faces[active_face].forward_batch_offset;

						active_face										 = item.view_slot;
						capture->faces[active_face].forward_batch_offset = static_cast<u32>(out_batches.size());
					}
				}

				u32 draw_id		   = 0;
				u32 instance_count = 1;

				switch (item.kind)
				{
				case stock_world_renderer_primitive_kind_e::mesh: {
					const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[item.draw_index];
					draw_id										 = mesh_cursor++;
					gpu_meshes[draw_id]							 = {
						.entity_index	= (static_cast<u32>(draw.material_slot) << 24u) | (draw.entity_index & 0x00FFFFFFu),
						.material_index = draw.material_index,
						.vertex_offset	= item.vertex_offset,
						.skinning_index = draw.skinning_index,
					};

					if (out_editor_items != nullptr)
					{
						const stock_world_renderer_material_t& mat = snapshot.materials[draw.material_index];
						bitmask_t<u32>						   sf  = 0;
						sf.set(shader_variant_flags_alpha_cutoff, mat.use_alpha_cutoff != 0);
						sf.set(shader_variant_flags_double_sided, mat.double_sided != 0);
						sf.set(shader_variant_flags_skinned, draw.skinning_index != UINT32_MAX);

						gfx_handle_t id_pso	 = {};
						gfx_handle_t sel_pso = {};
						resolve_mesh_editor_pipelines(snapshot.shaders[draw.shader_index], sf, render_resources, id_pso, sel_pso);

						out_editor_items->push_back({
							.id_pipeline		= id_pso,
							.selection_pipeline = sel_pso,
							.entity_id			= snapshot.entities[draw.entity_index].entity_id,
							.element_count		= item.element_count,
							.start_index		= item.start_index,
							.draw_id			= draw_id,
							.instance_count		= 1,
							.kind				= stock_world_renderer_primitive_kind_e::mesh,
							.has_id_pass		= static_cast<u8>((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::id)) != 0 ? 1 : 0),
						});
					}
					break;
				}
				case stock_world_renderer_primitive_kind_e::sprite: {
					draw_id = sprite_cursor++;
					write_sprite_gpu_instance(snapshot, item.draw_index, render_resources, gpu_sprites[draw_id]);

					if (out_editor_items != nullptr)
					{
						const stock_world_renderer_sprite_draw_t& draw	  = snapshot.sprite_draws[item.draw_index];
						gfx_handle_t							  id_pso  = {};
						gfx_handle_t							  sel_pso = {};
						resolve_simple_editor_pipelines(snapshot.shaders[draw.shader_index], render_resources, true, id_pso, sel_pso);

						out_editor_items->push_back({
							.id_pipeline		= id_pso,
							.selection_pipeline = sel_pso,
							.entity_id			= snapshot.entities[draw.entity_index].entity_id,
							.element_count		= 6,
							.start_index		= 0,
							.draw_id			= draw_id,
							.instance_count		= 1,
							.kind				= stock_world_renderer_primitive_kind_e::sprite,
							.has_id_pass		= static_cast<u8>((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::id)) != 0 ? 1 : 0),
						});
					}
					break;
				}
				case stock_world_renderer_primitive_kind_e::line: {
					const stock_world_renderer_line_draw_t& draw = snapshot.line_draws[item.draw_index];
					draw_id										 = line_cursor++;
					gpu_lines[draw_id]							 = {
						.line_index		= item.draw_index,
						.material_index = draw.material_index,
					};

					if (out_editor_items != nullptr)
					{
						gfx_handle_t id_pso	 = {};
						gfx_handle_t sel_pso = {};
						resolve_simple_editor_pipelines(snapshot.shaders[draw.shader_index], render_resources, true, id_pso, sel_pso);

						out_editor_items->push_back({
							.id_pipeline		= id_pso,
							.selection_pipeline = sel_pso,
							.entity_id			= snapshot.entities[draw.entity_index].entity_id,
							.element_count		= item.element_count,
							.start_index		= 0,
							.draw_id			= draw_id,
							.instance_count		= 1,
							.kind				= stock_world_renderer_primitive_kind_e::line,
							.has_id_pass		= static_cast<u8>((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::id)) != 0 ? 1 : 0),
						});
					}
					break;
				}
				case stock_world_renderer_primitive_kind_e::particle: {
					const stock_world_renderer_particle_draw_t& draw = snapshot.particle_draws[item.draw_index];
					draw_id											 = item.emitter_index;
					instance_count									 = draw.particle_count;

					if (out_editor_items != nullptr)
					{
						gfx_handle_t id_pso	 = {};
						gfx_handle_t sel_pso = {};
						resolve_simple_editor_pipelines(snapshot.shaders[draw.shader_index], render_resources, false, id_pso, sel_pso);

						out_editor_items->push_back({
							.id_pipeline		= id_pso,
							.selection_pipeline = {},
							.entity_id			= snapshot.entities[draw.entity_index].entity_id,
							.element_count		= 6,
							.start_index		= 0,
							.draw_id			= draw_id,
							.instance_count		= instance_count,
							.kind				= stock_world_renderer_primitive_kind_e::particle,
							.has_id_pass		= static_cast<u8>((draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::id)) != 0 ? 1 : 0),
						});
					}
					break;
				}
				}

				const bool can_merge = same_face && item.kind != stock_world_renderer_primitive_kind_e::particle && !out_batches.empty() && out_batches.back().kind == item.kind && out_batches.back().pipeline == item.pipeline &&
									   out_batches.back().element_count == item.element_count && out_batches.back().start_index == item.start_index;

				if (can_merge)
				{
					out_batches.back().instance_count++;
				}
				else
				{
					out_batches.push_back({
						.pipeline		= item.pipeline,
						.element_count	= item.element_count,
						.start_index	= item.start_index,
						.draw_id		= draw_id,
						.instance_count = instance_count,
						.kind			= item.kind,
					});
				}
			}

			if (capture != nullptr && active_face != UINT32_MAX)
				capture->faces[active_face].forward_batch_count = static_cast<u32>(out_batches.size()) - capture->faces[active_face].forward_batch_offset;
		}
	}

	void stock_world_renderer_prepare_t::init(const world_render_context_config_t& config)
	{
		_entity_history.reserve(config.entity_max);
		_bone_history.reserve(config.bone_max);
		_entity_models.reserve(config.entity_max);
		_decal_batches.reserve(std::min(config.decal_max, 256u));
		_depth_batches.reserve(std::min(config.mesh_draw_max, 512u));
		_depth_sprite_batches.reserve(64u);
		_depth_line_batches.reserve(64u);
		_gbuffer_batches.reserve(std::min(config.mesh_draw_max, 512u));
		_gbuffer_sprite_batches.reserve(64u);
		_gbuffer_line_batches.reserve(64u);
		_forward_batches.reserve(256u);
		_view_model_depth_batches.reserve(32u);
		_view_model_forward_batches.reserve(32u);
		_shadow_batches.reserve(std::min(config.mesh_draw_max, 512u));
		_shadow_sprite_batches.reserve(64u);
		_reflection_depth_batches.reserve(std::min(config.mesh_draw_max, 256u));
		_reflection_depth_sprite_batches.reserve(64u);
		_reflection_depth_line_batches.reserve(64u);
		_reflection_forward_batches.reserve(std::min(config.mesh_draw_max, 256u));
		_editor_items.reserve(std::min(config.mesh_draw_max, 512u));
		_shadow_views.reserve(config.shadow_view_max);
		_clustered_views.reserve(8u);
		_shadow_cull_views.reserve(config.shadow_view_max);
		_shadow_light_groups.reserve(config.shadow_view_max);
		_reflection_capture		   = {};
		_previous_view_proj		   = mat4x4_t::identity;
		_light_counts[0]		   = 0;
		_light_counts[1]		   = 0;
		_light_counts[2]		   = 0;
		_light_counts[3]		   = 0;
		_view_count				   = 1;
		_reflection_probe_count	   = 0;
		_mesh_instance_count	   = 0;
		_sprite_instance_count	   = 0;
		_line_count				   = 0;
		_line_instance_count	   = 0;
		_particle_emitter_count	   = 0;
		_particle_instance_count   = 0;
		_visible_renderables_count = 0;
		_frame					   = 0;
		_history_valid			   = false;
		_motion_off				   = true;
	}

	void stock_world_renderer_prepare_t::uninit()
	{
		_decal_batches					 = {};
		_entity_history					 = {};
		_bone_history					 = {};
		_entity_models					 = {};
		_depth_batches					 = {};
		_depth_sprite_batches			 = {};
		_depth_line_batches				 = {};
		_gbuffer_batches				 = {};
		_gbuffer_sprite_batches			 = {};
		_gbuffer_line_batches			 = {};
		_forward_batches				 = {};
		_view_model_depth_batches		 = {};
		_view_model_forward_batches		 = {};
		_shadow_batches					 = {};
		_shadow_sprite_batches			 = {};
		_reflection_depth_batches		 = {};
		_reflection_depth_sprite_batches = {};
		_reflection_depth_line_batches	 = {};
		_reflection_forward_batches		 = {};
		_editor_items					 = {};
		_shadow_views					 = {};
		_clustered_views				 = {};
		_shadow_cull_views				 = {};
		_shadow_light_groups			 = {};
		_reflection_capture				 = {};
		_previous_view_proj				 = mat4x4_t::identity;
		_light_counts[0]				 = 0;
		_light_counts[1]				 = 0;
		_light_counts[2]				 = 0;
		_light_counts[3]				 = 0;
		_view_count						 = 1;
		_reflection_probe_count			 = 0;
		_mesh_instance_count			 = 0;
		_sprite_instance_count			 = 0;
		_line_count						 = 0;
		_line_instance_count			 = 0;
		_particle_emitter_count			 = 0;
		_particle_instance_count		 = 0;
		_visible_renderables_count		 = 0;
		_frame							 = 0;
		_history_valid					 = false;
		_motion_off						 = true;
	}

	void stock_world_renderer_prepare_t::reset_history()
	{
		_entity_history.resize(0);
		_bone_history.resize(0);
		_previous_view_proj = mat4x4_t::identity;
		_history_valid		= false;
	}

	void stock_world_renderer_prepare_t::prepare(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		const bool motion_off = !(snapshot.environment.gi.enabled && core.get_gi_context().is_created());

		if (motion_off != _motion_off)
		{
			_motion_off = motion_off;
			reset_history();
		}

		if (!_motion_off)
		{
			++_frame;

			if (_frame == UINT32_MAX)
			{
				_frame = 1;
				reset_history();
			}
		}

		prepare_views_and_shadows(core, snapshot, main_view, interpolation_alpha, frame_index, cmd);
		prepare_reflection_probes(core, snapshot, main_view, interpolation_alpha, frame_index, cmd);
		prepare_lights(core, snapshot, interpolation_alpha, frame_index, cmd);
		prepare_entities_and_bones(core, snapshot, interpolation_alpha, frame_index, cmd);

		core.get_gi_context().prepare(snapshot, {.data = _entity_models.data(), .size = _entity_models.size()});
		const bool gi_active = core.get_gi_context().is_active();

		if (snapshot.post_process.ssao.enabled != 0 && core.get_ssao_context().is_created())
			core.get_ssao_context().update_cbv(frame_index, snapshot.post_process.ssao, main_view, core.get_size());

		core.get_post_context().update_exposure_cbv(frame_index, snapshot.post_process);
		core.get_post_context().update_tonemap_cbv(frame_index, snapshot.post_process);

		prepare_materials(core, snapshot, frame_index, cmd);
		prepare_debug_draw(core, snapshot, frame_index);
		prepare_draws(core, snapshot, main_view, interpolation_alpha, gi_active, frame_index, cmd);
		prepare_decals(core, snapshot, main_view, frame_index, cmd);
		prepare_scene_cbv(core, snapshot, main_view, gi_active, frame_index);

		if (!_motion_off)
		{
			_previous_view_proj = main_view.view_proj;
			_history_valid		= true;
		}
	}

	void stock_world_renderer_prepare_t::prepare_views_and_shadows(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		_shadow_views.resize(0);
		_clustered_views.resize(0);
		_shadow_cull_views.resize(0);
		_shadow_light_groups.resize(0);

		const vec2u16_t	 size			   = core.get_size();
		const vec2f_t	 viewport_size	   = {static_cast<f32>(size.x), static_cast<f32>(size.y)};
		const vec2f_t	 inv_viewport	   = {size.x != 0 ? 1.0f / viewport_size.x : 0.0f, size.y != 0 ? 1.0f / viewport_size.y : 0.0f};
		const frustum_t& fr				   = main_view.frustum;
		const f32		 safe_near		   = math::max(main_view.near_plane, 0.001f);
		const f32		 safe_far		   = math::max(main_view.far_plane, safe_near + 0.001f);
		const f32		 cluster_log_scale = static_cast<f32>(STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT) / std::log2(safe_far / safe_near);
		const f32		 cluster_log_bias  = -std::log2(safe_near) * cluster_log_scale;
		const u32		 cluster_count_x   = core.get_light_cluster_count_x();
		const u32		 cluster_count_y   = core.get_light_cluster_count_y();
		const u32		 cluster_count	   = core.get_light_cluster_count();

		core.ensure_light_cluster_capacity(frame_index, cluster_count);

		buffer_t& views_buffer = core.get_views_buffer(frame_index);
		auto*	  gpu_views	   = reinterpret_cast<stock_world_renderer_gpu_view_t*>(views_buffer.get_mapped());

		gpu_views[0] = {
			.view_proj	   = main_view.view_proj,
			.view		   = main_view.view,
			.inv_view	   = main_view.inv_view,
			.inv_view_proj = main_view.inv_view_proj,
			.frustum_planes =
				{
					{fr.left.normal.x, fr.left.normal.y, fr.left.normal.z, fr.left.distance},
					{fr.right.normal.x, fr.right.normal.y, fr.right.normal.z, fr.right.distance},
					{fr.bottom.normal.x, fr.bottom.normal.y, fr.bottom.normal.z, fr.bottom.distance},
					{fr.top.normal.x, fr.top.normal.y, fr.top.normal.z, fr.top.distance},
					{fr.near.normal.x, fr.near.normal.y, fr.near.normal.z, fr.near.distance},
					{fr.far.normal.x, fr.far.normal.y, fr.far.normal.z, fr.far.distance},
				},
			.camera_pos							 = {main_view.pos.x, main_view.pos.y, main_view.pos.z, 1.0f},
			.cluster_depth						 = {safe_near, safe_far, cluster_log_scale, cluster_log_bias},
			.cluster_dims						 = {cluster_count_x, cluster_count_y, STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT, STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE},
			.viewport_size						 = viewport_size,
			.inv_viewport_size					 = inv_viewport,
			.near_plane							 = main_view.near_plane,
			.far_plane							 = main_view.far_plane,
			.depth_texture_index				 = core.get_depth_texture_index(frame_index),
			.flags								 = static_cast<u32>(stock_world_renderer_gpu_view_flags_e::sample_reflections) | static_cast<u32>(stock_world_renderer_gpu_view_flags_e::sample_fog),
			.cluster_buffer_offset				 = 0,
			.cluster_light_indices_buffer_offset = 0,
			.cluster_light_capacity				 = STOCK_WORLD_RENDERER_CLUSTER_LIGHT_CAPACITY,
		};

		_clustered_views.push_back({
			.gpu_view_index	 = 0,
			.cluster_count_x = cluster_count_x,
			.cluster_count_y = cluster_count_y,
			.cluster_count_z = STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT,
		});

		stock_world_renderer_shadow_context_t& shadow_context	   = core.get_shadow_context();
		const engine_shadow_settings_t&		   shadows			   = snapshot.shadows;
		const u16							   shadow_view_max	   = math::min(shadow_context.get_view_max(), shadows.max_views);
		const u64							   shadow_texel_budget = static_cast<u64>(shadows.memory_budget_mb) * (1024u * 1024u / 4u);

		buffer_t& shadow_views_buffer = shadow_context.get_shadow_views_buffer(frame_index);
		auto*	  gpu_shadow_views	  = reinterpret_cast<stock_world_renderer_gpu_shadow_view_t*>(shadow_views_buffer.get_mapped());

		shadow_context.begin_allocations();

		u64 shadow_texels = 0;

		for (u32 light_index = 0; light_index < snapshot.lights.size() && _shadow_views.size() < shadow_view_max; ++light_index)
		{
			const stock_world_renderer_light_t& light = snapshot.lights[light_index];

			if (light.cast_shadows == 0)
				continue;

			const bool	  is_directional  = light.type == stock_world_renderer_light_type_e::directional;
			const f32	  shadow_distance = is_directional ? light.directional_shadows.shadow_distance : shadows.shadow_distance;
			const vec3f_t pos			  = vec3f_t::lerp(light.prev_pos, light.pos, interpolation_alpha);
			const quat_t  rot			  = quat_t::slerp(light.prev_rot, light.rot, interpolation_alpha);
			const f32	  camera_distance = vec3f_t::distance(pos, main_view.pos);

			if (!is_directional && camera_distance - light.range > shadow_distance)
				continue;

			const f32 shadow_fade = is_directional ? 1.0f : 1.0f - math::clamp((camera_distance - light.range - (shadow_distance - shadows.shadow_fade_distance)) / math::max(shadows.shadow_fade_distance, 0.001f), 0.0f, 1.0f);

			u16 resolution = static_cast<u16>(math::clamp<u32>(light.shadow_resolution, shadows.min_resolution, shadows.max_resolution));

			if (!is_directional)
			{
				const f32 projected = light.range * static_cast<f32>(size.y) / math::max(camera_distance, 0.1f);

				while (resolution > shadows.min_resolution && projected < static_cast<f32>(resolution) * 0.5f)
					resolution = static_cast<u16>(resolution / 2);

				const stock_world_renderer_shadow_allocation_t* current = shadow_context.find_allocation(light.stable_id, static_cast<u8>(light.type));

				if (current != nullptr && current->resolution.x >= shadows.min_resolution && current->resolution.x <= shadows.max_resolution)
				{
					if (resolution > current->resolution.x && projected < static_cast<f32>(current->resolution.x) * 0.75f)
						resolution = current->resolution.x;
					else if (resolution < current->resolution.x && projected > static_cast<f32>(current->resolution.x) * 0.35f)
						resolution = current->resolution.x;
				}
			}

			u8 layer_count = 1;

			if (light.type == stock_world_renderer_light_type_e::point)
				layer_count = 6;
			else if (is_directional)
				layer_count = light.directional_shadows.cascade_count;
			else if (light.type == stock_world_renderer_light_type_e::area && (light.flags & 1u) != 0)
				layer_count = 2;

			if (layer_count == 0)
				continue;

			const u64 requested_texels = static_cast<u64>(resolution) * resolution * layer_count;

			if (shadow_texels + requested_texels > shadow_texel_budget || _shadow_views.size() + layer_count > shadow_view_max)
				continue;

			stock_world_renderer_shadow_allocation_t* allocation = shadow_context.get_or_create_allocation(light.stable_id, static_cast<u8>(light.type), {resolution, resolution}, layer_count);

			if (allocation == nullptr)
				continue;

			shadow_texels += requested_texels;

			const u16 group_view_offset = static_cast<u16>(_shadow_views.size());

			_shadow_light_groups.push_back({
				.pos			= pos,
				.range			= light.range,
				.light_index	= light_index,
				.view_offset	= group_view_offset,
				.view_count		= layer_count,
				.is_directional = static_cast<u8>(is_directional ? 1 : 0),
			});

			const f32 res_f	  = static_cast<f32>(resolution);
			const f32 inv_res = 1.0f / res_f;

			for (u8 layer = 0; layer < layer_count; ++layer)
			{
				mat4x4_t light_view		 = mat4x4_t::identity;
				mat4x4_t light_proj		 = mat4x4_t::identity;
				vec3f_t	 light_view_pos	 = pos;
				f32		 split_near		 = light.shadow_near_plane;
				f32		 split_far		 = light.range;
				f32		 projection_near = light.shadow_near_plane;
				f32		 projection_far	 = light.range;
				f32		 texel_world	 = 0.0f;

				if (light.type == stock_world_renderer_light_type_e::spot)
				{
					light_view = mat4x4_t::view(rot, pos);
					light_proj = mat4x4_t::perspective(light.outer_cone_degrees * 2.0f, 1.0f, light.shadow_near_plane, light.range);
				}
				else if (light.type == stock_world_renderer_light_type_e::point)
				{
					light_view = mat4x4_t::look_at(pos, pos + CUBEMAP_FACE_DIRECTIONS[layer], CUBEMAP_FACE_UPS[layer]);
					light_proj = mat4x4_t::perspective(90.0f, 1.0f, light.shadow_near_plane, light.range);
				}
				else if (light.type == stock_world_renderer_light_type_e::area)
				{
					const vec3f_t forward = layer == 0 ? rot.get_forward() : -rot.get_forward();
					const f32	  fov	  = math::clamp(light.area_shadow_fov_degrees, 10.0f, 175.0f);
					light_view			  = mat4x4_t::look_at(pos, pos + forward, rot.get_up());
					light_proj			  = mat4x4_t::perspective(fov, 1.0f, light.shadow_near_plane, light.range);
				}
				else
				{
					const f32 n	 = main_view.near_plane;
					const f32 f	 = math::min(main_view.far_plane, shadow_distance);
					split_near	 = shadow_util::get_directional_split_depth(light.directional_shadows, n, f, layer, layer_count);
					split_far	 = shadow_util::get_directional_split_depth(light.directional_shadows, n, f, layer + 1, layer_count);
					f32 fit_near = split_near;

					if (layer != 0)
					{
						const f32 previous_near = shadow_util::get_directional_split_depth(light.directional_shadows, n, f, layer - 1, layer_count);
						fit_near -= (split_near - previous_near) * light.directional_shadows.cascade_blend_fraction;
					}

					const f32					 aspect		  = size.y != 0 ? static_cast<f32>(size.x) / static_cast<f32>(size.y) : 1.0f;
					const mat4x4_t				 cascade_proj = mat4x4_t::perspective_reverse_z(snapshot.main_view.fov_degrees, aspect, fit_near, split_far);
					inplace_vector_t<vec4f_t, 8> corners	  = {};
					vec3f_t						 center		  = vec3f_t::zero;
					shadow_util::get_world_space_ndc((cascade_proj * main_view.view).inverse(), corners, center);

					const vec3f_t forward = rot.get_forward();
					vec2f_t		  texel	  = vec2f_t::zero;
					shadow_util::get_stable_directional_matrices(light_view, light_proj, forward, corners, center, {resolution, resolution}, shadow_distance, static_cast<u8>(light.directional_shadows.filter), texel, projection_near, projection_far);
					light_view_pos = light_view.inverse().get_translation();
					texel_world	   = math::max(texel.x, texel.y);
				}

				const mat4x4_t	view_proj		  = light_proj * light_view;
				const frustum_t shadow_frustum	  = frustum_t::extract(view_proj);
				const u32		shadow_view_index = static_cast<u32>(_shadow_views.size());
				const u32		gpu_view_index	  = 1u + shadow_view_index;
				const f32		depth_range		  = math::max(projection_far - projection_near, 0.001f);

				SFG_ASSERT(gpu_view_index < core.get_view_max());

				gpu_views[gpu_view_index] = {
					.view_proj	   = view_proj,
					.view		   = light_view,
					.inv_view	   = light_view.inverse(),
					.inv_view_proj = view_proj.inverse(),
					.frustum_planes =
						{
							{shadow_frustum.left.normal.x, shadow_frustum.left.normal.y, shadow_frustum.left.normal.z, shadow_frustum.left.distance},
							{shadow_frustum.right.normal.x, shadow_frustum.right.normal.y, shadow_frustum.right.normal.z, shadow_frustum.right.distance},
							{shadow_frustum.bottom.normal.x, shadow_frustum.bottom.normal.y, shadow_frustum.bottom.normal.z, shadow_frustum.bottom.distance},
							{shadow_frustum.top.normal.x, shadow_frustum.top.normal.y, shadow_frustum.top.normal.z, shadow_frustum.top.distance},
							{shadow_frustum.near.normal.x, shadow_frustum.near.normal.y, shadow_frustum.near.normal.z, shadow_frustum.near.distance},
							{shadow_frustum.far.normal.x, shadow_frustum.far.normal.y, shadow_frustum.far.normal.z, shadow_frustum.far.distance},
						},
					.camera_pos			 = {light_view_pos.x, light_view_pos.y, light_view_pos.z, 1.0f},
					.viewport_size		 = {res_f, res_f},
					.inv_viewport_size	 = {inv_res, inv_res},
					.near_plane			 = projection_near,
					.far_plane			 = projection_far,
					.depth_texture_index = allocation->texture_index,
					.flags				 = static_cast<u32>(stock_world_renderer_gpu_view_flags_e::none),
				};

				gpu_shadow_views[shadow_view_index] = {
					.view_proj				= view_proj,
					.params0				= {split_near, split_far, projection_near, projection_far},
					.params1				= {inv_res, inv_res, texel_world, 1.0f / depth_range},
					.params2				= {light.shadow_bias, light.shadow_normal_bias, shadow_fade, shadows.shadow_fade_distance},
					.texture_index			= allocation->texture_index,
					.slice					= layer,
					.filter_radius			= is_directional ? static_cast<u32>(light.directional_shadows.filter) : 1u,
					.cascade_blend_fraction = light.directional_shadows.cascade_blend_fraction,
				};

				_shadow_cull_views.push_back({.frustum = shadow_frustum});
				_shadow_views.push_back({
					.texture		= allocation->texture,
					.texture_index	= allocation->texture_index,
					.light_index	= light_index,
					.gpu_view_index = gpu_view_index,
					.batch_offset	= 0,
					.batch_count	= 0,
					.resolution		= {resolution, resolution},
					.layer_index	= layer,
					.light_type		= static_cast<u8>(light.type),
				});
			}
		}

		shadow_context.end_allocations();

		if (!_shadow_views.empty())
			shadow_views_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_shadow_view_t) * _shadow_views.size());
	}

	void stock_world_renderer_prepare_t::prepare_reflection_probes(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		_reflection_probe_count = 0;
		_reflection_capture		= {};
		_view_count				= 1u + static_cast<u32>(_shadow_views.size());

		stock_world_renderer_reflection_context_t& reflection_context = core.get_reflection_context();
		buffer_t&								   probes_buffer	  = reflection_context.get_probes_buffer(frame_index);
		auto*									   gpu_probes		  = reinterpret_cast<stock_world_renderer_gpu_reflection_probe_t*>(probes_buffer.get_mapped());

		reflection_context.begin_allocations();

		for (u32 i = 0; i < snapshot.reflection_probes.size(); ++i)
		{
			const stock_world_renderer_reflection_probe_t& probe	  = snapshot.reflection_probes[i];
			const u16									   resolution = probe.resolution;
			stock_world_renderer_reflection_allocation_t*  allocation = reflection_context.get_or_create_allocation(probe.stable_id, resolution, probe.generation);

			if (allocation == nullptr || probe.disabled != 0 || allocation->ready == 0)
				continue;

			const vec3f_t pos	  = vec3f_t::lerp(probe.prev_pos, probe.pos, interpolation_alpha);
			const quat_t  rot	  = quat_t::slerp(probe.prev_rot, probe.rot, interpolation_alpha);
			const vec3f_t scale	  = vec3f_t::lerp(probe.prev_scale, probe.scale, interpolation_alpha);
			const vec3f_t extents = vec3f_t::abs(probe.extents * scale);

			if (probe.is_global == 0)
			{
				if (probe.max_distance > 0.0f)
				{
					const vec3f_t local_camera_offset = rot.conjugate() * (main_view.pos - pos);
					const vec3f_t bounds_distance	  = vec3f_t::max(vec3f_t::abs(local_camera_offset) - extents, vec3f_t::zero);

					if (bounds_distance.magnitude_sqr() > probe.max_distance * probe.max_distance)
						continue;
				}

				const aabb_t   influence_bounds(-extents, extents);
				const mat3x3_t rotation_matrix = mat3x3_t::rotation(rot);

				if (frustum_t::test(main_view.frustum, influence_bounds, rotation_matrix, pos) == frustum_result_e::outside)
					continue;
			}

			SFG_ASSERT(_reflection_probe_count < reflection_context.get_probe_max());

			gpu_probes[_reflection_probe_count] = {
				.position					   = {pos.x, pos.y, pos.z, 0.0f},
				.rotation					   = {rot.x, rot.y, rot.z, rot.w},
				.extents_diffuse_intensity	   = {extents.x, extents.y, extents.z, probe.diffuse_intensity},
				.specular_intensity			   = probe.specular_intensity,
				.flags						   = probe.is_global != 0 ? static_cast<u32>(stock_world_renderer_gpu_reflection_probe_flags_e::global) : static_cast<u32>(stock_world_renderer_gpu_reflection_probe_flags_e::none),
				.radiance_texture_index		   = allocation->radiance_texture_index,
				.specular_texture_index		   = allocation->specular_texture_index,
				.diffuse_sh_buffer_index	   = reflection_context.get_diffuse_sh_buffer_index(),
				.diffuse_sh_coefficient_offset = allocation->diffuse_sh_coefficient_offset,
				.specular_mip_count			   = allocation->specular_mip_count,
			};

			++_reflection_probe_count;
		}

		reflection_context.end_allocations();

		if (_reflection_probe_count != 0)
			probes_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_reflection_probe_t) * _reflection_probe_count);

		const u16									   allocation_count	  = reflection_context.get_probe_max();
		u16											   next_capture_index = reflection_context.get_next_capture_index();
		stock_world_renderer_reflection_allocation_t*  capture_allocation = nullptr;
		const stock_world_renderer_reflection_probe_t* capture_probe	  = nullptr;

		for (u16 scanned_count = 0; scanned_count < allocation_count; ++scanned_count)
		{
			stock_world_renderer_reflection_allocation_t& candidate = reflection_context.get_allocation(next_capture_index);
			++next_capture_index;

			if (next_capture_index == allocation_count)
				next_capture_index = 0;

			if (candidate.pending_render == 0)
				continue;

			for (const stock_world_renderer_reflection_probe_t& candidate_probe : snapshot.reflection_probes)
			{
				const u16 resolution = candidate_probe.resolution;

				if (candidate_probe.disabled != 0 || candidate_probe.stable_id != candidate.stable_id || resolution != candidate.resolution || candidate_probe.generation != candidate.generation)
					continue;

				capture_allocation = &candidate;
				capture_probe	   = &candidate_probe;
				break;
			}

			if (capture_allocation != nullptr)
				break;
		}

		buffer_t& views_buffer = core.get_views_buffer(frame_index);

		if (capture_allocation != nullptr && capture_probe != nullptr)
		{
			const vec3f_t  pos				 = vec3f_t::lerp(capture_probe->prev_pos, capture_probe->pos, interpolation_alpha);
			const quat_t   rot				 = quat_t::slerp(capture_probe->prev_rot, capture_probe->rot, interpolation_alpha);
			const f32	   safe_near		 = math::max(capture_probe->near_plane, 0.001f);
			const f32	   far_plane		 = math::max(capture_probe->far_plane, safe_near + 0.01f);
			const u32	   cluster_count_x	 = (static_cast<u32>(capture_allocation->resolution) + STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE - 1u) / STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE;
			const u32	   cluster_count_y	 = cluster_count_x;
			const u32	   face_clusters	 = cluster_count_x * cluster_count_y * STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT;
			const f32	   cluster_log_scale = static_cast<f32>(STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT) / std::log2(far_plane / safe_near);
			const f32	   cluster_log_bias	 = -std::log2(safe_near) * cluster_log_scale;
			const mat4x4_t projection		 = mat4x4_t::perspective_reverse_z(90.0f, 1.0f, safe_near, far_plane);
			const f32	   res_f			 = static_cast<f32>(capture_allocation->resolution);
			const f32	   inv_res			 = 1.0f / res_f;
			const u32	   main_clusters	 = core.get_light_cluster_count();
			const bool	   skybox_only		 = capture_probe->capture_type == stock_world_renderer_reflection_probe_capture_type_e::skybox;

			capture_allocation->capture_rotation	= rot;
			capture_allocation->capture_skybox_only = static_cast<u8>(skybox_only ? 1 : 0);
			++capture_allocation->capture_revision;
			capture_allocation->pending_render = 0;
			capture_allocation->ready		   = 1;
			reflection_context.set_next_capture_index(next_capture_index);

			_reflection_capture.allocation		= capture_allocation;
			_reflection_capture.pos				= pos;
			_reflection_capture.far_plane		= far_plane;
			_reflection_capture.probe_stable_id = capture_probe->stable_id;
			_reflection_capture.capture_mode	= capture_probe->capture_mode;
			_reflection_capture.skybox_only		= static_cast<u8>(skybox_only ? 1 : 0);

			auto* gpu_views = reinterpret_cast<stock_world_renderer_gpu_view_t*>(views_buffer.get_mapped());

			for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
			{
				const vec3f_t	direction					 = rot * CUBEMAP_FACE_DIRECTIONS[face];
				const vec3f_t	up							 = rot * CUBEMAP_FACE_UPS[face];
				const mat4x4_t	face_view					 = mat4x4_t::look_at(pos, pos + direction, up);
				const mat4x4_t	view_proj					 = projection * face_view;
				const frustum_t face_frustum				 = frustum_t::extract(view_proj);
				const u32		gpu_view_index				 = _view_count + face;
				const u32		cluster_offset				 = main_clusters + static_cast<u32>(face) * face_clusters;
				const u32		cluster_light_indices_offset = cluster_offset * STOCK_WORLD_RENDERER_CLUSTER_LIGHT_CAPACITY;

				SFG_ASSERT(gpu_view_index < core.get_view_max());

				gpu_views[gpu_view_index] = {
					.view_proj	   = view_proj,
					.view		   = face_view,
					.inv_view	   = face_view.inverse(),
					.inv_view_proj = view_proj.inverse(),
					.frustum_planes =
						{
							{face_frustum.left.normal.x, face_frustum.left.normal.y, face_frustum.left.normal.z, face_frustum.left.distance},
							{face_frustum.right.normal.x, face_frustum.right.normal.y, face_frustum.right.normal.z, face_frustum.right.distance},
							{face_frustum.bottom.normal.x, face_frustum.bottom.normal.y, face_frustum.bottom.normal.z, face_frustum.bottom.distance},
							{face_frustum.top.normal.x, face_frustum.top.normal.y, face_frustum.top.normal.z, face_frustum.top.distance},
							{face_frustum.near.normal.x, face_frustum.near.normal.y, face_frustum.near.normal.z, face_frustum.near.distance},
							{face_frustum.far.normal.x, face_frustum.far.normal.y, face_frustum.far.normal.z, face_frustum.far.distance},
						},
					.camera_pos							 = {pos.x, pos.y, pos.z, 1.0f},
					.cluster_depth						 = {safe_near, far_plane, cluster_log_scale, cluster_log_bias},
					.cluster_dims						 = {cluster_count_x, cluster_count_y, STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT, STOCK_WORLD_RENDERER_CLUSTER_TILE_SIZE},
					.viewport_size						 = {res_f, res_f},
					.inv_viewport_size					 = {inv_res, inv_res},
					.near_plane							 = safe_near,
					.far_plane							 = far_plane,
					.depth_texture_index				 = capture_allocation->depth_texture_index,
					.flags								 = static_cast<u32>(stock_world_renderer_gpu_view_flags_e::none),
					.cluster_buffer_offset				 = cluster_offset,
					.cluster_light_indices_buffer_offset = cluster_light_indices_offset,
					.cluster_light_capacity				 = STOCK_WORLD_RENDERER_CLUSTER_LIGHT_CAPACITY,
				};

				_reflection_capture.faces[face] = {
					.frustum			  = face_frustum,
					.gpu_view_index		  = gpu_view_index,
					.depth_batch_offset	  = 0,
					.depth_batch_count	  = 0,
					.forward_batch_offset = 0,
					.forward_batch_count  = 0,
				};

				if (!skybox_only)
				{
					_clustered_views.push_back({
						.gpu_view_index	 = gpu_view_index,
						.cluster_count_x = cluster_count_x,
						.cluster_count_y = cluster_count_y,
						.cluster_count_z = STOCK_WORLD_RENDERER_CLUSTER_DEPTH_SLICE_COUNT,
					});
				}
			}

			_view_count += STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT;

			if (!skybox_only)
				core.ensure_light_cluster_capacity(frame_index, main_clusters + face_clusters * STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT);
		}

		views_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_view_t) * _view_count);
	}

	void stock_world_renderer_prepare_t::prepare_lights(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		_light_counts[0] = 0;
		_light_counts[1] = 0;
		_light_counts[2] = 0;
		_light_counts[3] = 0;

		if (snapshot.lights.empty())
			return;

		SFG_ASSERT(snapshot.lights.size() <= core.get_light_max());

		const render_resources_t& render_resources = render_resources_t::get();
		buffer_t&				  lights_buffer	   = core.get_lights_buffer(frame_index);
		auto*					  gpu_lights	   = reinterpret_cast<stock_world_renderer_gpu_light_t*>(lights_buffer.get_mapped());

		u32 shadow_group_cursor = 0;

		for (u32 i = 0; i < snapshot.lights.size(); ++i)
		{
			const stock_world_renderer_light_t& light = snapshot.lights[i];
			SFG_ASSERT(light.type < stock_world_renderer_light_type_e::count);
			++_light_counts[static_cast<u32>(light.type)];

			const vec3f_t pos					  = vec3f_t::lerp(light.prev_pos, light.pos, interpolation_alpha);
			const quat_t  rot					  = quat_t::slerp(light.prev_rot, light.rot, interpolation_alpha);
			const vec3f_t forward				  = rot.get_forward();
			const vec3f_t right					  = rot.get_right();
			f32			  param0				  = 0.0f;
			f32			  param1				  = 0.0f;
			f32			  cookie_projection_scale = 0.0f;

			if (light.type == stock_world_renderer_light_type_e::spot)
			{
				param0 = math::cos(math::degrees_to_radians(light.inner_cone_degrees));
				param1 = math::cos(math::degrees_to_radians(light.outer_cone_degrees));

				if (!light.cookie_texture.is_null())
				{
					const f32 cookie_half_angle = math::clamp(math::max(light.inner_cone_degrees, light.outer_cone_degrees), 0.1f, 89.9f);
					cookie_projection_scale		= 0.5f / math::tan(math::degrees_to_radians(cookie_half_angle));
				}
			}
			else if (light.type == stock_world_renderer_light_type_e::area)
			{
				param0 = light.area_height * ((light.flags & 1u) != 0 ? -0.5f : 0.5f);
				param1 = light.area_width * 0.5f;
			}

			u32 shadow_offset = UINT32_MAX;
			u32 shadow_count  = 0;

			while (shadow_group_cursor < _shadow_light_groups.size() && _shadow_light_groups[shadow_group_cursor].light_index < i)
				++shadow_group_cursor;

			if (shadow_group_cursor < _shadow_light_groups.size() && _shadow_light_groups[shadow_group_cursor].light_index == i)
			{
				shadow_offset = _shadow_light_groups[shadow_group_cursor].view_offset;
				shadow_count  = _shadow_light_groups[shadow_group_cursor].view_count;
				++shadow_group_cursor;
			}

			gpu_lights[i] = {
				.position_range			 = {pos.x, pos.y, pos.z, light.range},
				.direction_param0		 = {forward.x, forward.y, forward.z, param0},
				.right_param1			 = {right.x, right.y, right.z, param1},
				.color_intensity		 = {light.color.x, light.color.y, light.color.z, light.intensity},
				.shadow					 = {shadow_offset, shadow_count},
				.cookie_texture_index	 = light.cookie_texture.is_null() ? NULL_GPU_INDEX : render_resources.get_texture_gpu_index(light.cookie_texture, 0),
				.cookie_projection_scale = cookie_projection_scale,
			};
		}

		lights_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_light_t) * snapshot.lights.size());
	}

	void stock_world_renderer_prepare_t::prepare_entities_and_bones(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, f32 interpolation_alpha, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		SFG_ASSERT(snapshot.entities.size() <= core.get_entity_max());
		SFG_ASSERT(snapshot.bones.size() <= core.get_bone_max());

		buffer_t& entities_buffer = core.get_entities_buffer(frame_index);
		buffer_t& bones_buffer	  = core.get_bones_buffer(frame_index);

		auto* gpu_entities = reinterpret_cast<stock_world_renderer_gpu_entity_t*>(entities_buffer.get_mapped());
		auto* gpu_bones	   = reinterpret_cast<stock_world_renderer_gpu_bone_t*>(bones_buffer.get_mapped());

		_entity_models.resize(snapshot.entities.size());

		if (_motion_off)
		{
			for (u32 i = 0; i < snapshot.entities.size(); ++i)
			{
				const stock_world_renderer_entity_t& entity = snapshot.entities[i];
				const vec3f_t						 pos	= vec3f_t::lerp(entity.prev_pos, entity.pos, interpolation_alpha);
				const quat_t						 rot	= quat_t::slerp(entity.prev_rot, entity.rot, interpolation_alpha);
				const vec3f_t						 scale	= vec3f_t::lerp(entity.prev_scale, entity.scale, interpolation_alpha);
				const mat4x3_t						 model	= mat4x3_t::transform(pos, rot, scale);

				_entity_models[i] = model;
				gpu_entities[i]	  = {
					.model		   = model,
					.normal_matrix = model.to_linear3x3().inversed().transposed(),
					.entity_id	   = entity.entity_id,
					.render_id	   = i,
					.flags		   = 0,
				};
			}

			if (!snapshot.bones.empty())
				SFG_MEMCPY(gpu_bones, snapshot.bones.data(), sizeof(stock_world_renderer_gpu_bone_t) * snapshot.bones.size());

			if (!snapshot.entities.empty())
				entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_entity_t) * snapshot.entities.size());

			if (!snapshot.bones.empty())
				bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_bone_t) * snapshot.bones.size());

			return;
		}

		buffer_t& previous_entities_buffer = core.get_previous_entities_buffer(frame_index);
		buffer_t& previous_bones_buffer	   = core.get_previous_bones_buffer(frame_index);

		auto* gpu_prev_entities = reinterpret_cast<stock_world_renderer_gpu_entity_previous_t*>(previous_entities_buffer.get_mapped());
		auto* gpu_prev_bones	= reinterpret_cast<stock_world_renderer_gpu_bone_previous_t*>(previous_bones_buffer.get_mapped());

		u32 max_entity_id = 0;

		for (const stock_world_renderer_entity_t& entity : snapshot.entities)
		{
			if (entity.entity_id >= max_entity_id)
				max_entity_id = entity.entity_id + 1;
		}

		if (max_entity_id > _entity_history.size())
			_entity_history.resize(max_entity_id);

		for (u32 i = 0; i < snapshot.entities.size(); ++i)
		{
			const stock_world_renderer_entity_t& entity = snapshot.entities[i];
			const vec3f_t						 pos	= vec3f_t::lerp(entity.prev_pos, entity.pos, interpolation_alpha);
			const quat_t						 rot	= quat_t::slerp(entity.prev_rot, entity.rot, interpolation_alpha);
			const vec3f_t						 scale	= vec3f_t::lerp(entity.prev_scale, entity.scale, interpolation_alpha);
			const mat4x3_t						 model	= mat4x3_t::transform(pos, rot, scale);

			_entity_models[i] = model;
			gpu_entities[i]	  = {
				.model		   = model,
				.normal_matrix = model.to_linear3x3().inversed().transposed(),
				.entity_id	   = entity.entity_id,
				.render_id	   = i,
				.flags		   = 0,
			};

			entity_history_t& previous = _entity_history[entity.entity_id];
			const bool		  valid	   = _history_valid && previous.seen == _frame - 1 && previous.guid == entity.guid;

			gpu_prev_entities[i].model = valid ? previous.gpu.model : model;
			previous.guid			   = entity.guid;
			previous.gpu.model		   = model;
			previous.seen			   = _frame;
		}

		if (!snapshot.bones.empty())
			SFG_MEMCPY(gpu_bones, snapshot.bones.data(), sizeof(stock_world_renderer_gpu_bone_t) * snapshot.bones.size());

		for (const stock_world_renderer_skin_t& skin : snapshot.skins)
		{
			const stock_world_renderer_entity_t& entity		   = snapshot.entities[skin.entity_index];
			entity_history_t&					 previous	   = _entity_history[entity.entity_id];
			const bool							 same_mesh	   = previous.skin.mesh_handle == skin.mesh_handle;
			const bool							 same_skeleton = previous.skin.skeleton == skin.skeleton && previous.skin.bone_count == skin.bone_count;
			const bool							 valid		   = _history_valid && previous.skin_seen == _frame - 1 && previous.guid == entity.guid && same_mesh && same_skeleton;

			if (valid)
				SFG_MEMCPY(gpu_prev_bones + skin.bone_offset, _bone_history.data() + previous.skin.bone_offset, sizeof(stock_world_renderer_gpu_bone_previous_t) * skin.bone_count);
			else
				SFG_MEMCPY(gpu_prev_bones + skin.bone_offset, snapshot.bones.data() + skin.bone_offset, sizeof(stock_world_renderer_gpu_bone_previous_t) * skin.bone_count);

			previous.skin	   = skin;
			previous.skin_seen = _frame;
		}

		_bone_history.resize(snapshot.bones.size());

		if (!snapshot.bones.empty())
			SFG_MEMCPY(_bone_history.data(), snapshot.bones.data(), sizeof(stock_world_renderer_gpu_bone_previous_t) * snapshot.bones.size());

		if (!snapshot.entities.empty())
		{
			entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_entity_t) * snapshot.entities.size());
			previous_entities_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_entity_previous_t) * snapshot.entities.size());
		}

		if (!snapshot.bones.empty())
		{
			bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_bone_t) * snapshot.bones.size());
			previous_bones_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_bone_previous_t) * snapshot.bones.size());
		}
	}

	void stock_world_renderer_prepare_t::prepare_materials(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		SFG_ASSERT(snapshot.materials.size() <= core.get_material_max());

		if (snapshot.materials.empty())
			return;

		const render_resources_t& render_resources = render_resources_t::get();
		buffer_t&				  materials_buffer = core.get_materials_buffer(frame_index);
		auto*					  gpu_materials	   = reinterpret_cast<stock_world_renderer_gpu_material_t*>(materials_buffer.get_mapped());

		for (u32 i = 0; i < snapshot.materials.size(); ++i)
		{
			const stock_world_renderer_material_t& mat	   = snapshot.materials[i];
			stock_world_renderer_gpu_material_t	   gpu_mat = {};

			const render_resource_handle_t param_buf = mat.material_buffers[frame_index];
			gpu_mat.parameter_buffer_index			 = param_buf.is_null() ? NULL_GPU_INDEX : render_resources.get_resource_gpu_index(param_buf);
			gpu_mat.texture_count					 = mat.texture_count;
			gpu_mat.flags							 = static_cast<u32>(stock_world_renderer_gpu_material_flags_e::none);

			if (mat.double_sided != 0)
				gpu_mat.flags |= static_cast<u32>(stock_world_renderer_gpu_material_flags_e::double_sided);

			if (mat.use_alpha_cutoff != 0)
				gpu_mat.flags |= static_cast<u32>(stock_world_renderer_gpu_material_flags_e::alpha_cutoff);

			for (u32 j = 0; j < mat.texture_count; ++j)
			{
				gpu_mat.texture_indices[j] = render_resources.get_texture_gpu_index(mat.material_textures[j], 0);

				const u32 sampler_idx = render_resources.get_sampler_gpu_index(mat.material_samplers[j]);
				SFG_ASSERT(sampler_idx <= UINT16_MAX);

				const u32 shift = (j & 1u) * 16u;
				u32&	  slot	= gpu_mat.packed_sampler_indices[j >> 1];
				slot			= (slot & ~(0xFFFFu << shift)) | ((sampler_idx & 0xFFFFu) << shift);
			}

			gpu_materials[i] = gpu_mat;
		}

		materials_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_material_t) * snapshot.materials.size());
	}

	void stock_world_renderer_prepare_t::prepare_debug_draw(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, u8 frame_index)
	{
		ZoneScoped;

		const world_debug_render_snapshot_t& debug_draw = snapshot.debug_draw;

		if (!debug_draw.textures.empty())
		{
			SFG_ASSERT(debug_draw.textures.size() <= core.get_debug_draw_config().texture_max_count);

			const render_resources_t& render_resources = render_resources_t::get();
			buffer_gpu_t&			  textures_buffer  = core.get_debug_textures_buffer(frame_index);

			for (size_t i = 0; i < debug_draw.textures.size(); ++i)
			{
				const world_debug_texture_t&				   texture	   = debug_draw.textures[i];
				const stock_world_renderer_gpu_debug_texture_t gpu_texture = {
					.color		   = texture.color,
					.position	   = texture.position,
					.texture_index = render_resources.get_texture_gpu_index(texture.texture, 0),
					.size_px	   = texture.size_px,
					.screen_offset = texture.screen_offset,
					.flags		   = texture.flags,
				};

				textures_buffer.buffer_data(i * sizeof(stock_world_renderer_gpu_debug_texture_t), &gpu_texture, sizeof(gpu_texture));
			}
		}

		if (!debug_draw.line_indices.empty())
		{
			SFG_ASSERT(!debug_draw.line_vertices.empty());
			core.get_debug_line_vb(frame_index).buffer_data(0, debug_draw.line_vertices.data(), static_cast<u32>(debug_draw.line_vertices.size() * sizeof(vertex_debug_line_t)));
			core.get_debug_line_ib(frame_index).buffer_data(0, debug_draw.line_indices.data(), static_cast<u32>(debug_draw.line_indices.size() * sizeof(primitive_index_t)));
		}

		if (!debug_draw.triangle_indices.empty())
		{
			SFG_ASSERT(!debug_draw.triangle_vertices.empty());
			core.get_debug_triangle_vb(frame_index).buffer_data(0, debug_draw.triangle_vertices.data(), static_cast<u32>(debug_draw.triangle_vertices.size() * sizeof(vertex_debug_triangle_t)));
			core.get_debug_triangle_ib(frame_index).buffer_data(0, debug_draw.triangle_indices.data(), static_cast<u32>(debug_draw.triangle_indices.size() * sizeof(primitive_index_t)));
		}

		if (!debug_draw.text_indices.empty())
		{
			SFG_ASSERT(!debug_draw.text_vertices.empty());
			core.get_debug_text_vb(frame_index).buffer_data(0, debug_draw.text_vertices.data(), static_cast<u32>(debug_draw.text_vertices.size() * sizeof(vertex_debug_text_t)));
			core.get_debug_text_ib(frame_index).buffer_data(0, debug_draw.text_indices.data(), static_cast<u32>(debug_draw.text_indices.size() * sizeof(primitive_index_t)));
		}
	}

	void stock_world_renderer_prepare_t::prepare_draws(
		stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, f32 interpolation_alpha, bool gi_active, u8 frame_index, gfx_handle_t cmd)
	{
		ZoneScoped;

		_depth_batches.resize(0);
		_depth_sprite_batches.resize(0);
		_depth_line_batches.resize(0);
		_gbuffer_batches.resize(0);
		_gbuffer_sprite_batches.resize(0);
		_gbuffer_line_batches.resize(0);
		_forward_batches.resize(0);
		_view_model_depth_batches.resize(0);
		_view_model_forward_batches.resize(0);
		_shadow_batches.resize(0);
		_shadow_sprite_batches.resize(0);
		_reflection_depth_batches.resize(0);
		_reflection_depth_sprite_batches.resize(0);
		_reflection_depth_line_batches.resize(0);
		_reflection_forward_batches.resize(0);
		_editor_items.resize(0);
		_mesh_instance_count	   = 0;
		_sprite_instance_count	   = 0;
		_line_count				   = 0;
		_line_instance_count	   = 0;
		_particle_emitter_count	   = 0;
		_particle_instance_count   = 0;
		_visible_renderables_count = 0;

		const bool has_meshes	 = !snapshot.mesh_draws.empty();
		const bool has_sprites	 = !snapshot.sprite_draws.empty();
		const bool has_lines	 = !snapshot.line_draws.empty();
		const bool has_particles = !snapshot.particle_draws.empty();

		if (!has_meshes && !has_sprites && !has_lines && !has_particles)
			return;

		const render_resources_t& render_resources	   = render_resources_t::get();
		const mat4x4_t&			  view_mat			   = main_view.view;
		const f32				  safe_near			   = math::max(main_view.near_plane, 0.001f);
		const f32				  safe_far			   = math::max(main_view.far_plane, safe_near + 0.001f);
		const u32				  near_bits			   = std::bit_cast<u32>(safe_near);
		const bool				  has_shadows		   = !_shadow_light_groups.empty();
		const bool				  has_reflection_scene = _reflection_capture.allocation != nullptr && _reflection_capture.skybox_only == 0;
		const u32				  gbuffer_gi_flag	   = gi_active ? shader_variant_flags_gi : 0u;
		const u32				  wireframe_flag	   = snapshot.environment.wireframe ? shader_variant_flags_wireframe : 0u;

		const auto* gpu_views = reinterpret_cast<const stock_world_renderer_gpu_view_t*>(core.get_views_buffer(frame_index).get_mapped());

		frame_vector_t<mesh_sort_item_t>	  depth_items					= {};
		frame_vector_t<mesh_sort_item_t>	  gbuffer_items					= {};
		frame_vector_t<mesh_sort_item_t>	  view_model_depth_items		= {};
		frame_vector_t<mesh_sort_item_t>	  view_model_forward_items		= {};
		frame_vector_t<shadow_sort_item_t>	  shadow_items					= {};
		frame_vector_t<shadow_sort_item_t>	  reflection_depth_items		= {};
		frame_vector_t<primitive_sort_item_t> depth_sprite_items			= {};
		frame_vector_t<primitive_sort_item_t> gbuffer_sprite_items			= {};
		frame_vector_t<primitive_sort_item_t> shadow_sprite_items			= {};
		frame_vector_t<primitive_sort_item_t> reflection_depth_sprite_items = {};
		frame_vector_t<primitive_sort_item_t> depth_line_items				= {};
		frame_vector_t<primitive_sort_item_t> gbuffer_line_items			= {};
		frame_vector_t<primitive_sort_item_t> reflection_depth_line_items	= {};
		frame_vector_t<forward_sort_item_t>	  forward_items					= {};
		frame_vector_t<forward_sort_item_t>	  reflection_forward_items		= {};

		if (has_meshes)
		{
			SFG_ASSERT(snapshot.mesh_draws.size() <= core.get_mesh_draw_max());
			depth_items.reserve(snapshot.mesh_draws.size());
			gbuffer_items.reserve(snapshot.mesh_draws.size());

			if (has_shadows)
				shadow_items.reserve(snapshot.mesh_draws.size() * 2u);

			if (has_reflection_scene)
			{
				reflection_depth_items.reserve(snapshot.mesh_draws.size());
				reflection_forward_items.reserve(snapshot.mesh_draws.size());
			}
		}

		// -------------------------------------------------------------------------
		// meshes
		// -------------------------------------------------------------------------

		for (u32 i = 0; i < snapshot.mesh_draws.size(); ++i)
		{
			const stock_world_renderer_mesh_draw_t& draw = snapshot.mesh_draws[i];

			if (draw.index_count == 0 || draw.mesh_handle.is_null())
				continue;

			const render_mesh_allocation_t& alloc = render_resources.get_mesh(draw.mesh_handle);

			if (!alloc.is_valid())
				continue;

			const bool is_view_model	= (draw.flags & static_cast<u8>(stock_world_renderer_renderable_flags_e::view_model)) != 0;
			const bool wants_depth		= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::depth)) != 0;
			const bool wants_gbuffer	= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::gbuffer)) != 0;
			const bool wants_forward	= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::forward)) != 0;
			const bool wants_shadow		= !is_view_model && has_shadows && (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::shadow)) != 0;
			const bool wants_reflection = !is_view_model && has_reflection_scene && (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::reflections)) != 0;

			if (!is_view_model && !wants_depth && !wants_gbuffer && !wants_forward && !wants_shadow && !wants_reflection)
				continue;

			const vec3f_t local_center = (draw.aabb.bounds_min + draw.aabb.bounds_max) * 0.5f;
			const vec3f_t local_extent = (draw.aabb.bounds_max - draw.aabb.bounds_min) * 0.5f;

			vec3f_t world_center = local_center;
			vec3f_t half_axis_x	 = {local_extent.x, 0.0f, 0.0f};
			vec3f_t half_axis_y	 = {0.0f, local_extent.y, 0.0f};
			vec3f_t half_axis_z	 = {0.0f, 0.0f, local_extent.z};

			if ((draw.flags & static_cast<u8>(stock_world_renderer_renderable_flags_e::world_space_aabb)) == 0)
			{
				const mat4x3_t& model = _entity_models[draw.entity_index];
				world_center		  = model * local_center;
				half_axis_x			  = model.get_column(0) * local_extent.x;
				half_axis_y			  = model.get_column(1) * local_extent.y;
				half_axis_z			  = model.get_column(2) * local_extent.z;
			}

			const bool has_bounds	= !draw.aabb.is_empty();
			const bool visible_main = (is_view_model || wants_depth || wants_gbuffer || wants_forward) && (!has_bounds || frustum_t::test(main_view.frustum, world_center, half_axis_x, half_axis_y, half_axis_z) != frustum_result_e::outside);

			if (!visible_main && !wants_shadow && !wants_reflection)
				continue;

			if (visible_main)
				++_visible_renderables_count;

			const stock_world_renderer_material_t& mat			   = snapshot.materials[draw.material_index];
			const stock_world_renderer_shader_t&   shader		   = snapshot.shaders[draw.shader_index];
			const bool							   is_alpha_cutoff = mat.use_alpha_cutoff != 0;

			bitmask_t<u32> surface_flags = 0;
			surface_flags.set(shader_variant_flags_alpha_cutoff, is_alpha_cutoff);
			surface_flags.set(shader_variant_flags_double_sided, mat.double_sided != 0);
			surface_flags.set(shader_variant_flags_skinned, draw.skinning_index != UINT32_MAX);

			const u32 start_index	= alloc.index_offset + draw.start_index;
			const u32 vertex_offset = alloc.vertex_offset + draw.start_vertex;

			gfx_handle_t depth_pipeline		= {};
			bool		 depth_pso_resolved = false;

			if (visible_main && is_view_model)
			{
				const f32 view_depth = -(view_mat[2] * world_center.x + view_mat[6] * world_center.y + view_mat[10] * world_center.z + view_mat[14]);

				if (wants_depth)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_z_prepass | wireframe_flag);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						const u32 depth_bucket = is_alpha_cutoff ? 0u : quantize_depth_bucket(view_depth, safe_near, safe_far, near_bits);

						view_model_depth_items.push_back({
							.sort_key	   = make_depth_sort_key(is_alpha_cutoff, depth_bucket, pipeline, start_index),
							.pipeline	   = pipeline,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.index_count   = draw.index_count,
							.draw_index	   = i,
						});
					}
				}

				const render_resource_handle_t fwd_handle = shader.find_pso(surface_flags.value() | wireframe_flag);
				const gfx_handle_t			   fwd_pso	  = fwd_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(fwd_handle);

				if (!fwd_pso.is_null())
				{
					view_model_forward_items.push_back({
						.sort_key	   = make_gbuffer_sort_key(is_alpha_cutoff, fwd_pso, start_index),
						.pipeline	   = fwd_pso,
						.start_index   = start_index,
						.vertex_offset = vertex_offset,
						.index_count   = draw.index_count,
						.draw_index	   = i,
					});
				}

				continue;
			}

			if (visible_main)
			{
				const f32 view_depth = -(view_mat[2] * world_center.x + view_mat[6] * world_center.y + view_mat[10] * world_center.z + view_mat[14]);

				if (wants_depth)
				{
					const render_resource_handle_t pso_handle		   = shader.find_pso(surface_flags.value() | shader_variant_flags_z_prepass | wireframe_flag);
					const gfx_handle_t			   main_depth_pipeline = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (wireframe_flag == 0u)
					{
						depth_pso_resolved = true;
						depth_pipeline	   = main_depth_pipeline;
					}

					if (!main_depth_pipeline.is_null())
					{
						const u32 depth_bucket = is_alpha_cutoff ? 0u : quantize_depth_bucket(view_depth, safe_near, safe_far, near_bits);

						depth_items.push_back({
							.sort_key	   = make_depth_sort_key(is_alpha_cutoff, depth_bucket, main_depth_pipeline, start_index),
							.pipeline	   = main_depth_pipeline,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.index_count   = draw.index_count,
							.draw_index	   = i,
						});
					}
				}

				if (wants_gbuffer)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_gbuffer | gbuffer_gi_flag | wireframe_flag);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						gbuffer_items.push_back({
							.sort_key	   = make_gbuffer_sort_key(is_alpha_cutoff, pipeline, start_index),
							.pipeline	   = pipeline,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.index_count   = draw.index_count,
							.draw_index	   = i,
						});
					}
				}

				if (wants_forward)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | wireframe_flag);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						forward_items.push_back({
							.view_depth	   = view_depth,
							.pipeline	   = pipeline,
							.element_count = draw.index_count,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.draw_index	   = i,
							.kind		   = stock_world_renderer_primitive_kind_e::mesh,
							.transparent   = 1,
							.alpha_cutoff  = static_cast<u8>(is_alpha_cutoff ? 1 : 0),
						});
					}
				}
			}

			const f32 obj_radius = ((wants_shadow || wants_reflection) && has_bounds) ? math::sqrt(half_axis_x.magnitude_sqr() + half_axis_y.magnitude_sqr() + half_axis_z.magnitude_sqr()) : 0.0f;

			if (wants_shadow)
			{
				gfx_handle_t shadow_pipeline	 = {};
				bool		 shadow_pso_resolved = false;

				for (const shadow_light_group_t& group : _shadow_light_groups)
				{
					if (group.is_directional == 0 && has_bounds)
					{
						const vec3f_t delta	   = world_center - group.pos;
						const f32	  max_dist = group.range + obj_radius;

						if (delta.magnitude_sqr() > max_dist * max_dist)
							continue;
					}

					const u32 view_end = static_cast<u32>(group.view_offset) + static_cast<u32>(group.view_count);

					for (u32 v = group.view_offset; v < view_end; ++v)
					{
						if (has_bounds && frustum_t::test(_shadow_cull_views[v].frustum, world_center, half_axis_x, half_axis_y, half_axis_z) == frustum_result_e::outside)
							continue;

						if (!shadow_pso_resolved)
						{
							shadow_pso_resolved						  = true;
							const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_z_prepass | shader_variant_flags_shadow_rendering);
							shadow_pipeline							  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);
						}

						if (shadow_pipeline.is_null())
							break;

						shadow_items.push_back({
							.sort_key	   = make_shadow_sort_key(v, is_alpha_cutoff, shadow_pipeline, start_index),
							.pipeline	   = shadow_pipeline,
							.start_index   = start_index,
							.vertex_offset = vertex_offset,
							.index_count   = draw.index_count,
							.draw_index	   = i,
							.shadow_view   = static_cast<u16>(v),
						});
					}

					if (shadow_pso_resolved && shadow_pipeline.is_null())
						break;
				}
			}

			if (wants_reflection)
			{
				bool in_probe_range = true;

				if (has_bounds)
				{
					const vec3f_t delta	   = world_center - _reflection_capture.pos;
					const f32	  max_dist = _reflection_capture.far_plane + obj_radius;
					in_probe_range		   = delta.magnitude_sqr() <= max_dist * max_dist;
				}

				if (in_probe_range)
				{
					const bool	 is_transparent		  = (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::gbuffer)) == 0;
					gfx_handle_t forward_pipeline	  = {};
					bool		 forward_pso_resolved = false;

					for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
					{
						if (has_bounds && frustum_t::test(_reflection_capture.faces[face].frustum, world_center, half_axis_x, half_axis_y, half_axis_z) == frustum_result_e::outside)
							continue;

						if (wants_depth)
						{
							if (!depth_pso_resolved)
							{
								depth_pso_resolved						  = true;
								const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value() | shader_variant_flags_z_prepass);
								depth_pipeline							  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);
							}

							if (!depth_pipeline.is_null())
							{
								reflection_depth_items.push_back({
									.sort_key	   = make_reflection_depth_sort_key(face, is_alpha_cutoff, depth_pipeline, start_index),
									.pipeline	   = depth_pipeline,
									.start_index   = start_index,
									.vertex_offset = vertex_offset,
									.index_count   = draw.index_count,
									.draw_index	   = i,
									.shadow_view   = face,
								});
							}
						}

						if (!forward_pso_resolved)
						{
							forward_pso_resolved					  = true;
							const render_resource_handle_t pso_handle = shader.find_pso(surface_flags.value());
							forward_pipeline						  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);
						}

						if (!forward_pipeline.is_null())
						{
							const mat4x4_t& face_view = gpu_views[_reflection_capture.faces[face].gpu_view_index].view;
							const f32		face_z	  = is_transparent ? -(face_view[2] * world_center.x + face_view[6] * world_center.y + face_view[10] * world_center.z + face_view[14]) : 0.0f;

							reflection_forward_items.push_back({
								.view_depth	   = face_z,
								.pipeline	   = forward_pipeline,
								.element_count = draw.index_count,
								.start_index   = start_index,
								.vertex_offset = vertex_offset,
								.draw_index	   = i,
								.view_slot	   = face,
								.kind		   = stock_world_renderer_primitive_kind_e::mesh,
								.transparent   = static_cast<u8>(is_transparent ? 1 : 0),
								.alpha_cutoff  = static_cast<u8>(is_alpha_cutoff ? 1 : 0),
							});
						}
					}
				}
			}
		}

		// -------------------------------------------------------------------------
		// sprites
		// -------------------------------------------------------------------------

		for (u32 i = 0; i < snapshot.sprite_draws.size(); ++i)
		{
			const stock_world_renderer_sprite_draw_t& draw = snapshot.sprite_draws[i];

			const bool wants_depth		= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::depth)) != 0;
			const bool wants_gbuffer	= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::gbuffer)) != 0;
			const bool wants_forward	= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::forward)) != 0;
			const bool wants_shadow		= has_shadows && (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::shadow)) != 0;
			const bool wants_reflection = has_reflection_scene && (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::reflections)) != 0;

			if (!wants_depth && !wants_gbuffer && !wants_forward && !wants_shadow && !wants_reflection)
				continue;

			const vec3f_t local_center = (draw.aabb.bounds_min + draw.aabb.bounds_max) * 0.5f;
			const vec3f_t local_extent = (draw.aabb.bounds_max - draw.aabb.bounds_min) * 0.5f;

			vec3f_t world_center = local_center;
			vec3f_t half_axis_x	 = {local_extent.x, 0.0f, 0.0f};
			vec3f_t half_axis_y	 = {0.0f, local_extent.y, 0.0f};
			vec3f_t half_axis_z	 = {0.0f, 0.0f, local_extent.z};

			if ((draw.flags & static_cast<u8>(stock_world_renderer_renderable_flags_e::world_space_aabb)) == 0)
			{
				const mat4x3_t& model = _entity_models[draw.entity_index];
				world_center		  = model * local_center;
				half_axis_x			  = model.get_column(0) * local_extent.x;
				half_axis_y			  = model.get_column(1) * local_extent.y;
				half_axis_z			  = model.get_column(2) * local_extent.z;
			}

			const bool has_bounds	= !draw.aabb.is_empty();
			const bool visible_main = (wants_depth || wants_gbuffer || wants_forward) && (!has_bounds || frustum_t::test(main_view.frustum, world_center, half_axis_x, half_axis_y, half_axis_z) != frustum_result_e::outside);

			if (!visible_main && !wants_shadow && !wants_reflection)
				continue;

			if (visible_main)
				++_visible_renderables_count;

			const stock_world_renderer_shader_t& shader = snapshot.shaders[draw.shader_index];

			if (visible_main)
			{
				if (wants_depth)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(shader_variant_flags_z_prepass);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						depth_sprite_items.push_back({
							.sort_key	  = make_primitive_sort_key(0, true, pipeline, 6),
							.pipeline	  = pipeline,
							.vertex_count = 6,
							.draw_index	  = i,
						});
					}
				}

				if (wants_gbuffer)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(shader_variant_flags_gbuffer | gbuffer_gi_flag);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						gbuffer_sprite_items.push_back({
							.sort_key	  = make_primitive_sort_key(0, true, pipeline, 6),
							.pipeline	  = pipeline,
							.vertex_count = 6,
							.draw_index	  = i,
						});
					}
				}

				if (wants_forward)
				{
					const render_resource_handle_t pso_handle = shader.find_pso(0);
					const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

					if (!pipeline.is_null())
					{
						const f32 view_depth = -(view_mat[2] * world_center.x + view_mat[6] * world_center.y + view_mat[10] * world_center.z + view_mat[14]);

						forward_items.push_back({
							.view_depth	   = view_depth,
							.pipeline	   = pipeline,
							.element_count = 6,
							.draw_index	   = i,
							.kind		   = stock_world_renderer_primitive_kind_e::sprite,
							.transparent   = 1,
						});
					}
				}
			}

			const f32 obj_radius = ((wants_shadow || wants_reflection) && has_bounds) ? math::sqrt(half_axis_x.magnitude_sqr() + half_axis_y.magnitude_sqr() + half_axis_z.magnitude_sqr()) : 0.0f;

			if (wants_shadow)
			{
				const render_resource_handle_t pso_handle = shader.find_pso(shader_variant_flags_z_prepass | shader_variant_flags_shadow_rendering);
				const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

				if (!pipeline.is_null())
				{
					for (const shadow_light_group_t& group : _shadow_light_groups)
					{
						if (group.is_directional == 0 && has_bounds)
						{
							const vec3f_t delta	   = world_center - group.pos;
							const f32	  max_dist = group.range + obj_radius;

							if (delta.magnitude_sqr() > max_dist * max_dist)
								continue;
						}

						const u32 view_end = static_cast<u32>(group.view_offset) + static_cast<u32>(group.view_count);

						for (u32 v = group.view_offset; v < view_end; ++v)
						{
							if (has_bounds && frustum_t::test(_shadow_cull_views[v].frustum, world_center, half_axis_x, half_axis_y, half_axis_z) == frustum_result_e::outside)
								continue;

							shadow_sprite_items.push_back({
								.sort_key	  = make_primitive_sort_key(v, true, pipeline, 6),
								.pipeline	  = pipeline,
								.vertex_count = 6,
								.draw_index	  = i,
								.view_slot	  = static_cast<u16>(v),
							});
						}
					}
				}
			}

			if (wants_reflection)
			{
				bool in_probe_range = true;

				if (has_bounds)
				{
					const vec3f_t delta	   = world_center - _reflection_capture.pos;
					const f32	  max_dist = _reflection_capture.far_plane + obj_radius;
					in_probe_range		   = delta.magnitude_sqr() <= max_dist * max_dist;
				}

				if (in_probe_range)
				{
					const bool					   is_transparent = !wants_gbuffer;
					const render_resource_handle_t depth_h		  = wants_depth ? shader.find_pso(shader_variant_flags_z_prepass) : render_resource_handle_t{};
					const gfx_handle_t			   depth_pso	  = depth_h.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(depth_h);
					const render_resource_handle_t fwd_h		  = shader.find_pso(0);
					const gfx_handle_t			   fwd_pso		  = fwd_h.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(fwd_h);

					for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
					{
						if (has_bounds && frustum_t::test(_reflection_capture.faces[face].frustum, world_center, half_axis_x, half_axis_y, half_axis_z) == frustum_result_e::outside)
							continue;

						if (!depth_pso.is_null())
						{
							reflection_depth_sprite_items.push_back({
								.sort_key	  = make_primitive_sort_key(face, true, depth_pso, 6),
								.pipeline	  = depth_pso,
								.vertex_count = 6,
								.draw_index	  = i,
								.view_slot	  = face,
							});
						}

						if (!fwd_pso.is_null())
						{
							const mat4x4_t& face_view = gpu_views[_reflection_capture.faces[face].gpu_view_index].view;
							const f32		face_z	  = is_transparent ? -(face_view[2] * world_center.x + face_view[6] * world_center.y + face_view[10] * world_center.z + face_view[14]) : 0.0f;

							reflection_forward_items.push_back({
								.view_depth	   = face_z,
								.pipeline	   = fwd_pso,
								.element_count = 6,
								.draw_index	   = i,
								.view_slot	   = face,
								.kind		   = stock_world_renderer_primitive_kind_e::sprite,
								.transparent   = static_cast<u8>(is_transparent ? 1 : 0),
								.alpha_cutoff  = 1,
							});
						}
					}
				}
			}
		}

		// -------------------------------------------------------------------------
		// lines
		// -------------------------------------------------------------------------

		if (has_lines)
		{
			SFG_ASSERT(snapshot.lines.size() <= core.get_line_max());

			buffer_t& lines_buffer = core.get_lines_buffer(frame_index);
			auto*	  gpu_lines	   = reinterpret_cast<stock_world_renderer_gpu_line_t*>(lines_buffer.get_mapped());

			for (u32 i = 0; i < snapshot.lines.size(); ++i)
			{
				stock_world_renderer_gpu_line_t line	 = snapshot.lines[i];
				vec3f_t							previous = vec3f_t::zero;
				vec3f_t							minimum	 = vec3f_t::zero;
				vec3f_t							maximum	 = vec3f_t::zero;

				for (u32 p = 0; p < line.point_count; ++p)
				{
					vec4f_t& pt		  = line.points[p];
					vec3f_t	 position = {pt.x, pt.y, pt.z};

					if (line.entity_index != UINT32_MAX)
						position = _entity_models[line.entity_index] * position;

					if (p != 0)
						line.total_length += (position - previous).magnitude();

					minimum	 = p == 0 ? position : vec3f_t::min(minimum, position);
					maximum	 = p == 0 ? position : vec3f_t::max(maximum, position);
					pt		 = {position.x, position.y, position.z, line.total_length};
					previous = position;
				}

				if (line.closed != 0)
					line.total_length += (previous - vec3f_t{line.points[0].x, line.points[0].y, line.points[0].z}).magnitude();

				gpu_lines[i] = line;

				const stock_world_renderer_line_draw_t& draw		 = snapshot.line_draws[i];
				const f32								radius		 = math::max(line.start_width, line.end_width) * 0.5f * stock_world_renderer_line_draw_t::MITER_LIMIT;
				const vec3f_t							extent		 = {radius, radius, radius};
				const vec3f_t							bounds_min	 = minimum - extent;
				const vec3f_t							bounds_max	 = maximum + extent;
				const vec3f_t							world_center = (bounds_min + bounds_max) * 0.5f;
				const vec3f_t							world_extent = (bounds_max - bounds_min) * 0.5f;
				const vec3f_t							half_axis_x	 = {world_extent.x, 0.0f, 0.0f};
				const vec3f_t							half_axis_y	 = {0.0f, world_extent.y, 0.0f};
				const vec3f_t							half_axis_z	 = {0.0f, 0.0f, world_extent.z};
				const u32								vertex_count = (line.point_count - (line.closed == 0 ? 1u : 0u)) * 12u;

				const bool wants_depth		= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::depth)) != 0;
				const bool wants_gbuffer	= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::gbuffer)) != 0;
				const bool wants_forward	= (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::forward)) != 0;
				const bool wants_reflection = has_reflection_scene && (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::reflections)) != 0;
				const bool visible_main		= (wants_depth || wants_gbuffer || wants_forward) && frustum_t::test(main_view.frustum, world_center, half_axis_x, half_axis_y, half_axis_z) != frustum_result_e::outside;

				if (!visible_main && !wants_reflection)
					continue;

				if (visible_main)
					++_visible_renderables_count;

				const stock_world_renderer_material_t& mat	  = snapshot.materials[draw.material_index];
				const stock_world_renderer_shader_t&   shader = snapshot.shaders[draw.shader_index];

				if (visible_main)
				{
					if (wants_depth)
					{
						const render_resource_handle_t pso_handle = shader.find_pso(shader_variant_flags_z_prepass);
						const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

						if (!pipeline.is_null())
						{
							depth_line_items.push_back({
								.sort_key	  = make_primitive_sort_key(0, true, pipeline, vertex_count),
								.pipeline	  = pipeline,
								.vertex_count = vertex_count,
								.draw_index	  = i,
							});
						}
					}

					if (wants_gbuffer)
					{
						const render_resource_handle_t pso_handle = shader.find_pso(shader_variant_flags_gbuffer | gbuffer_gi_flag);
						const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

						if (!pipeline.is_null())
						{
							gbuffer_line_items.push_back({
								.sort_key	  = make_primitive_sort_key(0, true, pipeline, vertex_count),
								.pipeline	  = pipeline,
								.vertex_count = vertex_count,
								.draw_index	  = i,
							});
						}
					}

					if (wants_forward)
					{
						const render_resource_handle_t pso_handle = shader.find_pso(mat.particle_variant_flags);
						const gfx_handle_t			   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

						if (!pipeline.is_null())
						{
							const f32 view_depth = -(view_mat[2] * world_center.x + view_mat[6] * world_center.y + view_mat[10] * world_center.z + view_mat[14]);

							forward_items.push_back({
								.view_depth	   = view_depth,
								.pipeline	   = pipeline,
								.element_count = vertex_count,
								.draw_index	   = i,
								.kind		   = stock_world_renderer_primitive_kind_e::line,
								.transparent   = 1,
							});
						}
					}
				}

				if (wants_reflection)
				{
					const f32	  obj_radius = world_extent.magnitude();
					const vec3f_t delta		 = world_center - _reflection_capture.pos;
					const f32	  max_dist	 = _reflection_capture.far_plane + obj_radius;

					if (delta.magnitude_sqr() <= max_dist * max_dist)
					{
						const bool					   is_transparent = wants_forward;
						const render_resource_handle_t depth_h		  = wants_depth ? shader.find_pso(shader_variant_flags_z_prepass) : render_resource_handle_t{};
						const gfx_handle_t			   depth_pso	  = depth_h.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(depth_h);
						const render_resource_handle_t fwd_h		  = shader.find_pso(is_transparent ? mat.particle_variant_flags : 0u);
						const gfx_handle_t			   fwd_pso		  = fwd_h.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(fwd_h);

						for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
						{
							if (frustum_t::test(_reflection_capture.faces[face].frustum, world_center, half_axis_x, half_axis_y, half_axis_z) == frustum_result_e::outside)
								continue;

							if (!depth_pso.is_null())
							{
								reflection_depth_line_items.push_back({
									.sort_key	  = make_primitive_sort_key(face, true, depth_pso, vertex_count),
									.pipeline	  = depth_pso,
									.vertex_count = vertex_count,
									.draw_index	  = i,
									.view_slot	  = face,
								});
							}

							if (!fwd_pso.is_null())
							{
								const mat4x4_t& face_view = gpu_views[_reflection_capture.faces[face].gpu_view_index].view;
								const f32		face_z	  = is_transparent ? -(face_view[2] * world_center.x + face_view[6] * world_center.y + face_view[10] * world_center.z + face_view[14]) : 0.0f;

								reflection_forward_items.push_back({
									.view_depth	   = face_z,
									.pipeline	   = fwd_pso,
									.element_count = vertex_count,
									.draw_index	   = i,
									.view_slot	   = face,
									.kind		   = stock_world_renderer_primitive_kind_e::line,
									.transparent   = static_cast<u8>(is_transparent ? 1 : 0),
									.alpha_cutoff  = 1,
								});
							}
						}
					}
				}
			}

			_line_count = static_cast<u32>(snapshot.lines.size());
			lines_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_line_t) * _line_count);
		}

		// -------------------------------------------------------------------------
		// particles
		// -------------------------------------------------------------------------

		if (has_particles)
		{
			buffer_t& emitters_buffer  = core.get_particle_emitters_buffer(frame_index);
			buffer_t& particles_buffer = core.get_particle_instances_buffer(frame_index);
			auto*	  gpu_emitters	   = reinterpret_cast<stock_world_renderer_gpu_particle_emitter_t*>(emitters_buffer.get_mapped());
			auto*	  gpu_particles	   = reinterpret_cast<stock_world_renderer_gpu_particle_instance_t*>(particles_buffer.get_mapped());

			u32									  emitter_cursor  = 0;
			u32									  particle_cursor = 0;
			frame_vector_t<particle_sort_entry_t> scratch_sort	  = {};

			for (u32 i = 0; i < snapshot.particle_draws.size(); ++i)
			{
				const stock_world_renderer_particle_draw_t& draw = snapshot.particle_draws[i];

				if (draw.particle_count == 0)
					continue;

				const vec3f_t world_center = (draw.aabb.bounds_min + draw.aabb.bounds_max) * 0.5f;
				const vec3f_t world_extent = (draw.aabb.bounds_max - draw.aabb.bounds_min) * 0.5f;
				const vec3f_t half_axis_x  = {world_extent.x, 0.0f, 0.0f};
				const vec3f_t half_axis_y  = {0.0f, world_extent.y, 0.0f};
				const vec3f_t half_axis_z  = {0.0f, 0.0f, world_extent.z};
				const bool	  has_bounds   = !draw.aabb.is_empty();

				const bool visible_main		= !has_bounds || frustum_t::test(main_view.frustum, world_center, half_axis_x, half_axis_y, half_axis_z) != frustum_result_e::outside;
				const bool wants_reflection = has_reflection_scene && (draw.pass_mask & static_cast<u8>(stock_world_renderer_pass_flags_e::reflections)) != 0;

				if (!visible_main && !wants_reflection)
					continue;

				const stock_world_renderer_material_t& mat		  = snapshot.materials[draw.material_index];
				const stock_world_renderer_shader_t&   shader	  = snapshot.shaders[draw.shader_index];
				const render_resource_handle_t		   pso_handle = shader.find_pso(mat.particle_variant_flags);
				const gfx_handle_t					   pipeline	  = pso_handle.is_null() ? gfx_handle_t{} : render_resources.get_shader_hw(pso_handle);

				if (pipeline.is_null())
					continue;

				if (visible_main)
				{
					++_visible_renderables_count;

					const u32 emitter_index =
						emit_particle_emitter(snapshot, render_resources, i, view_mat, interpolation_alpha, false, gpu_emitters, emitter_cursor, core.get_particle_emitter_max(), gpu_particles, particle_cursor, core.get_particle_instance_max(), scratch_sort);

					if (emitter_index != UINT32_MAX)
					{
						const f32 view_depth = -(view_mat[2] * world_center.x + view_mat[6] * world_center.y + view_mat[10] * world_center.z + view_mat[14]);

						forward_items.push_back({
							.view_depth	   = view_depth,
							.pipeline	   = pipeline,
							.element_count = 6,
							.draw_index	   = i,
							.emitter_index = emitter_index,
							.kind		   = stock_world_renderer_primitive_kind_e::particle,
							.transparent   = 1,
						});
					}
				}

				if (wants_reflection)
				{
					bool in_probe_range = true;

					if (has_bounds)
					{
						const vec3f_t delta	   = world_center - _reflection_capture.pos;
						const f32	  max_dist = _reflection_capture.far_plane + world_extent.magnitude();
						in_probe_range		   = delta.magnitude_sqr() <= max_dist * max_dist;
					}

					if (in_probe_range)
					{
						for (u8 face = 0; face < STOCK_WORLD_RENDERER_REFLECTION_FACE_COUNT; ++face)
						{
							if (has_bounds && frustum_t::test(_reflection_capture.faces[face].frustum, world_center, half_axis_x, half_axis_y, half_axis_z) == frustum_result_e::outside)
								continue;

							const mat4x4_t& face_view = gpu_views[_reflection_capture.faces[face].gpu_view_index].view;

							const u32 emitter_index = emit_particle_emitter(
								snapshot, render_resources, i, face_view, interpolation_alpha, false, gpu_emitters, emitter_cursor, core.get_particle_emitter_max(), gpu_particles, particle_cursor, core.get_particle_instance_max(), scratch_sort);

							if (emitter_index != UINT32_MAX)
							{
								const f32 face_z = -(face_view[2] * world_center.x + face_view[6] * world_center.y + face_view[10] * world_center.z + face_view[14]);

								reflection_forward_items.push_back({
									.view_depth	   = face_z,
									.pipeline	   = pipeline,
									.element_count = 6,
									.draw_index	   = i,
									.emitter_index = emitter_index,
									.view_slot	   = face,
									.kind		   = stock_world_renderer_primitive_kind_e::particle,
									.transparent   = 1,
								});
							}
						}
					}
				}
			}

			_particle_emitter_count	 = emitter_cursor;
			_particle_instance_count = particle_cursor;

			if (_particle_emitter_count != 0)
				emitters_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_particle_emitter_t) * _particle_emitter_count);

			if (_particle_instance_count != 0)
				particles_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_particle_instance_t) * _particle_instance_count);
		}

		// -------------------------------------------------------------------------
		// sort, batch, and upload instance buffers
		// -------------------------------------------------------------------------

		buffer_t& mesh_instances_buffer	  = core.get_mesh_instances_buffer(frame_index);
		buffer_t& sprite_instances_buffer = core.get_sprite_instances_buffer(frame_index);
		buffer_t& line_instances_buffer	  = core.get_line_instances_buffer(frame_index);

		auto* gpu_meshes  = reinterpret_cast<stock_world_renderer_gpu_mesh_instance_t*>(mesh_instances_buffer.get_mapped());
		auto* gpu_sprites = reinterpret_cast<stock_world_renderer_gpu_sprite_instance_t*>(sprite_instances_buffer.get_mapped());
		auto* gpu_lines	  = reinterpret_cast<stock_world_renderer_gpu_line_instance_t*>(line_instances_buffer.get_mapped());

		u32 mesh_cursor	  = 0;
		u32 sprite_cursor = 0;
		u32 line_cursor	  = 0;

		build_draw_batches(depth_items, snapshot, render_resources, gpu_meshes, mesh_cursor, _depth_batches, nullptr);
		build_draw_batches(gbuffer_items, snapshot, render_resources, gpu_meshes, mesh_cursor, _gbuffer_batches, &_editor_items);
		build_draw_batches(view_model_depth_items, snapshot, render_resources, gpu_meshes, mesh_cursor, _view_model_depth_batches, nullptr);
		build_draw_batches(view_model_forward_items, snapshot, render_resources, gpu_meshes, mesh_cursor, _view_model_forward_batches, &_editor_items);
		build_shadow_batches(shadow_items, snapshot, gpu_meshes, mesh_cursor, _shadow_batches, _shadow_views);
		build_reflection_face_batches(reflection_depth_items, snapshot, gpu_meshes, mesh_cursor, _reflection_depth_batches, _reflection_capture, true);

		build_sprite_batches(depth_sprite_items, snapshot, render_resources, gpu_sprites, sprite_cursor, _depth_sprite_batches, nullptr);
		build_sprite_batches(gbuffer_sprite_items, snapshot, render_resources, gpu_sprites, sprite_cursor, _gbuffer_sprite_batches, &_editor_items);
		build_shadow_sprite_batches(shadow_sprite_items, snapshot, render_resources, gpu_sprites, sprite_cursor, _shadow_sprite_batches, _shadow_views);
		build_reflection_depth_primitive_batches(reflection_depth_sprite_items, snapshot, render_resources, gpu_sprites, sprite_cursor, gpu_lines, line_cursor, _reflection_depth_sprite_batches, _reflection_capture, true);

		build_line_batches(depth_line_items, snapshot, render_resources, gpu_lines, line_cursor, _depth_line_batches, nullptr);
		build_line_batches(gbuffer_line_items, snapshot, render_resources, gpu_lines, line_cursor, _gbuffer_line_batches, &_editor_items);
		build_reflection_depth_primitive_batches(reflection_depth_line_items, snapshot, render_resources, gpu_sprites, sprite_cursor, gpu_lines, line_cursor, _reflection_depth_line_batches, _reflection_capture, false);

		build_forward_batches(forward_items, snapshot, render_resources, gpu_meshes, mesh_cursor, gpu_sprites, sprite_cursor, gpu_lines, line_cursor, _forward_batches, nullptr, &_editor_items);
		build_forward_batches(reflection_forward_items, snapshot, render_resources, gpu_meshes, mesh_cursor, gpu_sprites, sprite_cursor, gpu_lines, line_cursor, _reflection_forward_batches, &_reflection_capture, nullptr);

		SFG_ASSERT(mesh_cursor <= core.get_mesh_instance_max());
		SFG_ASSERT(sprite_cursor <= core.get_sprite_instance_max());
		SFG_ASSERT(line_cursor <= core.get_line_instance_max());

		_mesh_instance_count   = mesh_cursor;
		_sprite_instance_count = sprite_cursor;
		_line_instance_count   = line_cursor;

		if (_mesh_instance_count != 0)
			mesh_instances_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_mesh_instance_t) * _mesh_instance_count);

		if (_sprite_instance_count != 0)
			sprite_instances_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_sprite_instance_t) * _sprite_instance_count);

		if (_line_instance_count != 0)
			line_instances_buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_line_instance_t) * _line_instance_count);
	}

	void stock_world_renderer_prepare_t::prepare_decals(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, u8 frame_index, gfx_handle_t cmd)
	{
		_decal_batches.resize(0);

		struct decal_item_t
		{
			gfx_handle_t pipeline = {};
			u32			 index	  = 0;
		};

		frame_vector_t<decal_item_t> items = {};
		items.reserve(snapshot.decals.size());

		const render_resources_t& resources = render_resources_t::get();

		for (u32 i = 0; i < snapshot.decals.size(); ++i)
		{
			const stock_world_renderer_decal_t& decal		 = snapshot.decals[i];
			const mat4x3_t&						entity_model = _entity_models[decal.entity_index];
			const vec3f_t						center		 = entity_model.get_translation();
			const vec3f_t						axis_x		 = entity_model.get_column(0) * decal.half_extents.x;
			const vec3f_t						axis_y		 = entity_model.get_column(1) * decal.half_extents.y;
			const vec3f_t						axis_z		 = entity_model.get_column(2) * decal.half_extents.z;
			const bool							collapsed	 = axis_x.magnitude_sqr() < 0.00000001f || axis_y.magnitude_sqr() < 0.00000001f || axis_z.magnitude_sqr() < 0.00000001f;

			if (collapsed || decal.opacity <= 0.0f)
				continue;

			if (frustum_t::test(main_view.frustum, center, axis_x, axis_y, axis_z) == frustum_result_e::outside)
				continue;

			const stock_world_renderer_material_t& material = snapshot.materials[decal.material_index];
			const render_resource_handle_t		   pso		= snapshot.shaders[material.shader_index].find_pso(0);

			if (pso.is_null())
				continue;

			items.push_back({.pipeline = resources.get_shader_hw(pso), .index = i});
		}

		std::sort(items.begin(), items.end(), [&snapshot](const decal_item_t& a, const decal_item_t& b) -> bool {
			const stock_world_renderer_decal_t& left  = snapshot.decals[a.index];
			const stock_world_renderer_decal_t& right = snapshot.decals[b.index];

			if (left.sort_order != right.sort_order)
				return left.sort_order < right.sort_order;

			return snapshot.entities[left.entity_index].guid < snapshot.entities[right.entity_index].guid;
		});

		buffer_t& buffer	 = core.get_decals_buffer(frame_index);
		auto*	  gpu_decals = reinterpret_cast<stock_world_renderer_gpu_decal_t*>(buffer.get_mapped());
		u32		  cursor	 = 0;

		for (const decal_item_t& item : items)
		{
			const stock_world_renderer_decal_t& decal = snapshot.decals[item.index];
			const mat4x3_t						model = _entity_models[decal.entity_index] * mat4x3_t::scale(decal.half_extents);

			gpu_decals[cursor] = {
				.model			= model,
				.inverse_model	= model.inverse(),
				.uv_rect		= decal.uv_rect,
				.tint			= decal.tint,
				.opacity		= decal.opacity,
				.angle_fade_cos = decal.angle_fade_cos,
				.material_index = decal.material_index,
				.texture_index	= resources.get_texture_gpu_index(decal.texture, 0),
			};

			if (!_decal_batches.empty() && _decal_batches.back().pipeline == item.pipeline)
				++_decal_batches.back().instance_count;
			else
				_decal_batches.push_back({.pipeline = item.pipeline, .vertex_count = 36, .draw_id = cursor, .instance_count = 1});

			++cursor;
		}

		if (cursor != 0)
			buffer.copy_region(cmd, 0, sizeof(stock_world_renderer_gpu_decal_t) * cursor);

		_visible_renderables_count += cursor;
	}

	void stock_world_renderer_prepare_t::prepare_scene_cbv(stock_world_renderer_core_context_t& core, const stock_world_renderer_snapshot_t& snapshot, const world_renderer_view_t& main_view, bool gi_active, u8 frame_index)
	{
		ZoneScoped;

		const render_resources_t&						 render_resources	= render_resources_t::get();
		const render_resources_mesh_context_t&			 mesh_context		= render_resources.get_mesh_context();
		const stock_world_renderer_reflection_context_t& reflection_context = core.get_reflection_context();
		const stock_world_renderer_ssao_context_t&		 ssao_context		= core.get_ssao_context();
		const stock_world_renderer_gi_context_t&		 gi_context			= core.get_gi_context();
		const stock_world_renderer_post_context_t&		 post_context		= core.get_post_context();
		const vec2u16_t									 size				= core.get_size();
		const bool										 ssao_active		= snapshot.post_process.ssao.enabled != 0 && ssao_context.is_created();
		const bool										 bloom_active		= snapshot.post_process.bloom.enabled != 0 && post_context.is_bloom_created();
		const bool										 gi_history_valid	= gi_active && gi_context.is_history_valid() && _history_valid;

		stock_world_renderer_gpu_scene_t scene		  = {};
		scene.views_buffer							  = core.get_views_buffer(frame_index).get_index();
		scene.entities_buffer						  = core.get_entities_buffer(frame_index).get_index();
		scene.materials_buffer						  = core.get_materials_buffer(frame_index).get_index();
		scene.mesh_instances_buffer					  = core.get_mesh_instances_buffer(frame_index).get_index();
		scene.static_vertices_buffer				  = mesh_context.get_static_vertices_srv();
		scene.skinned_vertices_buffer				  = mesh_context.get_skinned_vertices_srv();
		scene.bones_buffer							  = core.get_bones_buffer(frame_index).get_index();
		scene.previous_entities_buffer				  = core.get_previous_entities_buffer(frame_index).get_index();
		scene.previous_bones_buffer					  = core.get_previous_bones_buffer(frame_index).get_index();
		scene.sprite_instances_buffer				  = core.get_sprite_instances_buffer(frame_index).get_index();
		scene.line_buffer							  = core.get_lines_buffer(frame_index).get_index();
		scene.line_instances_buffer					  = core.get_line_instances_buffer(frame_index).get_index();
		scene.particle_emitters_buffer				  = core.get_particle_emitters_buffer(frame_index).get_index();
		scene.particle_instances_buffer				  = core.get_particle_instances_buffer(frame_index).get_index();
		scene.main_view_index						  = 0;
		scene.lights_buffer							  = core.get_lights_buffer(frame_index).get_index();
		scene.shadow_views_buffer					  = core.get_shadow_context().get_shadow_views_buffer(frame_index).get_index();
		scene.reflection_probes_buffer				  = reflection_context.get_probes_buffer(frame_index).get_index();
		scene.cluster_buffer						  = core.get_light_cluster_buffer_index(frame_index);
		scene.cluster_buffer_uav					  = core.get_light_cluster_buffer_uav_index(frame_index);
		scene.cluster_light_indices_buffer			  = core.get_light_cluster_indices_buffer_index(frame_index);
		scene.cluster_light_indices_buffer_uav		  = core.get_light_cluster_indices_buffer_uav_index(frame_index);
		scene.gbuffer_albedo_texture				  = core.get_gbuffer_albedo_index(frame_index);
		scene.gbuffer_normal_texture				  = core.get_gbuffer_normal_index(frame_index);
		scene.gbuffer_orm_texture					  = core.get_gbuffer_orm_index(frame_index);
		scene.gbuffer_emissive_texture				  = core.get_gbuffer_emissive_index(frame_index);
		scene.ambient_occlusion_texture				  = ssao_active ? ssao_context.get_ao_texture_index(frame_index) : render_resources.get_texture_gpu_index(render_resources.get_white_texture(), 0);
		scene.lighting_texture						  = core.get_lighting_texture_index(frame_index);
		scene.brdf_lut_texture						  = render_resources.get_texture_gpu_index(render_resources.get_brdf_lut(), 0);
		scene.gi_diffuse_texture					  = gi_active ? gi_context.get_diffuse_texture_index() : NULL_GPU_INDEX;
		scene.gi_specular_texture					  = gi_active ? gi_context.get_specular_texture_index() : NULL_GPU_INDEX;
		scene.gi_motion_texture						  = gi_active ? gi_context.get_motion_texture_index() : NULL_GPU_INDEX;
		scene.debug_textures_buffer					  = core.get_debug_textures_buffer(frame_index).get_index();
		scene.ssao_cbv								  = ssao_active ? ssao_context.get_cbv_index(frame_index) : NULL_GPU_INDEX;
		scene.exposure_cbv							  = post_context.get_exposure_cbv_index(frame_index);
		scene.tonemap_cbv							  = post_context.get_tonemap_cbv_index(frame_index);
		scene.lighting.ambient_color				  = snapshot.environment.ambient_color;
		scene.lighting.light_counts[0]				  = _light_counts[0];
		scene.lighting.light_counts[1]				  = _light_counts[1];
		scene.lighting.light_counts[2]				  = _light_counts[2];
		scene.lighting.light_counts[3]				  = _light_counts[3];
		scene.lighting.environment_intensity		  = snapshot.environment.intensity;
		scene.lighting.reflection_probe_count		  = _reflection_probe_count;
		scene.deferred_lighting.gi_ambient_color	  = snapshot.environment.gi.use_separate_ambient ? snapshot.environment.gi.ambient_color.to_vector() : snapshot.environment.ambient_color;
		scene.deferred_lighting.debug_view			  = static_cast<u32>(snapshot.environment.debug_view);
		scene.deferred_lighting.gi_diffuse_intensity  = snapshot.environment.gi.diffuse_intensity;
		scene.deferred_lighting.gi_specular_intensity = snapshot.environment.gi.specular_intensity;
		scene.deferred_lighting.gi_probe_contribution = snapshot.environment.gi.probe_contribution;
		scene.fog.color_intensity					  = {snapshot.fog.color.x, snapshot.fog.color.y, snapshot.fog.color.z, snapshot.fog.intensity};
		scene.fog.distance_height					  = {snapshot.fog.density, snapshot.fog.start_distance, snapshot.fog.end_distance, snapshot.fog.height};
		scene.fog.height_falloff					  = snapshot.fog.height_falloff;
		scene.fog.max_opacity						  = snapshot.fog.max_opacity;
		scene.fog.type								  = static_cast<u32>(snapshot.fog.type);
		scene.gi.previous_view_proj					  = gi_history_valid ? _previous_view_proj : main_view.view_proj;
		scene.gi.size[0]							  = size.x;
		scene.gi.size[1]							  = size.y;
		scene.gi.reset_history						  = gi_history_valid ? 0u : 1u;
		scene.post_process.params0					  = {bloom_active ? snapshot.post_process.bloom.strength : 0.0f, snapshot.post_process.exposure_ev, snapshot.post_process.saturation, snapshot.post_process.reinhard_white_point};
		scene.post_process.params1					  = {snapshot.post_process.temperature, snapshot.post_process.tint, static_cast<f32>(snapshot.post_process.tonemap_mode), 0.0f};
		scene.post_process.params2					  = {1.0f / static_cast<f32>(size.x), 1.0f / static_cast<f32>(size.y), snapshot.post_process.smaa.threshold, 0.0f};
		scene.bloom.filter_radius					  = snapshot.post_process.bloom.filter_radius;
		scene.debug_draw.params						  = {0.00005f, 0.0f, 0.0f, 0.0f};

		core.get_scene_cbv(frame_index).buffer_data(0, &scene, sizeof(scene));
	}
}
