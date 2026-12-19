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

#include "core/data/inplace_vector.hpp"
#include "core/data/vector.hpp"
#include "core/reflection/reflection_registry.hpp"

namespace sfg
{
	/// <summary>
	/// Factory helpers that build <see cref="reflected_field_container_ops_t"/> descriptors for fixed C arrays, <see cref="vector_t"/>, <see cref="inplace_vector_t"/>, and inline sized-array fields.
	/// </summary>
	class SFG_API reflection_container_ops_t final
	{
	public:
		reflection_container_ops_t()											 = delete;
		~reflection_container_ops_t()											 = delete;
		reflection_container_ops_t(const reflection_container_ops_t&)			 = delete;
		reflection_container_ops_t& operator=(const reflection_container_ops_t&) = delete;
		reflection_container_ops_t(reflection_container_ops_t&&)				 = delete;
		reflection_container_ops_t& operator=(reflection_container_ops_t&&)		 = delete;
		/// <summary>
		/// Builds container operations for a fixed-size C array <c>T[N]</c> (non-resizable).
		/// Pass <paramref name="sub_type_id"/> when <paramref name="value_type"/> is <see cref="reflected_value_type_e::object"/> or an enum/resource reference.
		/// </summary>
		template <typename T, size_t N> static reflected_field_container_ops_t array_ops(reflected_value_type_e value_type, sid_t sub_type_id = 0)
		{
			static_assert(N > 0 && N <= UINT32_MAX);

			return {
				.get_element_ptr_fn	 = [](void* obj, u32 index) { return reinterpret_cast<u8*>(&static_cast<T*>(obj)[index]); },
				.get_element_size_fn = [](const void* obj) -> size_t { return N; },
				.element_value_type	 = value_type,
				.element_sub_type_id = sub_type_id,
				.element_value_size	 = sizeof(T),
				.capacity			 = static_cast<u32>(N),
				.storage			 = reflected_container_storage_e::fixed_array,
			};
		}

		/// <summary>
		/// Builds container operations for a <see cref="vector_t"/> field whose newly added elements are default-initialized (<c>T{}</c>).
		/// </summary>
		template <typename T> static inline reflected_field_container_ops_t vector_ops(reflected_value_type_e value_type, sid_t sub_type_id = 0)
		{
			return {
				.add_element_ptr_fn	 = &vector_add_element_ptr<T>,
				.reset_fn			 = &vector_reset<T>,
				.remove_index_fn	 = &vector_remove_index<T>,
				.get_element_ptr_fn	 = &vector_get_element_ptr<T>,
				.get_element_size_fn = &vector_get_element_size<T>,
				.element_value_type	 = value_type,
				.element_sub_type_id = sub_type_id,
				.element_value_size	 = sizeof(T),
			};
		}

		/// <summary>
		/// Builds container operations for a <see cref="vector_t"/> field whose newly added elements are initialized to <typeparamref name="DefaultValue"/> (e.g., <c>NULL_RESOURCE_HANDLE</c>).
		/// </summary>
		template <typename T, T DefaultValue> static inline reflected_field_container_ops_t vector_ops_with_default(reflected_value_type_e value_type, sid_t sub_type_id = 0)
		{
			reflected_field_container_ops_t ops = vector_ops<T>(value_type, sub_type_id);
			ops.add_element_ptr_fn				= &vector_add_element_default_ptr<T, DefaultValue>;
			return ops;
		}

		/// <summary>
		/// Builds container operations for an <see cref="inplace_vector_t"/> field of capacity <typeparamref name="N"/> whose newly added elements are default-initialized.
		/// </summary>
		template <typename T, int N> static inline reflected_field_container_ops_t inplace_vector_ops(reflected_value_type_e value_type, sid_t sub_type_id = 0)
		{
			return {
				.add_element_ptr_fn	 = &inplace_vector_add_element_ptr<T, N>,
				.reset_fn			 = &inplace_vector_reset<T, N>,
				.remove_index_fn	 = &inplace_vector_remove_index<T, N>,
				.get_element_ptr_fn	 = &inplace_vector_get_element_ptr<T, N>,
				.get_element_size_fn = &inplace_vector_get_element_size<T, N>,
				.element_value_type	 = value_type,
				.element_sub_type_id = sub_type_id,
				.element_value_size	 = sizeof(T),
			};
		}

