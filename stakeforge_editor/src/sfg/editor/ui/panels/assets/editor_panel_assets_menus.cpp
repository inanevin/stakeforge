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
#include "editor/ui/panels/assets/editor_panel_assets.hpp"
#include "editor/ui/panels/assets/editor_panel_assets_internal.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/assets/editor_asset_manager.hpp"

#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	namespace
	{
		editor_action_menu_row_desc_t ASSETS_ACTION_MENU_ANIMATION_ROWS[] = {
			{
				.text	 = "Animation Library",
				.command = assets_action_menu_create_animation_library,
			},
		};

		editor_action_menu_row_desc_t ASSETS_ACTION_MENU_SHADER_ROWS[] = {
			{.text = "Lit Shader", .command = assets_action_menu_create_lit_shader},
			{.text = "Unlit Shader", .command = assets_action_menu_create_unlit_shader},
			{.text = "UI Shader", .command = assets_action_menu_create_ui_shader},
			{.text = "UI Text Shader", .command = assets_action_menu_create_ui_text_shader},
			{.text = "UI Texture Shader", .command = assets_action_menu_create_ui_texture_shader},
			{.text = "Skybox Shader", .command = assets_action_menu_create_skybox_shader},
			{.text = "Sprite Lit Shader", .command = assets_action_menu_create_sprite_lit_shader},
			{.text = "Sprite Unlit Shader", .command = assets_action_menu_create_sprite_unlit_shader},
			{.text = "Line Shader", .command = assets_action_menu_create_line_shader},
			{.text = "Particle Shader", .command = assets_action_menu_create_particle_shader},
			{
				.text	 = "Custom Shader",
				.command = assets_action_menu_create_custom_shader,
			},
		};

		editor_action_menu_row_desc_t ASSETS_ACTION_MENU_MATERIAL_ROWS[] = {
			{.text = "Opaque Material", .command = assets_action_menu_create_opaque_material},
			{.text = "Opaque Unlit Material", .command = assets_action_menu_create_opaque_unlit_material},
			{.text = "Transparent Material", .command = assets_action_menu_create_transparent_material},
			{.text = "Transparent Unlit Material", .command = assets_action_menu_create_transparent_unlit_material},
			{.text = "Skybox Material", .command = assets_action_menu_create_skybox_material},
			{.text = "Sprite Lit Material", .command = assets_action_menu_create_sprite_lit_material},
			{.text = "Sprite Unlit Material", .command = assets_action_menu_create_sprite_unlit_material},
			{.text = "Line Material", .command = assets_action_menu_create_line_material},
			{.text = "Particle Material", .command = assets_action_menu_create_particle_material},
		};

		editor_action_menu_row_desc_t ASSETS_ACTION_MENU_PHYSICS_ROWS[] = {
			{.text = "Physical Material", .command = assets_action_menu_create_physical_material},
			{.text = "Ragdoll", .command = assets_action_menu_create_ragdoll},
		};

		editor_action_menu_row_desc_t ASSETS_ACTION_MENU_CREATE_ROWS[] = {
			{.text = "Folder", .command = assets_action_menu_create_folder},
			{.text = "World", .command = assets_action_menu_create_world},
			{
				.text	 = "Curve",
				.command = assets_action_menu_create_curve,
			},
			{
				.text	 = "Texture Sampler",
				.command = assets_action_menu_create_texture_sampler,
			},
			{.text = "Animation", .children = ASSETS_ACTION_MENU_ANIMATION_ROWS, .child_count = static_cast<u16>(sizeof(ASSETS_ACTION_MENU_ANIMATION_ROWS) / sizeof(ASSETS_ACTION_MENU_ANIMATION_ROWS[0]))},
			{
				.text		 = "Material",
				.children	 = ASSETS_ACTION_MENU_MATERIAL_ROWS,
				.child_count = static_cast<u16>(sizeof(ASSETS_ACTION_MENU_MATERIAL_ROWS) / sizeof(ASSETS_ACTION_MENU_MATERIAL_ROWS[0])),
			},
			{
				.text		 = "Shader",
				.children	 = ASSETS_ACTION_MENU_SHADER_ROWS,
				.child_count = static_cast<u16>(sizeof(ASSETS_ACTION_MENU_SHADER_ROWS) / sizeof(ASSETS_ACTION_MENU_SHADER_ROWS[0])),
			},
			{.text = "Physics", .children = ASSETS_ACTION_MENU_PHYSICS_ROWS, .child_count = static_cast<u16>(sizeof(ASSETS_ACTION_MENU_PHYSICS_ROWS) / sizeof(ASSETS_ACTION_MENU_PHYSICS_ROWS[0]))},
		};

		enum assets_action_menu_row_e : u8
		{
			assets_action_menu_row_create = 0,
			assets_action_menu_row_import,
			assets_action_menu_row_import_orm_texture,
			assets_action_menu_row_import_sprite,
			assets_action_menu_row_delete,
			assets_action_menu_row_duplicate,
			assets_action_menu_row_rename,
			assets_action_menu_row_toggle_favourite,
			assets_action_menu_row_open_directory,
			assets_action_menu_row_count,
		};

		editor_action_menu_row_desc_t ASSETS_ACTION_MENU_ROWS[] = {
			{.text = "Create", .children = ASSETS_ACTION_MENU_CREATE_ROWS, .child_count = static_cast<u16>(sizeof(ASSETS_ACTION_MENU_CREATE_ROWS) / sizeof(ASSETS_ACTION_MENU_CREATE_ROWS[0]))},
			{.text = "Import", .command = assets_action_menu_import},
			{.text = "Import ORM Texture", .command = assets_action_menu_import_orm_texture},
			{.text = "Import Sprite", .command = assets_action_menu_import_sprite},
			{.text = "Delete", .shortcut = "DEL", .command = assets_action_menu_delete},
			{.text = "Duplicate", .shortcut = "CTRL+D", .command = assets_action_menu_duplicate},
			{.text = "Rename", .shortcut = "F2", .command = assets_action_menu_rename},
			{.text = "Toggle Favourite", .icon = ICON_STAR, .command = assets_action_menu_toggle_favourite, .has_icon_color = true},
			{.text = "Open In OS", .command = assets_action_menu_open_directory},
		};

		static_assert(sizeof(ASSETS_ACTION_MENU_ROWS) / sizeof(ASSETS_ACTION_MENU_ROWS[0]) == assets_action_menu_row_count);

		editor_action_menu_row_desc_t ASSETS_ITEM_ACTION_MENU_ROWS[] = {
			{.text = "Rename", .shortcut = "F2", .command = assets_item_action_menu_rename},
			{.text = "Check Integrity", .command = assets_item_action_menu_check_integrity},
			{.text = "Fix Integrity", .command = assets_item_action_menu_fix_integrity},
			{.text = "Duplicate", .shortcut = "CTRL+D", .command = assets_item_action_menu_duplicate},
			{.text = "Delete", .shortcut = "DEL", .command = assets_item_action_menu_delete},
			{.text = "Show in OS", .command = assets_item_action_menu_open_directory},
			{.text = "Toggle Favourite", .icon = ICON_STAR, .command = assets_item_action_menu_toggle_favourite, .has_icon_color = true},
			{.text = "Create Ragdoll", .command = assets_item_action_menu_create_ragdoll},
		};
	}

	void editor_panel_assets_t::open_filter_popup()
	{
		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		editor_popup_item_desc_t items[] = {
			{.text = "All", .id = ASSETS_FILTER_ID_ALL, .selected = !_favourites_only},
			{.text = "Favourites", .id = ASSETS_FILTER_ID_FAVOURITES, .selected = _favourites_only},
		};

		const editor_theme_t&	theme = editor_theme_t::get();
		const ui::layout_out_t& out	  = _ui->get_tree().out(_filter_button.get_root());

		editor_popup_desc_t desc = {};
		desc.items				 = items;
		desc.item_count			 = static_cast<u16>(sizeof(items) / sizeof(items[0]));
		desc.pos				 = {out.pos.x, out.pos.y + out.size.y + theme.item_spacing};
		desc.width				 = theme.item_width;
		desc.pressed			 = on_filter_popup_pressed;
		desc.user_data			 = this;
		popup->request_popup(desc);
	}

	void editor_panel_assets_t::open_action_menu(const vec2f_t& pos, bool allow_folder_actions)
	{
		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		_create_asset_popup_command						 = 0;
		_create_folder_popup_pending					 = false;
		_action_menu_pos								 = pos;
		const editor_asset_manager_t&	 asset_manager	 = editor_asset_manager_t::get();
		const editor_asset_tree_t&		 tree			 = asset_manager.get_asset_tree();
		const editor_asset_node_handle_t root_handle	 = asset_manager.get_root_node();
		const bool						 folder_context	 = !_selected_folder_hashes.empty() && !_selected_folder_node.is_null() && tree.is_valid(_selected_folder_node) && !(_selected_folder_node == root_handle);
		const bool						 folder_actions	 = allow_folder_actions && folder_context;
		const bool						 multi_selected	 = _selected_folder_hashes.size() > 1;
		const bool						 import_disabled = _selected_folder_node.is_null();

		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_create].disabled				= multi_selected;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_import].disabled				= import_disabled;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_import_orm_texture].disabled = import_disabled;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_import_sprite].disabled		= import_disabled;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_delete].disabled				= !folder_actions;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_duplicate].disabled			= !folder_actions;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_rename].disabled				= !folder_actions || multi_selected;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_toggle_favourite].disabled	= !folder_actions;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_toggle_favourite].icon_color = editor_theme_t::get().color_accent1;
		ASSETS_ACTION_MENU_ROWS[assets_action_menu_row_open_directory].disabled		= !folder_context || multi_selected;

		editor_action_menu_desc_t desc = {};
		desc.rows					   = ASSETS_ACTION_MENU_ROWS;
		desc.row_count				   = static_cast<u16>(sizeof(ASSETS_ACTION_MENU_ROWS) / sizeof(ASSETS_ACTION_MENU_ROWS[0]));
		desc.pos					   = pos;
		desc.style					   = make_default_action_menu_style(editor_theme_t::get());
		desc.command_fn				   = on_action_menu_command;
		desc.command_user_data		   = this;
		desc.closed_fn				   = on_action_menu_closed;
		desc.closed_user_data		   = this;
		menu->request_action_menu(desc);
	}

	void editor_panel_assets_t::open_asset_action_menu(const vec2f_t& pos)
	{
		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		_create_asset_popup_command				   = 0;
		_create_folder_popup_pending			   = false;
		const editor_asset_tree_t& tree			   = editor_asset_manager_t::get().get_asset_tree();
		const bool				   is_asset_node   = !_selected_asset_node.is_null() && tree.is_valid(_selected_asset_node) && tree.value(_selected_asset_node).type == editor_asset_node_type_e::asset;
		const bool				   is_file_node	   = !_selected_asset_node.is_null() && tree.is_valid(_selected_asset_node) && (tree.value(_selected_asset_node).type == editor_asset_node_type_e::file);
		const bool				   multi_selected  = _selected_asset_nodes.size() > 1;
		const editor_asset_t*	   selected_asset  = is_asset_node ? editor_asset_manager_t::get().find_asset(tree.value(_selected_asset_node).asset_id) : nullptr;
		ASSETS_ITEM_ACTION_MENU_ROWS[0].disabled   = multi_selected;
		ASSETS_ITEM_ACTION_MENU_ROWS[1].disabled   = multi_selected || selected_asset == nullptr;
		ASSETS_ITEM_ACTION_MENU_ROWS[2].disabled   = multi_selected || selected_asset == nullptr || selected_asset->status == editor_asset_status_e::ok;
		ASSETS_ITEM_ACTION_MENU_ROWS[3].disabled   = !is_asset_node;
		ASSETS_ITEM_ACTION_MENU_ROWS[5].disabled   = multi_selected;
		ASSETS_ITEM_ACTION_MENU_ROWS[6].disabled   = is_file_node;
		ASSETS_ITEM_ACTION_MENU_ROWS[6].icon_color = editor_theme_t::get().color_accent1;

		ASSETS_ITEM_ACTION_MENU_ROWS[std::size(ASSETS_ITEM_ACTION_MENU_ROWS) - 1].disabled = multi_selected || selected_asset == nullptr || selected_asset->asset_type != editor_asset_type_e::skeleton;

		editor_action_menu_desc_t desc = {};
		desc.rows					   = ASSETS_ITEM_ACTION_MENU_ROWS;
		desc.row_count				   = static_cast<u16>(sizeof(ASSETS_ITEM_ACTION_MENU_ROWS) / sizeof(ASSETS_ITEM_ACTION_MENU_ROWS[0]));
		desc.pos					   = pos;
		desc.style					   = make_default_action_menu_style(editor_theme_t::get());
		desc.command_fn				   = on_asset_action_menu_command;
		desc.command_user_data		   = this;
		desc.closed_fn				   = on_action_menu_closed;
		desc.closed_user_data		   = this;
		menu->request_action_menu(desc);
	}

}
