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

#include "editor/editor_exports.hpp"

#include "editor/assets/editor_asset_descriptions.hpp"

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/span.hpp>
#include <sfg/core/data/vector.hpp>

namespace sfg
{
	class SFG_EDITOR_API editor_asset_thumbnailer_t final
	{
	public:
		editor_asset_thumbnailer_t()											 = delete;
		~editor_asset_thumbnailer_t()											 = delete;
		editor_asset_thumbnailer_t(const editor_asset_thumbnailer_t&)			 = delete;
		editor_asset_thumbnailer_t& operator=(const editor_asset_thumbnailer_t&) = delete;

		static bool generate_texture_thumbnail(const editor_asset_cook_context_t& context, vector_t<u8>& out_rgba256);
		static bool generate_font_thumbnail(const editor_asset_cook_context_t& context, vector_t<u8>& out_rgba256);
		static bool generate_and_save_cpu_thumbnail(editor_asset_thumbnail_fn thumbnail_fn, const editor_asset_cook_context_t& context, sid_t thumbnail_guid, u64 fingerprint, const char* cache_dir);
		static bool save_thumbnail(sid_t thumbnail_guid, u64 fingerprint, span_t<u8> pixels, const char* display_name, const char* cache_dir);
	};
}
