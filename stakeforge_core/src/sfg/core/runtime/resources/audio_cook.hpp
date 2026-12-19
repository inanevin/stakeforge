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

#include "core/common/type_id.hpp"

#include "core/runtime/resources/audio.hpp"

namespace sfg
{
	class ostream_t;
	struct resource_header_t;

	/// <summary>
	/// Asset cooking options controlling how a source audio file is encoded and stored.
	/// </summary>
	struct SFG_API audio_cook_config_t
	{
		audio_storage_e storage = audio_storage_e::resident;

		bool operator==(const audio_cook_config_t&) const = default;
	};

	/// <summary>
	/// Cooks source audio files (WAV/MP3) into engine binary audio resources.
	/// </summary>
	class SFG_API audio_cooker_t final
	{
	public:
		audio_cooker_t() = delete;

		/// <summary>Cooks the source audio file at <paramref name="full_path"/> using <paramref name="cfg"/>, populating <paramref name="out_header"/> and writing the binary payload to <paramref name="stream"/>.</summary>
		static bool cook_from_file(const audio_cook_config_t& cfg, const char* full_path, resource_header_t& out_header, ostream_t& stream);
	};

	SFG_DEFINE_TYPE_ID(audio_cook_config_t);

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="audio_cook_config_t"/>.</summary>
	struct audio_cook_config_reflection_t
	{
		audio_cook_config_reflection_t();
	};

}
