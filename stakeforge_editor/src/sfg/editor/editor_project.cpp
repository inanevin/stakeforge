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
#include "editor/editor_project.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_upgrader.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <cstddef>
#include <cstdio>

namespace sfg
{
	editor_project_reflection_t g_reflect_editor_project = {};

	void editor_project_settings_data_t::normalize(const editor_project_settings_data_t* previous)
	{
		project_settings.normalize(previous != nullptr ? &previous->project_settings : nullptr);
	}

	editor_project_t editor_project_t::make_default_project(const char* path)
	{
		editor_project_t project = {};
		project.refresh_runtime(path);
		project.settings.last_world_guid = NULL_SID;
		return project;
	}

	bool editor_project_t::save(const char* path)
	{
		nlohmann::json js = nlohmann::json::object();

		if (!reflection_registry_t::get().type_to_json(type_id_t<editor_project_t>::value, this, nullptr, js))
		{
			SFG_ERR("failed to serialize project settings {0}", path);
			return false;
		}

		string_t contents = {};

		try
		{
			editor_upgrader_t::write_project_wire_versions(js);
			js["layout"] = layout;
			contents	 = js.dump(4);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize project {0}: {1}", path, error.what());
			return false;
		}

		if (!serializer_t::write_to_file(path, contents))
		{
			SFG_ERR("failed to write project {0}", path);
			return false;
		}

		return true;
	}

	namespace
	{
		bool load_project_from_file(const char* path, editor_project_t& out_project)
		{
			if (path == nullptr || path[0] == '\0' || !file_system_t::exists(path))
				return false;

			const string_t& contents = file_system_t::read_file_as_string(path);
			nlohmann::json	js		 = nlohmann::json::parse(contents, nullptr, false);

			if (js.is_discarded())
			{
				SFG_ERR("failed to parse project {0}", path);
				return false;
			}

			editor_project_t project = {};

			try
			{
				editor_upgrader_t::validate_project_file(js);

				const bool converted = reflection_registry_t::get().type_from_json(type_id_t<editor_project_t>::value, &project, nullptr, js);

				if (!converted)
				{
					SFG_ERR("failed to deserialize project settings {0}", path);
					return false;
				}

				project.layout = js.value("layout", editor_layout_t{});
			}
			catch (const nlohmann::json::exception& error)
			{
				SFG_ERR("failed to deserialize project {0}: {1}", path, error.what());
				return false;
			}

			size_t primary_count = 0;

			for (const editor_layout_window_t& window : project.layout.windows)
				primary_count += window.is_primary ? 1 : 0;

			if (!project.layout.windows.empty() && primary_count != 1)
			{
				SFG_ERR("project layout must contain exactly one primary window: {0}", path);
				return false;
			}

			project.settings.normalize();
			project.refresh_runtime(path);
			out_project = std::move(project);
			return true;
		}