		/// <summary>
		/// Builds container operations for an <see cref="inplace_vector_t"/> field of capacity <typeparamref name="N"/> whose newly added elements are initialized to <typeparamref name="DefaultValue"/>.
		/// </summary>
		template <typename T, int N, T DefaultValue> static inline reflected_field_container_ops_t inplace_vector_ops_with_default(reflected_value_type_e value_type, sid_t sub_type_id = 0)
		{
			reflected_field_container_ops_t ops = inplace_vector_ops<T, N>(value_type, sub_type_id);
			ops.add_element_ptr_fn				= &inplace_vector_add_element_default_ptr<T, N, DefaultValue>;
			return ops;
		}

		/// <summary>
		/// Builds container operations for a POD-compatible inline array + count member pair (<typeparamref name="Data"/> and <typeparamref name="Size"/>) on <typeparamref name="TContainer"/>.
		/// Suitable for trivially copyable game-plugin components that cannot embed heap-backed vectors.
		/// </summary>
		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size> static inline reflected_field_container_ops_t sized_array_ops(reflected_value_type_e value_type, sid_t sub_type_id = 0)
		{
			static_assert(N > 0 && N <= UINT32_MAX && sizeof(TContainer) <= UINT32_MAX);

			const TContainer* base_ptr = reinterpret_cast<const TContainer*>(alignof(TContainer));
			const uintptr_t	  base	   = reinterpret_cast<uintptr_t>(base_ptr);

			return {
				.add_element_ptr_fn	 = &sized_array_add_element_ptr<TContainer, T, N, Data, Size>,
				.reset_fn			 = &sized_array_reset<TContainer, T, N, Data, Size>,
				.remove_index_fn	 = &sized_array_remove_index<TContainer, T, N, Data, Size>,
				.get_element_ptr_fn	 = &sized_array_get_element_ptr<TContainer, T, N, Data, Size>,
				.get_element_size_fn = &sized_array_get_element_size<TContainer, T, N, Data, Size>,
				.element_value_type	 = value_type,
				.element_sub_type_id = sub_type_id,
				.element_value_size	 = sizeof(T),
				.element_offset		 = static_cast<u32>(reinterpret_cast<uintptr_t>(&(base_ptr->*Data)[0]) - base),
				.count_offset		 = static_cast<u32>(reinterpret_cast<uintptr_t>(&(base_ptr->*Size)) - base),
				.capacity			 = static_cast<u32>(N),
				.storage			 = reflected_container_storage_e::sized_array,
			};
		}

		/// <summary>
		/// Builds container operations for an inline array + count member pair whose newly added elements are initialized to <typeparamref name="DefaultValue"/>.
		/// </summary>
		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size, T DefaultValue>
		static inline reflected_field_container_ops_t sized_array_ops_with_default(reflected_value_type_e value_type, sid_t sub_type_id = 0)
		{
			reflected_field_container_ops_t ops = sized_array_ops<TContainer, T, N, Data, Size>(value_type, sub_type_id);
			ops.add_element_ptr_fn				= &sized_array_add_element_default_ptr<TContainer, T, N, Data, Size, DefaultValue>;
			return ops;
		}

	private:
		template <typename T> static inline u8* vector_get_element_ptr(void* obj, u32 index)
		{
			vector_t<T>& values = *reinterpret_cast<vector_t<T>*>(obj);
			return reinterpret_cast<u8*>(&values[index]);
		}

		template <typename T> static inline u8* vector_add_element_ptr(void* obj)
		{
			vector_t<T>& values = *reinterpret_cast<vector_t<T>*>(obj);
			values.push_back(T{});
			return reinterpret_cast<u8*>(&values.back());
		}

		template <typename T, T DefaultValue> static inline u8* vector_add_element_default_ptr(void* obj)
		{
			vector_t<T>& values = *reinterpret_cast<vector_t<T>*>(obj);
			values.push_back(DefaultValue);
			return reinterpret_cast<u8*>(&values.back());
		}

