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
#include "editor/ui/widgets/outliner/editor_widget_outliner.hpp"
#include "editor/world/editor_world_edit_context.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/ui/widgets/editor_widgets_icon_button.hpp"
#include "editor/ui/widgets/outliner/editor_widget_outliner_internal.hpp"
#include <sfg/core/math/rectf.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	bool editor_widget_outliner_t::is_entity_expanded(entity_id_t entity) const
	{
		if (entity == NULL_ENTITY_ID || _edit_world.is_null())
			return false;

		const world_t& world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		return editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().is_entity_expanded(world.get_entity_guid(entity));
	}

	bool editor_widget_outliner_t::is_entity_selected(entity_id_t entity) const
	{
		if (_edit_world.is_null())
			return false;

		const span_t<const entity_id_t> selected = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().get_selected_entities();
		if (entity == NULL_ENTITY_ID || selected.size == 0)
			return false;
		return std::find(selected.data, selected.data + selected.size, entity) != selected.data + selected.size;
	}

	bool editor_widget_outliner_t::is_folder_selected(editor_world_folder_handle_t folder) const
	{
		if (folder.is_null())
			return false;

		return std::find(_selected_folders.begin(), _selected_folders.end(), folder) != _selected_folders.end();
	}

	bool editor_widget_outliner_t::is_create_enabled() const
	{
		if (_edit_world.is_null())
			return false;

		const editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		return editor_world->get_edit_context().get_selected_entities().size <= 1 && (_action_menu_entity == NULL_ENTITY_ID || editor_world->get_edit_context().is_entity_child_insertion_allowed(editor_world->get_world(), _action_menu_entity));
	}

	bool editor_widget_outliner_t::can_reparent_entities(const vector_t<editor_entity_payload_t>& entities, entity_id_t parent) const
	{
		if (entities.empty())
			return false;

		if (_edit_world.is_null())
			return false;

		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		world_t&		world		 = editor_world->get_world();
		if (parent != NULL_ENTITY_ID && !world.is_alive(parent))
			return false;
		if (parent != NULL_ENTITY_ID && !editor_world->get_edit_context().is_entity_child_insertion_allowed(world, parent))
			return false;

		for (const editor_entity_payload_t& payload_entity : entities)
		{
			if (!(payload_entity.world == _edit_world) || payload_entity.entity == NULL_ENTITY_ID || !world.is_alive(payload_entity.entity))
				return false;
			if (!editor_world->get_edit_context().is_entity_mutation_allowed(world, payload_entity.entity))
				return false;
			if (payload_entity.entity == parent)
				return false;

			for (entity_id_t cur = parent; cur != NULL_ENTITY_ID; cur = world.get_entity_parent(cur))
			{
				if (cur == payload_entity.entity)
					return false;
			}
		}
		return true;
	}

	size_t editor_widget_outliner_t::find_visible_entity_index(entity_id_t entity) const
	{
		const vector_t<editor_outliner_row_t>& rows = _outliner_rows;

		for (size_t i = 0; i < _visible_entity_count && i < rows.size(); ++i)
		{
			if (rows[i].type == editor_outliner_item_type_e::entity && rows[i].entity == entity)
				return i;
		}

		return SIZE_MAX;
	}

	size_t editor_widget_outliner_t::find_visible_folder_index(editor_world_folder_handle_t folder) const
	{
		const vector_t<editor_outliner_row_t>& rows = _outliner_rows;

		for (size_t i = 0; i < _visible_entity_count && i < rows.size(); ++i)
		{
			if (rows[i].type == editor_outliner_item_type_e::folder && rows[i].folder_handle == folder)
				return i;
		}

		return SIZE_MAX;
	}

	size_t editor_widget_outliner_t::find_visible_anchor_index() const
	{
		if (_selection_anchor_type == editor_outliner_item_type_e::folder)
			return _selection_anchor_folder.is_null() ? SIZE_MAX : find_visible_folder_index(_selection_anchor_folder);

		return _selection_anchor_entity == NULL_ENTITY_ID ? SIZE_MAX : find_visible_entity_index(_selection_anchor_entity);
	}

	const editor_outliner_item_t* editor_widget_outliner_t::find_outliner_item(entity_id_t entity) const
	{
		for (const editor_outliner_item_t& item : _outliner_items)
		{
			if (item.type == editor_outliner_item_type_e::entity && item.entity == entity)
				return &item;
		}

		return nullptr;
	}

	const editor_outliner_row_t* editor_widget_outliner_t::find_row_by_widget(ui::widget_id_t id, bool match_fold_icon) const
	{
		const vector_t<editor_outliner_row_t>& rows = _outliner_rows;
		for (u32 i = 0; i < _visible_entity_count && i < rows.size(); ++i)
		{
			const editor_outliner_row_t& row = rows[i];
			if (row.root == id || row.label == id || row.type_icon == id || row.type_icon_text == id || row.lock_button->get_root() == id || row.disable_button->get_root() == id || (match_fold_icon && (row.fold_icon == id || row.fold_icon_text == id)))
				return &row;
		}
		return nullptr;
	}

	const editor_outliner_row_t* editor_widget_outliner_t::find_row_by_pos(const vec2f_t& pos) const
	{
		const ui::layout_tree_t&			   tree = _ui->get_tree();
		const vector_t<editor_outliner_row_t>& rows = _outliner_rows;
		for (u32 i = 0; i < _visible_entity_count && i < rows.size(); ++i)
		{
			const editor_outliner_row_t& row = rows[i];
			const ui::layout_out_t&		 out = tree.out(row.root);
			if (rectf_t{out.pos.x, out.pos.y, out.size.x, out.size.y}.contains(pos))
				return &row;
		}
		return nullptr;
	}

	const editor_outliner_row_t* editor_widget_outliner_t::find_row_by_entity(entity_id_t entity) const
	{
		const size_t row_index = find_visible_entity_index(entity);

		if (row_index == SIZE_MAX)
			return nullptr;

		return &_outliner_rows[row_index];
	}

	const editor_outliner_row_t* editor_widget_outliner_t::find_row_by_folder(editor_world_folder_handle_t folder) const
	{
		const vector_t<editor_outliner_row_t>& rows = _outliner_rows;
		for (u32 i = 0; i < _visible_entity_count && i < rows.size(); ++i)
		{
			const editor_outliner_row_t& row = rows[i];
			if (row.type == editor_outliner_item_type_e::folder && row.folder_handle == folder)
				return &row;
		}
		return nullptr;
	}

}
