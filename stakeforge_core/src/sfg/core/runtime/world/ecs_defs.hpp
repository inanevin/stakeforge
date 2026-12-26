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

#include "core/common/size_definitions.hpp"
#include "core/io/assert.hpp"

#include <cstddef>
#include <limits>
#include <type_traits>

namespace sfg
{
	template <typename T> struct type_id_t;

	/// <summary>Compact 32-bit slot identifier for an entity inside a <see cref="world_t"/>.</summary>
	using entity_id_t = u32;

	/// <summary>World identity persisted for ordinary entities and prefab roots. Prefab children get fresh GUIDs on spawn.</summary>
	using entity_guid_t = u64;

	/// <summary>Sentinel value representing an invalid or unassigned <see cref="entity_id_t"/>.</summary>
	static inline constexpr entity_id_t NULL_ENTITY_ID = UINT32_MAX;

	/// <summary>Sentinel value representing an invalid or unassigned <see cref="entity_guid_t"/>.</summary>
	static inline constexpr entity_guid_t NULL_ENTITY_GUID = UINT64_MAX;

	/// <summary>Maximum number of concurrent entities supported per <see cref="world_t"/>.</summary>
	static inline constexpr entity_id_t ECS_MAX_ENTITIES = 256000;

	/// <summary>[Engine Internal] Number of entity IDs covered by each level-0 bitset tree node.</summary>
	static inline constexpr u32 ECS_L0_SPAN = 4096;

	/// <summary>[Engine Internal] Number of entity IDs covered by each level-1 64-bit leaf mask.</summary>
	static inline constexpr u32 ECS_L1_SPAN = 64;

	/// <summary>[Engine Internal] Total number of level-0 buckets covering <see cref="ECS_MAX_ENTITIES"/>.</summary>
	static inline constexpr u32 ECS_L0_SIZE = (ECS_MAX_ENTITIES + ECS_L0_SPAN - 1) / ECS_L0_SPAN;

	/// <summary>Maximum number of component tables that can participate in a single <see cref="ecs_t::inner_join"/> query.</summary>
	static inline constexpr u32 ECS_INNER_JOIN_MAX_TABLES = 16;

	/// <summary>Sentinel value returned when a component type is not found in a query row.</summary>
	static inline constexpr u32 ECS_INVALID_INDEX = UINT32_MAX;

	/// <summary>Modifiers attached to an <see cref="ecs_component_table_ref_t"/> controlling whether a table is optional or excluded in a query.</summary>
	enum ecs_component_table_flags_e : u8
	{
		ecs_component_table_flags_excluded = 1 << 0,
		ecs_component_table_flags_optional = 1 << 1,
	};

	class ecs_component_table_t;

	/// <summary>Single matched entity row yielded while iterating an <see cref="ecs_query_range_t"/>.</summary>
	struct ecs_query_row_t
	{
		void*		components[ECS_INNER_JOIN_MAX_TABLES]		  = {};
		sid_t		component_type_ids[ECS_INNER_JOIN_MAX_TABLES] = {};
		entity_id_t id											  = NULL_ENTITY_ID;
		u32			component_count								  = 0;

		/// <summary>Bitmask indicating which slots in <see cref="components"/> are non-null (relevant for optional tables).</summary>
		u32 component_presence_mask = 0;

		// -----------------------------------------------------------------------------
		// row
		// -----------------------------------------------------------------------------

		/// <summary>Returns the table slot index matching component <paramref name="type"/>, or <see cref="ECS_INVALID_INDEX"/> if absent.</summary>
		u32 get_index(sid_t type) const
		{
			for (u32 i = 0; i < component_count; i++)
			{
				if (component_type_ids[i] == type)
					return i;
			}

			return ECS_INVALID_INDEX;
		}

		/// <summary>Returns a const reference to component <typeparamref name="T"/> in this row by type lookup. Asserts the type is present.</summary>
		template <typename T> const T& get() const
		{
			const u32 idx = get_index(type_id_t<T>::value);

			SFG_ASSERT(idx < ECS_INNER_JOIN_MAX_TABLES);

			const T* ptr = reinterpret_cast<const T*>(components[idx]);

			return *ptr;
		}

		/// <summary>Returns a const reference to component <typeparamref name="T"/> at query table slot <paramref name="index"/>.</summary>
		template <typename T> const T& get(u32 index) const
		{
			const T* ptr = reinterpret_cast<const T*>(components[index]);

			return *ptr;
		}

		/// <summary>Returns a mutable reference to component <typeparamref name="T"/> in this row by type lookup. Asserts the type is present.</summary>
		template <typename T> T& get_mutable()
		{
			const u32 idx = get_index(type_id_t<T>::value);

			SFG_ASSERT(idx < ECS_INNER_JOIN_MAX_TABLES);

			T* ptr = reinterpret_cast<T*>(components[idx]);

			return *ptr;
		}

		/// <summary>Returns a mutable reference to component <typeparamref name="T"/> at query table slot <paramref name="index"/>.</summary>
		template <typename T> T& get_mutable(u32 index)
		{
			T* ptr = reinterpret_cast<T*>(components[index]);

			return *ptr;
		}
	};
}
