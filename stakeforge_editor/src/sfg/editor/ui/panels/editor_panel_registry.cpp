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

#include "editor/ui/panels/editor_panel_registry.hpp"
#include "editor/ui/panels/animation_library/editor_panel_animation_library.hpp"
#include "editor/ui/panels/editor_panel_animation.hpp"
#include "editor/ui/panels/editor_panel_assets.hpp"
#include "editor/ui/panels/editor_panel_entities.hpp"
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/ui/panels/editor_panel_project_settings.hpp"
#include "editor/ui/panels/editor_panel_ragdoll_viewer.hpp"
#include "editor/ui/panels/editor_panel_resources.hpp"
#include "editor/ui/panels/editor_panel_skeleton_viewer.hpp"
#include "editor/ui/panels/editor_panel_texture_packer.hpp"
#include "editor/ui/panels/editor_panel_types.hpp"
#include "editor/ui/panels/editor_panel_world.hpp"
#include "editor/ui/panels/widget_editor/editor_panel_widget_editor.hpp"
#include "editor/ui/panels/log/editor_panel_log.hpp"
#include "editor/editor_surface_controller.hpp"
#include <sfg/core/io/assert.hpp>

namespace sfg
{
	editor_panel_registry_t& editor_panel_registry_t::get()
	{
		static editor_panel_registry_t s_instance = {};

		return s_instance;
	}

