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
#include "core/data/string.hpp"
#include "core/data/vector.hpp"

namespace std
{
	namespace filesystem
	{
		class path;
	}
}

namespace sfg
{
	/// <summary>
	/// Kind of entry returned by recursive filesystem enumeration.
	/// </summary>
	enum class file_system_entry_type_e : u8
	{
		file,
		directory,
	};

	/// <summary>
	/// Normalized forward-slash path and entry kind yielded by <see cref="file_system_t::get_entries_recursive"/>.
	/// </summary>
	struct file_system_entry_t
	{
		string_t				 path;
		file_system_entry_type_e type = file_system_entry_type_e::file;
	};

	/// <summary>
	/// Static filesystem, path manipulation, file I/O, and timestamp formatting utilities.
	/// Engine paths canonically use forward slashes (<c>'/'</c>).
	/// </summary>
	class SFG_API file_system_t
	{
	public:
		/// <summary>
		/// Deletes the file at <paramref name="path"/> via <c>std::remove</c>.
		/// Note: returns <c>false</c> on success and <c>true</c> on failure (raw <c>remove()</c> return value converted to <c>bool</c>).
		/// </summary>
		static bool delete_file(const char* path);

		/// <summary>
		/// Creates directories along a forward-slash-delimited <paramref name="path"/> segment by segment.
		/// Prefer <see cref="ensure_directory"/> for general recursive directory creation.
		/// </summary>
		/// <returns><c>true</c> if all segments exist or were created; <c>false</c> if any segment creation fails.</returns>
		static bool create_directory(const char* path);

		/// <summary>
		/// Recursively ensures <paramref name="path"/> exists on disk (no-op if it already exists).
		/// </summary>
		/// <returns><c>true</c> if the directory exists or was created; <c>false</c> on filesystem error.</returns>
		static bool ensure_directory(const char* path);

		/// <summary>
		/// Recursively removes a directory and all of its contents.
		/// </summary>
		/// <returns><c>true</c> if no filesystem exception occurred; <c>false</c> on error.</returns>
		static bool delete_directory(const char* path);

		/// <summary>Returns <c>true</c> if <paramref name="path"/> exists and refers to a directory.</summary>
		static bool is_directory(const char* path);

		/// <summary>
		/// Renames a directory or file from <paramref name="oldPath"/> to <paramref name="new_path"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if <c>std::rename</c> fails.</returns>
		static bool change_directory_name(const char* oldPath, const char* new_path);

		/// <summary>Returns <c>true</c> if a file or directory exists at <paramref name="path"/>.</summary>
		static bool exists(const char* path);

		/// <summary>
		/// Returns the size of the file at <paramref name="path"/> in bytes, or <c>0</c> if the query fails.
		/// </summary>
		static u64 get_file_size(const char* path);

		/// <summary>Returns <c>true</c> if <paramref name="path"/> is an absolute filesystem path.</summary>
		static bool is_absolute_path(const char* path);

		/// <summary>
		/// Returns the local last-write timestamp of <paramref name="path"/> formatted via <c>std::asctime</c> (includes trailing newline).
		/// Throws if <paramref name="path"/> cannot be queried.
		/// </summary>
		static string_t get_last_modified_date(const char* path);

		/// <summary>
		/// Returns the platform file creation timestamp for <paramref name="path"/> (Windows FILETIME 100ns ticks; macOS birth time in nanoseconds), or <c>0</c> on failure.
		/// </summary>
		static u64 get_creation_ticks(const std::filesystem::path& path);

		/// <summary>
		/// Returns the last-write time of <paramref name="path"/> in filesystem clock nanoseconds since epoch, or <c>0</c> if the file cannot be queried.
		/// </summary>
		static u64 get_last_modified_ticks(const char* path) noexcept;

		/// <summary>
		/// Returns the last-write time of <paramref name="path"/> in filesystem clock nanoseconds since epoch, or <c>0</c> if the file cannot be queried.
		/// </summary>
		static u64 get_last_modified_ticks(const std::filesystem::path& path) noexcept;

		/// <summary>
		/// Resolves <paramref name="path"/> to a lexically normalized absolute path with forward slashes, or an empty string on error.
		/// </summary>
		static string_t get_absolute_path(const char* path);

		/// <summary>
		/// Returns the directory prefix of <paramref name="path"/> up to and including the last <c>'/'</c>.
		/// Expects forward-slash separators and a non-empty string; returns <paramref name="path"/> unchanged if no <c>'/'</c> is found.
		/// </summary>
		static string_t get_directory_of_file(const char* path);

		/// <summary>
		/// Strips the final extension (from the last <c>'.'</c> onward) from <paramref name="filename"/> and normalizes slashes to <c>'/'</c>.
		/// </summary>
		static string_t remove_extensions_from_path(const string_t& filename);

		/// <summary>
		/// Extracts the final path component (filename plus extension) after the last <c>'/'</c> or <c>'\\'</c>.
		/// </summary>
		static string_t get_filename_and_extension_from_path(const string_t& filename);

		/// <summary>
		/// Returns the substring after the last <c>'.'</c> (without the leading dot), or an empty string if <paramref name="file"/> is empty.
		/// If <paramref name="file"/> has no <c>'.'</c>, returns <paramref name="file"/> unchanged.
		/// </summary>
		static string_t get_file_extension(const string_t& file);

		/// <summary>
		/// Extracts the base filename without directory prefix or final extension.
		/// </summary>
		static string_t get_filename_from_path(const string_t& file);

