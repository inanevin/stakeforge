// Copyright (c) 2025 Inan Evin
#pragma once

#include "core/common/size_definitions.hpp"
#include "core/memory/pool_handle.hpp"

namespace sfg
{
	/// <summary>[Engine Internal] Type tag distinguishing <see cref="world_handle_t"/> from other pool handles.</summary>
	struct world_handle_tag
	{
	};

	/// <summary>Opaque generational handle referencing a managed engine world instance.</summary>
	using world_handle_t = pool_handle_t<u32, world_handle_tag>;
}