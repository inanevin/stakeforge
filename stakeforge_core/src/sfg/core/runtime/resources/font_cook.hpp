// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/common/type_id.hpp"

#include "core/runtime/resources/font.hpp"

namespace sfg
{
	class ostream_t;
	struct resource_header_t;

	/// <summary>
	/// Asset cooking configuration for font resources.
	/// </summary>
	struct font_cook_config_t
	{
		u32 reserved = 0;
	};

	/// <summary>
	/// Cooks TrueType/OpenType font files into engine binary font resources.
	/// </summary>
	class SFG_API font_cooker
	{
	public:
		/// <summary>Cooks the font file at <paramref name="full_path"/> using <paramref name="cfg"/> into <paramref name="out_header"/> and <paramref name="stream"/>.</summary>
		static bool cook_from_file(const font_cook_config_t& cfg, const char* full_path, resource_header_t& out_header, ostream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(font_cook_config_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="font_cook_config_t"/>.</summary>
	struct font_cook_config_reflection_t
	{
		font_cook_config_reflection_t();
	};

}
