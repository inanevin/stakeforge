// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

namespace sfg
{
	/// <summary>[Engine Internal] Process-wide FreeType library lifecycle wrapper managed by <see cref="engine_runtime_t"/>.</summary>
	class SFG_API freetype_runtime_t
	{
	public:
		/// <summary>[Engine Internal] Initializes the FreeType library instance and default LCD filter. Asserts not already initialized.</summary>
		static bool init();

		/// <summary>[Engine Internal] Releases the FreeType library instance. Asserts currently initialized.</summary>
		static void uninit();

		/// <summary>[Engine Internal] Returns the opaque <c>FT_Library</c> handle. Asserts currently initialized.</summary>
		static void* get_library();

	private:
		static void* s_library;
	};
}