		void sync_codex_config(const string_t& project_dir, const string_t& abs_project_dir, const string_t& abs_mcp_exe)
		{
			const string_t codex_dir = project_dir + ".codex/";

			if (!file_system_t::ensure_directory(codex_dir.c_str()))
			{
				SFG_WARN("could not create Codex config directory at {0}", codex_dir);
				return;
			}

			string_t toml_exe = abs_mcp_exe;
			string_util::replace_all(toml_exe, "\\", "\\\\");
			string_util::replace_all(toml_exe, "\"", "\\\"");

			string_t toml_project = abs_project_dir;
			string_util::replace_all(toml_project, "\\", "\\\\");
			string_util::replace_all(toml_project, "\"", "\\\"");

			const string_t command_line		 = "command = \"" + toml_exe + "\"";
			const string_t args_line		 = "args = [\"--project\", \"" + toml_project + "\"]";
			const string_t codex_config_path = codex_dir + "config.toml";
			string_t	   existing_text	 = {};

			if (file_system_t::exists(codex_config_path.c_str()))
				existing_text = file_system_t::read_file_as_string(codex_config_path.c_str());

			vector_t<string_t> lines = {};
			size_t			   pos	 = 0;

			while (pos < existing_text.size())
			{
				const size_t nl = existing_text.find('\n', pos);
				string_t	 ln = nl == string_t::npos ? existing_text.substr(pos) : existing_text.substr(pos, nl - pos);

				if (!ln.empty() && ln.back() == '\r')
					ln.pop_back();

				lines.push_back(std::move(ln));

				if (nl == string_t::npos)
					break;

				pos = nl + 1;
			}

			size_t section_start = string_t::npos;
			size_t section_end	 = lines.size();

			for (size_t i = 0; i < lines.size(); ++i)
			{
				const string_t& ln	  = lines[i];
				size_t			first = 0;

				while (first < ln.size() && (ln[first] == ' ' || ln[first] == '\t'))
					++first;

				if (first >= ln.size() || ln[first] != '[')
					continue;

				if (section_start != string_t::npos)
				{
					section_end = i;
					break;
				}

				const size_t hash_pos = ln.find('#', first);
				size_t		 last	  = hash_pos == string_t::npos ? ln.size() : hash_pos;

				while (last > first && (ln[last - 1] == ' ' || ln[last - 1] == '\t'))
					--last;

				if (ln.compare(first, last - first, "[mcp_servers.stakeforge]") == 0)
					section_start = i;
			}

			if (section_start != string_t::npos)
			{
				bool replaced_command = false;
				bool replaced_args	  = false;

				for (size_t i = section_start + 1; i < section_end; ++i)
				{
					const string_t& ln	  = lines[i];
					size_t			first = 0;

					while (first < ln.size() && (ln[first] == ' ' || ln[first] == '\t'))
						++first;

					if (first >= ln.size() || ln[first] == '#')
						continue;

					const size_t eq = ln.find('=', first);

					if (eq == string_t::npos)
						continue;

					size_t key_end = eq;

					while (key_end > first && (ln[key_end - 1] == ' ' || ln[key_end - 1] == '\t'))
						--key_end;

					if (!replaced_command && ln.compare(first, key_end - first, "command") == 0)
					{
						lines[i]		 = command_line;
						replaced_command = true;
					}
					else if (!replaced_args && ln.compare(first, key_end - first, "args") == 0)
					{
						lines[i]	  = args_line;
						replaced_args = true;
					}
				}

				if (!replaced_args)
					lines.insert(lines.begin() + static_cast<ptrdiff_t>(section_start + 1), args_line);

				if (!replaced_command)
					lines.insert(lines.begin() + static_cast<ptrdiff_t>(section_start + 1), command_line);
			}
			else
			{
				if (!lines.empty() && !lines.back().empty())
					lines.push_back("");

				lines.push_back("[mcp_servers.stakeforge]");
				lines.push_back(command_line);
				lines.push_back(args_line);
			}

			string_t desired_text = {};
			desired_text.reserve(existing_text.size() + 256);

			for (const string_t& ln : lines)
			{
				desired_text += ln;
				desired_text += '\n';
			}

			if (desired_text == existing_text)
				return;

			if (!serializer_t::write_to_file(codex_config_path.c_str(), desired_text))
				SFG_WARN("could not write Codex MCP config at {0}", codex_config_path);
		}

