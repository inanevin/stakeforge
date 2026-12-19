// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"

namespace sfg
{
	struct material_def_t;
	class ostream_t;
	struct resource_header_t;

	/// <summary>
	/// Cooks an authored <see cref="material_def_t"/> into a binary material resource and computes source-dependency fingerprints.
	/// </summary>
	class SFG_API material_cooker
	{
	public:
		/// <summary>Cooks <paramref name="def"/> into <paramref name="out_header"/> and binary payload <paramref name="stream"/>.</summary>
		static bool cook_from_def(const material_def_t& def, resource_header_t& out_header, ostream_t& stream);

		/// <summary>Computes a combined change-detection timestamp/fingerprint across <paramref name="def"/> and its referenced shader.</summary>
		static bool collect_source_tick(const material_def_t& def, u64& out);
	};
}
