// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/shader_types.hpp"
#include "core/runtime/resources/shader_limits.hpp"
#include "core/data/bitmask.hpp"
#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::shader"/> assets.
	/// </summary>
	class SFG_API shader_loader_t
	{
	public:
		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('S', 'H', 'D', 'R');
		static constexpr u32 WIRE_VERSION = 6;

		/// <summary>[Engine Internal] Loads cooked shader bytecode variants and queues GPU pipeline state creation.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Queues destruction of all GPU pipeline state variants owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>
	/// [Engine Internal] Header written at the start of a cooked shader payload.
	/// </summary>
	struct shader_cooked_header_t
	{
		u8 custom_fallback = 0;
	};

	/// <summary>
	/// [Engine Internal] View over a single compiled shader stage bytecode blob within a cooked shader payload.
	/// </summary>
	struct shader_runtime_stage_entry_t
	{
		span_t<u8> data	 = {};
		u8		   stage = 0;
	};

	/// <summary>
	/// [Engine Internal] Collection of compiled shader stage bytecodes sharing one macro/compile permutation.
	/// </summary>
	struct shader_runtime_compile_variant_t
	{
		u8							 stage_count							  = 0;
		shader_runtime_stage_entry_t stages[SFG_SHADER_MAX_STAGE_PER_VARIANT] = {};
	};

	/// <summary>
	/// [Engine Internal] Pipeline state descriptor stream paired with its variant flags and compile permutation index.
	/// </summary>
	struct shader_runtime_pso_variant_t
	{
		span_t<u8> desc_stream			 = {};
		u32		   variant_flags		 = 0;
		u8		   compile_variant_index = 0;
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::shader"/> asset describing its shader category and compiled PSO permutations.
	/// </summary>
	struct shader_runtime_t
	{
		shader_runtime_pso_variant_t	 pso_variants[SFG_SHADER_MAX_PSO_VARIANTS]		   = {};
		shader_runtime_compile_variant_t compile_variants[SFG_SHADER_MAX_COMPILE_VARIANTS] = {};
		shader_type_e					 type											   = shader_type_e::invalid;
		u8								 compile_variant_count							   = 0;
		u8								 pso_variant_count								   = 0;
	};

	/// <summary>
	/// [Engine Internal] Render-thread GPU pipeline state table owned by a loaded shader resource.
	/// </summary>
	struct SFG_API shader_internals_t
	{
		render_resource_handle_t psos[SFG_SHADER_MAX_PSO_VARIANTS]		= {};
		bitmask_t<u32>			 pso_flags[SFG_SHADER_MAX_PSO_VARIANTS] = {};
		u8						 pso_count								= 0;

		/// <summary>[Engine Internal] Finds the GPU pipeline state matching <paramref name="flags"/>, or returns an empty handle if absent.</summary>
		render_resource_handle_t find_pso(bitmask_t<u32> flags) const;
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for shader resources.</summary>
	extern SFG_API const resource_type_desc_t shader_resource_desc;
}