		void sync_mcp_config(const string_t& project_dir, const string_t& abs_mcp_exe)
		{
			if (abs_mcp_exe.empty() || !file_system_t::exists(abs_mcp_exe.c_str()))
				return;

			string_t abs_project_dir = file_system_t::get_absolute_path(project_dir.c_str());
			file_system_t::fix_path(abs_project_dir);

			while (abs_project_dir.size() > 3 && abs_project_dir.back() == '/')
				abs_project_dir.pop_back();

			const string_t mcp_config_path = project_dir + ".mcp.json";
			nlohmann::json root			   = nlohmann::json::object();
			string_t	   existing_text   = {};

			if (file_system_t::exists(mcp_config_path.c_str()))
			{
				existing_text				= file_system_t::read_file_as_string(mcp_config_path.c_str());
				const nlohmann::json parsed = nlohmann::json::parse(existing_text, nullptr, false);

				if (!parsed.is_discarded() && parsed.is_object())
					root = parsed;
			}

			if (!root.contains("mcpServers") || !root["mcpServers"].is_object())
				root["mcpServers"] = nlohmann::json::object();

			root["mcpServers"]["stakeforge"] = {
				{"command", abs_mcp_exe},
				{"args", nlohmann::json::array({"--project", abs_project_dir})},
			};

			const string_t desired_text = root.dump(4) + "\n";

			if (desired_text != existing_text)
			{
				if (!serializer_t::write_to_file(mcp_config_path.c_str(), desired_text))
					SFG_WARN("could not write MCP config at {0}", mcp_config_path);
			}

			sync_codex_config(project_dir, abs_project_dir, abs_mcp_exe);
		}

		void sync_shader_tools_config(const string_t& project_dir)
		{
			const string_t config_path	= project_dir + "shadertoolsconfig.json";
			const bool	   file_existed = file_system_t::exists(config_path.c_str());
			nlohmann::json root			= nlohmann::json::object();
			bool		   changed		= !file_existed;

			if (file_existed)
			{
				const string_t		 existing_text = file_system_t::read_file_as_string(config_path.c_str());
				const nlohmann::json parsed		   = nlohmann::json::parse(existing_text, nullptr, false, true);

				if (parsed.is_discarded() || !parsed.is_object())
				{
					SFG_WARN("could not parse shadertoolsconfig.json at {0}; skipping update", config_path);
					return;
				}

				root = parsed;
			}

			if (!root.contains("root"))
			{
				root["root"] = true;
				changed		 = true;
			}

			if (!root.contains("hlsl.additionalIncludeDirectories") || !root["hlsl.additionalIncludeDirectories"].is_array())
			{
				root["hlsl.additionalIncludeDirectories"] = nlohmann::json::array();
				changed									  = true;
			}

			nlohmann::json& includes	= root["hlsl.additionalIncludeDirectories"];
			const auto		existing_it = std::find_if(includes.begin(), includes.end(), [](const nlohmann::json& item) { return item.is_string() && item.get<string_t>() == "Intermediate/Shaders"; });

			if (existing_it == includes.end())
			{
				includes.push_back("Intermediate/Shaders");
				changed = true;
			}

			if (!changed)
				return;

			const string_t desired_text = root.dump(4) + "\n";

			if (!serializer_t::write_to_file(config_path.c_str(), desired_text))
				SFG_WARN("could not write shadertoolsconfig.json at {0}", config_path);
		}

		void sync_vscode_shader_settings(const string_t& project_dir)
		{
			const string_t vscode_dir	 = project_dir + ".vscode/";
			const string_t settings_path = vscode_dir + "settings.json";
			const bool	   file_existed	 = file_system_t::exists(settings_path.c_str());
			nlohmann::json root			 = nlohmann::json::object();
			bool		   changed		 = !file_existed;

			if (file_existed)
			{
				const string_t		 existing_text = file_system_t::read_file_as_string(settings_path.c_str());
				const nlohmann::json parsed		   = nlohmann::json::parse(existing_text, nullptr, false, true);

				if (parsed.is_discarded() || !parsed.is_object())
				{
					SFG_WARN("could not parse VS Code settings at {0}; skipping shader include update", settings_path);
					return;
				}

				root = parsed;
			}

			if (!root.contains("shader-validator.includes") || !root["shader-validator.includes"].is_array())
			{
				root["shader-validator.includes"] = nlohmann::json::array();
				changed							  = true;
			}

			nlohmann::json& includes	= root["shader-validator.includes"];
			const auto		existing_it = std::find_if(includes.begin(), includes.end(), [](const nlohmann::json& item) { return item.is_string() && item.get<string_t>() == "${workspaceFolder}/Intermediate/Shaders"; });

			if (existing_it == includes.end())
			{
				includes.push_back("${workspaceFolder}/Intermediate/Shaders");
				changed = true;
			}

			if (!changed)
				return;

			if (!file_system_t::ensure_directory(vscode_dir.c_str()))
			{
				SFG_WARN("could not create VS Code config directory at {0}", vscode_dir);
				return;
			}

			const string_t desired_text = root.dump(4) + "\n";

			if (!serializer_t::write_to_file(settings_path.c_str(), desired_text))
				SFG_WARN("could not write VS Code settings at {0}", settings_path);
		}

