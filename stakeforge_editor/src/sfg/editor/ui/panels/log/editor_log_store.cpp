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
#include "editor_log_store.hpp"
#include <sfg/core/io/log.hpp>
#include <sfg/core/memory/memory.hpp>

namespace sfg
{
#define EDITOR_LOG_LISTENER_ID 0x0E100001u

	u32 editor_log_store_t::buffer_t::append(editor_log_record_t record, const char* message)
	{
		const u32 bytes	 = record.text_size + 1;
		u64		  begin	 = text_end;
		const u32 offset = static_cast<u32>(begin % CATEGORY_TEXT_CAPACITY);

		if (offset + bytes > CATEGORY_TEXT_CAPACITY)
			begin += CATEGORY_TEXT_CAPACITY - offset;

		const u64 end	  = begin + bytes;
		u32		  evicted = 0;

		while (count != 0)
		{
			if (count < CATEGORY_RECORD_CAPACITY && end - records[head].text_begin <= CATEGORY_TEXT_CAPACITY)
				break;

			head = (head + 1) % CATEGORY_RECORD_CAPACITY;
			--count;
			++evicted;
		}

		record.text_begin								   = begin;
		records[(head + count) % CATEGORY_RECORD_CAPACITY] = record;
		char* destination								   = text + begin % CATEGORY_TEXT_CAPACITY;
		SFG_MEMCPY(destination, message, record.text_size);
		destination[record.text_size] = '\0';
		text_end					  = end;
		++count;
		return evicted;
	}

	void editor_log_store_t::buffer_t::reset()
	{
		text_end = 0;
		head	 = 0;
		count	 = 0;
	}

	void editor_log_store_t::init()
	{
		log_t::get().add_listener(EDITOR_LOG_LISTENER_ID, on_log, this);
	}

	void editor_log_store_t::uninit()
	{
		log_t::get().remove_listener(EDITOR_LOG_LISTENER_ID);
		clear();
	}

	void editor_log_store_t::on_log(log_source_e source, log_level_e level, const char* message, void* user_data)
	{
		editor_log_store_t& store  = *static_cast<editor_log_store_t*>(user_data);
		u32					length = 0;

		while (length < MAX_TEXT_LENGTH && message[length] != '\0')
			++length;

		const bool truncated = message[length] != '\0';

		if (truncated)
		{
			while (length != 0 && (static_cast<u8>(message[length]) & 0xC0) == 0x80)
				--length;
		}

		editor_log_record_t record{
			.timestamp = static_cast<i64>(std::time(nullptr)),
			.text_size = length,
			.level	   = level,
			.source	   = source,
			.truncated = truncated,
		};

		LOCK_GUARD(store._mutex);
		record.sequence = store._next_sequence++;
		store._pending_dropped_count += store._pending[store._write_buffer][get_category_index(level)].append(record, message);
		store._pending_truncated_count += truncated ? 1 : 0;
		store._has_pending = true;
	}

	u32 editor_log_store_t::get_category_index(log_level_e level)
	{
		switch (level)
		{
		case log_level_e::error:
			return 0;
		case log_level_e::warning:
			return 1;
		case log_level_e::info:
		case log_level_e::progress:
			return 2;
		case log_level_e::trace:
			return 3;
		}

		SFG_ASSERT(false);
		return 0;
	}

	void editor_log_store_t::drain()
	{
		u32 read_buffer = 0;

		{
			LOCK_GUARD(_mutex);

			if (!_has_pending)
				return;

			read_buffer = _write_buffer;
			_write_buffer ^= 1;
			_has_pending = false;
			_dropped_count += _pending_dropped_count;
			_truncated_count += _pending_truncated_count;
			_pending_dropped_count	 = 0;
			_pending_truncated_count = 0;
		}

		for (u32 category = 0; category < CATEGORY_COUNT; ++category)
		{
			buffer_t& pending = _pending[read_buffer][category];

			for (u32 i = 0; i < pending.count; ++i)
			{
				const editor_log_record_t& record = pending.records[(pending.head + i) % CATEGORY_RECORD_CAPACITY];
				_history[category].append(record, pending.text + record.text_begin % CATEGORY_TEXT_CAPACITY);
			}

			pending.reset();
		}

		u32 indices[CATEGORY_COUNT] = {};
		_record_count				= 0;

		while (true)
		{
			u64 next_sequence = UINT64_MAX;
			u32 next_category = CATEGORY_COUNT;
			u32 next_slot	  = 0;

			for (u32 category = 0; category < CATEGORY_COUNT; ++category)
			{
				const buffer_t& history = _history[category];

				if (indices[category] == history.count)
					continue;

				const u32 slot	   = (history.head + indices[category]) % CATEGORY_RECORD_CAPACITY;
				const u64 sequence = history.records[slot].sequence;

				if (sequence < next_sequence)
				{
					next_sequence = sequence;
					next_category = category;
					next_slot	  = slot;
				}
			}

			if (next_category == CATEGORY_COUNT)
				break;

			_record_slots[_record_count++] = static_cast<u16>(next_category * CATEGORY_RECORD_CAPACITY + next_slot);
			++indices[next_category];
		}

		++_revision;
	}

	void editor_log_store_t::clear()
	{
		{
			LOCK_GUARD(_mutex);

			for (buffer_t& pending : _pending[_write_buffer])
				pending.reset();

			_has_pending			 = false;
			_pending_dropped_count	 = 0;
			_pending_truncated_count = 0;
		}

		for (buffer_t& history : _history)
			history.reset();

		_record_count	 = 0;
		_dropped_count	 = 0;
		_truncated_count = 0;
		++_revision;
	}
}
