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

#include "core/data/string.hpp"
#include "core/reflection/reflection_registry.hpp"

namespace sfg
{
	/// <summary>
	/// [Engine Internal] Type-level diff between a previously loaded plugin schema and a newly hot-reloaded candidate schema.
	/// </summary>
	struct plugin_type_schema_delta_t
	{
		vector_t<sid_t> added		   = {};
		vector_t<sid_t> removed		   = {};
		vector_t<sid_t> layout_changed = {};
	};

	/// <summary>
	/// Reflection schema passed to a game plugin's <c>register_types</c> callback so it can declare custom components, structs, and enums.
	/// Game plugins should call <see cref="register_type"/> during <c>register_types</c>; validation, diffing, and migration methods are managed by the engine runtime.
	/// </summary>
	class SFG_API plugin_type_schema_t final
	{
	public:
		plugin_type_schema_t() = default;
		~plugin_type_schema_t();
		plugin_type_schema_t(const plugin_type_schema_t& other)			   = delete;
		plugin_type_schema_t& operator=(const plugin_type_schema_t& other) = delete;

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Registers a reflected game-plugin component, struct, or enum type <typeparamref name="T"/>.
		/// <typeparamref name="T"/> must be trivially copyable, standard-layout, and have <see cref="type_id_t"/> specialized via <see cref="SFG_DEFINE_TYPE_ID"/>.
		/// Automatically populates <c>type_id</c>, <c>size</c>, <c>alignment</c>, <c>owner</c>, and <c>default_init_fn</c>, and copies all descriptor strings into schema-owned storage.
		/// </summary>
		template <typename T> void register_type(reflected_type_descriptor_t descriptor)
		{
			static_assert(std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>);

			descriptor.type_id		   = type_id_t<T>::value;
			descriptor.size			   = sizeof(T);
			descriptor.alignment	   = alignof(T);
			descriptor.owner		   = reflection_owner_e::game_plugin;
			descriptor.default_init_fn = [](void* obj) { std::construct_at(static_cast<T*>(obj), T{}); };

			add_type(std::move(descriptor));
		}

		/// <summary>
		/// [Engine Internal] Validates capacity limits, unique type/field IDs, field layouts, and cycle freedom for all registered plugin types.
		/// </summary>
		/// <param name="diagnostics">Receives an error description when validation fails.</param>
		/// <returns><c>true</c> if the schema is valid; <c>false</c> otherwise.</returns>
		bool validate(string_t& diagnostics) const;

		/// <summary>
		/// [Engine Internal] Commits all types in this schema into the global <see cref="reflection_registry_t"/>.
		/// </summary>
		void register_reflection_types() const;

		/// <summary>
		/// [Engine Internal] Computes added, removed, and layout-changed type IDs between this schema and <paramref name="candidate"/>.
		/// </summary>
		plugin_type_schema_delta_t compare(const plugin_type_schema_t& candidate) const;

		/// <summary>
		/// [Engine Internal] Migrates a live component/object instance of <paramref name="type_id"/> from this schema's layout (<paramref name="source"/>) to <paramref name="current"/>'s layout (<paramref name="destination"/>) during plugin hot-reload.
		/// </summary>
		void migrate_type(const plugin_type_schema_t& current, sid_t type_id, const void* source, void* destination) const;

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Looks up a registered type descriptor in this schema by <paramref name="type_id"/>, or returns <c>nullptr</c> if not found.
		/// </summary>
		const reflected_type_descriptor_t* find_type(sid_t type_id) const;

		/// <summary>Returns all type descriptors registered in this schema.</summary>
		const vector_t<reflected_type_descriptor_t>& get_types() const
		{
			return _types;
		}

	private:
		void add_type(reflected_type_descriptor_t descriptor);
		bool is_layout_equal(const plugin_type_schema_t& candidate, sid_t type_id) const;
		bool is_field_valid(const reflected_type_descriptor_t& type, const reflected_field_descriptor_t& field, size_t depth, string_t& diagnostics) const;
		bool is_type_valid(const reflected_type_descriptor_t& type, size_t depth, string_t& diagnostics) const;

		vector_t<reflected_type_descriptor_t> _types		  = {};
		text_allocator_t					  _text_allocator = {};
		size_t								  _field_count	  = 0;
		bool								  _valid		  = true;
	};
}
