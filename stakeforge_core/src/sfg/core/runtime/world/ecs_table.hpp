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

#include "core/runtime/world/ecs_component_type.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	class ecs_t;
	struct ecs_query_range_t;
	struct ecs_query_chunk_range_t;

	/// <summary>[Engine Internal] Hierarchical 64-bit presence bitmask node inside an <see cref="ecs_component_table_t"/>.</summary>
	struct ecs_node_t
	{
		u64	  mask;
		void* child;
	};

	static_assert(std::is_trivial_v<ecs_node_t>);
	static_assert(alignof(ecs_node_t) == 8);

	/// <summary>Query term referencing an <see cref="ecs_component_table_t"/> with optional/excluded modifier flags for <see cref="ecs_t::inner_join"/>.</summary>
	struct ecs_component_table_ref_t
	{
		const ecs_component_table_t* table = nullptr;

		/// <summary>Bitmask of <see cref="ecs_component_table_flags_e"/>.</summary>
		u8 flags = 0;

		/// <summary>Returns a copy of this reference marked optional (entities without this component still match, with a null component pointer).</summary>
		ecs_component_table_ref_t optional() const
		{
			return {.table = table, .flags = static_cast<u8>(flags | ecs_component_table_flags_optional)};
		}

		/// <summary>Returns a copy of this reference marked excluded (entities having this component are filtered out).</summary>
		ecs_component_table_ref_t excluded() const
		{
			return {.table = table, .flags = static_cast<u8>(flags | ecs_component_table_flags_excluded)};
		}

		/// <summary>Shorthand for <see cref="excluded"/>.</summary>
		ecs_component_table_ref_t operator!() const
		{
			return excluded();
		}
	};

	/// <summary>
	/// Two-level hierarchical bitset table storing component payloads (or tag presence bits) indexed directly by <see cref="entity_id_t"/>.
	/// </summary>
	class SFG_API ecs_component_table_t final
	{
		friend class ecs_t;
		friend struct ecs_query_range_t;
		friend struct ecs_query_chunk_range_t;

	public:
		ecs_component_table_t()												 = default;
		~ecs_component_table_t()											 = default;
		ecs_component_table_t(const ecs_component_table_t& other)			 = delete;
		ecs_component_table_t& operator=(const ecs_component_table_t& other) = delete;

		ecs_component_table_t(ecs_component_table_t&& other) noexcept;
		ecs_component_table_t& operator=(ecs_component_table_t&& other) noexcept;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Allocates level-0 storage and configures stride/alignment from <paramref name="type_desc"/>.</summary>
		void init(const ecs_component_type_desc_t& type_desc);

		/// <summary>[Engine Internal] Frees all component chunks and level-0/level-1 nodes.</summary>
		void uninit();

		/// <summary>[Engine Internal] Removes all entity components from the table while retaining level-0 node storage.</summary>
		void clear();

		// -----------------------------------------------------------------------------
		// table
		// -----------------------------------------------------------------------------

		/// <summary>Helper constructing an <see cref="ecs_component_type_desc_t"/> from type metadata and debug name.</summary>
		static ecs_component_type_desc_t make_component_desc(sid_t type_id, size_t size, size_t alignment, bitmask_t<u32> flags, const char* debug_name);

		/// <summary>Ensures entity <paramref name="id"/> has an entry in this table and returns a raw pointer to its storage (or nullptr for tag tables).</summary>
		void* add(entity_id_t id);

		/// <summary>Removes entity <paramref name="id"/> from this table if present (no-op if absent).</summary>
		void remove(entity_id_t id);

		/// <summary>[Engine Internal] Updates the stored <see cref="ecs_component_type_desc_t"/> metadata during plugin hot-reload migration.</summary>
		void set_type_desc(const ecs_component_type_desc_t& type_desc);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>Returns true if no entity currently has a component in this table.</summary>
		bool is_empty() const;

		/// <summary>Returns true if entity <paramref name="id"/> currently has a component in this table.</summary>
		bool has(entity_id_t id) const;

		/// <summary>Returns a mutable raw pointer to entity <paramref name="id"/>'s component storage, or nullptr if absent or tag-only.</summary>
		void* get(entity_id_t id);

		/// <summary>Returns a read-only raw pointer to entity <paramref name="id"/>'s component storage, or nullptr if absent or tag-only.</summary>
		const void* get(entity_id_t id) const;

		/// <summary>Returns a mutable reference to entity <paramref name="id"/>'s component as <typeparamref name="T"/>. Asserts the entity has the component.</summary>
		template <typename T> T& get_as(entity_id_t id)
		{
			void* ptr = get(id);

			SFG_ASSERT(ptr != nullptr);

			return *reinterpret_cast<T*>(ptr);
		}

		/// <summary>Returns a const reference to entity <paramref name="id"/>'s component as <typeparamref name="T"/>. Asserts the entity has the component.</summary>
		template <typename T> const T& get_as_const(entity_id_t id) const
		{
			const void* ptr = get(id);

			SFG_ASSERT(ptr != nullptr);

			return *reinterpret_cast<const T*>(ptr);
		}

		/// <summary>Returns a mutable pointer to entity <paramref name="id"/>'s component as <typeparamref name="T"/>, or nullptr if absent.</summary>
		template <typename T> T* find_as(entity_id_t id)
		{
			return reinterpret_cast<T*>(get(id));
		}

		/// <summary>Returns a const pointer to entity <paramref name="id"/>'s component as <typeparamref name="T"/>, or nullptr if absent.</summary>
		template <typename T> const T* find_as_const(entity_id_t id) const
		{
			return reinterpret_cast<const T*>(get(id));
		}

		/// <summary>Adds a default-initialized <typeparamref name="T"/> component for entity <paramref name="id"/> if absent, and returns a mutable reference to it.</summary>
		template <typename T> T& add_or_get_as(entity_id_t id)
		{
			const bool existed = has(id);
			T*		   value   = reinterpret_cast<T*>(add(id));

			if (!existed)
				*value = T{};

			return *value;
		}

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the <see cref="ecs_component_type_desc_t"/> describing this table's component type.</summary>
		const ecs_component_type_desc_t& get_type_desc() const
		{
			return _type_desc;
		}

		/// <summary>Returns the <see cref="sid_t"/> type ID of the component stored in this table.</summary>
		sid_t get_type_id() const
		{
			return _component_type_id;
		}

		/// <summary>Creates a required <see cref="ecs_component_table_ref_t"/> for passing this table into <see cref="ecs_t::inner_join"/>.</summary>
		ecs_component_table_ref_t ref() const
		{
			return {.table = this, .flags = 0};
		}

	private:
		static void calculate_indices(entity_id_t id, u32& l0_out, u32& l1_out, u32& bit_out)
		{
			const u32 within = id % ECS_L0_SPAN;

			l0_out	= id / ECS_L0_SPAN;
			l1_out	= within / ECS_L1_SPAN;
			bit_out = within % ECS_L1_SPAN;
		}

		ecs_component_type_desc_t _type_desc				  = {};
		ecs_node_t*				  _l0_nodes					  = nullptr;
		size_t					  _component_struct_stride	  = 0;
		size_t					  _component_struct_alignment = 0;
		sid_t					  _component_type_id		  = 0;
	};
}
