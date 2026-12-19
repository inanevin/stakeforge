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

#include "core/common/size_definitions.hpp"
#include "core/common/type_id.hpp"
#include "core/data/string.hpp"
#include "core/data/vector.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/resources/resource_type.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
	/// <summary>
	/// Value type discriminator for an entry in a <see cref="data_table_def_t"/> or <see cref="data_table_runtime_t"/>.
	/// </summary>
	enum class data_table_value_type_e : u8
	{
		invalid,
		string,
		int32,
		float32,
		boolean,
		color,
		vec2,
		vec4,
		resource,
	};

	SFG_DEFINE_TYPE_ID(data_table_value_type_e);

	/// <summary>
	/// Authored key/value entry inside a <see cref="data_table_def_t"/>.
	/// </summary>
	struct SFG_API data_table_entry_def_t
	{
		string_t				key				= {};
		string_t				string_value	= {};
		vec4f_t					vec4_value		= vec4f_t::zero;
		vec2f_t					vec2_value		= vec2f_t::zero;
		resource_handle_t		resource_handle = NULL_RESOURCE_HANDLE;
		f32						float_value		= 0.0f;
		i32						int_value		= 0;
		data_table_value_type_e type			= data_table_value_type_e::string;
		resource_type_e			resource_type	= resource_type_e::invalid;
		bool					bool_value		= false;

		/// <summary>Returns <c>true</c> if two entries have the same key, type, and active value.</summary>
		bool operator==(const data_table_entry_def_t& other) const;

		/// <summary>Returns <c>true</c> if two entries differ.</summary>
		inline bool operator!=(const data_table_entry_def_t& other) const
		{
			return !(*this == other);
		}
	};

	/// <summary>
	/// Authored collection of typed key/value entries cooked into a binary <see cref="data_table_runtime_t"/>.
	/// </summary>
	struct SFG_API data_table_def_t
	{
		vector_t<data_table_entry_def_t> entries = {};

		/// <summary>Returns <c>true</c> if both tables contain equal entries in the same order.</summary>
		inline bool operator==(const data_table_def_t& other) const
		{
			return entries == other.entries;
		}

		/// <summary>Returns <c>true</c> if the two tables differ.</summary>
		inline bool operator!=(const data_table_def_t& other) const
		{
			return !(*this == other);
		}
	};

	SFG_DEFINE_TYPE_ID(data_table_entry_def_t);
	SFG_DEFINE_TYPE_ID(data_table_def_t);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, data_table_value_type_e value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, data_table_value_type_e& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, resource_type_e value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, resource_type_e& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const data_table_entry_def_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, data_table_entry_def_t& value);

	/// <summary>[Engine Internal] Serializes <paramref name="value"/> to JSON.</summary>
	SFG_API void to_json(nlohmann::json& j, const data_table_def_t& value);

	/// <summary>[Engine Internal] Deserializes <paramref name="value"/> from JSON.</summary>
	SFG_API void from_json(const nlohmann::json& j, data_table_def_t& value);
}