		/// <summary>
		/// Returns the final path segment of <paramref name="path"/>, ignoring a trailing slash if present.
		/// </summary>
		static string_t get_last_folder_from_path(const char* path);

		/// <summary>
		/// Reads the entire contents of a text file into a string. Returns an empty string if the file cannot be opened or is empty.
		/// </summary>
		static string_t read_file_as_string(const char* file);

		/// <summary>
		/// Returns the process's current working directory with forward slashes and a trailing <c>'/'</c>, or an empty string on error.
		/// </summary>
		static string_t get_running_directory();

		/// <summary>
		/// Returns the OS user application-data directory (Windows <c>%APPDATA%</c> with forward slashes; macOS <c>~/Library/Application Support/</c>), or an empty string on error.
		/// </summary>
		static string_t get_user_directory();

		/// <summary>
		/// Normalizes backslashes (<c>'\\'</c> and <c>"\\\\"</c>) in <paramref name="str"/> to forward slashes (<c>'/'</c>) in place.
		/// </summary>
		static void fix_path(string_t& str);

		/// <summary>
		/// Appends a trailing <c>'/'</c> to <paramref name="str"/> in place if it is non-empty and does not already end with <c>'/'</c>.
		/// </summary>
		static void fix_path_end_slash(string_t& str);

		/// <summary>
		/// Duplicates a file or directory on disk alongside the original with a unique <c>" (Copy)"</c> suffix.
		/// </summary>
		/// <returns>Path of the created duplicate, or an empty string on failure.</returns>
		static string_t duplicate(const char* path);

		/// <summary>
		/// Computes the relative path from base directory <paramref name="src"/> to <paramref name="target"/>, normalized with forward slashes.
		/// </summary>
		/// <param name="src">Base directory path.</param>
		/// <param name="target">Target file or directory path to express relative to <paramref name="src"/>.</param>
		static string_t get_relative(const char* src, const char* target);

		/// <summary>Returns the current local wall-clock time formatted as <c>HH:MM:SS</c>.</summary>
		static string_t get_system_time_str();

		/// <summary>Returns the current local time tag formatted as <c>[HH:MM:SS]</c> (or <c>[HH:MM:SSxN]</c> when <paramref name="count"/> &gt; 1).</summary>
		static string_t get_system_time_tag_str(u32 count = 1);

		/// <summary>Formats a duration in <paramref name="microseconds"/> as <c>HH:MM:SS</c> (hours modulo 24).</summary>
		static string_t get_time_str_from_microseconds(i64 microseconds);

		/// <summary>
		/// Reads a binary file into a newly allocated <c>char[]</c> buffer.
		/// Caller owns <paramref name="out_data"/> and must free it with <c>delete[]</c> when <paramref name="out_size"/> &gt; 0.
		/// Leaves <paramref name="out_data"/> untouched if the file fails to open or is empty.
		/// </summary>
		/// <param name="file_path">Path to the file to read.</param>
		/// <param name="out_data">Receives the heap-allocated buffer on non-empty read.</param>
		/// <param name="out_size">Receives the file length in bytes (untouched if opening fails).</param>
		static void read_file(const char* file_path, char*& out_data, size_t& out_size);

		/// <summary>
		/// Scans a text file line-by-line and appends every line containing <paramref name="keyword"/> as a substring to <paramref name="out_lines"/>.
		/// </summary>
		static void find_lines_with_keyword(const char* file, const char* keyword, vector_t<string_t>& out_lines);

		/// <summary>
		/// Moves <paramref name="target_file"/> into existing directory <paramref name="target_dir"/>, preserving its filename.
		/// </summary>
		static void perform_move(const char* target_file, const char* target_dir);

		/// <summary>Writes the current local wall-clock hours (0..23), minutes (0..59), and seconds (0..59) to the output parameters.</summary>
		static void get_sys_time_ints(i32& hours, i32& minutes, i32& seconds);

		/// <summary>
		/// Recursively copies <paramref name="copyDir"/> into <paramref name="target_parent_folder"/> under the same folder name, replacing any existing destination folder.
		/// </summary>
		static void copy_directory(const char* copyDir, const char* target_parent_folder);

		/// <summary>
		/// Copies regular file <paramref name="file"/> to <paramref name="target_file"/>, overwriting if the destination exists.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if the source is missing/not a regular file or copy fails.</returns>
		static bool copy_file(const char* file, const char* target_file);

		/// <summary>
		/// Atomically moves <paramref name="source_path"/> over <paramref name="target_path"/>, replacing any existing target file (write-through on Windows).
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> on OS error.</returns>
		static bool replace_file(const char* source_path, const char* target_path);

		/// <summary>
		/// Copies regular file <paramref name="file"/> into existing directory <paramref name="target_parent_folder"/>, overwriting any existing file with the same name.
		/// </summary>
		static void copy_file_to_directory(const char* file, const char* target_parent_folder);

		/// <summary>
		/// Recursively enumerates all regular files under <paramref name="directory"/>, appending normalized forward-slash paths to <paramref name="out_files"/>.
		/// </summary>
		static void get_files_recursive(const char* directory, vector_t<string_t>& out_files);

		/// <summary>
		/// Recursively enumerates all regular files and directories under <paramref name="directory"/>, appending normalized entries to <paramref name="out_entries"/>.
		/// </summary>
		static void get_entries_recursive(const char* directory, vector_t<file_system_entry_t>& out_entries);
	};
}
