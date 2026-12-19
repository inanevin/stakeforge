// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/gfx/common/gfx_constants.hpp"

namespace sfg
{
	class engine_runtime_t;

	/// <summary>Provides access to the engine's shared bindless graphics and compute root layouts initialized by <see cref="engine_runtime_t"/>.</summary>
	class SFG_API render_globals_t
	{
	public:
		/// <summary>Returns the global bindless graphics root layout handle (root constants + immutable samplers).</summary>
		static gfx_handle_t get_global_bind_layout()
		{
			return s_global_bind_layout;
		}

		/// <summary>Returns the global bindless compute root layout handle (root constants + compute immutable samplers).</summary>
		static gfx_handle_t get_global_compute_bind_layout()
		{
			return s_global_compute_bind_layout;
		}

	private:
		friend class engine_runtime_t;

		static gfx_handle_t s_global_bind_layout;
		static gfx_handle_t s_global_compute_bind_layout;
	};
}
