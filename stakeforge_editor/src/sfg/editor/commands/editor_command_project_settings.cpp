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
#include "editor/commands/editor_command_project_settings.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/commands/editor_command_snapshot.hpp"
#include "editor/editor_project.hpp"
#include "editor/editor_world_controller.hpp"
#include <sfg/core/io/log.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>

namespace sfg
{
	namespace
	{
		using settings_snapshot_t = editor_command_snapshot_t<editor_command_project_settings_data_t>;

		template <bool undo> bool apply_and_save_project_settings(editor_command_system_t& system, editor_command_t& command)
		{
			const settings_snapshot_t&			   snapshot = system.get_payload_as<settings_snapshot_t>(command);
			editor_command_project_settings_data_t settings = *snapshot.get(system.get_aux_data(), undo);
			settings.project.normalize();
			settings.editor.normalize();

			if (!editor_settings_t::get().save_with_project(settings.project, settings.editor))
				return false;

			editor_command_project_settings_t::apply(settings);
			return true;
		}

		bool project_settings_cleanup(editor_command_system_t& system, editor_command_t& command)
		{
			system.get_payload_as<settings_snapshot_t>(command).destroy(system.get_aux_data());
			return true;
		}
	}

	editor_command_project_settings_data_t editor_command_project_settings_t::read()
	{
		return {
			.project = editor_project_t::get().settings,
			.editor	 = editor_settings_t::get().configurable,
		};
	}

	void editor_command_project_settings_t::apply(const editor_command_project_settings_data_t& settings)
	{
		editor_project_t& project = editor_project_t::get();
		project.settings		  = settings.project;
		project.settings.normalize();
		engine_runtime_t::get().update_project_settings(project.settings.project_settings);

		editor_settings_t::get().configurable = settings.editor;
		editor_settings_t::get().configurable.normalize();

		const world_physics_config_t physics_config = project.settings.project_settings.physics.make_runtime_config(project.settings.project_settings.world_physics_rate, project.settings.project_settings.max_sim_steps);
		editor_world_controller_t::get().update_physics_settings(physics_config.collision_masks, physics_config.active_collision_layers, physics_config.physics_rate, physics_config.max_sub_steps, physics_config.kinematic_sensors_collide_with_non_dynamic);
	}

	bool editor_command_project_settings_t::edit(const editor_command_project_settings_data_t& previous, const editor_command_project_settings_data_t& post)
	{
		if (previous == post)
			return true;

		editor_command_system_t&  system  = editor_command_system_t::get();
		const settings_snapshot_t payload = settings_snapshot_t::capture(system.get_aux_data(), previous, post);

		const editor_command_issue_desc_t desc{
			.undo		= apply_and_save_project_settings<true>,
			.redo		= apply_and_save_project_settings<false>,
			.cleanup	= project_settings_cleanup,
			.debug_name = "Edit Project Settings",
			.type		= editor_command_type_e::project_settings_edit,
		};

		const editor_command_handle_t handle = system.issue_command(desc, payload);

		if (handle.is_null())
		{
			SFG_ERR("failed to issue project settings edit command");

			return false;
		}

		return true;
	}
}