		void sync_shader_workspace(const string_t& project_dir, const string_t& intermediate_path)
		{
			const string_t& editor_assets = editor_directories_t::get_editor_assets();

			if (editor_assets.empty())
				return;

			const string_t src_dir = editor_assets + "shaders/";

			if (!file_system_t::is_directory(src_dir.c_str()))
				return;

			sync_shader_tools_config(project_dir);
			sync_vscode_shader_settings(project_dir);

			vector_t<string_t> src_files = {};
			file_system_t::get_files_recursive(src_dir.c_str(), src_files);
			std::sort(src_files.begin(), src_files.end());

			u64 content_hash = hashing_t::hash_u64("shader-includes-v1");

			for (const string_t& src_file : src_files)
			{
				const string_t rel		= file_system_t::get_relative(src_dir.c_str(), src_file.c_str());
				const u64	   size		= file_system_t::get_file_size(src_file.c_str());
				const u64	   modified = file_system_t::get_last_modified_ticks(src_file.c_str());
				content_hash			= hashing_t::hash_u64(content_hash, rel.data(), rel.size());
				content_hash			= hashing_t::hash_u64_combine(content_hash, size, modified);
			}

			char sig_buf[64] = {};
			std::snprintf(sig_buf, sizeof(sig_buf), "shader-includes-v1\n%016llx\n", static_cast<unsigned long long>(content_hash));

			const string_t signature = sig_buf;
			const string_t dst_dir	 = intermediate_path + "Shaders/";
			const string_t sig_path	 = dst_dir + "sync_signature.txt";

			if (file_system_t::exists(sig_path.c_str()) && file_system_t::read_file_as_string(sig_path.c_str()) == signature)
				return;

			if (file_system_t::exists(dst_dir.c_str()))
			{
				vector_t<string_t> existing_files = {};
				file_system_t::get_files_recursive(dst_dir.c_str(), existing_files);

				for (const string_t& existing_file : existing_files)
					file_system_t::set_read_only(existing_file.c_str(), false);

				file_system_t::delete_directory(dst_dir.c_str());
			}

			if (!file_system_t::ensure_directory(dst_dir.c_str()))
			{
				SFG_WARN("could not create shader includes directory at {0}", dst_dir);
				return;
			}

			for (const string_t& src_file : src_files)
			{
				const string_t rel		  = file_system_t::get_relative(src_dir.c_str(), src_file.c_str());
				const string_t dst_file	  = dst_dir + rel;
				const string_t dst_parent = file_system_t::get_directory_of_file(dst_file.c_str());

				if (!dst_parent.empty() && !file_system_t::ensure_directory(dst_parent.c_str()))
				{
					SFG_WARN("could not create shader includes subdirectory {0}", dst_parent);
					continue;
				}

				if (!file_system_t::copy_file(src_file.c_str(), dst_file.c_str()))
				{
					SFG_WARN("could not copy shader include {0} to {1}", src_file, dst_file);
					continue;
				}

				file_system_t::set_read_only(dst_file.c_str(), true);
			}

			if (!serializer_t::write_to_file(sig_path.c_str(), signature))
				SFG_WARN("could not write shader includes sync signature {0}", sig_path);
		}

