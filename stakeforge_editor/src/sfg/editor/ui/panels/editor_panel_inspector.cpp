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
#include "editor/ui/panels/editor_panel_inspector.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/ui/panels/editor_panel_assets.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>

namespace sfg
{
	editor_panel_inspector_t::editor_panel_inspector_t()
	{
		set_type(EDITOR_PANEL_TYPE_INSPECTOR);
		refresh_title();
		set_icon(ICON_GLASSES);
	}

	void editor_panel_inspector_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);
		_command_listener	   = editor_command_system_t::get().add_listener(on_command_system_event, this);
		_asset_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);

		ui::layout_in_t& root_in = ui.get_tree().in(_root);
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;

		ui::layout_tree_t& tree = ui.get_tree();
		_scroll_area			= ui.allocate_widget();
		ui.set_widget_debug_name(_scroll_area, "inspector_scroll_area");
		tree.attach(_root, _scroll_area);

		ui::layout_in_t& scroll_area_in = tree.in(_scroll_area);
		scroll_area_in.flags			= ui::wf_visible | ui::wf_input | ui::wf_scroll_y;
		scroll_area_in.child_clip_mode	= ui::clip_mode_e::scissor_rect;
		scroll_area_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		scroll_area_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		scroll_area_in.size_value		= {1.0f, 1.0f};

		_content = ui.allocate_widget();
		ui.set_widget_debug_name(_content, "inspector_content");
		tree.attach(_scroll_area, _content);
		tree.draw_order(_content) = tree.draw_order(_scroll_area) + 1;

		ui::layout_in_t& content_in = tree.in(_content);
		content_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		content_in.size_mode_y		= ui::axis_mode_e::sum_children;
		content_in.size_value		= {1.0f, 1.0f};
		content_in.flow				= ui::flow_e::column;
		content_in.child_spacing	= 0.0f;

		editor_scrollbar_config_t scrollbar_config = {};
		scrollbar_config.target					   = _scroll_area;
		scrollbar_config.axes					   = editor_scrollbar_axis_y;
		_scrollbar.init(ui, scrollbar_config);

		_entity_inspector.init(ui,
							   _content,
							   {
								   .allow_prefab_blocks = true,
							   });
		_material_editor.init(ui, _content);
		_texture_sampler_editor.init(ui, _content);
		_shader_editor.init(ui, _content);
		_curve_editor.init(ui, _content);
		_physical_material_editor.init(ui, _content);
		_audio_viewer.init(ui, _content);
		_texture_viewer.init(ui, _content);
		_mesh_viewer.init(ui, _content);
		_collision_mesh_editor.init(ui, _content);
		_cubemap_editor.init(ui, _content);
		_data_table_editor.init(ui, _content);

		set_edit_world(editor_world_controller_t::get().get_main_world_handle());
		refresh_from_available_selection(editor_panel_inspector_source_e::none);
	}

	void editor_panel_inspector_t::uninit()
	{
		save_entity_scroll_state();

		if (!_command_listener.is_null())
			editor_command_system_t::get().remove_listener(_command_listener);

		if (!_asset_action_listener.is_null())
			editor_asset_manager_t::get().get_operations().remove_action_listener(_asset_action_listener);

		if (!_selection_listener.is_null())
			editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().remove_selection_listener(_selection_listener);

		_data_table_editor.uninit();
		_cubemap_editor.uninit();
		_collision_mesh_editor.uninit();
		_mesh_viewer.uninit();
		_texture_viewer.uninit();
		_audio_viewer.uninit();
		_curve_editor.uninit();
		_physical_material_editor.uninit();
		_shader_editor.uninit();
		_texture_sampler_editor.uninit();
		_material_editor.uninit();
		_entity_inspector.uninit();
		_scrollbar.uninit();
		_ui->deallocate_widget(_content);
		_ui->deallocate_widget(_scroll_area);

		_display_entities.resize(0);
		_material_ids.resize(0);
		_texture_sampler_ids.resize(0);
		_shader_ids.resize(0);
		_curve_ids.resize(0);
		_physical_material_ids.resize(0);
		_mesh_ids.resize(0);
		_collision_mesh_ids.resize(0);
		_cubemap_ids.resize(0);
		_texture_ids.resize(0);

		_audio_id			   = 0;
		_data_table_id		   = 0;
		_command_listener	   = {};
		_asset_action_listener = {};
		_selection_listener	   = {};
		_edit_world			   = {};
		_scroll_area		   = NULL_WIDGET;
		_content			   = NULL_WIDGET;
		_display			   = editor_panel_inspector_display_e::none;

		editor_panel_t::uninit();
	}

	void editor_panel_inspector_t::set_display_none()
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		_material_ids.resize(0);
		_texture_sampler_ids.resize(0);
		_shader_ids.resize(0);
		_curve_ids.resize(0);
		_physical_material_ids.resize(0);
		_mesh_ids.resize(0);
		_collision_mesh_ids.resize(0);
		_cubemap_ids.resize(0);
		_texture_ids.resize(0);
		_audio_id	   = 0;
		_data_table_id = 0;

		_entity_inspector.set_display_entity(span_t<const entity_id_t>{});
		_material_editor.set_materials({});
		_texture_sampler_editor.set_texture_samplers({});
		_shader_editor.set_shaders({});
		_curve_editor.set_curves({});
		_physical_material_editor.set_physical_materials({});
		clear_preview_viewers();
		_cubemap_editor.set_cubemaps({});
		_data_table_editor.set_data_table(NULL_SID);

		_display = editor_panel_inspector_display_e::none;
		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_entity(entity_id_t entity)
	{
		save_entity_scroll_state();

		_display_entities.assign(&entity, &entity + 1);
		clear_preview_viewers();

		_entity_inspector.set_display_entity(entity);
		_display	 = editor_panel_inspector_display_e::entity;
		_last_source = editor_panel_inspector_source_e::entity;

		apply_display_visibility();
		restore_entity_scroll_state();
	}

	void editor_panel_inspector_t::set_display_entity(span_t<const entity_id_t> entities)
	{
		save_entity_scroll_state();

		_display_entities.assign(entities.data, entities.data + entities.size);
		clear_preview_viewers();

		_entity_inspector.set_display_entity(entities);
		_display	 = editor_panel_inspector_display_e::entity;
		_last_source = editor_panel_inspector_source_e::entity;

		apply_display_visibility();
		restore_entity_scroll_state();
	}

	void editor_panel_inspector_t::prepare_component_reload()
	{
		if (_display == editor_panel_inspector_display_e::entity)
			save_entity_scroll_state();

		_entity_inspector.prepare_component_reload();
	}

	editor_panel_inspector_reload_state_t editor_panel_inspector_t::begin_world_reload()
	{
		SFG_ASSERT(!_world_reload_active);

		editor_panel_inspector_reload_state_t state{.scroll_y = _ui->get_tree().in_const(_scroll_area).scroll_offset.y};

		if (_display == editor_panel_inspector_display_e::entity)
		{
			const world_t& world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();

			state.entities.reserve(_display_entities.size());

			for (entity_id_t entity : _display_entities)
			{
				if (world.is_alive(entity))
					state.entities.push_back(world.get_entity_guid(entity));
			}
		}

		_world_reload_active = true;
		_entity_inspector.set_display_entity(span_t<const entity_id_t>{});
		_display_entities.resize(0);
		_entity_scroll_states.resize(0);

		return state;
	}

	void editor_panel_inspector_t::end_world_reload(const editor_panel_inspector_reload_state_t& state, bool restored)
	{
		SFG_ASSERT(_world_reload_active);

		_world_reload_active = false;

		if (_display != editor_panel_inspector_display_e::entity)
			return;

		frame_vector_t<entity_id_t> entities = {};

		if (restored)
		{
			const world_t& world = editor_world_controller_t::get().get_editor_world(_edit_world)->get_world();

			entities.reserve(state.entities.size());

			for (entity_guid_t guid : state.entities)
			{
				const entity_id_t entity = world.find_by_guid(guid);

				if (entity != NULL_ENTITY_ID)
					entities.push_back(entity);
			}
		}

		if (entities.empty())
		{
			set_display_none();
			return;
		}

		set_display_entity({.data = entities.data(), .size = entities.size()});
		_scrollbar.set_scroll_y_immediate(state.scroll_y);
		save_entity_scroll_state();
	}

	void editor_panel_inspector_t::refresh_display()
	{
		if (_display == editor_panel_inspector_display_e::entity)
		{
			save_entity_scroll_state();
			_entity_inspector.refresh_display();
			restore_entity_scroll_state();
		}
		else if (_display == editor_panel_inspector_display_e::material)
			_material_editor.set_materials({.data = _material_ids.data(), .size = _material_ids.size()});
		else if (_display == editor_panel_inspector_display_e::shader)
			_shader_editor.set_shaders({.data = _shader_ids.data(), .size = _shader_ids.size()});
		else if (_display == editor_panel_inspector_display_e::texture_sampler)
			_texture_sampler_editor.set_texture_samplers({.data = _texture_sampler_ids.data(), .size = _texture_sampler_ids.size()});
		else if (_display == editor_panel_inspector_display_e::curve)
			_curve_editor.set_curves({.data = _curve_ids.data(), .size = _curve_ids.size()});
		else if (_display == editor_panel_inspector_display_e::physical_material)
			_physical_material_editor.set_physical_materials({.data = _physical_material_ids.data(), .size = _physical_material_ids.size()});
		else if (_display == editor_panel_inspector_display_e::audio)
			_audio_viewer.set_audio(_audio_id);
		else if (_display == editor_panel_inspector_display_e::texture)
			_texture_viewer.set_textures({.data = _texture_ids.data(), .size = _texture_ids.size()});
		else if (_display == editor_panel_inspector_display_e::mesh)
			_mesh_viewer.set_meshes({.data = _mesh_ids.data(), .size = _mesh_ids.size()});
		else if (_display == editor_panel_inspector_display_e::collision_mesh)
			_collision_mesh_editor.set_collision_meshes({.data = _collision_mesh_ids.data(), .size = _collision_mesh_ids.size()});
		else if (_display == editor_panel_inspector_display_e::cubemap)
			_cubemap_editor.set_cubemaps({.data = _cubemap_ids.data(), .size = _cubemap_ids.size()});
		else if (_display == editor_panel_inspector_display_e::data_table)
			_data_table_editor.set_data_table(_data_table_id);
	}

	void editor_panel_inspector_t::refresh_from_selection()
	{
		refresh_from_available_selection(editor_panel_inspector_source_e::entity);
	}

	void editor_panel_inspector_t::refresh_from_assets()
	{
		refresh_from_available_selection(editor_panel_inspector_source_e::asset);
	}

	void editor_panel_inspector_t::refresh_component_reflection(sid_t component_type)
	{
		_entity_inspector.refresh_component_reflection(component_type);
	}

	void editor_panel_inspector_t::set_edit_world(editor_world_handle_t world)
	{
		if (_edit_world != world && !_selection_listener.is_null())
		{
			editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().remove_selection_listener(_selection_listener);
			_selection_listener = {};
		}

		_edit_world = world;
		_entity_inspector.set_edit_world(world);

		if (!_edit_world.is_null() && _selection_listener.is_null())
		{
			const auto component_changed = [](sid_t type, void* user_data) {
				editor_panel_inspector_t& panel = *static_cast<editor_panel_inspector_t*>(user_data);

				if (type == NULL_SID)
					panel.refresh_display();
				else
					panel.refresh_component_reflection(type);
			};

			_selection_listener = editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context().add_selection_listener(on_entity_selection_changed, this, component_changed);
		}
	}

	void editor_panel_inspector_t::on_asset_selection_changed()
	{
		refresh_from_available_selection(editor_panel_inspector_source_e::asset);
	}

	void editor_panel_inspector_t::clear_preview_viewers(editor_panel_inspector_display_e keep_display)
	{
		if (keep_display != editor_panel_inspector_display_e::texture)
			_texture_viewer.clear_textures();

		if (keep_display != editor_panel_inspector_display_e::audio)
			_audio_viewer.clear_audio();

		if (keep_display != editor_panel_inspector_display_e::mesh)
			_mesh_viewer.clear_meshes();

		if (keep_display != editor_panel_inspector_display_e::collision_mesh)
			_collision_mesh_editor.clear_collision_meshes();
	}

	void editor_panel_inspector_t::set_display_material(span_t<const sid_t> materials)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_material_ids.assign(materials.data, materials.data + materials.size);
		_material_editor.set_materials({.data = _material_ids.data(), .size = _material_ids.size()});
		_display	 = editor_panel_inspector_display_e::material;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_texture_sampler(span_t<const sid_t> samplers)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_texture_sampler_ids.assign(samplers.data, samplers.data + samplers.size);
		_texture_sampler_editor.set_texture_samplers({.data = _texture_sampler_ids.data(), .size = _texture_sampler_ids.size()});
		_display	 = editor_panel_inspector_display_e::texture_sampler;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_shader(span_t<const sid_t> shaders)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_shader_ids.assign(shaders.data, shaders.data + shaders.size);
		_shader_editor.set_shaders({.data = _shader_ids.data(), .size = _shader_ids.size()});
		_display	 = editor_panel_inspector_display_e::shader;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_curve(span_t<const sid_t> curves)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_curve_ids.assign(curves.data, curves.data + curves.size);
		_curve_editor.set_curves({.data = _curve_ids.data(), .size = _curve_ids.size()});
		_display	 = editor_panel_inspector_display_e::curve;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_physical_material(span_t<const sid_t> physical_materials)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_physical_material_ids.assign(physical_materials.data, physical_materials.data + physical_materials.size);
		_physical_material_editor.set_physical_materials({.data = _physical_material_ids.data(), .size = _physical_material_ids.size()});
		_display	 = editor_panel_inspector_display_e::physical_material;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_texture(span_t<const sid_t> textures)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers(editor_panel_inspector_display_e::texture);

		_texture_ids.assign(textures.data, textures.data + textures.size);
		_texture_viewer.set_textures({.data = _texture_ids.data(), .size = _texture_ids.size()});
		_display	 = editor_panel_inspector_display_e::texture;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_audio(sid_t audio)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_audio_id = audio;
		_audio_viewer.set_audio(audio);
		_display	 = editor_panel_inspector_display_e::audio;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_mesh(span_t<const sid_t> meshes)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers(editor_panel_inspector_display_e::mesh);

		_mesh_ids.assign(meshes.data, meshes.data + meshes.size);
		_mesh_viewer.set_meshes({.data = _mesh_ids.data(), .size = _mesh_ids.size()});
		_display	 = editor_panel_inspector_display_e::mesh;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_collision_mesh(span_t<const sid_t> collision_meshes)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers(editor_panel_inspector_display_e::collision_mesh);

		_collision_mesh_ids.assign(collision_meshes.data, collision_meshes.data + collision_meshes.size);
		_collision_mesh_editor.set_collision_meshes({.data = _collision_mesh_ids.data(), .size = _collision_mesh_ids.size()});
		_display	 = editor_panel_inspector_display_e::collision_mesh;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_cubemap(span_t<const sid_t> cubemaps)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_cubemap_ids.assign(cubemaps.data, cubemaps.data + cubemaps.size);
		_cubemap_editor.set_cubemaps({.data = _cubemap_ids.data(), .size = _cubemap_ids.size()});
		_display	 = editor_panel_inspector_display_e::cubemap;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::set_display_data_table(sid_t data_table)
	{
		save_entity_scroll_state();

		_display_entities.resize(0);
		clear_preview_viewers();

		_data_table_id = data_table;
		_data_table_editor.set_data_table(_data_table_id);
		_display	 = editor_panel_inspector_display_e::data_table;
		_last_source = editor_panel_inspector_source_e::asset;

		apply_display_visibility();
		reset_scroll_state();
	}

	void editor_panel_inspector_t::refresh_from_available_selection(editor_panel_inspector_source_e preferred_source)
	{
		const editor_world_edit_context_t* edit_context		   = !_edit_world.is_null() ? &editor_world_controller_t::get().get_editor_world(_edit_world)->get_edit_context() : nullptr;
		const span_t<const entity_id_t>	   selected_entities   = edit_context != nullptr ? edit_context->get_selected_entities() : span_t<const entity_id_t>{};
		const editor_panel_t*			   assets_panel		   = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ASSETS);
		const bool						   has_asset_selection = assets_panel != nullptr && !static_cast<const editor_panel_assets_t*>(assets_panel)->is_asset_selection_empty();

		frame_vector_t<sid_t> selected_shaders			  = {};
		frame_vector_t<sid_t> selected_materials		  = {};
		frame_vector_t<sid_t> selected_samplers			  = {};
		frame_vector_t<sid_t> selected_curves			  = {};
		frame_vector_t<sid_t> selected_physical_materials = {};
		frame_vector_t<sid_t> selected_meshes			  = {};
		frame_vector_t<sid_t> selected_collision_meshes	  = {};
		frame_vector_t<sid_t> selected_cubemaps			  = {};
		frame_vector_t<sid_t> selected_textures			  = {};
		sid_t				  selected_audio			  = 0;
		sid_t				  selected_data_table		  = 0;
		const bool			  has_shaders				  = collect_selected_assets_by_descriptor("shader"_hs, selected_shaders);
		const bool			  has_materials				  = collect_selected_assets_by_descriptor("material"_hs, selected_materials);
		const bool			  has_samplers				  = collect_selected_assets_by_descriptor("texture_sampler"_hs, selected_samplers);
		const bool			  has_curves				  = collect_selected_assets_by_descriptor("curve"_hs, selected_curves);
		const bool			  has_physical_materials	  = collect_selected_assets_by_descriptor("physical_material"_hs, selected_physical_materials);
		const bool			  has_meshes				  = collect_selected_assets_by_descriptor("mesh"_hs, selected_meshes);
		const bool			  has_collision_meshes		  = collect_selected_assets_by_descriptor("physics_collision_mesh"_hs, selected_collision_meshes);
		const bool			  has_cubemaps				  = collect_selected_assets_by_descriptor("cubemap"_hs, selected_cubemaps);
		const bool			  has_textures				  = collect_selected_assets_by_descriptor("texture"_hs, selected_textures);
		const bool			  has_audio					  = collect_selected_single_asset_by_descriptor("audio"_hs, selected_audio);
		const bool			  has_data_table			  = collect_selected_single_asset_by_descriptor("data_table"_hs, selected_data_table);
		const bool			  has_entities				  = edit_context != nullptr && !edit_context->get_world().is_null() && selected_entities.size != 0;

		const auto apply_asset_selection = [&]() {
			if (has_materials)
				set_display_material({.data = selected_materials.data(), .size = selected_materials.size()});
			else if (has_shaders)
				set_display_shader({.data = selected_shaders.data(), .size = selected_shaders.size()});
			else if (has_samplers)
				set_display_texture_sampler({.data = selected_samplers.data(), .size = selected_samplers.size()});
			else if (has_curves)
				set_display_curve({.data = selected_curves.data(), .size = selected_curves.size()});
			else if (has_physical_materials)
				set_display_physical_material({.data = selected_physical_materials.data(), .size = selected_physical_materials.size()});
			else if (has_meshes)
				set_display_mesh({.data = selected_meshes.data(), .size = selected_meshes.size()});
			else if (has_collision_meshes)
				set_display_collision_mesh({.data = selected_collision_meshes.data(), .size = selected_collision_meshes.size()});
			else if (has_cubemaps)
				set_display_cubemap({.data = selected_cubemaps.data(), .size = selected_cubemaps.size()});
			else if (has_audio)
				set_display_audio(selected_audio);
			else if (has_data_table)
				set_display_data_table(selected_data_table);
			else if (has_textures)
				set_display_texture({.data = selected_textures.data(), .size = selected_textures.size()});
			else
				set_display_none();
		};

		if (preferred_source == editor_panel_inspector_source_e::asset)
		{
			if (!has_asset_selection)
				return;

			_last_source = editor_panel_inspector_source_e::asset;
			apply_asset_selection();
			return;
		}

		if (preferred_source == editor_panel_inspector_source_e::entity)
		{
			_last_source = editor_panel_inspector_source_e::entity;
			if (has_entities)
				set_display_entity(selected_entities);
			else
				set_display_none();

			return;
		}

		if (_last_source == editor_panel_inspector_source_e::asset)
		{
			apply_asset_selection();
			return;
		}

		if (_last_source == editor_panel_inspector_source_e::entity)
		{
			if (has_entities)
				set_display_entity(selected_entities);
			else
				set_display_none();

			return;
		}

		if (has_entities)
		{
			set_display_entity(selected_entities);
			return;
		}

		apply_asset_selection();
	}

	void editor_panel_inspector_t::apply_display_visibility()
	{
		ui::layout_tree_t& tree = _ui->get_tree();

		tree.set_visible(_entity_inspector.get_root(), _display == editor_panel_inspector_display_e::entity, false);
		tree.set_visible(_material_editor.get_root(), _display == editor_panel_inspector_display_e::material, false);
		tree.set_visible(_shader_editor.get_root(), _display == editor_panel_inspector_display_e::shader, false);
		tree.set_visible(_texture_sampler_editor.get_root(), _display == editor_panel_inspector_display_e::texture_sampler, false);
		tree.set_visible(_curve_editor.get_root(), _display == editor_panel_inspector_display_e::curve, false);
		tree.set_visible(_physical_material_editor.get_root(), _display == editor_panel_inspector_display_e::physical_material, false);
		tree.set_visible(_audio_viewer.get_root(), _display == editor_panel_inspector_display_e::audio, false);
		tree.set_visible(_texture_viewer.get_root(), _display == editor_panel_inspector_display_e::texture, false);
		tree.set_visible(_mesh_viewer.get_root(), _display == editor_panel_inspector_display_e::mesh, false);
		tree.set_visible(_collision_mesh_editor.get_root(), _display == editor_panel_inspector_display_e::collision_mesh, false);
		tree.set_visible(_cubemap_editor.get_root(), _display == editor_panel_inspector_display_e::cubemap, false);
		tree.set_visible(_data_table_editor.get_root(), _display == editor_panel_inspector_display_e::data_table, false);
	}

	void editor_panel_inspector_t::save_entity_scroll_state()
	{
		if (_display != editor_panel_inspector_display_e::entity || _display_entities.size() != 1)
			return;

		entity_scroll_state_t* state = find_entity_scroll_state(_display_entities[0]);
		if (state == nullptr)
		{
			_entity_scroll_states.push_back({.entity = _display_entities[0]});
			state = &_entity_scroll_states.back();
		}
		state->scroll_y = _ui->get_tree().in_const(_scroll_area).scroll_offset.y;
	}

	void editor_panel_inspector_t::restore_entity_scroll_state()
	{
		if (_display != editor_panel_inspector_display_e::entity || _display_entities.size() != 1)
		{
			reset_scroll_state();
			return;
		}

		const entity_scroll_state_t* state = find_entity_scroll_state(_display_entities[0]);
		_scrollbar.set_scroll_y_immediate(state != nullptr ? state->scroll_y : 0.0f);
	}

	void editor_panel_inspector_t::reset_scroll_state()
	{
		_scrollbar.set_scroll_y_immediate(0.0f);
	}

	bool editor_panel_inspector_t::collect_selected_assets_by_descriptor(sid_t descriptor, frame_vector_t<sid_t>& out_assets) const
	{
		out_assets.resize(0);

		editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ASSETS);

		if (panel == nullptr)
			return false;

		static_cast<editor_panel_assets_t*>(panel)->collect_selected_asset_guids(out_assets);

		if (out_assets.empty())
			return false;

		const editor_asset_manager_t& assets = editor_asset_manager_t::get();

		for (sid_t guid : out_assets)
		{
			const editor_asset_t* asset = assets.find_asset(guid);

			if (asset == nullptr || asset->descriptor != descriptor)
			{
				out_assets.resize(0);
				return false;
			}
		}

		return true;
	}

	bool editor_panel_inspector_t::collect_selected_single_asset_by_descriptor(sid_t descriptor, sid_t& out_asset) const
	{
		out_asset = 0;

		editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_ASSETS);

		if (panel == nullptr)
			return false;

		const sid_t selected = static_cast<editor_panel_assets_t*>(panel)->get_single_selected_asset_guid();

		if (selected == NULL_SID)
			return false;

		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(selected);

		if (asset == nullptr || asset->descriptor != descriptor)
			return false;

		out_asset = selected;
		return true;
	}

	editor_panel_inspector_t::entity_scroll_state_t* editor_panel_inspector_t::find_entity_scroll_state(entity_id_t entity)
	{
		for (entity_scroll_state_t& state : _entity_scroll_states)
		{
			if (state.entity == entity)
				return &state;
		}
		return nullptr;
	}

	void editor_panel_inspector_t::on_entity_selection_changed(editor_world_edit_context_t& context, void* user_data)
	{
		editor_panel_inspector_t& panel = *static_cast<editor_panel_inspector_t*>(user_data);

		if (panel._world_reload_active)
			return;

		panel.refresh_from_available_selection(editor_panel_inspector_source_e::entity);
	}

	void editor_panel_inspector_t::on_assets_action(editor_asset_manager_t& asset_manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data)
	{
		editor_panel_inspector_t& panel = *static_cast<editor_panel_inspector_t*>(user_data);

		if (action == editor_asset_action_e::cooked)
		{
			if (panel._display == editor_panel_inspector_display_e::mesh)
			{
				for (size_t i = 0; i < asset_ids.size; ++i)
				{
					if (std::find(panel._mesh_ids.begin(), panel._mesh_ids.end(), asset_ids.data[i]) != panel._mesh_ids.end())
					{
						panel._mesh_viewer.refresh_preview();
						break;
					}
				}
			}
			else if (panel._display == editor_panel_inspector_display_e::collision_mesh)
			{
				for (size_t i = 0; i < asset_ids.size; ++i)
				{
					if (std::find(panel._collision_mesh_ids.begin(), panel._collision_mesh_ids.end(), asset_ids.data[i]) != panel._collision_mesh_ids.end())
					{
						panel._collision_mesh_editor.refresh_preview();
						break;
					}
				}
			}
			else if (panel._display == editor_panel_inspector_display_e::texture)
			{
				for (size_t i = 0; i < asset_ids.size; ++i)
				{
					if (std::find(panel._texture_ids.begin(), panel._texture_ids.end(), asset_ids.data[i]) != panel._texture_ids.end())
					{
						panel._texture_viewer.refresh_preview();
						break;
					}
				}
			}

			return;
		}

		if (action != editor_asset_action_e::deleted)
			return;

		bool asset_is_displayed = false;

		for (size_t i = 0; i < asset_ids.size; ++i)
		{
			const sid_t asset_id = asset_ids.data[i];

			switch (panel._display)
			{
			case editor_panel_inspector_display_e::material:
				asset_is_displayed = std::find(panel._material_ids.begin(), panel._material_ids.end(), asset_id) != panel._material_ids.end();
				break;
			case editor_panel_inspector_display_e::shader:
				asset_is_displayed = std::find(panel._shader_ids.begin(), panel._shader_ids.end(), asset_id) != panel._shader_ids.end();
				break;
			case editor_panel_inspector_display_e::texture_sampler:
				asset_is_displayed = std::find(panel._texture_sampler_ids.begin(), panel._texture_sampler_ids.end(), asset_id) != panel._texture_sampler_ids.end();
				break;
			case editor_panel_inspector_display_e::curve:
				asset_is_displayed = std::find(panel._curve_ids.begin(), panel._curve_ids.end(), asset_id) != panel._curve_ids.end();
				break;
			case editor_panel_inspector_display_e::physical_material:
				asset_is_displayed = std::find(panel._physical_material_ids.begin(), panel._physical_material_ids.end(), asset_id) != panel._physical_material_ids.end();
				break;
			case editor_panel_inspector_display_e::audio:
				asset_is_displayed = panel._audio_id == asset_id;
				break;
			case editor_panel_inspector_display_e::texture:
				asset_is_displayed = std::find(panel._texture_ids.begin(), panel._texture_ids.end(), asset_id) != panel._texture_ids.end();
				break;
			case editor_panel_inspector_display_e::mesh:
				asset_is_displayed = std::find(panel._mesh_ids.begin(), panel._mesh_ids.end(), asset_id) != panel._mesh_ids.end();
				break;
			case editor_panel_inspector_display_e::collision_mesh:
				asset_is_displayed = std::find(panel._collision_mesh_ids.begin(), panel._collision_mesh_ids.end(), asset_id) != panel._collision_mesh_ids.end();
				break;
			case editor_panel_inspector_display_e::cubemap:
				asset_is_displayed = std::find(panel._cubemap_ids.begin(), panel._cubemap_ids.end(), asset_id) != panel._cubemap_ids.end();
				break;
			case editor_panel_inspector_display_e::data_table:
				asset_is_displayed = panel._data_table_id == asset_id;
				break;
			default:
				break;
			}

			if (asset_is_displayed)
				break;
		}

		if (asset_is_displayed)
			panel.set_display_none();
	}

	void editor_panel_inspector_t::on_command_system_event(editor_command_system_t& system, const editor_command_t& command, void* user_data)
	{
		editor_panel_inspector_t& panel = *static_cast<editor_panel_inspector_t*>(user_data);

		switch (command.type)
		{
		case editor_command_type_e::project_settings_edit:
			if (panel._display == editor_panel_inspector_display_e::entity)
				panel.refresh_display();
			break;
		case editor_command_type_e::material_edit:
		case editor_command_type_e::shader_edit:
			if (panel._display == editor_panel_inspector_display_e::material)
				panel.refresh_display();
			break;
		case editor_command_type_e::shader_options_edit:
			if (panel._display == editor_panel_inspector_display_e::shader)
				panel.refresh_display();
			break;
		case editor_command_type_e::texture_sampler_edit:
			if (panel._display == editor_panel_inspector_display_e::texture_sampler)
				panel.refresh_display();
			break;
		case editor_command_type_e::audio_edit:
			if (panel._display == editor_panel_inspector_display_e::audio)
				panel.refresh_display();
			break;
		case editor_command_type_e::asset_cook_options_edit:
			if (panel._display == editor_panel_inspector_display_e::texture || panel._display == editor_panel_inspector_display_e::mesh || panel._display == editor_panel_inspector_display_e::collision_mesh ||
				panel._display == editor_panel_inspector_display_e::cubemap)
				panel.refresh_display();
			break;
		case editor_command_type_e::curve_edit:
			if (panel._display == editor_panel_inspector_display_e::curve)
				panel.refresh_display();
			break;
		case editor_command_type_e::physical_material_edit:
			if (panel._display == editor_panel_inspector_display_e::physical_material)
				panel.refresh_display();
			break;
		case editor_command_type_e::data_table_edit:
			if (panel._display == editor_panel_inspector_display_e::data_table)
				panel.refresh_display();
			break;
		default:
			break;
		}
	}
}
