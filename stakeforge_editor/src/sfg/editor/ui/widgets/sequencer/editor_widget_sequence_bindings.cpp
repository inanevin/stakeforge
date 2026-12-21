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

#include "editor/ui/widgets/sequencer/editor_widget_sequence_bindings.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widget_fold_label.hpp"
#include "editor/ui/widgets/editor_widget_reference.hpp"
#include "editor/ui/widgets/editor_widget_reflection.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/world/editor_world.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/sequence_def.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	namespace
	{
		entity_guid_t find_binding_guid(const component_sequence_player_t& player, sid_t slot_id)
		{
			for (size_t i = 0; i < player.bindings.size(); ++i)
			{
				if (player.bindings[i].slot_id == slot_id)
					return player.bindings[i].target_entity;
			}

			return NULL_ENTITY_GUID;
		}
	}

	void editor_widget_sequence_bindings_t::init(ui::ui_context_t& ui, ui::widget_id_t parent, const editor_widget_reflection_field_context_t& context)
	{
		_ui		   = &ui;
		_callbacks = context.callbacks;
		_world	   = context.world;

		_players.resize(0);
		_players.reserve(context.root_objects.size);

		for (size_t i = 0; i < context.root_objects.size; ++i)
			_players.push_back(static_cast<component_sequence_player_t*>(context.root_objects.data[i]));

		_fold = new editor_widget_fold_label_t();
		_fold->init(ui,
					parent,
					{
						.label		  = "Slot Bindings",
						.indentation  = context.indentation,
						.button_style = editor_widget_fold_label_button_style_e::none,
						.folded		  = context.folded,
						.sub_item	  = context.sub_item,
					});

		_root		 = _fold->get_root();
		_indentation = context.indentation + editor_theme_t::get().margin_horizontal;

		rebuild_rows();
		ui.set_pre_layout_tick(_root, on_pre_layout_tick, this);
	}

	void editor_widget_sequence_bindings_t::uninit()
	{
		if (_ui != nullptr && _root != NULL_WIDGET)
			_ui->clear_pre_layout_tick(_root);

		clear_rows();
		_players.resize(0);

		if (_fold != nullptr)
		{
			_fold->uninit();
			delete _fold;
			_fold = nullptr;
		}

		_ui						 = nullptr;
		_root					 = NULL_WIDGET;
		_info_row				 = NULL_WIDGET;
		_world					 = {};
		_callbacks				 = {};
		_displayed_sequence_guid = NULL_SID;
		_indentation			 = 0.0f;
		_displayed_mixed		 = false;
	}

	void editor_widget_sequence_bindings_t::clear_rows()
	{
		for (slot_row_t* entry : _slot_rows)
		{
			if (entry->reference != nullptr)
			{
				entry->reference->uninit();
				delete entry->reference;
			}

			if (_ui != nullptr && entry->row != NULL_WIDGET)
				_ui->deallocate_widget(entry->row);

			delete entry;
		}

		_slot_rows.resize(0);

		if (_ui != nullptr && _info_row != NULL_WIDGET)
		{
			_ui->deallocate_widget(_info_row);
			_info_row = NULL_WIDGET;
		}
	}

	void editor_widget_sequence_bindings_t::rebuild_rows()
	{
		clear_rows();

		if (_ui == nullptr || _fold == nullptr)
			return;

		const editor_theme_t& theme = editor_theme_t::get();

		if (_players.empty())
		{
			_displayed_sequence_guid = NULL_SID;
			_displayed_mixed		 = false;
			add_info_row("No sequence player selected.", _indentation);
			return;
		}

		const sid_t seq_guid = _players[0]->sequence;
		bool		mixed	 = false;

		for (size_t i = 1; i < _players.size(); ++i)
		{
			if (_players[i]->sequence != seq_guid)
			{
				mixed = true;
				break;
			}
		}

		_displayed_sequence_guid = seq_guid;
		_displayed_mixed		 = mixed;

		if (mixed)
		{
			add_info_row("Mixed sequence assets.", _indentation);
			return;
		}

		if (seq_guid == NULL_RESOURCE_HANDLE)
		{
			add_info_row("Assign a sequence asset to bind slots.", _indentation);
			return;
		}

		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(seq_guid);

		if (asset == nullptr || asset->descriptor != "sequence"_hs || asset->embedded_source.empty())
		{
			add_info_row("Sequence asset not found.", _indentation);
			return;
		}

		const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);
		sequence_def_t		 def	= {};

		if (parsed.is_discarded() || !parsed.is_object() || !reflection_registry_t::get().type_from_json(type_id_t<sequence_def_t>::value, &def, nullptr, parsed))
		{
			add_info_row("Failed to load sequence slots.", _indentation);
			return;
		}

		if (def.slots.empty())
		{
			add_info_row("No entity slots in sequence yet.", _indentation);
			return;
		}

		_slot_rows.reserve(def.slots.size());

		for (size_t s = 0; s < def.slots.size(); ++s)
		{
			const sequence_slot_t& slot		 = def.slots[s];
			const sid_t			   slot_id	 = slot.slot_id != NULL_SID ? slot.slot_id : hashing_t::to_sid(static_cast<const char*>(slot.name));
			const char*			   slot_name = slot.name[0] != '\0' ? slot.name : "Slot";

			slot_row_t* entry = new slot_row_t();
			entry->owner	  = this;
			entry->slot_id	  = slot_id;
			entry->guids.reserve(_players.size());

			frame_vector_t<u64*> field_ptrs = {};
			field_ptrs.reserve(_players.size());

			for (size_t p = 0; p < _players.size(); ++p)
			{
				entry->guids.push_back(find_binding_guid(*_players[p], slot_id));
				field_ptrs.push_back(&entry->guids.back());
			}

			const editor_property_row_t prop_row = editor_misc_widgets_t::make_property_row_with_label(*_ui, _fold->get_body(), slot_name, true, false, _indentation);
			entry->row							 = prop_row.row;

			editor_widget_reference_t* ref = new editor_widget_reference_t();
			ref->init(*_ui,
					  prop_row.right,
					  {
						  .callbacks =
							  {
								  .edit_begin	  = on_slot_edit_begin,
								  .edited		  = on_slot_edited,
								  .edit_submitted = on_slot_edit_submitted,
								  .user_data	  = entry,
							  },
						  .fields = {.data = field_ptrs.data(), .size = field_ptrs.size()},
						  .world  = _world,
						  .type	  = editor_widget_reference_type_e::entity,
					  });

			ui::layout_in_t& ref_in = _ui->get_tree().in(ref->get_root());
			ref_in.size_mode_x		= ui::axis_mode_e::fill;
			ref_in.size_mode_y		= ui::axis_mode_e::fixed;
			ref_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
			ref_in.anchor_y			= ui::anchor_e::center;
			ref_in.pos_value.y		= 0.5f;
			ref_in.size_value		= {1.0f, theme.item_height};

			entry->reference = ref;
			_slot_rows.push_back(entry);
		}
	}

	void editor_widget_sequence_bindings_t::on_pre_layout_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_sequence_bindings_t& self = *static_cast<editor_widget_sequence_bindings_t*>(user_data);

		if (self._players.empty())
			return;

		const sid_t current_seq = self._players[0]->sequence;
		bool		mixed		= false;

		for (size_t i = 1; i < self._players.size(); ++i)
		{
			if (self._players[i]->sequence != current_seq)
			{
				mixed = true;
				break;
			}
		}

		if (current_seq != self._displayed_sequence_guid || mixed != self._displayed_mixed)
			self.rebuild_rows();
	}

	void editor_widget_sequence_bindings_t::add_info_row(const char* text, f32 indentation)
	{
		const editor_theme_t&		theme = editor_theme_t::get();
		const editor_property_row_t row	  = editor_misc_widgets_t::make_property_row_with_label(*_ui, _fold->get_body(), "", true, false, indentation);
		_info_row						  = row.row;
		const ui::widget_id_t label		  = _ui->allocate_widget();
		_ui->get_tree().attach(row.row, label);

		ui::layout_in_t& lbl_in = _ui->get_tree().in(label);
		lbl_in.pos_mode_x		= ui::pos_mode_e::offset_in_parent;
		lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		lbl_in.pos_value		= {indentation, 0.5f};
		lbl_in.anchor_y			= ui::anchor_e::center;

		_ui->set_widget_text(label, text);
		_ui->get_paint().set_text(label,
								  _ui->widget_text(label),
								  _ui->widget_text_len(label),
								  {
									  .font		   = theme.font_default,
									  .color	   = theme.color_text2,
									  .point_size  = theme.text_small_px_size,
									  .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
								  });
	}

	void editor_widget_sequence_bindings_t::apply_slot_row_to_players(const slot_row_t& row)
	{
		for (size_t p = 0; p < _players.size() && p < row.guids.size(); ++p)
		{
			component_sequence_player_t& player = *_players[p];
			const entity_guid_t			 guid	= static_cast<entity_guid_t>(row.guids[p]);

			size_t existing_index = SIZE_MAX;

			for (size_t i = 0; i < player.bindings.size(); ++i)
			{
				if (player.bindings[i].slot_id == row.slot_id)
				{
					existing_index = i;
					break;
				}
			}

			if (guid == NULL_ENTITY_GUID)
			{
				if (existing_index != SIZE_MAX)
				{
					if (existing_index + 1 < player.bindings.size())
						player.bindings[existing_index] = player.bindings.back();

					player.bindings.pop_back();
				}
			}
			else if (existing_index != SIZE_MAX)
			{
				player.bindings[existing_index].target_entity = guid;
			}
			else if (player.bindings.size() < SFG_SEQUENCE_PLAYER_MAX_BINDINGS)
			{
				player.bindings.push_back({.slot_id = row.slot_id, .target_entity = guid});
			}
		}

		if (!_world.is_null())
		{
			if (editor_world_t* ew = editor_world_controller_t::get().get_editor_world(_world))
				ew->get_world().get_sequence_controller().invalidate_bindings();
		}
	}

	void editor_widget_sequence_bindings_t::on_slot_edit_begin(void* user_data)
	{
		slot_row_t&						   row	= *static_cast<slot_row_t*>(user_data);
		editor_widget_sequence_bindings_t& self = *row.owner;

		if (self._callbacks.edit_begin != nullptr)
			self._callbacks.edit_begin(self._callbacks.user_data);
	}

	void editor_widget_sequence_bindings_t::on_slot_edited(void* user_data)
	{
		slot_row_t&						   row	= *static_cast<slot_row_t*>(user_data);
		editor_widget_sequence_bindings_t& self = *row.owner;
		self.apply_slot_row_to_players(row);

		if (self._callbacks.edited != nullptr)
			self._callbacks.edited(self._callbacks.user_data);
	}

	void editor_widget_sequence_bindings_t::on_slot_edit_submitted(void* user_data)
	{
		slot_row_t&						   row		 = *static_cast<slot_row_t*>(user_data);
		editor_widget_sequence_bindings_t& self		 = *row.owner;
		const editor_widget_callback_fn	   submit_fn = self._callbacks.edit_submitted;
		void* const						   submit_ud = self._callbacks.user_data;

		self.apply_slot_row_to_players(row);

		if (submit_fn != nullptr)
			submit_fn(submit_ud);
	}
}
