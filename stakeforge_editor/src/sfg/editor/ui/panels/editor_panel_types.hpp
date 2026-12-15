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

namespace sfg
{
	inline constexpr sid_t EDITOR_PANEL_TYPE_ENTITIES		   = "entities"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_LOG			   = "log"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_WORLD			   = "world"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_INSPECTOR		   = "inspector"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_ANIMATION		   = "animation"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_RESOURCES		   = "resources"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_PROJECT_SETTINGS  = "project_settings"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_SKELETON_VIEWER   = "skeleton_viewer"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_RAGDOLL_VIEWER	   = "ragdoll_viewer"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_ANIMATION_LIBRARY = "animation_library"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_ASSETS			   = "assets"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_TEXTURE_PACKER	   = "texture_packer"_hs;
	inline constexpr sid_t EDITOR_PANEL_TYPE_WIDGET_EDITOR	   = "widget_editor"_hs;
}