		void sync_agent_workspace(const string_t& project_dir, const string_t& intermediate_path, const string_t& assets_path, const string_t& sdk_path, const string_t& cmake_path, const string_t& build_path)
		{
			const string_t project_agents_path	= project_dir + "AGENTS.md";
			const string_t template_agents_path = assets_path + "packaging/templates/project/AGENTS.md";

			if (!file_system_t::exists(project_agents_path.c_str()) && file_system_t::exists(template_agents_path.c_str()))
			{
				if (!file_system_t::copy_file(template_agents_path.c_str(), project_agents_path.c_str()))
					SFG_WARN("could not create starter AGENTS.md at {0}", project_agents_path);
			}

			const string_t abs_sdk_path			 = file_system_t::get_absolute_path(sdk_path.c_str());
			const string_t abs_cmake_path		 = file_system_t::get_absolute_path(cmake_path.c_str());
			const string_t abs_assets_path		 = file_system_t::get_absolute_path(assets_path.c_str());
			const string_t abs_intermediate_path = file_system_t::get_absolute_path(intermediate_path.c_str());

			const string_t abs_mcp_exe = abs_sdk_path + "tools/mcp/stakeforge_mcp.exe";
			sync_mcp_config(project_dir, abs_mcp_exe);

			const string_t sdk_agent_dir = sdk_path + "agent/";

			if (!file_system_t::is_directory(sdk_agent_dir.c_str()))
				return;

			char version_buf[32] = {};
			std::snprintf(version_buf, sizeof(version_buf), "%u.%u.%u", static_cast<u32>(SFG_MAJOR), static_cast<u32>(SFG_MINOR), static_cast<u32>(SFG_PATCH));

			string_t sdk_paths_content = "# Stakeforge Local SDK Paths (Auto-generated by Stakeforge Editor - do not commit)\n\n";
			sdk_paths_content += "engine_version = " + string_t(version_buf) + "\n";
			sdk_paths_content += "build_id = " + string_t(SFG_BUILD) + "\n";
			sdk_paths_content += "configuration = " + string_t(SFG_CONFIGURATION) + "\n";
			sdk_paths_content += "sdk_root = " + abs_sdk_path + "\n";
			sdk_paths_content += "engine_include_and_sources = " + abs_sdk_path + "include/sfg/\n";
			sdk_paths_content += "engine_shaders = " + abs_assets_path + "shaders/\n";
			sdk_paths_content += "project_shader_includes = " + abs_intermediate_path + "Shaders/\n";
			sdk_paths_content += "cmake_exe = " + abs_cmake_path + "\n";
			sdk_paths_content += "mcp_exe = " + abs_mcp_exe + "\n";
			sdk_paths_content += "plugin_build_dir = " + build_path + "\n";
			sdk_paths_content += "plugin_build_log = " + build_path + "build.log\n";
			sdk_paths_content += "plugin_generation_log = " + build_path + "generation.log\n";

			const string_t agent_dir		  = intermediate_path + "Agent/";
			const string_t agent_sig_path	  = agent_dir + "sync_signature.txt";
			const string_t agent_entry		  = agent_dir + "STAKEFORGE_AGENT.md";
			const string_t agent_hash_path	  = sdk_agent_dir + "content_hash.txt";
			const string_t agent_content_hash = file_system_t::exists(agent_hash_path.c_str()) ? file_system_t::read_file_as_string(agent_hash_path.c_str()) : "";
			const string_t agent_signature	  = "agent-docs-v3\n" + agent_content_hash + sdk_paths_content;

			if (file_system_t::exists(agent_sig_path.c_str()) && file_system_t::exists(agent_entry.c_str()) && file_system_t::read_file_as_string(agent_sig_path.c_str()) == agent_signature)
				return;

			if (file_system_t::exists(agent_dir.c_str()))
				file_system_t::delete_directory(agent_dir.c_str());

			if (!file_system_t::ensure_directory(agent_dir.c_str()))
			{
				SFG_WARN("could not create agent docs directory at {0}", agent_dir);
				return;
			}

			vector_t<string_t> files = {};
			file_system_t::get_files_recursive(sdk_agent_dir.c_str(), files);

			for (const string_t& src_file : files)
			{
				const string_t rel = file_system_t::get_relative(sdk_agent_dir.c_str(), src_file.c_str());

				if (rel == "content_hash.txt")
					continue;

				const string_t dst_file	  = agent_dir + rel;
				const string_t dst_parent = file_system_t::get_directory_of_file(dst_file.c_str());

				if (!dst_parent.empty() && !file_system_t::ensure_directory(dst_parent.c_str()))
				{
					SFG_WARN("could not create agent docs subdirectory {0}", dst_parent);
					continue;
				}

				if (!file_system_t::copy_file(src_file.c_str(), dst_file.c_str()))
					SFG_WARN("could not copy agent doc {0} to {1}", src_file, dst_file);
			}

			const string_t sdk_paths_file = agent_dir + "sdk_paths.txt";

			if (!serializer_t::write_to_file(sdk_paths_file.c_str(), sdk_paths_content))
				SFG_WARN("could not write agent SDK paths file {0}", sdk_paths_file);

			if (!serializer_t::write_to_file(agent_sig_path.c_str(), agent_signature))
				SFG_WARN("could not write agent sync signature {0}", agent_sig_path);
		}
	}