		template <typename T> static inline size_t vector_get_element_size(const void* obj)
		{
			const vector_t<T>& values = *reinterpret_cast<const vector_t<T>*>(obj);
			return values.size();
		}

		template <typename T> static inline void vector_reset(void* obj)
		{
			vector_t<T>& values = *reinterpret_cast<vector_t<T>*>(obj);
			values.resize(0);
		}

		template <typename T> static inline void vector_remove_index(void* obj, u32 index)
		{
			vector_t<T>& values = *reinterpret_cast<vector_t<T>*>(obj);
			values.erase(values.begin() + index);
		}

		template <typename T, int N> static inline u8* inplace_vector_get_element_ptr(void* obj, u32 index)
		{
			inplace_vector_t<T, N>& values = *reinterpret_cast<inplace_vector_t<T, N>*>(obj);
			return reinterpret_cast<u8*>(&values[index]);
		}

		template <typename T, int N> static inline u8* inplace_vector_add_element_ptr(void* obj)
		{
			inplace_vector_t<T, N>& values = *reinterpret_cast<inplace_vector_t<T, N>*>(obj);
			if (values.full())
				return nullptr;

			values.push_back(T{});
			return reinterpret_cast<u8*>(&values.back());
		}

		template <typename T, int N, T DefaultValue> static inline u8* inplace_vector_add_element_default_ptr(void* obj)
		{
			inplace_vector_t<T, N>& values = *reinterpret_cast<inplace_vector_t<T, N>*>(obj);
			if (values.full())
				return nullptr;

			values.push_back(DefaultValue);
			return reinterpret_cast<u8*>(&values.back());
		}

		template <typename T, int N> static inline size_t inplace_vector_get_element_size(const void* obj)
		{
			const inplace_vector_t<T, N>& values = *reinterpret_cast<const inplace_vector_t<T, N>*>(obj);
			return values.size();
		}

		template <typename T, int N> static inline void inplace_vector_reset(void* obj)
		{
			inplace_vector_t<T, N>& values = *reinterpret_cast<inplace_vector_t<T, N>*>(obj);
			values.resize(0);
		}

		template <typename T, int N> static inline void inplace_vector_remove_index(void* obj, u32 index)
		{
			inplace_vector_t<T, N>& values = *reinterpret_cast<inplace_vector_t<T, N>*>(obj);
			values.remove_index(index);
		}

		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size> static inline u8* sized_array_get_element_ptr(void* obj, u32 index)
		{
			TContainer& values = *reinterpret_cast<TContainer*>(obj);
			return reinterpret_cast<u8*>(&(values.*Data)[index]);
		}

		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size> static inline u8* sized_array_add_element_ptr(void* obj)
		{
			TContainer& values = *reinterpret_cast<TContainer*>(obj);
			if (values.*Size == N)
				return nullptr;

			(values.*Data)[values.*Size] = T{};
			return reinterpret_cast<u8*>(&(values.*Data)[(values.*Size)++]);
		}

		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size, T DefaultValue> static inline u8* sized_array_add_element_default_ptr(void* obj)
		{
			TContainer& values = *reinterpret_cast<TContainer*>(obj);
			if (values.*Size == N)
				return nullptr;

			(values.*Data)[values.*Size] = DefaultValue;
			return reinterpret_cast<u8*>(&(values.*Data)[(values.*Size)++]);
		}

		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size> static inline size_t sized_array_get_element_size(const void* obj)
		{
			const TContainer& values = *reinterpret_cast<const TContainer*>(obj);
			return values.*Size;
		}

		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size> static inline void sized_array_reset(void* obj)
		{
			TContainer& values = *reinterpret_cast<TContainer*>(obj);
			values.*Size	   = 0;
		}

		template <typename TContainer, typename T, size_t N, T (TContainer::*Data)[N], size_t TContainer::* Size> static inline void sized_array_remove_index(void* obj, u32 index)
		{
			TContainer& values = *reinterpret_cast<TContainer*>(obj);
			for (size_t i = index + 1; i < values.*Size; ++i)
				(values.*Data)[i - 1] = (values.*Data)[i];
			--(values.*Size);
		}
	};
}
