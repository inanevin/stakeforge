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
#include "editor/ui/widgets/outliner/editor_widget_outliner_internal.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	void editor_widget_outliner_t::select_row(editor_outliner_item_type_e type, entity_id_t entity, editor_world_folder_handle_t folder, bool range_select, bool incremental_select)
	{
		editor_world_edit_context_t&	controller = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		const span_t<const entity_id_t> selected   = controller.get_selected_entities();

		frame_vector_t<entity_id_t>					 next_entities = {};
		frame_vector_t<editor_world_folder_handle_t> next_folders  = {};
		next_entities.reserve(selected.size + _visible_entity_count);
		next_folders.reserve(_selected_folders.size() + _visible_entity_count);

		for (size_t i = 0; i < selected.size; ++i)
			next_entities.push_back(selected.data[i]);

		for (editor_world_folder_handle_t selected_folder : _selected_folders)
			next_folders.push_back(selected_folder);

		const size_t anchor_index = find_visible_anchor_index();
		const size_t target_index = type == editor_outliner_item_type_e::folder ? find_visible_folder_index(folder) : find_visible_entity_index(entity);

		if (range_select && anchor_index != SIZE_MAX && target_index != SIZE_MAX)
		{
			if (!incremental_select)
			{
				next_entities.resize(0);
				next_folders.resize(0);
			}

			const vector_t<editor_outliner_row_t>& rows	 = _outliner_rows;
			const size_t						   first = std::min(anchor_index, target_index);
			const size_t						   last	 = std::max(anchor_index, target_index);

			for (size_t i = first; i <= last; ++i)
			{
				if (rows[i].type == editor_outliner_item_type_e::entity)
				{
					if (std::find(next_entities.begin(), next_entities.end(), rows[i].entity) == next_entities.end())
						next_entities.push_back(rows[i].entity);
				}
				else if (std::find(next_folders.begin(), next_folders.end(), rows[i].folder_handle) == next_folders.end())
					next_folders.push_back(rows[i].folder_handle);
			}
		}
		else if (incremental_select)
		{
			if (type == editor_outliner_item_type_e::entity)
			{
				auto it = std::find(next_entities.begin(), next_entities.end(), entity);

				if (it != next_entities.end())
					next_entities.erase(it);
				else
					next_entities.push_back(entity);
			}
			else
			{
				auto it = std::find(next_folders.begin(), next_folders.end(), folder);

				if (it != next_folders.end())
					next_folders.erase(it);
				else
					next_folders.push_back(folder);
			}

			_selection_anchor_type	 = type;
			_selection_anchor_entity = type == editor_outliner_item_type_e::entity ? entity : NULL_ENTITY_ID;
			_selection_anchor_folder = type == editor_outliner_item_type_e::folder ? folder : editor_world_folder_handle_t{};
		}
		else
		{
			next_entities.resize(0);
			next_folders.resize(0);

			if (type == editor_outliner_item_type_e::entity)
				next_entities.push_back(entity);
			else
				next_folders.push_back(folder);

			_selection_anchor_type	 = type;
			_selection_anchor_entity = type == editor_outliner_item_type_e::entity ? entity : NULL_ENTITY_ID;
			_selection_anchor_folder = type == editor_outliner_item_type_e::folder ? folder : editor_world_folder_handle_t{};
		}

		_selected_folders.resize(0);
		_selected_folders.reserve(next_folders.size());

		for (editor_world_folder_handle_t selected_folder : next_folders)
			_selected_folders.push_back(selected_folder);

		entity_id_t entity_anchor = NULL_ENTITY_ID;

		if (!next_entities.empty())
		{
			if (type == editor_outliner_item_type_e::entity && std::find(next_entities.begin(), next_entities.end(), entity) != next_entities.end())
				entity_anchor = entity;
			else if (controller.get_entity_anchor() != NULL_ENTITY_ID && std::find(next_entities.begin(), next_entities.end(), controller.get_entity_anchor()) != next_entities.end())
				entity_anchor = controller.get_entity_anchor();
			else
				entity_anchor = next_entities.back();
		}

		_updating_selection = true;
		controller.issue_entity_selection({.data = next_entities.data(), .size = next_entities.size()}, entity_anchor);
		_updating_selection = false;
	}

	void editor_widget_outliner_t::clear_selection()
	{
		if (_edit_world.is_null())
			return;

		_selected_folders.resize(0);
		_selection_anchor_type	 = editor_outliner_item_type_e::entity;
		_selection_anchor_entity = NULL_ENTITY_ID;
		_selection_anchor_folder = {};

		editor_world_edit_context_t& controller = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		_updating_selection						= true;
		controller.issue_entity_selection({}, NULL_ENTITY_ID);
		_updating_selection = false;
	}

	void editor_widget_outliner_t::select_all_visible_items()
	{
		frame_vector_t<entity_id_t> selection = {};
		selection.reserve(_visible_entity_count);
		_selected_folders.resize(0);

		const vector_t<editor_outliner_row_t>& rows = _outliner_rows;

		for (u32 i = 0; i < _visible_entity_count && i < rows.size(); ++i)
		{
			if (rows[i].type == editor_outliner_item_type_e::entity)
				selection.push_back(rows[i].entity);
			else
				_selected_folders.push_back(rows[i].folder_handle);
		}

		if (_visible_entity_count > 0 && _visible_entity_count <= rows.size())
		{
			const editor_outliner_row_t& last_row = rows[_visible_entity_count - 1];
			_selection_anchor_type				  = last_row.type;
			_selection_anchor_entity			  = last_row.type == editor_outliner_item_type_e::entity ? last_row.entity : NULL_ENTITY_ID;
			_selection_anchor_folder			  = last_row.type == editor_outliner_item_type_e::folder ? last_row.folder_handle : editor_world_folder_handle_t{};
		}
		else
		{
			_selection_anchor_type	 = editor_outliner_item_type_e::entity;
			_selection_anchor_entity = NULL_ENTITY_ID;
			_selection_anchor_folder = {};
		}

		editor_world_edit_context_t& controller = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		_updating_selection						= true;
		controller.issue_entity_selection({.data = selection.data(), .size = selection.size()}, selection.empty() ? NULL_ENTITY_ID : selection.back());
		_updating_selection = false;
	}

	void editor_widget_outliner_t::append_selected_root_entities(frame_vector_t<entity_id_t>& out_entities) const
	{
		const editor_world_t*			editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		const span_t<const entity_id_t> selected	 = editor_world->get_edit_context().get_selected_entities();
		out_entities.resize(selected.size);
		out_entities.resize(editor_world->get_edit_context().collect_selected_mutable_root_entities(editor_world->get_world(), {.data = out_entities.data(), .size = out_entities.size()}));
	}

	void editor_widget_outliner_t::append_selected_root_folders(frame_vector_t<editor_world_folder_handle_t>& out_folders) const
	{
		const editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		out_folders.reserve(_selected_folders.size());

		for (editor_world_folder_handle_t folder : _selected_folders)
		{
			if (!metadata.is_folder_valid(folder))
				continue;

			bool has_selected_parent = false;

			for (editor_world_folder_handle_t parent = metadata.get_folder(folder).parent_handle; !parent.is_null(); parent = metadata.get_folder(parent).parent_handle)
			{
				if (std::find(_selected_folders.begin(), _selected_folders.end(), parent) != _selected_folders.end())
				{
					has_selected_parent = true;
					break;
				}
			}

			if (!has_selected_parent)
				out_folders.push_back(folder);
		}
	}

	void editor_widget_outliner_t::collect_payload_entities(entity_id_t entity)
	{
		_payload_entities.resize(0);

		if (_edit_world.is_null())
			return;

		editor_world_t* editor_world = editor_world_controller_t::get().get_editor_world(_edit_world);
		world_t&		world		 = editor_world->get_world();
		if (is_entity_selected(entity))
		{
			frame_vector_t<entity_id_t> root_entities;
			append_selected_root_entities(root_entities);
			for (entity_id_t selected_entity : root_entities)
			{
				if (selected_entity != NULL_ENTITY_ID && world.is_alive(selected_entity))
					_payload_entities.push_back({.world = _edit_world, .entity = selected_entity});
			}
		}

		if (_payload_entities.empty() && entity != NULL_ENTITY_ID && world.is_alive(entity) && editor_world->get_edit_context().is_entity_mutation_allowed(world, entity))
			_payload_entities.push_back({.world = _edit_world, .entity = entity});
	}

	void editor_widget_outliner_t::prune_selection()
	{
		editor_world_edit_context_t&	controller = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		const span_t<const entity_id_t> selected   = controller.get_selected_entities();

		frame_vector_t<editor_world_folder_handle_t> valid_folders = {};
		valid_folders.reserve(_selected_folders.size());

		for (editor_world_folder_handle_t folder : _selected_folders)
		{
			if (controller.is_folder_valid(folder))
				valid_folders.push_back(folder);
		}

		_selected_folders.resize(0);

		for (editor_world_folder_handle_t folder : valid_folders)
			_selected_folders.push_back(folder);

		if (!_selection_anchor_folder.is_null() && !controller.is_folder_valid(_selection_anchor_folder))
			_selection_anchor_folder = _selected_folders.empty() ? editor_world_folder_handle_t{} : _selected_folders.back();

		frame_vector_t<entity_id_t> selection = {};
		selection.reserve(selected.size);

		for (size_t i = 0; i < selected.size; ++i)
		{
			if (find_outliner_item(selected.data[i]) != nullptr)
				selection.push_back(selected.data[i]);
		}

		entity_id_t anchor = controller.get_entity_anchor();

		if (anchor != NULL_ENTITY_ID && std::find(selection.begin(), selection.end(), anchor) == selection.end())
			anchor = selection.empty() ? NULL_ENTITY_ID : selection.back();

		if (_selection_anchor_type == editor_outliner_item_type_e::entity && _selection_anchor_entity != NULL_ENTITY_ID && std::find(selection.begin(), selection.end(), _selection_anchor_entity) == selection.end())
			_selection_anchor_entity = anchor;

		bool same_selection = selected.size == selection.size();

		for (size_t i = 0; same_selection && i < selected.size; ++i)
			same_selection = selected.data[i] == selection[i];

		if (same_selection && controller.get_entity_anchor() == anchor)
			return;

		_updating_selection = true;
		controller.apply_entity_selection({.data = selection.data(), .size = selection.size()}, anchor);
		_updating_selection = false;
	}

	void editor_widget_outliner_t::show_entity(entity_guid_t guid)
	{
		if (guid == NULL_ENTITY_GUID || _edit_world.is_null())
			return;

		world_t&		  world	 = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		const entity_id_t entity = world.find_by_guid(guid);
		if (entity == NULL_ENTITY_ID || !world.is_alive(entity))
			return;

		if (!_search_str.empty())
		{
			_search_str.resize(0);
			_search_str_lower.resize(0);
			_search_input.set_text("");
		}

		reveal_entity(entity);
		refresh_entities();
		select_row(editor_outliner_item_type_e::entity, entity, {}, false, false);

		const size_t entity_index = find_visible_entity_index(entity);
		if (entity_index == SIZE_MAX)
			return;

		ui::layout_tree_t&		tree		= _ui->get_tree();
		ui::layout_in_t&		list_in		= tree.in(_entity_list_area);
		const ui::layout_out_t& list_out	= tree.out(_entity_list_area);
		const editor_theme_t&	theme		= editor_theme_t::get();
		const f32				scale		= ui::get_valid_scale(_ui->get_ui_scale());
		const f32				viewport	= list_out.size.y / scale;
		const f32				row_top		= theme.margin_vertical + static_cast<f32>(entity_index) * theme.item_height;
		const f32				row_bottom	= row_top + theme.item_height;
		const f32				current_top = -list_in.scroll_offset.y;
		f32						target		= current_top;
		if (row_top < current_top)
			target = row_top;
		else if (row_bottom > current_top + viewport)
			target = row_bottom - viewport;
		list_in.scroll_offset.y = -math::max(0.0f, target);
	}

	bool editor_widget_outliner_t::reveal_entity(entity_id_t entity)
	{
		if (entity == NULL_ENTITY_ID || _edit_world.is_null())
			return false;

		world_t& world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		if (!world.is_alive(entity))
			return false;

		editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		bool						 changed  = false;
		entity_id_t					 root	  = entity;
		for (entity_id_t parent = world.get_entity_parent(entity); parent != NULL_ENTITY_ID; parent = world.get_entity_parent(parent))
		{
			const entity_guid_t guid = world.get_entity_guid(parent);
			if (!metadata.is_entity_expanded(guid))
			{
				metadata.set_entity_folded(guid, false);
				changed = true;
			}
			root = parent;
		}

		for (editor_world_folder_handle_t folder = metadata.get_entity_folder(world.get_entity_guid(root)); !folder.is_null(); folder = metadata.get_folder(folder).parent_handle)
		{
			if (metadata.get_folder(folder).folded)
			{
				metadata.set_folder_folded(folder, false);
				changed = true;
			}
		}
		return changed;
	}

	void editor_widget_outliner_t::toggle_entity_fold(entity_id_t entity)
	{
		world_t&					 world	  = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();
		editor_world_edit_context_t& metadata = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context();
		const entity_guid_t			 guid	  = world.get_entity_guid(entity);
		metadata.set_entity_folded(guid, metadata.is_entity_expanded(guid));
		refresh_entities();
	}

}