	bool editor_project_t::try_validate(const char* path)
	{
		editor_project_t project = {};

		return load_project_from_file(path, project);
	}

	bool editor_project_t::try_load(const char* path)
	{
		editor_project_t project = {};

		if (!load_project_from_file(path, project))
			return false;

		*this = std::move(project);
		engine_runtime_t::get().update_project_settings(settings.project_settings);

		const string_t project_dir = file_system_t::get_directory_of_file(_runtime.path.c_str());
		sync_shader_workspace(project_dir, _runtime.intermediate_path);

		return true;
	}

	bool editor_project_t::ensure_plugin_project()
	{
		const string_t executable_path = process_t::get_executable_path();

		if (executable_path.empty())
			return false;

		const string_t assets_path	 = file_system_t::get_directory_of_file(executable_path.c_str()) + "assets/";
		const string_t sdk_path		 = assets_path + "stakeforge_sdk/";
		const string_t template_path = assets_path + "packaging/templates/plugin/";
		const string_t settings_path = sdk_path + "build_settings.json";
		const string_t cmake_path	 = sdk_path + "tools/cmake/bin/cmake.exe";
		const string_t package_path	 = sdk_path + "cmake/StakeforgeConfig.cmake";

		if (!file_system_t::exists(settings_path.c_str()) || !file_system_t::exists(cmake_path.c_str()) || !file_system_t::exists(package_path.c_str()))
		{
			SFG_ERR("plugin project generation needs a complete SDK at {0}", sdk_path);
			return false;
		}

		const string_t		 settings_text = file_system_t::read_file_as_string(settings_path.c_str());
		const nlohmann::json settings	   = nlohmann::json::parse(settings_text, nullptr, false);

		if (settings.is_discarded() || !settings.is_object())
		{
			SFG_ERR("could not read SDK build settings at {0}", settings_path);
			return false;
		}

		const nlohmann::json build_info	  = settings.value<nlohmann::json>("build_info", nlohmann::json::object());
		const string_t		 generator	  = settings.value<string_t>("generator", "");
		const string_t		 architecture = settings.value<string_t>("architecture", "");
		const string_t		 toolset	  = settings.value<string_t>("toolset", "");
		const string_t		 windows_sdk  = settings.value<string_t>("windows_sdk", "");

		if (settings.value<i32>("sdk_format", 0) != 1 || settings.value<string_t>("configuration", "") != SFG_CONFIGURATION || build_info.value<string_t>("build_id", "") != SFG_BUILD)
		{
			SFG_ERR("SDK does not match this editor build ({0}, {1}): {2}", SFG_BUILD, SFG_CONFIGURATION, settings_path);
			return false;
		}

		if (!generator.starts_with("Visual Studio ") || architecture.empty() || toolset.empty() || windows_sdk.empty())
		{
			SFG_ERR("SDK does not contain the Visual Studio generator, architecture, toolset and Windows SDK settings needed to generate a solution: {0}", settings_path);
			return false;
		}

		const string_t source_path	= file_system_t::get_absolute_path(_runtime.plugin_source_path.c_str());
		const string_t build_path	= file_system_t::get_absolute_path(_runtime.plugin_intermediate_path.c_str());
		const string_t library_path = file_system_t::get_absolute_path(_runtime.plugin_library_path.c_str());

		if (source_path.empty() || build_path.empty() || library_path.empty() || !file_system_t::ensure_directory(source_path.c_str()) || !file_system_t::ensure_directory(build_path.c_str()))
		{
			SFG_ERR("could not create plugin project directories for {0}", _runtime.path);
			return false;
		}

		const string_t game_editor_path = source_path + "editor/";

		if (!file_system_t::ensure_directory(game_editor_path.c_str()))
		{
			SFG_ERR("could not create editor source directory in {0}", source_path);
			return false;
		}

		if (file_system_t::exists((source_path + "runtime/CMakeLists.txt").c_str()))
		{
			SFG_ERR("C++ project at {0} uses the old two-DLL layout. Move game sources to Source and merge editor hooks into game_plugin.cpp before regenerating.", source_path);
			return false;
		}

		for (const char* name : {"CMakeLists.txt",
								 ".clang-format",
								 "game_plugin.cpp",
								 "game_world.hpp",
								 "game_world.cpp",
								 "game_components.hpp",
								 "game_plugin_type_registry.hpp",
								 "game_plugin_type_registry.cpp",
								 "editor/game_editor.hpp",
								 "editor/game_editor.cpp",
								 "editor/game_editor_example_panel.hpp",
								 "editor/game_editor_example_panel.cpp",
								 "editor/game_editor_type_registry.hpp",
								 "editor/game_editor_type_registry.cpp"})
		{
			const string_t destination = source_path + name;

			if (file_system_t::exists(destination.c_str()))
				continue;

			const string_t source = template_path + name;

			if (!file_system_t::copy_file(source.c_str(), destination.c_str()))
			{
				SFG_ERR("could not create plugin project source {0}", destination);
				return false;
			}
		}

		const string_t project_dir = file_system_t::get_directory_of_file(_runtime.path.c_str());
		sync_agent_workspace(project_dir, _runtime.intermediate_path, assets_path, sdk_path, cmake_path, build_path);

		const string_t signature_path = _runtime.plugin_intermediate_path + "stakeforge_generation.txt";
		const string_t signature	  = "game-plugin-v2\n" + sdk_path + "\n" + source_path + "\n" + library_path + "\n" + _runtime.name + "\n" + settings_text;
		const bool	   fresh		  = !file_system_t::exists(signature_path.c_str()) || file_system_t::read_file_as_string(signature_path.c_str()) != signature;
		string_t	   command		  = "\"" + cmake_path + "\" -S \"" + source_path + "\" -B \"" + build_path + "\"";
		command += " -G \"" + generator + "\" -A \"" + architecture + ",version=" + windows_sdk + "\" -T \"" + toolset + "\"";
		command += " \"-DStakeforge_DIR=" + sdk_path + "cmake\"";
		command += " \"-DSFG_GAME_PROJECT_NAME=" + _runtime.name + "\"";
		command += " \"-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=" + library_path + "\"";
		command += " \"-DCMAKE_ARCHIVE_OUTPUT_DIRECTORY=" + library_path + "\"";

		if (fresh)
			command += " --fresh";

		SFG_INFO("generating plugin game solution in {0}", build_path);

		const process_execute_result_t result	= process_t::execute(command.c_str());
		const string_t				   log_path = _runtime.plugin_intermediate_path + "generation.log";
		const string_t				   log		= command + "\n\n" + result.output;

		if (!serializer_t::write_to_file(log_path.c_str(), log))
			SFG_ERR("could not save plugin project generation log to {0}", log_path);

		if (!result.started || result.exit_code != 0)
		{
			SFG_ERR("plugin project generation failed (exit {0}). Install the Visual Studio C++ tools ({1}) and Windows SDK {2} required by this engine, or fix the CMake errors below. Log: {3}\n{4}",
					result.exit_code,
					toolset,
					windows_sdk,
					log_path,
					result.output);
			return false;
		}

		if (!serializer_t::write_to_file(signature_path.c_str(), signature))
		{
			SFG_ERR("could not save plugin project generation settings to {0}", signature_path);
			return false;
		}

		SFG_INFO("plugin game solution ready in {0}", build_path);
		return true;
	}

