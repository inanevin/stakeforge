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

#include "core/memory/pool_handle.hpp"
#include "core/memory/memory.hpp"
#include "core/io/assert.hpp"
#include <new>
#include <type_traits>

namespace sfg
{
	/// <summary>
	/// Fixed-capacity generational object pool returning strongly typed <see cref="pool_handle_t"/> handles.
	/// Element addresses remain stable for the lifetime of each entry. Call <see cref="init"/> before inserting; destructor automatically calls <see cref="uninit"/>.
	/// Range-based <c>for</c> iterates active objects; <see cref="begin_handle"/>/<see cref="end_handle"/> iterate active handles.
	/// </summary>
	template <typename T, typename SIZE_TYPE = u32, typename TAG = T> class gen_pool_t
	{
	public:
		using HANDLE   = pool_handle_t<SIZE_TYPE, TAG>;
		using handle_t = HANDLE;

	private:
		struct storage_t
		{
			alignas(T) unsigned char bytes[sizeof(T)];
		};

	public:
		gen_pool_t()								   = default;
		gen_pool_t(const gen_pool_t& other)			   = delete;
		gen_pool_t& operator=(const gen_pool_t& other) = delete;

		gen_pool_t(gen_pool_t&& other) noexcept
		{
			move_from(other);
		}

		gen_pool_t& operator=(gen_pool_t&& other) noexcept
		{
			if (this == &other)
				return *this;

			uninit();
			move_from(other);
			return *this;
		}

		~gen_pool_t()
		{
			uninit();
		}

		// -----------------------------------------------------------------------------
		// lifecycle
		// -----------------------------------------------------------------------------

		/// <summary>Allocates storage for up to <paramref name="capacity"/> elements (must be &gt; 0). Asserts if already initialized.</summary>
		void init(SIZE_TYPE capacity)
		{
			SFG_ASSERT(_items == nullptr);
			SFG_ASSERT(capacity > 0);

			_capacity	 = capacity;
			_items		 = static_cast<storage_t*>(::operator new(sizeof(storage_t) * capacity, std::align_val_t(alignof(storage_t))));
			_free_list	 = new SIZE_TYPE[capacity];
			_generations = new SIZE_TYPE[capacity];
			_actives	 = new u8[capacity];

			for (SIZE_TYPE i = 0; i < capacity; i++)
			{
				_generations[i] = 1;
				_free_list[i]	= 0;
				_actives[i]		= 0;
			}
		}

		/// <summary>Destroys all live elements and releases backing storage. Safe to call when uninitialized.</summary>
		void uninit()
		{
			if (_items == nullptr)
				return;

			for (SIZE_TYPE i = 0; i < _head; i++)
			{
				if (_actives[i] != 0)
					std::destroy_at(ptr(i));
			}

			::operator delete(_items, std::align_val_t(alignof(storage_t)));
			delete[] _free_list;
			delete[] _generations;
			delete[] _actives;

			_items		 = nullptr;
			_free_list	 = nullptr;
			_generations = nullptr;
			_actives	 = nullptr;
			_free_count	 = 0;
			_head		 = 0;
			_size		 = 0;
			_capacity	 = 0;
		}

		/// <summary>Default-constructs a new element in the pool and returns its handle. Asserts if the pool is full.</summary>
		inline HANDLE add()
		{
			return emplace();
		}

		/// <summary>Constructs a new element in place from <paramref name="args"/> and returns its handle. Asserts if the pool is full.</summary>
		template <typename... Args> inline HANDLE emplace(Args&&... args)
		{
			if (_free_count > 0)
			{
				const SIZE_TYPE index = _free_list[_free_count - 1];
				_free_count--;
				std::construct_at(ptr(index), std::forward<Args>(args)...);
				_actives[index] = 1;
				_size++;
				return {
					.generation = _generations[index],
					.index		= index,
				};
			}

			SFG_ASSERT(_head < _capacity);

			const SIZE_TYPE index = _head;
			std::construct_at(ptr(index), std::forward<Args>(args)...);
			_actives[index] = 1;
			_head++;
			_size++;
			return {
				.generation = _generations[index],
				.index		= index,
			};
		}

		/// <summary>Returns <c>true</c> when no free slots remain and capacity is reached.</summary>
		inline bool is_full() const
		{
			return _free_count == 0 && _head >= _capacity;
		}

		/// <summary>Destroys the element at <paramref name="handle"/>, advances its slot generation (invalidating stale handles), and recycles the slot. Asserts that <paramref name="handle"/> is valid.</summary>
		void remove(HANDLE handle)
		{
			SFG_ASSERT(is_valid(handle));
			_free_list[_free_count] = handle.index;
			_free_count++;
			increment_generation(_generations[handle.index]);
			std::destroy_at(ptr(handle.index));
			_actives[handle.index] = 0;
			_size--;
		}

		/// <summary>Returns <c>true</c> if <paramref name="handle"/> refers to a currently live element.</summary>
		inline bool is_valid(HANDLE handle) const
		{
			return handle.generation != 0 && handle.index < _head && _actives[handle.index] != 0 && _generations[handle.index] == handle.generation;
		}

		/// <summary>Destroys all live elements and bumps their generations while retaining allocated capacity.</summary>
		void reset()
		{
			for (SIZE_TYPE i = 0; i < _head; i++)
			{
				if (_actives[i] != 0)
				{
					std::destroy_at(ptr(i));
					increment_generation(_generations[i]);
				}

				_free_list[i] = 0;
				_actives[i]	  = 0;
			}

			_head		= 0;
			_free_count = 0;
			_size		= 0;
		}

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns a reference to the element at <paramref name="handle"/>. Asserts that <paramref name="handle"/> is valid.</summary>
		T& get(HANDLE handle)
		{
			SFG_ASSERT(is_valid(handle));
			return *ptr(handle.index);
		}

		/// <summary>Returns a const reference to the element at <paramref name="handle"/>. Asserts that <paramref name="handle"/> is valid.</summary>
		const T& get(HANDLE handle) const
		{
			SFG_ASSERT(is_valid(handle));
			return *ptr(handle.index);
		}

		/// <summary>Returns the current generation counter stored for raw slot <paramref name="index"/>. Asserts <paramref name="index"/> &lt; capacity.</summary>
		inline SIZE_TYPE get_generation(SIZE_TYPE index) const
		{
			SFG_ASSERT(index < _capacity);
			return _generations[index];
		};

		inline SIZE_TYPE size() const
		{
			return _size;
		}

		inline SIZE_TYPE head() const
		{
			return _head;
		}

		inline SIZE_TYPE capacity() const
		{
			return _capacity;
		}

		inline bool empty() const
		{
			return _size == 0;
		}

		// -----------------------------------------------------------------------------
		// iterator
		// -----------------------------------------------------------------------------

		template <typename TYPE> struct iterator_t
		{
			using reference		= TYPE&;
			using pointer		= TYPE*;
			using storage_ptr_t = std::conditional_t<std::is_const_v<TYPE>, const storage_t*, storage_t*>;

			iterator_t(storage_ptr_t storage, const u8* actives, SIZE_TYPE begin, SIZE_TYPE end) : _storage(storage), _actives(actives), _current(begin), _end(end)
			{
				while (_current != end && actives[_current] == 0)
					++_current;
			}

			reference operator*() const
			{
				return *std::launder(reinterpret_cast<pointer>(&_storage[_current]));
			};
			pointer operator->()
			{
				return std::launder(reinterpret_cast<pointer>(&_storage[_current]));
			}

			iterator_t& operator++()
			{
				do
				{
					_current++;
				} while (_current != _end && _actives[_current] == 0);
				return *this;
			}

			iterator_t operator++(int)
			{
				iterator_t tmp = *this;
				++(*this);
				return tmp;
			}

			friend bool operator==(const iterator_t& a, const iterator_t& b)
			{
				return a._current == b._current;
			}

			friend bool operator!=(const iterator_t& a, const iterator_t& b)
			{
				return a._current != b._current;
			}

			storage_ptr_t _storage = nullptr;
			const u8*	  _actives = nullptr;
			SIZE_TYPE	  _current = 0;
			SIZE_TYPE	  _end	   = 0;
		};

		iterator_t<const T> begin() const
		{
			return iterator_t<const T>(_items, _actives, 0, _head);
		}

		iterator_t<const T> end() const
		{
			return iterator_t<const T>(_items, _actives, _head, _head);
		}

		iterator_t<T> begin()
		{
			return iterator_t<T>(_items, _actives, 0, _head);
		}

		iterator_t<T> end()
		{
			return iterator_t<T>(_items, _actives, _head, _head);
		}

		// -----------------------------------------------------------------------------
		// handle iterators
		// -----------------------------------------------------------------------------

		struct handle_iterator_t
		{
			handle_iterator_t(const SIZE_TYPE* gens, const u8* actives, SIZE_TYPE begin, SIZE_TYPE end) : _gens(gens), _actives(actives), _current(begin), _end(end)
			{
				while (_current != end && actives[_current] == 0)
					++_current;
			}

			HANDLE operator*() const
			{
				return {
					.generation = _gens[_current],
					.index		= _current,
				};
			}

			handle_iterator_t& operator++()
			{
				do
				{
					_current++;
				} while (_current != _end && _actives[_current] == 0);
				return *this;
			}

			handle_iterator_t operator++(int)
			{
				handle_iterator_t tmp = *this;
				++(*this);
				return tmp;
			}

			friend bool operator==(const handle_iterator_t& a, const handle_iterator_t& b)
			{
				return a._current == b._current;
			}

			friend bool operator!=(const handle_iterator_t& a, const handle_iterator_t& b)
			{
				return a._current != b._current;
			}

			const u8*		 _actives = nullptr;
			const SIZE_TYPE* _gens	  = nullptr;
			SIZE_TYPE		 _current = 0;
			SIZE_TYPE		 _end	  = 0;
		};

		handle_iterator_t handles_begin() const
		{
			return handle_iterator_t(_generations, _actives, 0, _head);
		}

		handle_iterator_t handles_end() const
		{
			return handle_iterator_t(_generations, _actives, _head, _head);
		}

		handle_iterator_t begin_handle() const
		{
			return handles_begin();
		}

		handle_iterator_t end_handle() const
		{
			return handles_end();
		}

	private:
		T* ptr(SIZE_TYPE index)
		{
			return std::launder(reinterpret_cast<T*>(&_items[index]));
		}

		const T* ptr(SIZE_TYPE index) const
		{
			return std::launder(reinterpret_cast<const T*>(&_items[index]));
		}

		void increment_generation(SIZE_TYPE& generation)
		{
			generation++;
			if (generation == 0)
				generation++;
		}

		inline void move_from(gen_pool_t& other)
		{
			_items			   = other._items;
			_free_list		   = other._free_list;
			_generations	   = other._generations;
			_actives		   = other._actives;
			_free_count		   = other._free_count;
			_head			   = other._head;
			_size			   = other._size;
			_capacity		   = other._capacity;
			other._items	   = nullptr;
			other._free_list   = nullptr;
			other._generations = nullptr;
			other._actives	   = nullptr;
			other._free_count  = 0;
			other._head		   = 0;
			other._size		   = 0;
			other._capacity	   = 0;
		}

	private:
		storage_t* _items		= nullptr;
		SIZE_TYPE* _free_list	= nullptr;
		SIZE_TYPE* _generations = nullptr;
		u8*		   _actives		= nullptr;
		SIZE_TYPE  _free_count	= 0;
		SIZE_TYPE  _head		= 0;
		SIZE_TYPE  _size		= 0;
		SIZE_TYPE  _capacity	= 0;
	};

}
