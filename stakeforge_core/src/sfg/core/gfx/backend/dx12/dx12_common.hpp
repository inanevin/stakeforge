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

#include "core/data/string.hpp"
#include "core/common/size_definitions.hpp"
#include "core/io/log.hpp"
#include "core/io/assert.hpp"
#include <stdexcept>

namespace sfg
{
	/// <summary>[Engine Internal] Formats a Win32/DXGI/D3D12 <c>HRESULT</c> code into a hexadecimal string.</summary>
	inline string_t hr_to_string(HRESULT hr)
	{
		char s_str[64] = {};
		sprintf_s(s_str, "HRESULT of 0x%08X", static_cast<UINT>(hr));
		return string_t(s_str);
	}

	/// <summary>[Engine Internal] Exception type thrown by <see cref="throw_if_failed"/> on failing Direct3D 12 calls.</summary>
	class SFG_API hr_exception_t final : public std::runtime_error
	{
	public:
		/// <summary>[Engine Internal] Constructs an exception wrapping the failing <paramref name="hr"/> code.</summary>
		explicit hr_exception_t(HRESULT hr) : std::runtime_error(hr_to_string(hr).c_str()), _hr(hr)
		{
		}

		/// <summary>[Engine Internal] Returns the underlying failing <c>HRESULT</c>.</summary>
		HRESULT get_error() const
		{
			return _hr;
		}

	private:
		const HRESULT _hr;
	};

	/// <summary>[Engine Internal] Throws <see cref="hr_exception_t"/> via <c>SFG_THROW</c> if <c>FAILED(hr)</c>.</summary>
	inline void throw_if_failed(HRESULT hr)
	{
		if (FAILED(hr))
			SFG_THROW(hr_exception_t(hr));
	}

}