	void editor_project_t::refresh_runtime(const char* path)
	{
		_runtime = {};

		_runtime.path = path;
		file_system_t::fix_path(_runtime.path);

		_runtime.name	   = file_system_t::get_filename_from_path(path);
		const string_t dir = file_system_t::get_directory_of_file(_runtime.path.c_str());

		_runtime.assets_path			  = dir + "assets/";
		_runtime.cache_path				  = dir + "Cache/";
		_runtime.game_assets_path		  = _runtime.assets_path + "_game_assets/";
		_runtime.cook_path				  = dir + "Cooked/";
		_runtime.intermediate_path		  = dir + "Intermediate/";
		_runtime.library_path			  = dir + "Library/";
		_runtime.plugin_source_path		  = dir + "Source/";
		_runtime.plugin_intermediate_path = _runtime.intermediate_path + "Plugin/" + SFG_BUILD + "/" + SFG_CONFIGURATION + "/";
		_runtime.plugin_library_path	  = _runtime.library_path + "Plugin/" + SFG_BUILD + "/";

		if (!file_system_t::exists(_runtime.assets_path.c_str()))
			file_system_t::create_directory(_runtime.assets_path.c_str());

		if (!file_system_t::exists(_runtime.cache_path.c_str()))
			file_system_t::create_directory(_runtime.cache_path.c_str());

		if (!file_system_t::exists(_runtime.game_assets_path.c_str()))
			file_system_t::create_directory(_runtime.game_assets_path.c_str());

		if (!file_system_t::exists(_runtime.cook_path.c_str()))
			file_system_t::create_directory(_runtime.cook_path.c_str());
	}

}

