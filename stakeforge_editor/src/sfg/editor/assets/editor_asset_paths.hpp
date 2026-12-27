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

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/data/string_view.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>

#include <cctype>
#include <filesystem>

namespace sfg::editor_asset_paths
{
	inline string_t make_relative_entry_path(const string_t& assets_path, const std::filesystem::path& entry_path)
	{
		string_t full_path = entry_path.lexically_normal().string();
		file_system_t::fix_path(full_path);

		string_t relative_path = file_system_t::get_relative(assets_path.c_str(), full_path.c_str());
		file_system_t::fix_path(relative_path);

		while (!relative_path.empty() && relative_path.back() == '/')
			relative_path.pop_back();

		if (relative_path == ".")
			relative_path.resize(0);

		return relative_path;
	}

	inline sid_t compute_parent_folder_guid(const string_t& relative_path)
	{
		const size_t slash = relative_path.rfind('/');

		if (slash == string_t::npos || slash == 0)
			return NULL_SID;

		return TO_SID(string_view_t(relative_path.data(), slash));
	}

	inline sid_t hash_lower_extension(const char* begin, size_t len)
	{
		char   buffer[64] = {};
		size_t copy_len	  = len < sizeof(buffer) - 1 ? len : sizeof(buffer) - 1;

		for (size_t i = 0; i < copy_len; ++i)
			buffer[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(begin[i])));

		return hashing_t::to_sid(static_cast<const char*>(buffer));
	}

	inline bool contains_sid(const frame_vector_t<sid_t>& values, sid_t target)
	{
		for (sid_t value : values)
		{
			if (value == target)
				return true;
		}

		return false;
	}

	inline bool is_strict_descendant_path(const string_t& path, const string_t& folder_prefix)
	{
		return path.size() > folder_prefix.size() && path.compare(0, folder_prefix.size(), folder_prefix) == 0 && path[folder_prefix.size()] == '/';
	}

	template <typename fn_t> void for_each_directory_entry(const char* scan_root, bool recursive, fn_t&& fn)
	{
		std::error_code ec = {};

		if (recursive)
		{
			std::filesystem::recursive_directory_iterator it(scan_root, std::filesystem::directory_options::skip_permission_denied, ec);

			if (ec)
			{
				SFG_ERR("failed to scan directory recursively {0}: {1}", scan_root, ec.message());
				return;
			}

			const std::filesystem::recursive_directory_iterator end = {};

			for (; !ec && it != end; it.increment(ec))
				fn(*it);
		}
		else
		{
			std::filesystem::directory_iterator it(scan_root, std::filesystem::directory_options::skip_permission_denied, ec);

			if (ec)
			{
				SFG_ERR("failed to scan directory {0}: {1}", scan_root, ec.message());
				return;
			}

			const std::filesystem::directory_iterator end = {};

			for (; !ec && it != end; it.increment(ec))
				fn(*it);
		}
	}
}