	void editor_panel_registry_t::init()
	{
		_descriptors.clear();
		_order.resize(0);
		_descriptors.reserve(16);
		_order.reserve(16);
		_revision = 0;

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_entities_t(); },
			.type_id		= EDITOR_PANEL_TYPE_ENTITIES,
			.menu_order		= -80,
			.display_name	= "Entities",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_assets_t(); },
			.type_id		= EDITOR_PANEL_TYPE_ASSETS,
			.menu_order		= -70,
			.display_name	= "Assets",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_log_t(); },
			.type_id		= EDITOR_PANEL_TYPE_LOG,
			.menu_order		= -60,
			.display_name	= "Log",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_world_t(); },
			.type_id		= EDITOR_PANEL_TYPE_WORLD,
			.menu_order		= -50,
			.display_name	= "World",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_inspector_t(); },
			.type_id		= EDITOR_PANEL_TYPE_INSPECTOR,
			.menu_order		= -40,
			.display_name	= "Inspector",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn				   = [](void* user_data) -> editor_panel_t* { return new editor_panel_animation_t(); },
			.type_id				   = EDITOR_PANEL_TYPE_ANIMATION,
			.menu_order				   = -30,
			.display_name			   = "Animation",
			.menu_placement			   = editor_panel_menu_placement_e::raw,
			.allows_multiple_instances = true,
		});

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_resources_t(); },
			.type_id		= EDITOR_PANEL_TYPE_RESOURCES,
			.menu_order		= -20,
			.display_name	= "Resources",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_project_settings_t(); },
			.type_id		= EDITOR_PANEL_TYPE_PROJECT_SETTINGS,
			.menu_order		= -10,
			.display_name	= "Project Settings",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn		= [](void* user_data) -> editor_panel_t* { return new editor_panel_texture_packer_t(); },
			.type_id		= EDITOR_PANEL_TYPE_TEXTURE_PACKER,
			.menu_order		= -5,
			.display_name	= "Texture Packer",
			.menu_placement = editor_panel_menu_placement_e::raw,
		});

		register_descriptor({
			.create_fn				   = [](void* user_data) -> editor_panel_t* { return new editor_panel_skeleton_viewer_t(); },
			.type_id				   = EDITOR_PANEL_TYPE_SKELETON_VIEWER,
			.display_name			   = "Skeleton Viewer",
			.menu_placement			   = editor_panel_menu_placement_e::none,
			.allows_multiple_instances = true,
		});

		register_descriptor({
			.create_fn				   = [](void* user_data) -> editor_panel_t* { return new editor_panel_ragdoll_viewer_t(); },
			.type_id				   = EDITOR_PANEL_TYPE_RAGDOLL_VIEWER,
			.display_name			   = "Ragdoll Viewer",
			.menu_placement			   = editor_panel_menu_placement_e::none,
			.allows_multiple_instances = true,
		});

		register_descriptor({
			.create_fn				   = [](void* user_data) -> editor_panel_t* { return new editor_panel_animation_library_t(); },
			.type_id				   = EDITOR_PANEL_TYPE_ANIMATION_LIBRARY,
			.display_name			   = "Animation Library",
			.menu_placement			   = editor_panel_menu_placement_e::none,
			.allows_multiple_instances = true,
		});

		register_descriptor({
			.create_fn				   = [](void* user_data) -> editor_panel_t* { return new editor_panel_widget_editor_t(); },
			.type_id				   = EDITOR_PANEL_TYPE_WIDGET_EDITOR,
			.display_name			   = "Widget Editor",
			.menu_placement			   = editor_panel_menu_placement_e::none,
			.allows_multiple_instances = true,
		});
	}

	void editor_panel_registry_t::uninit()
	{
		_descriptors.clear();
		_order.clear();
		_revision = 0;
	}

	void editor_panel_registry_t::register_descriptor(editor_panel_descriptor_t descriptor)
	{
		SFG_ASSERT(descriptor.type_id != NULL_SID);
		SFG_ASSERT(descriptor.create_fn != nullptr);
		SFG_ASSERT(descriptor.display_name[0] != '\0');
		SFG_ASSERT(descriptor.menu_placement != editor_panel_menu_placement_e::dropdown || descriptor.menu_category[0] != '\0');
		SFG_ASSERT(_descriptors.find(descriptor.type_id) == _descriptors.end());

		const sid_t type_id = descriptor.type_id;
		_descriptors.emplace(type_id, descriptor);
		_order.push_back(type_id);
		++_revision;
	}

	void editor_panel_registry_t::unregister_descriptor(sid_t type_id)
	{
		SFG_ASSERT(type_id != NULL_SID);

		const auto it = _descriptors.find(type_id);

		if (it == _descriptors.end())
			return;

		if (!editor_surface_controller_t::get().is_empty())
			editor_surface_controller_t::get().close_panels_of_type(type_id);

		_descriptors.erase(it);

		const auto order_it = std::find(_order.begin(), _order.end(), type_id);

		if (order_it != _order.end())
			_order.erase(order_it);

		++_revision;
	}

	editor_panel_t* editor_panel_registry_t::create_panel(sid_t type_id) const
	{
		const editor_panel_descriptor_t* desc = find_descriptor(type_id);

		if (desc == nullptr)
			return nullptr;

		editor_panel_t* panel = desc->create_fn(desc->user_data);

		if (panel == nullptr)
			return nullptr;

		panel->set_type(type_id);

		if (panel->get_title() == nullptr || panel->get_title()[0] == '\0')
			panel->set_title(desc->display_name);

		if (panel->get_icon() == nullptr && desc->icon[0] != '\0')
			panel->set_icon(desc->icon);

		return panel;
	}

	void editor_panel_registry_t::destroy_panel(editor_panel_t* panel) const
	{
		SFG_ASSERT(panel != nullptr);

		const editor_panel_descriptor_t* desc = find_descriptor(panel->get_type());

		if (desc != nullptr && desc->destroy_fn != nullptr)
			desc->destroy_fn(panel, desc->user_data);
		else
			delete panel;
	}

	const editor_panel_descriptor_t* editor_panel_registry_t::find_descriptor(sid_t type_id) const
	{
		if (type_id == NULL_SID)
			return nullptr;

		const auto it = _descriptors.find(type_id);
		return it != _descriptors.end() ? &it->second : nullptr;
	}
}