namespace sfg
{
	editor_project_reflection_t::editor_project_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();
		registry.register_type({
			.name		  = "editor_project_settings_data_t",
			.display_name = "Editor Project Settings",
			.fields =
				{
					{.name = "last_world_guid", .display_name = "Last World GUID", .offset = offsetof(editor_project_settings_data_t, last_world_guid), .size = sizeof(sid_t), .flags = reflected_field_flag_no_ui, .type = reflected_value_type_e::u64},
					{.name		   = "project_settings",
					 .display_name = "Project",
					 .sub_type_id  = type_id_t<project_settings_t>::value,
					 .offset	   = offsetof(editor_project_settings_data_t, project_settings),
					 .size		   = sizeof(project_settings_t),
					 .type		   = reflected_value_type_e::object},
				},
			.type_id   = type_id_t<editor_project_settings_data_t>::value,
			.size	   = sizeof(editor_project_settings_data_t),
			.alignment = alignof(editor_project_settings_data_t),
		});
		registry.register_type({
			.name		  = "editor_project_t",
			.display_name = "Project Settings",
			.fields =
				{
					{.name		   = "settings",
					 .display_name = "Settings",
					 .sub_type_id  = type_id_t<editor_project_settings_data_t>::value,
					 .offset	   = offsetof(editor_project_t, settings),
					 .size		   = sizeof(editor_project_settings_data_t),
					 .type		   = reflected_value_type_e::object},
				},
			.type_id   = type_id_t<editor_project_t>::value,
			.size	   = sizeof(editor_project_t),
			.alignment = alignof(editor_project_t),
		});
	}
}
