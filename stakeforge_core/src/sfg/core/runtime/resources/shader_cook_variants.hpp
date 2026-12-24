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

#include "core/data/string.hpp"
#include "core/data/vector.hpp"
#include "core/gfx/common/shader_description.hpp"

namespace sfg
{
	enum class shader_type_e : u8;

	/// <summary>
	/// Compiled bytecode blob for a single shader stage produced during cooking.
	/// </summary>
	struct cook_stage_blob_t
	{
		vector_t<u8> bytes;
		u8			 stage = 0;
	};

	/// <summary>
	/// Set of compiled stage bytecodes belonging to one shader compile permutation.
	/// </summary>
	struct cook_compile_variant_t
	{
		vector_t<cook_stage_blob_t> stages;
	};

	/// <summary>
	/// Pipeline state description paired with its variant bitmask and referenced <see cref="cook_compile_variant_t"/> index.
	/// </summary>
	struct cook_pso_variant_t
	{
		shader_desc_t desc					= {};
		u32			  variant_flags			= 0;
		u8			  compile_variant_index = 0;
	};

	/// <summary>
	/// Input parameters passed to a game plugin's custom shader cook callback (<see cref="game_plugin_callbacks_t::cook_custom_shader"/>).
	/// </summary>
	struct shader_custom_cook_request_t
	{
		const string_t&			  type_name;
		const string_t&			  source;
		const vector_t<string_t>& include_paths;
		const char*				  source_path = nullptr;
	};

	/// <summary>
	/// Output compile and PSO permutations returned by a custom shader cook callback.
	/// </summary>
	struct SFG_API shader_custom_cook_result_t
	{
		vector_t<cook_compile_variant_t> compiles = {};
		vector_t<cook_pso_variant_t>	 psos	  = {};

		/// <summary>Validates that variant counts are within engine limits and every PSO references a valid compile permutation.</summary>
		bool is_valid() const;
	};

	/// <summary>
	/// Built-in shader variant cooking recipes for every engine <see cref="shader_type_e"/>.
	/// </summary>
	class SFG_API shader_cook_variants_t final
	{
	public:
		shader_cook_variants_t() = delete;

		/// <summary>Compiles variants for deferred decal shaders.</summary>
		static bool cook_decal_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Emits a minimal fallback shader variant set when a custom shader plugin callback is unavailable.</summary>
		static bool cook_custom_fallback(vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles standard mesh object shader permutations (static/skinned, depth, shadow, G-buffer, forward, ID, outline, wireframe).</summary>
		static bool cook_object_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles world-space sprite shader permutations.</summary>
		static bool cook_sprite_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles 3D polyline renderer shader permutations.</summary>
		static bool cook_line_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles particle emitter shader permutations across blend modes.</summary>
		static bool cook_particle_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles editor or world canvas UI shader variants for <paramref name="type"/>.</summary>
		static bool cook_ui_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos, shader_type_e type);

		/// <summary>Compiles skybox shader variants.</summary>
		static bool cook_skybox_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles deferred lighting fullscreen pass variants (standard and GI-enabled).</summary>
		static bool cook_deferred_lighting_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles post-processing combiner/tonemapper shader variants.</summary>
		static bool cook_post_combiner_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles fullscreen alpha-blended screen overlay (letterbox and fade) shader variants.</summary>
		static bool cook_screen_overlay_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles SMAA edge, weight, and neighborhood blend shader variants.</summary>
		static bool cook_smaa_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles fullscreen texture blit shader variants.</summary>
		static bool cook_texture_blit_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles editor transform gizmo shader variants.</summary>
		static bool cook_editor_gizmo_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles 3D debug line shader variants.</summary>
		static bool cook_debug_line_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles 2D/3D debug text shader variants.</summary>
		static bool cook_debug_text_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles filled 3D debug triangle shader variants.</summary>
		static bool cook_debug_triangle_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles editor viewport entity-icon billboard shader variants.</summary>
		static bool cook_editor_icon_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles 3D debug billboard texture shader variants.</summary>
		static bool cook_debug_texture_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);

		/// <summary>Compiles a single-stage compute shader variant.</summary>
		static bool cook_compute_shader(const string_t& source, const vector_t<string_t>& include_paths, vector_t<cook_compile_variant_t>& out_compiles, vector_t<cook_pso_variant_t>& out_psos);
	};
}
