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

#include "core/memory/memory_tracer.hpp"

#ifdef SFG_PROFILE

#include "core/memory/memory.hpp"
#include "core/io/assert.hpp"
#include "core/io/file_system.hpp"
#include "core/io/log.hpp"
#include "core/platform/process.hpp"
#include <tracy/Tracy.hpp>
#include <fstream>
#include <sstream>
#include <Windows.h>
#include <DbgHelp.h>

#include <iostream>

#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "DbgHelp.lib")

namespace sfg
{
	constexpr char VRAM_NAME[] = "VRAM";

	namespace
	{
		void print(u32 n)
		{
			const size_t bufferSize = 256;
			char*		 buffer_t	= static_cast<char*>(malloc(bufferSize));
			if (!buffer_t)
				return;
			const int written = snprintf(buffer_t, bufferSize, " %d\n", n);

			if (written > 0 && static_cast<size_t>(written) < bufferSize)
			{
				WriteConsole(GetStdHandle(STD_OUTPUT_HANDLE), buffer_t, static_cast<DWORD>(written), NULL, NULL);
			}
		}
	}

	void memory_tracer_t::on_allocation(void* ptr, size_t sz, bool is_vram)
	{
		if (ptr == nullptr)
			return;

		LOCK_GUARD(_allocation_mtx);

		SFG_ASSERT(_allocations.find(ptr) == _allocations.end());
		memory_track_t& track = _allocations[ptr];
		track.ptr			  = ptr;
		track.size			  = sz;
		track.is_vram		  = is_vram;
		capture_trace(track);

		if (track.is_vram)
		{
			_vram_usage_bytes.fetch_add(track.size, std::memory_order_relaxed);
			TracyAllocN(ptr, sz, VRAM_NAME);
		}
		else
		{
			_ram_usage_bytes.fetch_add(track.size, std::memory_order_relaxed);
			TracyAlloc(ptr, sz);
		}
	}

	void memory_tracer_t::on_free(void* ptr)
	{
		if (ptr == nullptr)
			return;

		LOCK_GUARD(_allocation_mtx);

		auto it = _allocations.find(ptr);

		if (it == _allocations.end())
		{
			// TracyFree(ptr);
			return;
		}

		const memory_track_t& track = it->second;
		if (track.is_vram)
		{
			_vram_usage_bytes.fetch_sub(track.size, std::memory_order_relaxed);
			TracyFreeN(ptr, VRAM_NAME);
		}
		else
		{
			_ram_usage_bytes.fetch_sub(track.size, std::memory_order_relaxed);
			TracyFree(ptr);
		}

		_allocations.erase(it);
	}

	void memory_tracer_t::capture_trace(memory_track_t& track)
	{
		track.stack_size = CaptureStackBackTrace(3, MEMORY_STACK_TRACE_SIZE, track.stack, nullptr);
	}

	memory_tracer_t::~memory_tracer_t()
	{
		HANDLE process = GetCurrentProcess();
		SymCleanup(process);

		check_leaks();
	}

	void memory_tracer_t::check_leaks()
	{
		std::ostringstream leak_stream;
		size_t			   total_leak = 0;

		for (auto& [ptr, alloc] : _allocations)
		{
			total_leak += alloc.size;

			HANDLE		process = GetCurrentProcess();
			static bool inited	= false;

			if (!inited)
			{
				inited = true;
				SymInitialize(process, nullptr, TRUE);
			}

			void* symbolAll = calloc(sizeof(SYMBOL_INFO) + MAX_SYM_NAME * sizeof(TCHAR), 1);

			if (symbolAll == NULL)
				return;

			SYMBOL_INFO* symbol	 = static_cast<SYMBOL_INFO*>(symbolAll);
			symbol->MaxNameLen	 = 255;
			symbol->SizeOfStruct = sizeof(SYMBOL_INFO);

			DWORD			 displacement;
			IMAGEHLP_LINE64* line = NULL;
			line				  = (IMAGEHLP_LINE64*)std::malloc(sizeof(IMAGEHLP_LINE64));

			if (line == NULL)
				return;

			line->SizeOfStruct = sizeof(IMAGEHLP_LINE64);

			bool not_valid = false;

			for (int i = 0; i < alloc.stack_size; ++i)
			{
				leak_stream << "------ Stack Trace " << i << "------\n";

				DWORD64 address = (DWORD64)(alloc.stack[i]);

				SymFromAddr(process, address, NULL, symbol);

				if (SymGetLineFromAddr64(process, address, &displacement, line))
				{
					const string_t fn = line->FileName;

					leak_stream << "Location:" << line->FileName << "\n";
					leak_stream << "Smybol:" << symbol->Name << "\n";
					leak_stream << "Line:" << line->LineNumber << "\n";
					leak_stream << "SymbolAddr:" << symbol->Address << "\n";
				}
				else
				{
					leak_stream << "Smybol:" << symbol->Name << "\n";
					leak_stream << "SymbolAddr:" << symbol->Address << "\n";
				}

				IMAGEHLP_MODULE64 moduleInfo;
				moduleInfo.SizeOfStruct = sizeof(moduleInfo);
				if (::SymGetModuleInfo64(process, symbol->ModBase, &moduleInfo))
					leak_stream << "Module:" << moduleInfo.ModuleName << "\n";
			}

			if (not_valid)
				continue;

			std::free(line);
			std::free(symbolAll);

			leak_stream << "\n";
			leak_stream << "\n";
		}

		if (total_leak != 0)
		{
			std::ostringstream head;
			head << "Total: " << total_leak << " bytes, " << (static_cast<double>(total_leak) / (double)(1024 * 1024)) << " mbs \n";
			head << leak_stream.str();

			process::message_box("Leak detected!", head.str().c_str());
			leak_stream.clear();
			head.clear();
			__debugbreak();
		}
	}
}

#endif
