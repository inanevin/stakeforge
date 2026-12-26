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
#include "editor/editor_settings.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_upgrader.hpp"

#include <sfg/core/data/string_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <ctime>

namespace sfg
{
	editor_settings_reflection_t g_reflect_editor_settings = {};

	namespace
	{
		template <typename T> nlohmann::json reflected_to_json(const T& value)
		{
			nlohmann::json out = {};

			if (!reflection_registry_t::get().type_to_json(type_id_t<T>::value, const_cast<T*>(&value), nullptr, out))
				throw nlohmann::json::type_error::create(302, "failed to serialize reflected editor settings", &out);

			return out;
		}

		template <typename T> void reflected_from_json(const nlohmann::json& doc, const char* key, T& value)
		{
			if (!doc.contains(key))
				return;

			const nlohmann::json& json = doc.at(key);

			if (!json.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<T>::value, &value, nullptr, json))
				throw nlohmann::json::type_error::create(302, "failed to deserialize reflected editor settings", &json);
		}

		void write_settings(nlohmann::json& j, const editor_settings_t& settings, const editor_settings_configurable_t& configurable)
		{
			j["wire_version"]	= editor_settings_t::WIRE_VERSION;
			j["import"]			= settings.import;
			j["import_options"] = nlohmann::json::object();

			for (const auto& pair : settings.import_options)
			{
				nlohmann::json parsed = nlohmann::json::parse(pair.second, nullptr, false);

				if (!parsed.is_discarded() && parsed.is_object())
					j["import_options"][pair.first] = std::move(parsed);
			}

			j["project_cook"]				  = reflected_to_json(settings.project_cook);
			j["configurable"]				  = reflected_to_json(configurable);
			j["project_path"]				  = settings.last_project_path;
			j["recent_projects"]			  = settings.recent_projects;
			j["texture_preview_channel_mask"] = settings.texture_preview_channel_mask;
			j["panel_window_sizes"]			  = nlohmann::json::object();

			for (const auto& pair : settings.panel_window_sizes)
				j["panel_window_sizes"][std::to_string(pair.first)] = pair.second;
		}
	}

	void editor_settings_configurable_t::normalize()
	{
		editor_ui_scale									= math::clamp(editor_ui_scale, 0.1f, 8.0f);
		world_view_settings.grid_scale					= math::clamp(world_view_settings.grid_scale, 0.01f, 100.0f);
		world_view_settings.snap_translate				= math::clamp(world_view_settings.snap_translate, 0.0f, 100.0f);
		world_view_settings.snap_rotate					= math::clamp(world_view_settings.snap_rotate, 0.0f, 100.0f);
		world_view_settings.snap_scale					= math::clamp(world_view_settings.snap_scale, 0.0f, 100.0f);
		world_view_settings.camera_speed				= math::clamp(world_view_settings.camera_speed, editor_world_view_settings_t::CAMERA_SPEED_MIN, editor_world_view_settings_t::CAMERA_SPEED_MAX);
		world_view_settings.camera_pan_multiplier		= math::clamp(world_view_settings.camera_pan_multiplier, 0.0f, 100.0f);
		world_view_settings.camera_wheel_speed			= math::clamp(world_view_settings.camera_wheel_speed, 0.0f, 100.0f);
		world_view_settings.framing_guides.mask_opacity = math::clamp(world_view_settings.framing_guides.mask_opacity, 0.0f, 1.0f);
	}

	bool editor_settings_t::save_with_project(const editor_project_settings_data_t& project_settings, const editor_settings_configurable_t& editor_settings) const
	{
		const editor_project_t& project			 = editor_project_t::get();
		const string_t&			editor_path		 = editor_directories_t::get_editor_settings();
		string_t				project_contents = {};
		string_t				editor_contents	 = {};

		try
		{
			nlohmann::json project_json = {};
			nlohmann::json editor_json	= {};
			project_json["settings"]	= reflected_to_json(project_settings);
			editor_upgrader_t::write_project_wire_versions(project_json);
			project_json["layout"] = project.layout;
			write_settings(editor_json, *this, editor_settings);
			project_contents = project_json.dump(4);
			editor_contents	 = editor_json.dump(4);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize settings for project {0}: {1}", project._runtime.path, error.what());
			return false;
		}

		const serialized_file_t files[] = {
			{
				.contents = project_contents,
				.path	  = project._runtime.path.c_str(),
			},
			{
				.contents = editor_contents,
				.path	  = editor_path.c_str(),
			},
		};

		return serializer_t::write_files_transactional({.data = files, .size = std::size(files)});
	}

	bool editor_settings_t::save()
	{
		const string_t settings = editor_directories_t::get_editor_settings();
		string_t	   data		= {};

		try
		{
			const nlohmann::json json_data = *this;

			data = json_data.dump(4);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to serialize editor settings {0}: {1}", settings, error.what());
			return false;
		}

		if (!serializer_t::write_to_file(settings.c_str(), string_view_t(data.data(), data.size())))
		{
			SFG_ERR("failed to write editor settings {0}", settings);
			return false;
		}

		return true;
	}
}

