// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/runtime/resources/common_resources.hpp"
#include "core/memory/chunk_handle.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Loader callbacks for <see cref="resource_type_e::font"/> assets.
	/// </summary>
	class SFG_API font_loader_t
	{
	public:
		static constexpr u32 WIRE_MAGIC	  = make_resource_wire_magic('F', 'O', 'N', 'T');
		static constexpr u32 WIRE_VERSION = 0;

		/// <summary>[Engine Internal] Loads a cooked TrueType font payload and initializes its FreeType face.</summary>
		static bool load(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);

		/// <summary>[Engine Internal] Destroys the FreeType face and frees font memory chunks owned by <paramref name="entry"/>.</summary>
		static void unload(resource_entry_t& entry, resource_context_t& ctx);
	};

	/// <summary>
	/// Runtime payload for a loaded <see cref="resource_type_e::font"/> asset, exposing its FreeType face handle and unscaled font metrics.
	/// </summary>
	struct font_runtime_t
	{
		/// <summary>Opaque FreeType <c>FT_Face</c> handle used for glyph rasterization and shaping.</summary>
		void* face = nullptr;

		const u8*		 ttf_data  = nullptr;
		chunk_handle32_t ttf_chunk = {};
		u32				 ttf_size  = 0;
		i32				 ascent	   = 0;
		i32				 descent   = 0;
		i32				 height	   = 0;

		/// <summary>Unique identifier assigned to this loaded face for glyph atlas cache keying.</summary>
		u64 face_id = 0;
	};

	/// <summary>
	/// [Engine Internal] Reserved loader internals struct for font resources.
	/// </summary>
	struct font_internals_t
	{
		u32 reserved = 0;
	};

	/// <summary>[Engine Internal] Static <see cref="resource_type_desc_t"/> descriptor for font resources.</summary>
	extern SFG_API const resource_type_desc_t font_resource_desc;
}
