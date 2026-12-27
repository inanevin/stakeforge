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

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <fcntl.h>
#include <io.h>

#include <json.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
#define SFG_MCP_SERVER_NAME		 "stakeforge"
#define SFG_MCP_SERVER_VERSION	 "0.3.0"
#define SFG_MCP_PROTOCOL_DEFAULT "2024-11-05"
#define SFG_MCP_MAX_FRAME_BYTES	 (16u * 1024u * 1024u)
#define SFG_MCP_PIPE_WAIT_MS	 2500u

	struct resource_entry_t
	{
		std::string			  uri		  = {};
		std::string			  name		  = {};
		std::string			  description = {};
		std::string			  mime_type	  = {};
		std::filesystem::path file_path	  = {};
	};

	enum class process_probe_e : uint8_t
	{
		dead,
		alive,
		access_denied,
	};

	struct editor_discovery_t
	{
		std::string		pipe		 = {};
		std::string		token		 = {};
		std::string		project_name = {};
		uint32_t		pid			 = 0;
		process_probe_e pid_state	 = process_probe_e::dead;
		bool			file_found	 = false;
		bool			valid		 = false;
	};

	std::string normalize_slashes(std::string path)
	{
		std::replace(path.begin(), path.end(), '\\', '/');
		return path;
	}

	std::string read_text_file(const std::filesystem::path& path, bool& out_ok)
	{
		out_ok = false;

		std::ifstream in(path, std::ios::in | std::ios::binary);

		if (!in.is_open())
			return {};

		std::ostringstream ss = {};
		ss << in.rdbuf();
		out_ok = true;
		return ss.str();
	}

	process_probe_e probe_process(uint32_t pid)
	{
		if (pid == 0)
			return process_probe_e::dead;

		HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));

		if (proc == nullptr)
			return GetLastError() == ERROR_ACCESS_DENIED ? process_probe_e::access_denied : process_probe_e::dead;

		DWORD	   exit_code = 0;
		const BOOL queried	 = GetExitCodeProcess(proc, &exit_code);
		CloseHandle(proc);
		return queried != FALSE && exit_code == STILL_ACTIVE ? process_probe_e::alive : process_probe_e::dead;
	}

	std::string find_project_file(const std::filesystem::path& project_dir)
	{
		std::error_code ec = {};

		if (!std::filesystem::is_directory(project_dir, ec))
			return {};

		for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(project_dir, ec))
		{
			if (entry.is_regular_file(ec) && entry.path().extension() == ".sfg_proj")
				return normalize_slashes(entry.path().string());
		}

		return {};
	}

	std::filesystem::path resolve_project_directory(int argc, char** argv)
	{
		std::string arg_project = {};

		for (int i = 1; i < argc; ++i)
		{
			const std::string arg = argv[i] != nullptr ? argv[i] : "";

			if (arg == "--project" && i + 1 < argc && argv[i + 1] != nullptr)
			{
				arg_project = argv[i + 1];
				++i;
			}
		}

		std::error_code		  ec  = {};
		std::filesystem::path dir = arg_project.empty() ? std::filesystem::current_path(ec) : std::filesystem::path(arg_project);

		if (!dir.empty() && std::filesystem::is_regular_file(dir, ec))
			dir = dir.parent_path();

		const std::filesystem::path abs_dir = std::filesystem::weakly_canonical(dir, ec);
		std::filesystem::path		base	= ec ? dir : abs_dir;

		if (arg_project.empty() && !base.empty())
		{
			std::filesystem::path cursor = base;

			while (!cursor.empty())
			{
				if (!find_project_file(cursor).empty() || std::filesystem::is_regular_file(cursor / "Intermediate" / "editor_mcp.json", ec))
					return cursor;

				const std::filesystem::path parent = cursor.parent_path();

				if (parent == cursor)
					break;

				cursor = parent;
			}
		}

		return base;
	}

	nlohmann::json parse_sdk_paths_txt(const std::filesystem::path& project_dir)
	{
		nlohmann::json				result	 = nlohmann::json::object();
		const std::filesystem::path txt_path = project_dir / "Intermediate" / "Agent" / "sdk_paths.txt";
		bool						ok		 = false;
		const std::string			contents = read_text_file(txt_path, ok);

		if (!ok)
			return result;

		std::istringstream iss(contents);
		std::string		   line = {};

		while (std::getline(iss, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();

			if (line.empty() || line[0] == '#')
				continue;

			const size_t eq = line.find('=');

			if (eq == std::string::npos)
				continue;

			std::string key = line.substr(0, eq);
			std::string val = line.substr(eq + 1);

			while (!key.empty() && (key.back() == ' ' || key.back() == '\t'))
				key.pop_back();

			size_t val_start = 0;

			while (val_start < val.size() && (val[val_start] == ' ' || val[val_start] == '\t'))
				++val_start;

			val = val.substr(val_start);

			if (!key.empty())
				result[key] = val;
		}

		return result;
	}

	editor_discovery_t read_editor_discovery(const std::filesystem::path& project_dir)
	{
		editor_discovery_t			info	  = {};
		const std::filesystem::path disc_path = project_dir / "Intermediate" / "editor_mcp.json";
		bool						ok		  = false;
		const std::string			contents  = read_text_file(disc_path, ok);

		if (!ok || contents.empty())
			return info;

		const nlohmann::json doc = nlohmann::json::parse(contents, nullptr, false);

		if (doc.is_discarded() || !doc.is_object())
			return info;

		info.pipe		  = doc.value<std::string>("pipe", "");
		info.token		  = doc.value<std::string>("token", "");
		info.project_name = doc.value<std::string>("project_name", "");
		info.pid		  = doc.value<uint32_t>("pid", 0u);
		info.file_found	  = !info.pipe.empty() && !info.token.empty();
		info.pid_state	  = info.file_found ? probe_process(info.pid) : process_probe_e::dead;
		info.valid		  = info.file_found && info.pid_state != process_probe_e::dead;
		return info;
	}

	bool read_exact_pipe(HANDLE pipe, void* dest, uint32_t total_bytes)
	{
		uint8_t* dst	   = static_cast<uint8_t*>(dest);
		uint32_t remaining = total_bytes;

		while (remaining > 0)
		{
			DWORD	   bytes_read = 0;
			const BOOL ok		  = ReadFile(pipe, dst, remaining, &bytes_read, nullptr);

			if (ok == FALSE || bytes_read == 0)
				return false;

			dst += bytes_read;
			remaining -= bytes_read;
		}

		return true;
	}

	bool write_exact_pipe(HANDLE pipe, const void* src_ptr, uint32_t total_bytes)
	{
		const uint8_t* src		 = static_cast<const uint8_t*>(src_ptr);
		uint32_t	   remaining = total_bytes;

		while (remaining > 0)
		{
			DWORD	   bytes_written = 0;
			const BOOL ok			 = WriteFile(pipe, src, remaining, &bytes_written, nullptr);

			if (ok == FALSE || bytes_written == 0)
				return false;

			src += bytes_written;
			remaining -= bytes_written;
		}

		return true;
	}

	bool call_editor_pipe(const editor_discovery_t& discovery, const std::string& method, const nlohmann::json& params, nlohmann::json& out_envelope, std::string& out_transport_error, DWORD& out_win32_error)
	{
		out_win32_error = 0;
		HANDLE pipe		= INVALID_HANDLE_VALUE;
		DWORD  last_err = 0;

		for (int attempt = 0; attempt < 3; ++attempt)
		{
			pipe = CreateFileA(discovery.pipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);

			if (pipe != INVALID_HANDLE_VALUE)
				break;

			last_err = GetLastError();

			if (last_err == ERROR_PIPE_BUSY)
				WaitNamedPipeA(discovery.pipe.c_str(), SFG_MCP_PIPE_WAIT_MS);
			else
				break;
		}

		if (pipe == INVALID_HANDLE_VALUE)
		{
			out_win32_error = last_err;

			if (last_err == ERROR_ACCESS_DENIED)
			{
				out_transport_error = "access denied (Windows error 5) connecting to Stakeforge Editor pipe (" + discovery.pipe + "). The editor appears to be running (PID " + std::to_string(discovery.pid) +
									  "), but this MCP process lacks permission to open the pipe (likely sandbox restrictions or an elevation mismatch between the MCP client and Stakeforge Editor)";
			}
			else if (last_err == ERROR_FILE_NOT_FOUND)
				out_transport_error = "Stakeforge Editor pipe not found (" + discovery.pipe + ", Windows error 2). The editor may have closed or disabled its MCP server";
			else if (last_err == ERROR_PIPE_BUSY)
				out_transport_error = "Stakeforge Editor pipe is busy (" + discovery.pipe + ", Windows error 231). The editor may be blocked on a long operation or modal dialog";
			else
				out_transport_error = "could not connect to Stakeforge Editor pipe (" + discovery.pipe + ", Windows error " + std::to_string(last_err) + ")";

			return false;
		}

		const nlohmann::json request = {
			{"token", discovery.token},
			{"method", method},
			{"params", params.is_object() ? params : nlohmann::json::object()},
		};

		const std::string payload = request.dump();

		if (payload.size() > SFG_MCP_MAX_FRAME_BYTES)
		{
			CloseHandle(pipe);
			out_transport_error = "request payload exceeds maximum MCP frame size";
			return false;
		}

		const uint32_t req_len = static_cast<uint32_t>(payload.size());
		const bool	   wrote   = write_exact_pipe(pipe, &req_len, sizeof(uint32_t)) && write_exact_pipe(pipe, payload.data(), req_len);

		if (!wrote)
		{
			out_win32_error = GetLastError();
			CloseHandle(pipe);
			out_transport_error = "failed writing request to Stakeforge Editor pipe (Windows error " + std::to_string(out_win32_error) + ")";
			return false;
		}

		uint32_t resp_len = 0;

		if (!read_exact_pipe(pipe, &resp_len, sizeof(uint32_t)) || resp_len == 0 || resp_len > SFG_MCP_MAX_FRAME_BYTES)
		{
			out_win32_error = GetLastError();
			CloseHandle(pipe);
			out_transport_error = "failed reading response header from Stakeforge Editor pipe (Windows error " + std::to_string(out_win32_error) + ")";
			return false;
		}

		std::string resp_payload(resp_len, '\0');

		if (!read_exact_pipe(pipe, resp_payload.data(), resp_len))
		{
			out_win32_error = GetLastError();
			CloseHandle(pipe);
			out_transport_error = "failed reading response body from Stakeforge Editor pipe (Windows error " + std::to_string(out_win32_error) + ")";
			return false;
		}

		CloseHandle(pipe);

		const nlohmann::json parsed = nlohmann::json::parse(resp_payload, nullptr, false);

		if (parsed.is_discarded() || !parsed.is_object())
		{
			out_transport_error = "received malformed JSON from Stakeforge Editor pipe";
			return false;
		}

		out_envelope = parsed;
		return true;
	}

	std::vector<resource_entry_t> discover_resources(const std::filesystem::path& project_dir)
	{
		std::vector<resource_entry_t> entries	= {};
		std::error_code				  ec		= {};
		const std::filesystem::path	  agent_dir = project_dir / "Intermediate" / "Agent";

		const std::filesystem::path agents_md = project_dir / "AGENTS.md";

		if (std::filesystem::is_regular_file(agents_md, ec))
		{
			entries.push_back({
				.uri		 = "stakeforge://project/agents_md",
				.name		 = "Project AGENTS.md",
				.description = "Project-level agent instructions and pointers to Stakeforge docs and MCP workflows.",
				.mime_type	 = "text/markdown",
				.file_path	 = agents_md,
			});
		}

		const std::filesystem::path overview_md = agent_dir / "STAKEFORGE_AGENT.md";

		if (std::filesystem::is_regular_file(overview_md, ec))
		{
			entries.push_back({
				.uri		 = "stakeforge://agent/overview",
				.name		 = "Stakeforge Agent Overview",
				.description = "Engine-synced overview of Stakeforge architecture, project layout, C++ plugins, asset formats, and MCP workflows.",
				.mime_type	 = "text/markdown",
				.file_path	 = overview_md,
			});
		}

		const std::filesystem::path sdk_paths = agent_dir / "sdk_paths.txt";

		if (std::filesystem::is_regular_file(sdk_paths, ec))
		{
			entries.push_back({
				.uri		 = "stakeforge://agent/sdk_paths",
				.name		 = "Stakeforge SDK Paths",
				.description = "Absolute local paths for the installed Stakeforge SDK, engine headers, CMake, plugin build directory, and MCP binary.",
				.mime_type	 = "text/plain",
				.file_path	 = sdk_paths,
			});
		}

		const std::filesystem::path guides_dir = agent_dir / "guides";

		if (std::filesystem::is_directory(guides_dir, ec))
		{
			std::vector<std::filesystem::path> guide_files = {};

			for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(guides_dir, ec))
			{
				if (entry.is_regular_file(ec) && entry.path().extension() == ".md")
					guide_files.push_back(entry.path());
			}

			std::sort(guide_files.begin(), guide_files.end());

			for (const std::filesystem::path& file : guide_files)
			{
				const std::string stem = file.stem().string();
				entries.push_back({
					.uri		 = "stakeforge://agent/guides/" + stem,
					.name		 = "Guide: " + stem,
					.description = "Stakeforge agent guide (" + stem + ".md).",
					.mime_type	 = "text/markdown",
					.file_path	 = file,
				});
			}
		}

		return entries;
	}

	nlohmann::json build_tools_list()
	{
		nlohmann::json tools = nlohmann::json::array();

		tools.push_back({
			{"name", "project_info"},
			{"description", "Returns Stakeforge project paths, SDK paths, active main world, play session status, and C++ game plugin state. Works offline when the editor is closed (returning local paths and editor_running=false)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties", nlohmann::json::object()},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "reflection_list_types"},
			{"description", "Lists reflected engine and game-plugin types (ECS components, resources, enums, structs) registered in the running Stakeforge Editor."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"owner", {{"type", "string"}, {"enum", {"all", "engine", "game_plugin"}}, {"description", "Filter by owner (default: all)."}}},
					  {"filter", {{"type", "string"}, {"description", "Case-insensitive substring match against type name, display_name, or category."}}},
					  {"components_only", {{"type", "boolean"}, {"description", "Only return ECS component types."}}},
					  {"resources_only", {{"type", "boolean"}, {"description", "Only return resource types."}}},
					  {"enums_only", {{"type", "boolean"}, {"description", "Only return reflected enum types."}}},
					  {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", 2000}, {"description", "Maximum number of results to return (default: 200)."}}},
					  {"offset", {{"type", "integer"}, {"minimum", 0}, {"description", "Pagination offset (default: 0)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "reflection_get_type"},
			{"description", "Returns the complete reflected schema (fields, value types, sub-types, sizes, offsets, flags, clamp ranges, container ops, enum values) for a registered engine or game-plugin type."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"name", {{"type", "string"}, {"description", "Exact reflected C++ type name (e.g. transform_component_t or game_player_component_t)."}}},
					  {"type_id", {{"type", "integer"}, {"description", "Numeric sid_t type ID returned by reflection_list_types."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "logs_read"},
			{"description", "Reads recent engine, editor, and game log records from the running Stakeforge Editor with cursor pagination and filtering."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"since_sequence", {{"type", "integer"}, {"minimum", 0}, {"description", "Only return records with sequence strictly greater than this value."}}},
					  {"level", {{"type", "string"}, {"enum", {"all", "info", "warning", "error", "trace", "progress"}}, {"description", "Filter by severity level (default: all)."}}},
					  {"source", {{"type", "string"}, {"enum", {"all", "engine", "game"}}, {"description", "Filter by log source (default: all)."}}},
					  {"contains", {{"type", "string"}, {"description", "Case-insensitive substring filter on the log message."}}},
					  {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", 768}, {"description", "Maximum number of most-recent matching records to return (default: 100)."}}},
					  {"clear", {{"type", "boolean"}, {"description", "If true, clears the editor log buffer after reading."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "plugin_compile"},
			{"description", "Compiles the project's C++ game plugin in the running Stakeforge Editor, automatically hot-reloads on success, and returns exit code, diagnostics, and build.log."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"timeout_ms", {{"type", "integer"}, {"minimum", 5000}, {"maximum", 600000}, {"description", "Maximum time to wait for build completion in milliseconds (default: 120000)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "plugin_reload"},
			{"description", "Stages and hot-reloads the compiled C++ game plugin DLL in the running Stakeforge Editor without recompiling."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"timeout_ms", {{"type", "integer"}, {"minimum", 5000}, {"maximum", 300000}, {"description", "Maximum time to wait for reload completion in milliseconds (default: 60000)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "play_control"},
			{"description", "Controls the running Stakeforge Editor's play-in-editor session (status, start, stop, pause, resume, deterministic step, or toggle edit_mode)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"action", {{"type", "string"}, {"enum", {"status", "start", "stop", "pause", "resume", "step", "set_edit_mode"}}, {"description", "Play session action to execute."}}},
					  {"edit_mode", {{"type", "boolean"}, {"description", "When action is start or set_edit_mode, selects editor-controlled camera/editing (true) vs game-controlled input (false)."}}},
					  {"steps", {{"type", "integer"}, {"minimum", 1}, {"maximum", 120}, {"description", "Number of simulation ticks to advance when action is step (default: 1)."}}},
					  {"dt_seconds", {{"type", "number"}, {"minimum", 0.0001}, {"maximum", 0.25}, {"description", "Delta time per step in seconds when action is step (defaults to 1 / world_tick_rate)."}}},
				  }},
				 {"required", {"action"}},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "particle_control"},
			{"description",
			 "Controls live particle emitters on an entity and its descendants without changing authored settings or stepping the world. Reports per-emitter state, time, seed, live count and world-space bounds. Seek replays at the current transform and "
			 "leaves the effect paused."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"action", {{"type", "string"}, {"enum", {"status", "restart", "pause", "resume", "seek", "stop"}}}},
					  {"guid", {{"type", "integer"}, {"description", "Root entity GUID."}}},
					  {"name", {{"type", "string"}, {"description", "Exact root name when GUID is omitted."}}},
					  {"include_children", {{"type", "boolean"}, {"default", true}, {"description", "Apply to the entire subtree. Disabled emitters are reported and skipped."}}},
					  {"time_seconds", {{"type", "number"}, {"minimum", 0}, {"maximum", 60}, {"description", "Required for seek. Rounded to the nearest fixed simulation step."}}},
					  {"clear_particles", {{"type", "boolean"}, {"default", true}, {"description", "Stop clears live particles by default. Set false to let them expire."}}},
				  }},
				 {"required", {"action"}},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "viewport_capture"},
			{"description", "Captures the running Stakeforge Editor's main world viewport into a PNG file and returns its file path and pixel dimensions."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"output_path", {{"type", "string"}, {"description", "Optional output PNG path. Relative paths resolve under Intermediate/Agent/captures/. Omit for an auto-timestamped PNG."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "world_load"},
			{"description", "Loads a world asset into the running Stakeforge Editor's main viewport by guid or relative path."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "World asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "World asset relative path under assets/."}}},
					  {"save_current", {{"type", "boolean"}, {"description", "If true, saves the currently open world before switching when it has unsaved changes."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "world_save"},
			{"description", "Saves the currently open main world asset to disk."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties", nlohmann::json::object()},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "entity_list"},
			{"description", "Lists entities in the running editor's main world (GUID, name, enabled, parent, transform, and attached component type names)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"name_contains", {{"type", "string"}, {"description", "Case-insensitive substring match against entity name."}}},
					  {"component_type", {{"type", "string"}, {"description", "Filter to entities carrying this reflected component type name."}}},
					  {"parent_guid", {{"type", "integer"}, {"description", "Filter to direct children of this parent GUID (0 for root entities)."}}},
					  {"include_disabled", {{"type", "boolean"}, {"description", "Include disabled entities (default: true)."}}},
					  {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", 2000}, {"description", "Maximum entities to return (default: 200)."}}},
					  {"offset", {{"type", "integer"}, {"minimum", 0}, {"description", "Pagination offset (default: 0)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "entity_get"},
			{"description", "Returns full details for an entity (GUID, name, parent, children, local/world transforms, and full reflected JSON for every attached component)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Entity GUID."}}},
					  {"name", {{"type", "string"}, {"description", "Exact entity name (used when guid is omitted)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "entity_create"},
			{"description", "Creates a new entity in the main world (undo-safe), with optional preset, parent, transform, enabled flag, and initial components."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"name", {{"type", "string"}, {"description", "Entity display name."}}},
					  {"preset", {{"type", "string"}, {"enum", {"empty", "camera", "directional_light", "point_light", "spot_light", "area_light", "ground", "character", "decal"}}, {"description", "Built-in entity preset (default: empty)."}}},
					  {"parent_guid", {{"type", "integer"}, {"description", "Optional parent entity GUID."}}},
					  {"space", {{"type", "string"}, {"enum", {"local", "world"}}, {"description", "Transform coordinate space (default: local)."}}},
					  {"position", {{"description", "Position as [x, y, z] or {x, y, z}."}}},
					  {"rotation_euler_degrees", {{"description", "Euler rotation [pitch_x, yaw_y, roll_z] in degrees."}}},
					  {"rotation_quat", {{"description", "Unit quaternion [x, y, z, w] or {x, y, z, w}."}}},
					  {"scale", {{"description", "Scale as [x, y, z] or {x, y, z}."}}},
					  {"enabled", {{"type", "boolean"}, {"description", "Initial enabled state (default: true)."}}},
					  {"components",
					   {{"type", "array"},
						{"description", "Optional initial components to attach and configure."},
						{"items",
						 {
							 {"type", "object"},
							 {"properties",
							  {
								  {"type", {{"type", "string"}, {"description", "Reflected component type name."}}},
								  {"type_id", {{"type", "integer"}, {"description", "Reflected component type_id."}}},
								  {"fields", {{"type", "object"}, {"description", "JSON field overrides merged onto the component."}}},
							  }},
						 }}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "entity_delete"},
			{"description", "Deletes one or more entities (and their children) from the main world (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Single entity GUID to delete."}}},
					  {"guids", {{"type", "array"}, {"items", {{"type", "integer"}}}, {"description", "Array of entity GUIDs to delete."}}},
					  {"name", {{"type", "string"}, {"description", "Exact entity name to delete (if guid/guids omitted)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "entity_duplicate"},
			{"description", "Duplicates an entity (and its hierarchy) in the main world (undo-safe) and returns the new entity details."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Entity GUID to duplicate."}}},
					  {"name", {{"type", "string"}, {"description", "Exact entity name (if guid omitted)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "entity_reparent"},
			{"description", "Reparents an entity under another parent entity (or root when parent_guid is 0) (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Entity GUID to reparent."}}},
					  {"name", {{"type", "string"}, {"description", "Exact entity name (if guid omitted)."}}},
					  {"parent_guid", {{"type", "integer"}, {"description", "New parent entity GUID (0 to detach to root)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "entity_set_transform"},
			{"description", "Updates an entity's transform (position, rotation, scale), display name (new_name), and/or enabled state (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Entity GUID."}}},
					  {"name", {{"type", "string"}, {"description", "Exact entity name lookup (if guid omitted)."}}},
					  {"new_name", {{"type", "string"}, {"description", "Optional new display name for the entity."}}},
					  {"space", {{"type", "string"}, {"enum", {"local", "world"}}, {"description", "Transform space (default: local)."}}},
					  {"position", {{"description", "Position as [x, y, z] or {x, y, z}."}}},
					  {"rotation_euler_degrees", {{"description", "Euler rotation [pitch_x, yaw_y, roll_z] in degrees."}}},
					  {"rotation_quat", {{"description", "Unit quaternion [x, y, z, w] or {x, y, z, w}."}}},
					  {"scale", {{"description", "Scale as [x, y, z] or {x, y, z}."}}},
					  {"enabled", {{"type", "boolean"}, {"description", "Enable or disable the entity."}}},
					  {"recurse_children", {{"type", "boolean"}, {"description", "When setting enabled, also apply to descendants (default: true)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "component_add"},
			{"description", "Adds any engine or game-plugin reflected ECS component to an entity (undo-safe), with optional initial JSON field overrides."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Target entity GUID."}}},
					  {"entity_guid", {{"type", "integer"}, {"description", "Alias for guid."}}},
					  {"name", {{"type", "string"}, {"description", "Target entity name (if guid omitted)."}}},
					  {"type", {{"type", "string"}, {"description", "Reflected component type name (e.g. component_mesh_renderer_t)."}}},
					  {"type_id", {{"type", "integer"}, {"description", "Reflected component sid_t type_id."}}},
					  {"fields", {{"type", "object"}, {"description", "Optional JSON fields merged onto the newly added component."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "component_remove"},
			{"description", "Removes an ECS component from an entity (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Target entity GUID."}}},
					  {"entity_guid", {{"type", "integer"}, {"description", "Alias for guid."}}},
					  {"name", {{"type", "string"}, {"description", "Target entity name (if guid omitted)."}}},
					  {"type", {{"type", "string"}, {"description", "Reflected component type name."}}},
					  {"type_id", {{"type", "integer"}, {"description", "Reflected component sid_t type_id."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "component_get"},
			{"description", "Reads the current reflected JSON field values of an ECS component attached to an entity."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Target entity GUID."}}},
					  {"entity_guid", {{"type", "integer"}, {"description", "Alias for guid."}}},
					  {"name", {{"type", "string"}, {"description", "Target entity name (if guid omitted)."}}},
					  {"type", {{"type", "string"}, {"description", "Reflected component type name."}}},
					  {"type_id", {{"type", "integer"}, {"description", "Reflected component sid_t type_id."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "component_set"},
			{"description", "Deep-merges JSON field overrides onto an existing ECS component on an entity (validated on a scratch copy and committed undo-safely)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Target entity GUID."}}},
					  {"entity_guid", {{"type", "integer"}, {"description", "Alias for guid."}}},
					  {"name", {{"type", "string"}, {"description", "Target entity name (if guid omitted)."}}},
					  {"type", {{"type", "string"}, {"description", "Reflected component type name."}}},
					  {"type_id", {{"type", "integer"}, {"description", "Reflected component sid_t type_id."}}},
					  {"fields", {{"type", "object"}, {"description", "Partial or full JSON object of component fields to update."}}},
				  }},
				 {"required", {"fields"}},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "prefab_spawn"},
			{"description", "Spawns a prefab asset into the main world (undo-safe) at an optional position, rotation, scale, and parent."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"asset_guid", {{"type", "integer"}, {"description", "Prefab asset GUID."}}},
					  {"asset_path", {{"type", "string"}, {"description", "Prefab asset relative path under assets/."}}},
					  {"parent_guid", {{"type", "integer"}, {"description", "Optional parent entity GUID."}}},
					  {"name", {{"type", "string"}, {"description", "Optional name override for the spawned root entity."}}},
					  {"position", {{"description", "World position [x, y, z] or {x, y, z}."}}},
					  {"rotation_euler_degrees", {{"description", "Euler rotation [pitch_x, yaw_y, roll_z] in degrees."}}},
					  {"rotation_quat", {{"description", "Unit quaternion [x, y, z, w] or {x, y, z, w}."}}},
					  {"scale", {{"description", "Scale [x, y, z] or {x, y, z}."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "prefab_create"},
			{"description", "Saves an existing entity hierarchy in the main world as a new prefab asset."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"entity_guid", {{"type", "integer"}, {"description", "Root entity GUID to turn into a prefab."}}},
					  {"guid", {{"type", "integer"}, {"description", "Alias for entity_guid."}}},
					  {"folder_path", {{"type", "string"}, {"description", "Target folder relative to assets/ (auto-created if missing)."}}},
					  {"folder_guid", {{"type", "integer"}, {"description", "Target folder GUID."}}},
					  {"name", {{"type", "string"}, {"description", "Prefab asset name (defaults to entity name)."}}},
					  {"allow_overwrite", {{"type", "boolean"}, {"description", "Overwrite existing prefab of the same name (default: false)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_list"},
			{"description", "Lists project (and optionally built-in engine) assets and folders registered in the running editor."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"type",
					   {{"type", "string"},
						{"description", "Filter by asset type (e.g. mesh, material, texture, skeleton, animation, ragdoll, world, prefab, sequence, shader, audio, font, physical_material, data_table, widget, curve, animation_library, cubemap)."}}},
					  {"filter", {{"type", "string"}, {"description", "Case-insensitive substring filter on relative path."}}},
					  {"include_engine", {{"type", "boolean"}, {"description", "Include read-only engine assets (default: false)."}}},
					  {"include_folders", {{"type", "boolean"}, {"description", "Also include folder list in response (default: false)."}}},
					  {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", 2000}, {"description", "Maximum assets to return (default: 200)."}}},
					  {"offset", {{"type", "integer"}, {"minimum", 0}, {"description", "Pagination offset (default: 0)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_get"},
			{"description", "Returns full metadata, parsed embedded_source JSON, cook_options JSON, and source path for an asset. For skeleton assets, also returns the joint index/name table."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Asset relative path under assets/."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_create"},
			{"description", "Creates a folder or any creatable Stakeforge asset (material, shader, world, physical_material, texture_sampler, curve, animation_library, ragdoll, sequence, data_table, widget) with optional variant and initial JSON overrides."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"type", {{"type", "string"}, {"description", "Asset type (folder, material, shader, world, physical_material, texture_sampler, curve, animation_library, ragdoll, sequence, data_table, widget)."}}},
					  {"name", {{"type", "string"}, {"description", "Asset or folder name."}}},
					  {"variant",
					   {{"type", "string"},
						{"description",
						 "Template variant (material: opaque/opaque_unlit/transparent/transparent_unlit/skybox/sprite_lit/sprite_unlit/decal/line/particle/particle_lit; shader: "
						 "lit/unlit/ui/ui_text/ui_texture/skybox/sprite_lit/sprite_unlit/decal/line/particle/particle_lit/custom)."}}},
					  {"folder_path", {{"type", "string"}, {"description", "Target folder relative to assets/ (auto-created if missing)."}}},
					  {"folder_guid", {{"type", "integer"}, {"description", "Target folder GUID."}}},
					  {"embedded_source", {{"description", "Optional JSON object (or raw string) applied to embedded_source immediately after creation."}}},
					  {"cook_options", {{"description", "Optional JSON object (or raw string) applied to cook_options immediately after creation."}}},
					  {"merge", {{"type", "boolean"}, {"description", "Deep-merge embedded_source/cook_options with template defaults (default: true)."}}},
				  }},
				 {"required", {"type", "name"}},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_update"},
			{"description", "Updates embedded_source and/or cook_options on a project asset (materials, ragdolls, physics materials, sequences, data tables, curves, animation libraries, widgets, etc.) and triggers re-cook/reload."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Asset relative path under assets/."}}},
					  {"embedded_source", {{"description", "JSON object or raw string to merge or replace into embedded_source."}}},
					  {"cook_options", {{"description", "JSON object or raw string to merge or replace into cook_options."}}},
					  {"merge", {{"type", "boolean"}, {"description", "Deep-merge JSON objects into existing content (true, default) or replace completely (false)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_import"},
			{"description", "Imports one or more external files from disk (.glb/.gltf models, .png/.jpg/.tga textures, .hdr cubemaps, .wav/.mp3/.ogg audio, .ttf/.otf fonts, etc.) through the editor importer and returns the newly created assets."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"path", {{"type", "string"}, {"description", "Single absolute file path on disk to import."}}},
					  {"paths", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "Array of absolute file paths on disk to import."}}},
					  {"folder_path", {{"type", "string"}, {"description", "Destination folder relative to assets/ (auto-created if missing)."}}},
					  {"folder_guid", {{"type", "integer"}, {"description", "Destination folder GUID."}}},
					  {"options", {{"type", "object"}, {"description", "Optional importer options JSON."}}},
					  {"timeout_ms", {{"type", "integer"}, {"minimum", 5000}, {"maximum", 600000}, {"description", "Timeout in milliseconds (default: 120000)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_move"},
			{"description", "Moves one or more project assets to another folder under assets/ while preserving GUID references."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Single asset GUID to move."}}},
					  {"guids", {{"type", "array"}, {"items", {{"type", "integer"}}}, {"description", "Array of asset GUIDs to move."}}},
					  {"path", {{"type", "string"}, {"description", "Asset relative path (if guid/guids omitted)."}}},
					  {"folder_path", {{"type", "string"}, {"description", "Target folder path relative to assets/ (empty for root)."}}},
					  {"folder_guid", {{"type", "integer"}, {"description", "Target folder GUID."}}},
					  {"create_folder", {{"type", "boolean"}, {"description", "Create target folder_path if missing (default: true)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_rename"},
			{"description", "Renames a project asset while preserving its GUID and references."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Asset relative path (if guid omitted)."}}},
					  {"new_name", {{"type", "string"}, {"description", "New asset name (without extension)."}}},
				  }},
				 {"required", {"new_name"}},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_delete"},
			{"description", "Deletes one or more project assets from the editor and disk."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Single asset GUID to delete."}}},
					  {"guids", {{"type", "array"}, {"items", {{"type", "integer"}}}, {"description", "Array of asset GUIDs to delete."}}},
					  {"path", {{"type", "string"}, {"description", "Asset relative path (if guid/guids omitted)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "asset_recook"},
			{"description", "Enqueues a re-cook of an asset through the editor asset cooker."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Asset relative path under assets/."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "ragdoll_create"},
			{"description", "Auto-generates a ragdoll asset from a skeleton asset (capsules, masses, and swing-twist limits), optionally applies ragdoll_def_t overrides, and returns the created ragdoll JSON alongside the skeleton joint index/name table."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"skeleton_guid", {{"type", "integer"}, {"description", "Source skeleton asset GUID."}}},
					  {"skeleton_path", {{"type", "string"}, {"description", "Source skeleton asset relative path under assets/."}}},
					  {"overrides", {{"type", "object"}, {"description", "Optional ragdoll_def_t JSON overrides to apply immediately."}}},
					  {"merge", {{"type", "boolean"}, {"description", "Deep-merge overrides onto generated ragdoll_def_t (default: true)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "sequencer_get"},
			{"description",
			 "Returns the editor sequencer panel state (open/active, cursor_time, playing, loop, snap, auto_key, preview_camera, inspector_visible), all sequence player entities and slot bindings in the main world, human-readable resolved tracks, and the "
			 "full sequence_def_t JSON."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Optional sequence asset GUID (defaults to the active sequence in the sequencer panel)."}}},
					  {"path", {{"type", "string"}, {"description", "Optional sequence asset relative path under assets/."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "sequencer_control"},
			{"description",
			 "Controls the live editor sequencer panel and viewport preview: open/close panel, switch active sequence player, scrub cursor_time, toggle preview_camera (lock viewport to sequence camera cuts/blends), play/pause, loop, snap, auto_key, "
			 "inspector_visible, or restore_base_state."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"open_panel", {{"type", "boolean"}, {"description", "Open or close the editor sequencer panel."}}},
					  {"player_entity_guid", {{"type", "integer"}, {"description", "Select the active sequence player entity by GUID."}}},
					  {"player_entity_name", {{"type", "string"}, {"description", "Select the active sequence player entity by exact name."}}},
					  {"sequence_guid", {{"type", "integer"}, {"description", "Select the first sequence player referencing this sequence asset GUID."}}},
					  {"sequence_path", {{"type", "string"}, {"description", "Select the first sequence player referencing this sequence asset relative path."}}},
					  {"cursor_time", {{"type", "number"}, {"description", "Scrub sequencer preview cursor to this timestamp in seconds and evaluate the scene immediately."}}},
					  {"playing", {{"type", "boolean"}, {"description", "Start or pause live sequencer preview playback."}}},
					  {"loop", {{"type", "boolean"}, {"description", "Toggle sequencer preview looping."}}},
					  {"snap", {{"type", "boolean"}, {"description", "Toggle FPS snapping."}}},
					  {"auto_key", {{"type", "boolean"}, {"description", "Toggle Auto-Key (REC) mode."}}},
					  {"preview_camera", {{"type", "boolean"}, {"description", "Lock/unlock viewport rendering to the sequence's active camera cut / camera blend."}}},
					  {"inspector_visible", {{"type", "boolean"}, {"description", "Show or hide the sequencer right-hand inspector pane."}}},
					  {"restore_base_state", {{"type", "boolean"}, {"description", "Restore pre-preview entity state snapshot."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "sequencer_edit"},
			{"description",
			 "Edits a sequence asset's raw sequence_def_t JSON (slots, tracks, keyframes, camera_cuts, events, duration, fps) via an undo-safe command with automatic slot_id/event_id hashing and timestamp sorting, and optionally opens or closes the sequencer "
			 "panel."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Sequence asset GUID (defaults to active sequence if omitted)."}}},
					  {"path", {{"type", "string"}, {"description", "Sequence asset relative path under assets/."}}},
					  {"sequence_def", {{"type", "object"}, {"description", "Full or partial sequence_def_t JSON to validate and apply."}}},
					  {"merge", {{"type", "boolean"}, {"description", "Deep-merge sequence_def into existing sequence (true, default) or replace (false)."}}},
					  {"open_panel", {{"type", "boolean"}, {"description", "Optional flag to open or close the editor sequencer panel."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "sequencer_bind_slot"},
			{"description", "Adds, renames, binds, unbinds, or removes an actor slot in a sequence asset (auto-hashing slot_id) and syncs the matching component_sequence_player_t binding on the player entity (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Sequence asset GUID (defaults to active sequence)."}}},
					  {"path", {{"type", "string"}, {"description", "Sequence asset relative path under assets/."}}},
					  {"action", {{"type", "string"}, {"enum", {"upsert", "remove"}}, {"description", "Operation to perform (default: upsert)."}}},
					  {"slot_index", {{"type", "integer"}, {"description", "Existing slot index."}}},
					  {"slot_name", {{"type", "string"}, {"description", "Slot display name (looked up or created on upsert)."}}},
					  {"new_name", {{"type", "string"}, {"description", "Optional new display name when updating an existing slot."}}},
					  {"bind_to_self", {{"type", "boolean"}, {"description", "Bind this slot implicitly to the sequence player entity itself."}}},
					  {"player_entity_guid", {{"type", "integer"}, {"description", "Player entity GUID whose component_sequence_player_t stores the binding (defaults to active or first matching player)."}}},
					  {"player_entity_name", {{"type", "string"}, {"description", "Player entity exact name (alternative to player_entity_guid)."}}},
					  {"target_entity_guid", {{"type", "integer"}, {"description", "Target world entity GUID to bind to this slot (0 clears the binding)."}}},
					  {"target_entity_name", {{"type", "string"}, {"description", "Target world entity exact name (empty string clears the binding)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "sequencer_track"},
			{"description",
			 "Creates, updates, or removes a sequence track and its keyframes using human-readable fields across all 9 track kinds (transform_pos/rot/scale, entity_enabled, animation_clip, audio_trigger, particle_trigger, look_at, and reflected_property "
			 "resolved by component + field_path names) (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Sequence asset GUID (defaults to active sequence)."}}},
					  {"path", {{"type", "string"}, {"description", "Sequence asset relative path under assets/."}}},
					  {"action", {{"type", "string"}, {"enum", {"upsert_track", "remove_track", "upsert_keys", "remove_keys", "clear_keys"}}, {"description", "Operation to perform (default: upsert_track)."}}},
					  {"track_index", {{"type", "integer"}, {"description", "Existing track index (alternative to slot + kind lookup)."}}},
					  {"slot_index", {{"type", "integer"}, {"description", "Owner actor slot index."}}},
					  {"slot_name", {{"type", "string"}, {"description", "Owner actor slot name."}}},
					  {"kind", {{"type", "string"}, {"enum", {"transform_pos", "transform_rot", "transform_scale", "entity_enabled", "audio_trigger", "particle_trigger", "look_at", "animation_clip", "reflected_property"}}, {"description", "Track kind."}}},
					  {"component", {{"type", "string"}, {"description", "For reflected_property: reflected component name or display name (e.g. 'component_light_t' or 'Light')."}}},
					  {"component_type_id", {{"type", "integer"}, {"description", "For reflected_property: numeric component type_id (alternative to component name)."}}},
					  {"field_path", {{"type", "string"}, {"description", "For reflected_property: dot-separated reflected field path (e.g. 'intensity' or 'shadows.bias')."}}},
					  {"muted", {{"type", "boolean"}, {"description", "Mute or unmute the track."}}},
					  {"use_spline", {{"type", "boolean"}, {"description", "Enable/disable centripetal Catmull-Rom spline interpolation (for transform_pos tracks)."}}},
					  {"replace_keys", {{"type", "boolean"}, {"description", "When true, replaces all existing keys on the track instead of upserting by timestamp."}}},
					  {"keys",
					   {{"type", "array"},
						{"items", {{"type", "object"}}},
						{"description",
						 "Keyframes to upsert: {time, ease?, value?, euler_deg? (for rot/quat), animation_guid/path + duration/speed/blend_in/blend_out/start_trim/loop/in_place (for animation_clip), audio_guid/path + duration/volume/pitch (for "
						 "audio_trigger), "
						 "particle_action (play|stop|burst) + burst_count/immediate (for particle_trigger), target_slot_index/name/release + offset/weight (for look_at), resource_guid/path (for resource_handle)}."}}},
					  {"key_indices", {{"type", "array"}, {"items", {{"type", "integer"}}}, {"description", "For remove_keys: key indices to delete."}}},
					  {"times", {{"type", "array"}, {"items", {{"type", "number"}}}, {"description", "For remove_keys: timestamps (matched within 5ms) to delete."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "sequencer_markers"},
			{"description",
			 "Adds, updates, replaces, removes, or clears sequence-level Camera Cuts (with smooth blend_duration, blend_ease, and gameplay-camera release) or Custom Events (with none/boolean/f32/u32/string parameters and auto-hashed event_id) (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Sequence asset GUID (defaults to active sequence)."}}},
					  {"path", {{"type", "string"}, {"description", "Sequence asset relative path under assets/."}}},
					  {"target", {{"type", "string"}, {"enum", {"camera_cuts", "events"}}, {"description", "Sequence-level marker lane to edit."}}},
					  {"action", {{"type", "string"}, {"enum", {"upsert", "replace", "remove", "clear"}}, {"description", "Operation to perform (default: upsert)."}}},
					  {"items",
					   {{"type", "array"},
						{"items", {{"type", "object"}}},
						{"description", "For camera_cuts: {time, slot_index?|slot_name?|release?, blend_duration?, blend_ease?}. For events: {time, name, param_type? (none|boolean|f32|u32|string), param_bool?, param_f32?, param_u32?, param_string?}."}}},
					  {"indices", {{"type", "array"}, {"items", {{"type", "integer"}}}, {"description", "For remove: marker indices to delete."}}},
					  {"times", {{"type", "array"}, {"items", {{"type", "number"}}}, {"description", "For remove: marker timestamps (matched within 5ms) to delete."}}},
					  {"names", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "For events remove: event names to delete."}}},
				  }},
				 {"required", {"target"}},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "project_settings_get"},
			{"description", "Reads the project's project_settings_t (entity tags, physics collision layers and symmetric collision matrix, tick rates, shadow budgets, and rendering/GI settings)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties", nlohmann::json::object()},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "project_settings_set"},
			{"description",
			 "Updates and saves project settings (undo-safe), supporting entity tags (add_tags/remove_tags/set_tags), physics collision layers (add_collision_layers/rename_collision_layer/remove_collision_layer/set_collision_matrix), and direct JSON patching "
			 "of project_settings_t (tick rates, shadows, rendering/GI)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"settings", {{"type", "object"}, {"description", "Partial or full project_settings_t JSON object to deep-merge (world_tick_rate, world_physics_rate, max_sim_steps, shadows, rendering, physics, tags)."}}},
					  {"add_tags", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "Tag names to append if not already present."}}},
					  {"remove_tags", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "Tag names to remove."}}},
					  {"set_tags", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "Replaces the entire project tag list."}}},
					  {"add_collision_layers", {{"type", "array"}, {"description", "Layer names (string) or objects {name, collides_with?: [layer_name_or_slot, ...]} to add."}}},
					  {"rename_collision_layer",
					   {{"type", "object"},
						{"properties",
						 {
							 {"slot", {{"type", "integer"}, {"description", "Existing layer slot index."}}},
							 {"from", {{"type", "string"}, {"description", "Existing layer name (alternative to slot)."}}},
							 {"name", {{"type", "string"}, {"description", "New layer name."}}},
							 {"to", {{"type", "string"}, {"description", "Alias for name."}}},
						 }}}},
					  {"remove_collision_layer", {{"description", "Collision layer slot index (integer) or name (string) to remove (slot 0 cannot be removed)."}}},
					  {"set_collision_matrix",
					   {{"type", "array"},
						{"description", "Symmetric collision rules to set between pairs of layers."},
						{"items",
						 {
							 {"type", "object"},
							 {"properties",
							  {
								  {"layer_a", {{"description", "Layer slot index or name."}}},
								  {"layer_b", {{"description", "Layer slot index or name."}}},
								  {"collides", {{"type", "boolean"}, {"description", "Whether layer_a and layer_b collide."}}},
							  }},
							 {"required", {"layer_a", "layer_b", "collides"}},
						 }}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "project_cook"},
			{"description", "Compiles the Packaged C++ plugin and cooks/packages the standalone game build into Cooked/, returning build status, output directory, and executable path."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"main_world_guid", {{"type", "integer"}, {"description", "Startup world asset GUID (defaults to saved cook setting or currently open world)."}}},
					  {"main_world_path", {{"type", "string"}, {"description", "Startup world asset relative path under assets/."}}},
					  {"worlds", {{"type", "array"}, {"description", "Array of world asset GUIDs or relative paths to include in the package."}}},
					  {"extra_resources", {{"type", "array"}, {"items", {{"type", "integer"}}}, {"description", "Additional resource asset GUIDs to force-include."}}},
					  {"resolution", {{"type", "array"}, {"items", {{"type", "integer"}}}, {"minItems", 2}, {"maxItems", 2}, {"description", "Window resolution [width, height] (e.g. [1920, 1080])."}}},
					  {"is_borderless", {{"type", "boolean"}, {"description", "Borderless window mode."}}},
					  {"is_fullscreen", {{"type", "boolean"}, {"description", "Fullscreen window mode."}}},
					  {"timeout_ms", {{"type", "integer"}, {"minimum", 10000}, {"maximum", 900000}, {"description", "Timeout in milliseconds (default: 300000)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		const nlohmann::json brush_common_props = {
			{"name", {{"type", "string"}, {"description", "Optional entity display name."}}},
			{"shape", {{"type", "string"}, {"enum", {"box", "ramp", "stairs", "cylinder", "arch", "poly_extrude"}}, {"description", "Parametric brush shape (default: box)."}}},
			{"space", {{"type", "string"}, {"enum", {"local", "world"}}, {"description", "Transform coordinate space."}}},
			{"position", {{"description", "Position as [x, y, z] or {x, y, z}."}}},
			{"rotation_euler_degrees", {{"description", "Euler rotation [pitch_x, yaw_y, roll_z] in degrees."}}},
			{"rotation_quat", {{"description", "Unit quaternion [x, y, z, w] or {x, y, z, w}."}}},
			{"scale", {{"description", "Scale as [x, y, z] or {x, y, z}."}}},
			{"size", {{"description", "Parametric brush dimensions [width_x, height_y, depth_z] in meters (default: [2, 2, 2])."}}},
			{"curve", {{"type", "number"}, {"minimum", -1.0}, {"maximum", 1.0}, {"description", "Ramp curvature tension in [-1, 1] (negative = concave quarterpipe, positive = convex bank)."}}},
			{"bowl_curve", {{"type", "number"}, {"minimum", -1.0}, {"maximum", 1.0}, {"description", "Cylinder wall curvature in [-1, 1] for curved bowls/transitions."}}},
			{"inner_radius", {{"type", "number"}, {"minimum", 0.0}, {"description", "Inner hollow radius in meters for cylinder/tube/bowl (0 = solid)."}}},
			{"sweep_degrees", {{"type", "number"}, {"minimum", 15.0}, {"maximum", 360.0}, {"description", "Angular sweep in degrees [15, 360] for cylinder/arc/bowl."}}},
			{"arch_height", {{"type", "number"}, {"minimum", 0.1}, {"maximum", 0.9}, {"description", "Normalized arch spring ratio [0.1, 0.9] along height."}}},
			{"arch_wall_thickness", {{"type", "number"}, {"minimum", 0.05}, {"description", "Frame pillar/lintel thickness in meters for frame_wall arches."}}},
			{"arch_mode", {{"type", "string"}, {"enum", {"frame_wall", "solid_plug"}}, {"description", "Arch geometry mode (frame_wall = arched wall opening, solid_plug = solid arch)."}}},
			{"bevel_size", {{"type", "number"}, {"minimum", 0.0}, {"description", "Edge chamfer width in meters for box and poly_extrude."}}},
			{"step_count", {{"type", "integer"}, {"minimum", 1}, {"maximum", 64}, {"description", "Number of steps [1, 64] for stairs."}}},
			{"stair_style", {{"type", "string"}, {"enum", {"solid", "floating"}}, {"description", "Under-stair structure style (solid or floating slab)."}}},
			{"stair_slab_thickness", {{"type", "number"}, {"minimum", 0.05}, {"description", "Slab thickness in meters for floating stairs."}}},
			{"segments", {{"type", "integer"}, {"minimum", 3}, {"maximum", 64}, {"description", "Subdivision segments [3, 64] for curved ramps, cylinders, arches, and poly fillets."}}},
			{"poly_points", {{"type", "array"}, {"minItems", 3}, {"maxItems", 24}, {"description", "Local 2D XZ footprint vertices for poly_extrude (each [x, z] or {x, z, fillet_radius?} or {position: [x, z], fillet_radius?})."}}},
			{"uv_mode", {{"type", "string"}, {"enum", {"local_box", "world_box"}}, {"description", "Box-projected UV space (default: local_box)."}}},
			{"uv_scale", {{"description", "UV scale [u, v] or {x, y}."}}},
			{"uv_offset", {{"description", "UV offset [u, v] or {x, y}."}}},
			{"uv_rotation", {{"type", "number"}, {"description", "UV rotation in degrees."}}},
			{"auto_collider", {{"type", "boolean"}, {"description", "Automatically generate and bind static mesh physics collision (default: true)."}}},
			{"smooth_stair_collision", {{"type", "boolean"}, {"description", "Generate smooth ramp collider for stairs (default: true)."}}},
			{"material_slot_top", {{"type", "integer"}, {"minimum", 0}, {"maximum", 7}, {"description", "Material slot index [0, 7] for top-facing surfaces."}}},
			{"material_slot_side", {{"type", "integer"}, {"minimum", 0}, {"maximum", 7}, {"description", "Material slot index [0, 7] for side surfaces."}}},
			{"material_slot_bottom", {{"type", "integer"}, {"minimum", 0}, {"maximum", 7}, {"description", "Material slot index [0, 7] for bottom surfaces."}}},
			{"materials", {{"type", "array"}, {"description", "Material asset GUIDs (integer) or relative paths under assets/ (string, or 'default') assigned to material slots."}}},
			{"cast_shadows", {{"type", "boolean"}, {"description", "Whether the mesh casts shadows."}}},
			{"dynamic_gi", {{"type", "boolean"}, {"description", "Whether the mesh participates in dynamic GI."}}},
			{"enabled", {{"type", "boolean"}, {"description", "Initial enabled state (default: true)."}}},
		};

		nlohmann::json create_brush_props = brush_common_props;
		create_brush_props["parent_guid"] = {{"type", "integer"}, {"description", "Optional parent entity GUID."}};

		nlohmann::json update_blockout_props	  = brush_common_props;
		update_blockout_props["guid"]			  = {{"type", "integer"}, {"description", "Target blockout brush entity GUID."}};
		update_blockout_props["entity_guid"]	  = {{"type", "integer"}, {"description", "Alias for guid."}};
		update_blockout_props["new_name"]		  = {{"type", "string"}, {"description", "Optional new display name for the entity."}};
		update_blockout_props["recurse_children"] = {{"type", "boolean"}, {"description", "When updating enabled, also apply to descendants (default: true)."}};

		tools.push_back({
			{"name", "blockout_list"},
			{"description", "Lists all parametric blockout brushes in the main world with shapes, transforms, materials, and derived mesh/collision GUIDs."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"filter", {{"type", "string"}, {"description", "Case-insensitive substring filter on entity name."}}},
					  {"shape", {{"type", "string"}, {"enum", {"box", "ramp", "stairs", "cylinder", "arch", "poly_extrude"}}, {"description", "Filter brushes by shape."}}},
					  {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", 2000}, {"description", "Maximum entries to return (default: 200)."}}},
					  {"offset", {{"type", "integer"}, {"minimum", 0}, {"description", "Pagination offset (default: 0)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "blockout_get"},
			{"description", "Returns full parametric recipe, transform, materials, derived GUIDs, and evaluated mesh/collision stats (vertex/triangle counts and bounds) for a blockout brush."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Blockout brush entity GUID."}}},
					  {"entity_guid", {{"type", "integer"}, {"description", "Alias for guid."}}},
					  {"name", {{"type", "string"}, {"description", "Exact entity name (if guid omitted)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "blockout_create_brush"},
			{"description", "Creates a parametric blockout brush (box, curved ramp, stairs, cylinder/bowl, arch, or 2D poly_extrude) in the main world (undo-safe) and immediately builds its derived visual/collision meshes."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties", create_brush_props},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "blockout_update"},
			{"description", "Updates any parametric brush parameters, transform, materials, or UV/collider settings on an existing blockout brush (undo-safe) and immediately re-evaluates its derived visual/collision meshes."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties", update_blockout_props},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "blockout_bake"},
			{"description", "Bakes a blockout brush into permanent .sfg_mesh / .sfg_col / .sfg_asset files under assets/blockout/, swaps the entity to the baked static assets, and strips the blockout component."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Blockout brush entity GUID to bake."}}},
					  {"entity_guid", {{"type", "integer"}, {"description", "Alias for guid."}}},
					  {"name", {{"type", "string"}, {"description", "Exact entity name (if guid omitted)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "blockout_tool_state"},
			{"description", "Reads or updates the interactive viewport Blockout Mode state (enabled and active brush placement mode)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"enabled", {{"type", "boolean"}, {"description", "Toggle interactive Blockout Mode on/off in the viewport."}}},
					  {"mode", {{"type", "string"}, {"enum", {"select_edit", "place_box", "place_ramp", "place_stairs", "place_cylinder", "place_arch", "draw_poly"}}, {"description", "Active viewport placement/edit mode."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "widget_get"},
			{"description", "Reads a UI widget asset's full hierarchical node tree (layout, paint, render, and nested children) by guid or relative path."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Widget asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Widget asset relative path under assets/."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "widget_add_node"},
			{"description", "Adds a template UI node (container, rect, text, image, button, checkbox, slider, progress_bar, scroll_area) — and optionally an entire nested 'children' subtree — to a widget asset (undo-safe, updates open Widget Editor live)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Widget asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Widget asset relative path under assets/."}}},
					  {"replace_root", {{"type", "boolean"}, {"description", "If true, clears existing nodes and makes this node (and its children) the new widget root."}}},
					  {"parent_guid", {{"type", "integer"}, {"description", "Parent node GUID (0 for new root; defaults to first root node if omitted)."}}},
					  {"parent_name", {{"type", "string"}, {"description", "Parent node name (alternative to parent_guid)."}}},
					  {"type", {{"type", "string"}, {"enum", {"container", "rect", "text", "image", "button", "checkbox", "slider", "progress_bar", "scroll_area"}}, {"description", "Widget node template type (default: container)."}}},
					  {"name", {{"type", "string"}, {"description", "Node display name."}}},
					  {"text", {{"type", "string"}, {"description", "Convenience text label applied to text nodes or to the first text child of composite controls like button/checkbox."}}},
					  {"draw_order_offset", {{"type", "integer"}, {"description", "Optional draw-order offset (keep 0 unless layering is required)."}}},
					  {"layout", {{"type", "object"}, {"description", "Partial layout JSON (size_mode_x/y, size_value, pos_mode_x/y, pos_value, anchor_x/y, flow, child_margins, child_spacing, clip_mode, flags)."}}},
					  {"paint",
					   {{"type", "object"}, {"description", "Partial paint JSON (kind, fill_color_a/b, outline_color, rounding, outline_thickness, gradient, filled, text, font, color, point_size, hover_color, press_color, focus_color, disabled_color)."}}},
					  {"render", {{"type", "object"}, {"description", "Optional render JSON ({shader, texture} resource GUIDs)."}}},
					  {"children", {{"type", "array"}, {"items", {{"type", "object"}}}, {"description", "Optional recursive child node specs (same type/name/text/layout/paint/render/children fields) to build a whole UI hierarchy in one call."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "widget_set_node"},
			{"description", "Updates layout, paint, render, text, name (new_name), or draw_order_offset on an existing node in a widget asset while preserving tree links (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Widget asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Widget asset relative path under assets/."}}},
					  {"node_guid", {{"type", "integer"}, {"description", "Target node GUID."}}},
					  {"node_name", {{"type", "string"}, {"description", "Target node name (alternative to node_guid)."}}},
					  {"new_name", {{"type", "string"}, {"description", "New node name."}}},
					  {"text", {{"type", "string"}, {"description", "Convenience text label update."}}},
					  {"draw_order_offset", {{"type", "integer"}, {"description", "Draw-order offset."}}},
					  {"layout", {{"type", "object"}, {"description", "Partial layout JSON to merge."}}},
					  {"paint", {{"type", "object"}, {"description", "Partial paint JSON to merge."}}},
					  {"render", {{"type", "object"}, {"description", "Partial render JSON to merge."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "widget_reparent_node"},
			{"description", "Reparents a node under another parent node (or root when parent_guid=0) and/or shifts its sibling order via move_delta (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Widget asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Widget asset relative path under assets/."}}},
					  {"node_guid", {{"type", "integer"}, {"description", "Target node GUID."}}},
					  {"node_name", {{"type", "string"}, {"description", "Target node name (alternative to node_guid)."}}},
					  {"parent_guid", {{"type", "integer"}, {"description", "New parent node GUID (0 for root)."}}},
					  {"parent_name", {{"type", "string"}, {"description", "New parent node name (alternative to parent_guid)."}}},
					  {"move_delta", {{"type", "integer"}, {"description", "Optional sibling index shift (negative = earlier, positive = later)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		tools.push_back({
			{"name", "widget_delete_node"},
			{"description", "Deletes a node and its entire descendant subtree from a widget asset (undo-safe)."},
			{"inputSchema",
			 {
				 {"type", "object"},
				 {"properties",
				  {
					  {"guid", {{"type", "integer"}, {"description", "Widget asset GUID."}}},
					  {"path", {{"type", "string"}, {"description", "Widget asset relative path under assets/."}}},
					  {"node_guid", {{"type", "integer"}, {"description", "Target node GUID to delete."}}},
					  {"node_name", {{"type", "string"}, {"description", "Target node name to delete (alternative to node_guid)."}}},
				  }},
				 {"additionalProperties", false},
			 }},
		});

		return tools;
	}

	bool is_known_tool(const std::string& name)
	{
		return name == "project_info" || name == "reflection_list_types" || name == "reflection_get_type" || name == "logs_read" || name == "plugin_compile" || name == "plugin_reload" || name == "play_control" || name == "viewport_capture" ||
			   name == "world_load" || name == "world_save" || name == "entity_list" || name == "entity_get" || name == "entity_create" || name == "entity_delete" || name == "entity_duplicate" || name == "entity_reparent" || name == "entity_set_transform" ||
			   name == "component_add" || name == "component_remove" || name == "component_get" || name == "component_set" || name == "prefab_spawn" || name == "prefab_create" || name == "asset_list" || name == "asset_get" || name == "asset_create" ||
			   name == "asset_update" || name == "asset_import" || name == "asset_move" || name == "asset_rename" || name == "asset_delete" || name == "asset_recook" || name == "ragdoll_create" || name == "sequencer_get" || name == "sequencer_control" ||
			   name == "sequencer_edit" || name == "sequencer_bind_slot" || name == "sequencer_track" || name == "sequencer_markers" || name == "project_settings_get" || name == "project_settings_set" || name == "project_cook" || name == "blockout_list" ||
			   name == "blockout_get" || name == "blockout_create_brush" || name == "blockout_update" || name == "blockout_bake" || name == "blockout_tool_state" || name == "widget_get" || name == "widget_add_node" || name == "widget_set_node" ||
			   name == "widget_reparent_node" || name == "widget_delete_node" || name == "particle_control";
	}

	nlohmann::json make_jsonrpc_result(const nlohmann::json& id, const nlohmann::json& result)
	{
		return {
			{"jsonrpc", "2.0"},
			{"id", id},
			{"result", result},
		};
	}

	nlohmann::json make_jsonrpc_error(const nlohmann::json& id, int code, const std::string& message)
	{
		return {
			{"jsonrpc", "2.0"},
			{"id", id},
			{"error", {{"code", code}, {"message", message}}},
		};
	}

	nlohmann::json make_tool_result_text(const std::string& text, bool is_error)
	{
		return {
			{"content", nlohmann::json::array({{{"type", "text"}, {"text", text}}})},
			{"isError", is_error},
		};
	}

	nlohmann::json handle_tool_call(const std::filesystem::path& project_dir, const std::string& tool_name, const nlohmann::json& arguments)
	{
		if (!is_known_tool(tool_name))
			return make_tool_result_text("unknown tool: " + tool_name, true);

		const editor_discovery_t discovery = read_editor_discovery(project_dir);

		if (discovery.valid)
		{
			nlohmann::json envelope		  = nlohmann::json::object();
			std::string	   pipe_err		  = {};
			DWORD		   pipe_win32_err = 0;
			const bool	   connected	  = call_editor_pipe(discovery, tool_name, arguments, envelope, pipe_err, pipe_win32_err);

			if (connected)
			{
				const bool ok = envelope.value<bool>("ok", false);

				if (ok)
				{
					const nlohmann::json res = envelope.contains("result") ? envelope["result"] : nlohmann::json::object();
					return make_tool_result_text(res.dump(2), false);
				}

				const std::string err = envelope.value<std::string>("error", "editor returned an error");
				return make_tool_result_text(err, true);
			}

			if (tool_name != "project_info")
				return make_tool_result_text(pipe_err, true);

			const bool	   pipe_missing = pipe_win32_err == ERROR_FILE_NOT_FOUND;
			nlohmann::json info			= nlohmann::json::object();
			info["editor_running"]		= !pipe_missing;
			info["editor_connected"]	= false;
			info["editor_pid"]			= discovery.pid;
			info["pipe"]				= discovery.pipe;
			info["project_dir"]			= normalize_slashes(project_dir.string());
			info["project_file"]		= find_project_file(project_dir);
			info["discovery_file"]		= normalize_slashes((project_dir / "Intermediate" / "editor_mcp.json").string());
			info["sdk_paths"]			= parse_sdk_paths_txt(project_dir);
			info["connection_error"]	= pipe_err;
			info["windows_error"]		= static_cast<uint32_t>(pipe_win32_err);

			info["hint"] = pipe_missing ? "Stakeforge Editor is not currently running or its MCP server is stopped. Open the project in Stakeforge Editor (and ensure the bottom-right MCP indicator is ON) to use live tools."
										: "Stakeforge Editor appears to be running, but the MCP bridge could not connect to its named pipe. Check connection_error and windows_error (for Windows error 5, run the MCP server outside a sandbox and at the same "
										  "elevation level as the editor).";

			return make_tool_result_text(info.dump(2), false);
		}

		const std::string disc_file = normalize_slashes((project_dir / "Intermediate" / "editor_mcp.json").string());

		if (tool_name == "project_info")
		{
			nlohmann::json offline		= nlohmann::json::object();
			offline["editor_running"]	= false;
			offline["editor_connected"] = false;
			offline["project_dir"]		= normalize_slashes(project_dir.string());
			offline["project_file"]		= find_project_file(project_dir);
			offline["discovery_file"]	= disc_file;
			offline["sdk_paths"]		= parse_sdk_paths_txt(project_dir);

			offline["hint"] = discovery.file_found ? "Found a stale MCP discovery file referencing exited PID " + std::to_string(discovery.pid) + ". Open the project in Stakeforge Editor to use live tools."
												   : "Stakeforge Editor is not currently running for this project. Open the project in Stakeforge Editor to use live tools (compile, reload, logs, play, reflection, viewport capture).";

			return make_tool_result_text(offline.dump(2), false);
		}

		if (discovery.file_found)
			return make_tool_result_text("Stakeforge Editor is not running for this project (stale discovery file at " + disc_file + " references exited PID " + std::to_string(discovery.pid) + "). Open the project in Stakeforge Editor and retry.", true);

		return make_tool_result_text("Stakeforge Editor is not running for this project (no live editor found via " + disc_file + "). Open the project in Stakeforge Editor and retry.", true);
	}

	void send_response(const nlohmann::json& response)
	{
		const std::string line = response.dump();
		std::cout << line << '\n';
		std::cout.flush();
	}
}

int main(int argc, char** argv)
{
	_setmode(_fileno(stdin), _O_BINARY);
	_setmode(_fileno(stdout), _O_BINARY);
	std::ios::sync_with_stdio(false);
	std::cin.tie(nullptr);

	const std::filesystem::path project_dir = resolve_project_directory(argc, argv);
	std::string					line		= {};

	while (std::getline(std::cin, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();

		if (line.empty())
			continue;

		const nlohmann::json msg = nlohmann::json::parse(line, nullptr, false);

		if (msg.is_discarded() || !msg.is_object())
		{
			send_response(make_jsonrpc_error(nullptr, -32700, "parse error"));
			continue;
		}

		const bool			 has_id = msg.contains("id") && !msg["id"].is_null();
		const nlohmann::json id		= has_id ? msg["id"] : nlohmann::json(nullptr);
		const std::string	 method = msg.value<std::string>("method", "");
		const nlohmann::json params = msg.contains("params") && msg["params"].is_object() ? msg["params"] : nlohmann::json::object();

		if (!has_id)
			continue;

		if (method == "initialize")
		{
			const std::string protocol_version = params.value<std::string>("protocolVersion", SFG_MCP_PROTOCOL_DEFAULT);

			const nlohmann::json result = {
				{"protocolVersion", protocol_version},
				{"capabilities",
				 {
					 {"tools", nlohmann::json::object()},
					 {"resources", nlohmann::json::object()},
					 {"prompts", nlohmann::json::object()},
				 }},
				{"serverInfo",
				 {
					 {"name", SFG_MCP_SERVER_NAME},
					 {"version", SFG_MCP_SERVER_VERSION},
				 }},
				{"instructions", "Stakeforge Engine MCP server. Read stakeforge://agent/overview and stakeforge://agent/sdk_paths for project architecture and local engine header paths; use live tools when Stakeforge Editor is open."},
			};

			send_response(make_jsonrpc_result(id, result));
			continue;
		}

		if (method == "ping")
		{
			send_response(make_jsonrpc_result(id, nlohmann::json::object()));
			continue;
		}

		if (method == "prompts/list")
		{
			send_response(make_jsonrpc_result(id, {{"prompts", nlohmann::json::array()}}));
			continue;
		}

		if (method == "resources/list")
		{
			const std::vector<resource_entry_t> entries	  = discover_resources(project_dir);
			nlohmann::json						resources = nlohmann::json::array();

			for (const resource_entry_t& entry : entries)
			{
				resources.push_back({
					{"uri", entry.uri},
					{"name", entry.name},
					{"description", entry.description},
					{"mimeType", entry.mime_type},
				});
			}

			send_response(make_jsonrpc_result(id, {{"resources", resources}}));
			continue;
		}

		if (method == "resources/read")
		{
			const std::string					uri		= params.value<std::string>("uri", "");
			const std::vector<resource_entry_t> entries = discover_resources(project_dir);
			const resource_entry_t*				matched = nullptr;

			for (const resource_entry_t& entry : entries)
			{
				if (entry.uri == uri)
				{
					matched = &entry;
					break;
				}
			}

			if (matched == nullptr)
			{
				send_response(make_jsonrpc_error(id, -32602, "resource not found: " + uri));
				continue;
			}

			bool			  ok	   = false;
			const std::string contents = read_text_file(matched->file_path, ok);

			if (!ok)
			{
				send_response(make_jsonrpc_error(id, -32603, "failed reading resource file: " + uri));
				continue;
			}

			const nlohmann::json result = {
				{"contents",
				 nlohmann::json::array({{
					 {"uri", matched->uri},
					 {"mimeType", matched->mime_type},
					 {"text", contents},
				 }})},
			};

			send_response(make_jsonrpc_result(id, result));
			continue;
		}

		if (method == "tools/list")
		{
			send_response(make_jsonrpc_result(id, {{"tools", build_tools_list()}}));
			continue;
		}

		if (method == "tools/call")
		{
			const std::string	 tool_name = params.value<std::string>("name", "");
			const nlohmann::json arguments = params.contains("arguments") && params["arguments"].is_object() ? params["arguments"] : nlohmann::json::object();
			const nlohmann::json result	   = handle_tool_call(project_dir, tool_name, arguments);
			send_response(make_jsonrpc_result(id, result));
			continue;
		}

		send_response(make_jsonrpc_error(id, -32601, "method not found: " + method));
	}

	return 0;
}