namespace sfg
{
	editor_settings_reflection_t::editor_settings_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name		  = "editor_settings_configurable_t",
			.display_name = "Editor",
			.fields =
				{
					{
						.name		  = "world_view_settings",
						.display_name = "World View Settings",
						.sub_type_id  = type_id_t<editor_world_view_settings_t>::value,
						.offset		  = offsetof(editor_settings_configurable_t, world_view_settings),
						.size		  = sizeof(editor_world_view_settings_t),
						.type		  = reflected_value_type_e::object,
					},
					{.name				= "editor_ui_scale",
					 .display_name		= "Editor UI Scale",
					 .offset			= offsetof(editor_settings_configurable_t, editor_ui_scale),
					 .size				= sizeof(f32),
					 .flags				= reflected_field_flag_clamped,
					 .min_clamp			= 0.1f,
					 .max_clamp			= 8.0f,
					 .clamp_granularity = 0.1f,
					 .type				= reflected_value_type_e::f32},
				},
			.type_id   = type_id_t<editor_settings_configurable_t>::value,
			.size	   = sizeof(editor_settings_configurable_t),
			.alignment = alignof(editor_settings_configurable_t),
		});
	}

	void to_json(nlohmann::json& j, const editor_import_settings_t& settings)
	{
		j["texture"] = reflected_to_json(settings.texture);
		j["audio"]	 = reflected_to_json(settings.audio);
		j["cubemap"] = reflected_to_json(settings.cubemap);
		j["glb"]	 = reflected_to_json(settings.glb);
	}

	void from_json(const nlohmann::json& j, editor_import_settings_t& settings)
	{
		reflected_from_json(j, "texture", settings.texture);
		reflected_from_json(j, "audio", settings.audio);
		reflected_from_json(j, "cubemap", settings.cubemap);
		reflected_from_json(j, "glb", settings.glb);
	}

	void to_json(nlohmann::json& j, const editor_panel_window_size_t& size)
	{
		j["width"]	= size.width;
		j["height"] = size.height;
	}

	void from_json(const nlohmann::json& j, editor_panel_window_size_t& size)
	{
		size.width	= j.value<f32>("width", 0.0f);
		size.height = j.value<f32>("height", 0.0f);
	}

	void editor_settings_t::record_recent_project(const char* path)
	{
		if (path == nullptr || path[0] == '\0')
			return;

		string_t normalized = path;
		file_system_t::fix_path(normalized);

		for (size_t i = 0; i < recent_projects.size(); ++i)
		{
			if (recent_projects[i].path == normalized)
			{
				recent_projects.erase(recent_projects.begin() + i);
				break;
			}
		}

		const editor_recent_project_t entry{
			.path		 = normalized,
			.last_opened = static_cast<i64>(std::time(nullptr)),
		};

		recent_projects.insert(recent_projects.begin(), entry);

		if (recent_projects.size() > RECENT_PROJECTS_MAX)
			recent_projects.resize(RECENT_PROJECTS_MAX);

		last_project_path = normalized;
	}

	void editor_settings_t::remove_recent_project(const char* path)
	{
		if (path == nullptr || path[0] == '\0')
			return;

		string_t normalized = path;
		file_system_t::fix_path(normalized);

		for (size_t i = 0; i < recent_projects.size(); ++i)
		{
			if (recent_projects[i].path == normalized)
			{
				recent_projects.erase(recent_projects.begin() + i);
				break;
			}
		}

		if (last_project_path == normalized)
			last_project_path.resize(0);
	}

	void to_json(nlohmann::json& j, const editor_recent_project_t& project)
	{
		j["path"]		 = project.path;
		j["last_opened"] = project.last_opened;
	}

	void from_json(const nlohmann::json& j, editor_recent_project_t& project)
	{
		project.path		= j.value<string_t>("path", {});
		project.last_opened = j.value<i64>("last_opened", 0);
	}

	void to_json(nlohmann::json& j, const editor_settings_t& settings)
	{
		write_settings(j, settings, settings.configurable);
	}

	void from_json(const nlohmann::json& j, editor_settings_t& settings)
	{
		settings.import = j.value("import", editor_import_settings_t{});
		settings.import_options.clear();

		if (j.contains("import_options") && j["import_options"].is_object())
		{
			for (const auto& item : j["import_options"].items())
			{
				if (item.value().is_object())
					settings.import_options[item.key()] = item.value().dump();
			}
		}

		reflected_from_json(j, "project_cook", settings.project_cook);
		settings.configurable = {};
		reflected_from_json(j, "configurable", settings.configurable);
		settings.configurable.normalize();
		settings.last_project_path			  = j.value<string_t>("project_path", {});
		settings.recent_projects			  = j.value<vector_t<editor_recent_project_t>>("recent_projects", {});
		settings.texture_preview_channel_mask = static_cast<u8>(j.value<u32>("texture_preview_channel_mask", 0x0Fu) & 0x0Fu);
		settings.panel_window_sizes.clear();

		if (j.contains("panel_window_sizes") && j.at("panel_window_sizes").is_object())
		{
			for (const auto& item : j.at("panel_window_sizes").items())
			{
				u64 key = 0;

				if (!string_util::to_big_uint(item.key(), key) || key == NULL_SID)
					continue;

				settings.panel_window_sizes[static_cast<sid_t>(key)] = item.value().get<editor_panel_window_size_t>();
			}
		}
	}
}
