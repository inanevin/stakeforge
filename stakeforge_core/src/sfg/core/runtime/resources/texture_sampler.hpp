// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/runtime/resources/common_resources.hpp"
#include "core/gfx/common/descriptions.hpp"
#include "core/runtime/render/render_resource_handle.hpp"

namespace sfg
{
	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::texture_sampler"/> asset exposing its <see cref="sampler_desc_t"/>.
	/// </summary>
	struct texture_sampler_runtime_t
	{
		sampler_desc_t desc = {};
	};

	/// <summary>
	/// [Engine Internal] Render-thread GPU sampler handle owned by a loaded texture sampler resource.
	/// </summary>
	struct texture_sampler_internals_t
	{
		render_resource_handle_t sampler = {};
	};

	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::texture_sampler"/> assets.
	/// </summary>
	class SFG_API texture_sampler_loader_t
	{
	public:
		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('S', 'A', 'M', 'P');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads a cooked sampler descriptor and queues GPU sampler creation.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Queues destruction of the GPU sampler handle owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for texture sampler resources.</summary>
	extern SFG_API const resource_type_desc_t texture_sampler_resource_desc;
}
