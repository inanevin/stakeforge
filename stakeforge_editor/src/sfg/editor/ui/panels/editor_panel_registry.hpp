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

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/data/hash_map.hpp>
#include <sfg/core/data/vector.hpp>

namespace sfg
{
	class editor_panel_t;

	using editor_panel_create_fn  = editor_panel_t* (*)(void* user_data);
	using editor_panel_destroy_fn = void (*)(editor_panel_t* panel, void* user_data);
	using editor_panel_menu_fn	  = void (*)(sid_t type_id, void* user_data);

	enum class editor_panel_menu_placement_e : u8
	{
		none,
		raw,
		dropdown,
	};

	struct SFG_EDITOR_API editor_panel_descriptor_t
	{
		editor_panel_create_fn		  create_fn					= nullptr;
		editor_panel_destroy_fn		  destroy_fn				= nullptr;
		editor_panel_menu_fn		  on_menu_click				= nullptr;
		void*						  user_data					= nullptr;
		sid_t						  type_id					= NULL_SID;
		i32							  menu_order				= 0;
		char						  display_name[64]			= {};
		char						  menu_category[64]			= {}; // submenu name under View -> Panels when menu_placement is dropdown
		char						  icon[16]					= {};
		editor_panel_menu_placement_e menu_placement			= editor_panel_menu_placement_e::none;
		bool						  allows_multiple_instances = false;
	};

	class SFG_EDITOR_API editor_panel_registry_t final
	{
	public:
		editor_panel_registry_t()										   = default;
		~editor_panel_registry_t()										   = default;
		editor_panel_registry_t(const editor_panel_registry_t&)			   = delete;
		editor_panel_registry_t& operator=(const editor_panel_registry_t&) = delete;

		static editor_panel_registry_t& get();

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init();
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void			register_descriptor(editor_panel_descriptor_t descriptor);
		void			unregister_descriptor(sid_t type_id);
		editor_panel_t* create_panel(sid_t type_id) const;
		void			destroy_panel(editor_panel_t* panel) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		const editor_panel_descriptor_t* find_descriptor(sid_t type_id) const;

		inline const hash_map_t<sid_t, editor_panel_descriptor_t>& get_descriptors() const
		{
			return _descriptors;
		}

		inline const vector_t<sid_t>& get_order() const
		{
			return _order;
		}

		inline u64 get_revision() const
		{
			return _revision;
		}

	private:
		hash_map_t<sid_t, editor_panel_descriptor_t> _descriptors = {};
		vector_t<sid_t>								 _order		  = {};
		u64											 _revision	  = 0;
	};
}
