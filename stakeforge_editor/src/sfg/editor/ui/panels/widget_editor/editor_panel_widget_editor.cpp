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

#include "editor/ui/panels/widget_editor/editor_panel_widget_editor.hpp"

#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_widget.hpp"
#include "editor/editor_app.hpp"
#include "editor/editor_command_system.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/editor_renderer.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/panels/editor_panel_types.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/resources/common_resources.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/shader_types.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <cstdio>
#include <cstring>

namespace sfg
{
	namespace
	{
#define WIDGET_EDITOR_SIDE_MIN	   0.14f
#define WIDGET_EDITOR_MID_MIN	   0.30f
#define WIDGET_PREVIEW_MAX_WIDGETS 1024u
#define WIDGET_MAX_USER_NODES	   (WIDGET_PREVIEW_MAX_WIDGETS - 1u)

		void append_unique_tracked(frame_vector_t<std::pair<resource_handle_t, resource_type_e>>& list, resource_handle_t handle, resource_type_e type)
		{
			if (handle == NULL_RESOURCE_HANDLE || type == resource_type_e::invalid)
				return;

			for (const auto& entry : list)
			{
				if (entry.first == handle && entry.second == type)
					return;
			}

			list.push_back({handle, type});
		}

		u32 get_template_node_count(widget_node_type_e type)
		{
			switch (type)
			{
			case widget_node_type_e::button:
			case widget_node_type_e::progress_bar:
				return 2;
			case widget_node_type_e::slider:
				return 3;
			case widget_node_type_e::checkbox:
				return 4;
			default:
				return 1;
			}
		}

		u32 count_subtree_nodes(const widget_def_t& def, sid_t root_guid)
		{
			const widget_node_def_t* node = def.find_node(root_guid);

			if (node == nullptr)
				return 0;

			u32	  count = 1;
			sid_t child = node->first_child_guid;

			for (size_t guard = 0; child != NULL_SID && guard < def.nodes.size(); ++guard)
			{
				const widget_node_def_t* child_node = def.find_node(child);

				if (child_node == nullptr)
					break;

				count += count_subtree_nodes(def, child);
				child = child_node->next_sibling_guid;
			}

			return count;
		}

		void notify_widget_limit_exceeded(u32 requested_total)
		{
			SFG_ERR("cannot add widget(s): {0} exceeds preview UI limit of {1} widgets", requested_total, WIDGET_MAX_USER_NODES);

			char message[160] = {};
			std::snprintf(message, sizeof(message), "Widget limit reached (%u / %u max widgets).", requested_total, WIDGET_MAX_USER_NODES);

			editor_notification_controller_t::get().push_log_notification({
				.message  = message,
				.severity = editor_notification_severity_e::error,
			});
		}
	}

	editor_panel_widget_editor_t::editor_panel_widget_editor_t()
	{
		set_type(EDITOR_PANEL_TYPE_WIDGET_EDITOR);
		set_icon(ICON_FRAME);
		refresh_title();
	}

	editor_panel_widget_editor_t::~editor_panel_widget_editor_t() = default;

	void editor_panel_widget_editor_t::serialize(nlohmann::json& j) const
	{
		j["widget_guid"]   = _widget_guid;
		j["asset_name"]	   = _asset_name;
		j["left_split"]	   = _left_split;
		j["right_split"]   = _right_split;
		j["aspect_preset"] = static_cast<u8>(_aspect_preset);
		j["backdrop_mode"] = static_cast<u8>(_backdrop_mode);
		j["show_guides"]   = _show_guides;
		j["snap_enabled"]  = _snap_enabled;
	}

	void editor_panel_widget_editor_t::deserialize(const nlohmann::json& j)
	{
		_left_split	   = math::clamp(j.value<f32>("left_split", 0.20f), WIDGET_EDITOR_SIDE_MIN, 0.45f);
		_right_split   = math::clamp(j.value<f32>("right_split", 0.72f), _left_split + WIDGET_EDITOR_MID_MIN, 1.0f - WIDGET_EDITOR_SIDE_MIN);
		_aspect_preset = static_cast<widget_stage_aspect_e>(j.value<u8>("aspect_preset", static_cast<u8>(widget_stage_aspect_e::hd_1080p)));
		_backdrop_mode = static_cast<widget_stage_backdrop_e>(j.value<u8>("backdrop_mode", static_cast<u8>(widget_stage_backdrop_e::checkerboard)));
		_show_guides   = j.value<bool>("show_guides", true);
		_snap_enabled  = j.value<bool>("snap_enabled", true);

		apply_pane_splits();
		refresh_stage_toolbar();

		const sid_t	   guid = j.value<sid_t>("widget_guid", NULL_SID);
		const string_t name = j.value<string_t>("asset_name", string_t{});

		if (guid != NULL_SID)
			set_widget(guid, name.c_str());
	}

	void editor_panel_widget_editor_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);

		ui::layout_tree_t&	  tree	= ui.get_tree();
		const editor_theme_t& theme = editor_theme_t::get();

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::row;
		root_in.child_spacing	 = 0.0f;

		ui.set_pre_layout_tick(_root, on_panel_tick, this);

		_left_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_left_pane, "widget_editor_left_pane");
		tree.attach(_root, _left_pane);

		ui::layout_in_t& left_in = tree.in(_left_pane);
		left_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		left_in.size_mode_y		 = ui::axis_mode_e::parent_relative;
		left_in.size_value		 = {_left_split, 1.0f};
		left_in.flow			 = ui::flow_e::column;
		left_in.child_spacing	 = 0.0f;

		_left_split_border.init(ui,
								_root,
								{
									.on_drag   = on_split_border_drag,
									.user_data = this,
									.direction = editor_split_border_direction_e::horizontal,
								});

		_mid_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_mid_pane, "widget_editor_mid_pane");
		tree.attach(_root, _mid_pane);

		ui::layout_in_t& mid_in = tree.in(_mid_pane);
		mid_in.size_mode_x		= ui::axis_mode_e::fill;
		mid_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		mid_in.size_value		= {1.0f, 1.0f};
		mid_in.flow				= ui::flow_e::column;
		mid_in.child_spacing	= 0.0f;

		_right_split_border.init(ui,
								 _root,
								 {
									 .on_drag	= on_split_border_drag,
									 .user_data = this,
									 .direction = editor_split_border_direction_e::horizontal,
								 });

		_right_pane = ui.allocate_widget();
		ui.set_widget_debug_name(_right_pane, "widget_editor_right_pane");
		tree.attach(_root, _right_pane);

		ui::layout_in_t& right_in = tree.in(_right_pane);
		right_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		right_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		right_in.size_value		  = {1.0f - _right_split, 1.0f};
		right_in.flow			  = ui::flow_e::column;
		right_in.child_spacing	  = 0.0f;

		ui.get_paint().set_rect(_left_pane, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});
		ui.get_paint().set_rect(_mid_pane, {.fill_color_a = theme.color_frame_dark, .fill_color_b = theme.color_frame_dark});

		init_hierarchy_pane(ui);
		init_stage_pane(ui);
		init_inspector_pane(ui);

		_preview_ui.init({
			.user_ui_scale			   = 1.0f,
			.dpi_scale				   = 1.0f,
			.max_widgets			   = WIDGET_PREVIEW_MAX_WIDGETS,
			.text_pool_budget_bytes	   = 64 * 1024,
			.snapshot_vertex_max_bytes = 512 * 1024,
			.snapshot_index_max_bytes  = 256 * 1024,
			.pipeline_variant_flags	   = shader_variant_flags_canvas_ldr,
			.render_snapshots_enabled  = true,
		});
		_preview_ui.get_paint().set_pipelines({
			.default_pipeline = DEFAULT_CANVAS_UI_SHADER_ASSET_GUID,
			.text_pipeline	  = DEFAULT_CANVAS_UI_TEXT_SHADER_ASSET_GUID,
			.texture_pipeline = DEFAULT_CANVAS_UI_TEXTURE_SHADER_ASSET_GUID,
		});
		_preview_ui_initialized = true;

		_preview_target_id = editor_app_t::get().get_renderer().create_ui_preview_target(get_stage_resolution(), &_preview_ui);

		_asset_action_listener = editor_asset_manager_t::get().get_operations().add_action_listener(on_assets_action, this);
		editor_payload_controller_t::get().register_listener(on_payload_drop, nullptr, nullptr, this);

		sync_required_resources();
		apply_pane_splits();

		if (_widget_guid != NULL_SID)
		{
			_hierarchy_dirty = true;
			_inspector_dirty = true;
			_preview_dirty	 = true;
		}
	}

	void editor_panel_widget_editor_t::uninit()
	{
		editor_command_system_t::get().clear_user_data(this);
		editor_payload_controller_t::get().unregister_listener(this);

		if (!_asset_action_listener.is_null())
		{
			editor_asset_manager_t::get().get_operations().remove_action_listener(_asset_action_listener);
			_asset_action_listener = {};
		}

		if (_preview_target_id != 0)
		{
			editor_app_t::get().get_renderer().destroy_ui_preview_target(_preview_target_id);
			_preview_target_id = 0;
		}

		clear_preview_widgets();

		if (_preview_ui_initialized)
		{
			_preview_ui.uninit();
			_preview_ui_initialized = false;
		}

		unload_all_required_resources();

		clear_property_edit();
		clear_hierarchy_rows();
		clear_inspector();

		_design_button.uninit();
		_preview_button.uninit();
		_snap_button.uninit();
		_guides_button.uninit();
		_backdrop_button.uninit();
		_zoom_dropdown.uninit();
		_aspect_dropdown.uninit();
		_hierarchy_search.uninit();
		_left_scrollbar.uninit();
		_right_scrollbar.uninit();
		_left_split_border.uninit();
		_right_split_border.uninit();

		_ui->clear_pre_layout_tick(_root);
		_ui->deallocate_widget(_left_pane);
		_ui->deallocate_widget(_mid_pane);
		_ui->deallocate_widget(_right_pane);

		_left_pane				   = NULL_WIDGET;
		_mid_pane				   = NULL_WIDGET;
		_right_pane				   = NULL_WIDGET;
		_hierarchy_scroll		   = NULL_WIDGET;
		_hierarchy_list			   = NULL_WIDGET;
		_stage_toolbar			   = NULL_WIDGET;
		_stage_canvas			   = NULL_WIDGET;
		_inspector_header		   = NULL_WIDGET;
		_inspector_header_name	   = NULL_WIDGET;
		_inspector_header_badge	   = NULL_WIDGET;
		_inspector_header_badge_tx = NULL_WIDGET;
		_inspector_scroll		   = NULL_WIDGET;
		_inspector_content		   = NULL_WIDGET;
		_hierarchy_footer		   = {};

		editor_panel_t::uninit();
	}

	void editor_panel_widget_editor_t::set_widget(sid_t widget_guid, const char* asset_name)
	{
		clear_property_edit();

		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(widget_guid);

		if (asset == nullptr || asset->descriptor != "widget"_hs || asset->embedded_source.empty())
			return;

		const nlohmann::json parsed = nlohmann::json::parse(asset->embedded_source, nullptr, false);

		if (parsed.is_discarded() || !parsed.is_object())
		{
			SFG_ERR("invalid widget JSON for asset {0}", widget_guid);
			return;
		}

		widget_def_t loaded = {};

		try
		{
			parsed.get_to(loaded);
		}
		catch (const nlohmann::json::exception& error)
		{
			SFG_ERR("failed to parse widget asset {0}: {1}", widget_guid, error.what());
			return;
		}

		_widget_guid		   = widget_guid;
		_widget_def			   = std::move(loaded);
		_asset_name			   = (asset_name != nullptr && asset_name[0] != '\0') ? string_t(asset_name) : file_system_t::get_filename_from_path(asset->runtime.relative_path);
		_selected_node_guid	   = _widget_def.get_first_root_guid();
		_selection_anchor_guid = _selected_node_guid;
		_selected_node_guids.resize(0);

		if (_selected_node_guid != NULL_SID)
			_selected_node_guids.push_back(_selected_node_guid);

		_hovered_node_guid = NULL_SID;

		string_t tab_title = "Widget: ";
		tab_title += _asset_name;
		refresh_title(tab_title.c_str());

		sync_required_resources();
		refresh_stage_toolbar();

		_hierarchy_dirty = true;
		_inspector_dirty = true;
		_preview_dirty	 = true;
	}

	void editor_panel_widget_editor_t::apply_external_edit(const widget_def_t& def, sid_t selected_node_guid)
	{
		clear_property_edit();
		_widget_def			   = def;
		_selected_node_guid	   = _widget_def.find_node(selected_node_guid) != nullptr ? selected_node_guid : _widget_def.get_first_root_guid();
		_selection_anchor_guid = _selected_node_guid;
		_selected_node_guids.resize(0);

		if (_selected_node_guid != NULL_SID)
			_selected_node_guids.push_back(_selected_node_guid);

		sync_required_resources();
		_hierarchy_dirty = true;
		_inspector_dirty = true;
		_preview_dirty	 = true;
	}

	void editor_panel_widget_editor_t::apply_pane_splits()
	{
		if (_ui == nullptr || _left_pane == NULL_WIDGET || _right_pane == NULL_WIDGET)
			return;

		ui::layout_tree_t& tree			  = _ui->get_tree();
		tree.in(_left_pane).size_value.x  = _left_split;
		tree.in(_right_pane).size_value.x = 1.0f - _right_split;
		tree.mark_layout_dirty();
	}

	void editor_panel_widget_editor_t::sync_required_resources()
	{
		frame_vector_t<std::pair<resource_handle_t, resource_type_e>> required = {};
		required.reserve(32);

		append_unique_tracked(required, DEFAULT_FONT_ASSET_GUID, resource_type_e::font);
		append_unique_tracked(required, DEFAULT_CANVAS_UI_SHADER_ASSET_GUID, resource_type_e::shader);
		append_unique_tracked(required, DEFAULT_CANVAS_UI_TEXT_SHADER_ASSET_GUID, resource_type_e::shader);
		append_unique_tracked(required, DEFAULT_CANVAS_UI_TEXTURE_SHADER_ASSET_GUID, resource_type_e::shader);

		for (const widget_node_def_t& node : _widget_def.nodes)
		{
			append_unique_tracked(required, node.text_style.font, resource_type_e::font);
			append_unique_tracked(required, node.shader, resource_type_e::shader);
			append_unique_tracked(required, node.texture, resource_type_e::texture);
		}

		resource_manager_t& resources = resource_manager_t::get();

		for (size_t i = _loaded_resources.size(); i > 0; --i)
		{
			const tracked_resource_t& loaded = _loaded_resources[i - 1];
			const auto				  it	 = std::find_if(required.begin(), required.end(), [&](const auto& req) { return req.first == loaded.handle && req.second == loaded.type; });

			if (it == required.end())
			{
				resources.unload_resource(loaded.handle, false);
				_loaded_resources.erase(_loaded_resources.begin() + static_cast<std::ptrdiff_t>(i - 1));
			}
		}

		for (const auto& req : required)
		{
			const auto it = std::find_if(_loaded_resources.begin(), _loaded_resources.end(), [&](const tracked_resource_t& loaded) { return loaded.handle == req.first && loaded.type == req.second; });

			if (it != _loaded_resources.end())
				continue;

			if (resources.load_resource(req.first, req.second) != resource_state_e::failed)
			{
				_loaded_resources.push_back({
					.handle = req.first,
					.type	= req.second,
				});
			}
		}
	}

	void editor_panel_widget_editor_t::unload_all_required_resources()
	{
		resource_manager_t& resources = resource_manager_t::get();

		for (size_t i = _loaded_resources.size(); i > 0; --i)
			resources.unload_resource(_loaded_resources[i - 1].handle, false);

		_loaded_resources.resize(0);
	}

	void editor_panel_widget_editor_t::clear_preview_widgets()
	{
		if (_preview_ui_initialized)
		{
			for (const ui::widget_id_t wid : _preview_root_widgets)
			{
				if (wid != NULL_WIDGET)
					_preview_ui.deallocate_widget(wid);
			}
		}

		_preview_root_widgets.resize(0);
		_preview_guid_to_widget.clear();
		_preview_widget_to_guid.clear();
	}

	void editor_panel_widget_editor_t::build_preview_subtree(ui::widget_id_t parent_wid, sid_t first_child_guid)
	{
		ui::layout_tree_t&			tree	  = _preview_ui.get_tree();
		ui::paint_layer_t&			paint	  = _preview_ui.get_paint();
		const ui::paint_pipelines_t pipelines = paint.get_pipelines();
		resource_manager_t&			resources = resource_manager_t::get();

		sid_t cur_guid = first_child_guid;

		for (size_t guard = 0; cur_guid != NULL_SID && guard < _widget_def.nodes.size(); ++guard)
		{
			const widget_node_def_t* node = _widget_def.find_node(cur_guid);

			if (node == nullptr)
				break;

			if (_preview_guid_to_widget.size() >= WIDGET_MAX_USER_NODES)
			{
				notify_widget_limit_exceeded(static_cast<u32>(_widget_def.nodes.size()));
				return;
			}

			const ui::widget_id_t id = _preview_ui.allocate_widget();

			if (node->name[0] != '\0')
				_preview_ui.set_widget_debug_name(id, node->name);

			tree.attach(parent_wid, id);

			if (parent_wid == tree.get_root())
				_preview_root_widgets.push_back(id);

			const u32 parent_order = tree.draw_order_const(parent_wid);
			i64		  target_order = static_cast<i64>(parent_order) + static_cast<i64>(node->draw_order_offset);

			if (node->paint_kind == ui::paint_kind_e::text && node->draw_order_offset == 0 && paint.def(parent_wid).kind == ui::paint_kind_e::rect)
				target_order += 1;

			if (target_order < 0)
				target_order = 0;

			tree.draw_order(id) = static_cast<u32>(target_order);
			tree.in(id)			= node->layout;

			ui::ui_render_state_t state = {};

			if (node->paint_kind == ui::paint_kind_e::rect)
			{
				if (node->texture != NULL_RESOURCE_HANDLE)
				{
					state.pipeline			  = node->shader != NULL_RESOURCE_HANDLE ? node->shader : pipelines.texture_pipeline;
					state.constants[0].type	  = ui::ui_resource_type_e::texture;
					state.constants[0].handle = node->texture;
				}
				else
					state.pipeline = node->shader != NULL_RESOURCE_HANDLE ? node->shader : pipelines.default_pipeline;

				paint.set_rect(id, node->rect, state);
			}
			else if (node->paint_kind == ui::paint_kind_e::text)
			{
				ui::vg_text_style_t text_style = node->text_style;

				if (text_style.font == NULL_RESOURCE_HANDLE || resources.find_entry(text_style.font) == nullptr)
					text_style.font = DEFAULT_FONT_ASSET_GUID;

				state.pipeline = node->shader != NULL_RESOURCE_HANDLE ? node->shader : pipelines.text_pipeline;
				_preview_ui.set_widget_text(id, node->text.c_str(), static_cast<u32>(node->text.size()));
				paint.set_text(id, _preview_ui.widget_text(id), _preview_ui.widget_text_len(id), text_style, state);
			}

			if ((node->state_flags & ui::psf_has_hover) != 0)
				paint.set_hover_color(id, node->hover_color);

			if ((node->state_flags & ui::psf_has_press) != 0)
				paint.set_press_color(id, node->press_color);

			if ((node->state_flags & ui::psf_has_focus) != 0)
				paint.set_focus_color(id, node->focus_color);

			if ((node->state_flags & ui::psf_has_disabled) != 0)
				paint.set_disabled_color(id, node->disabled_color);

			_preview_guid_to_widget[node->guid] = id;
			_preview_widget_to_guid[id]			= node->guid;

			if (node->first_child_guid != NULL_SID)
				build_preview_subtree(id, node->first_child_guid);

			cur_guid = node->next_sibling_guid;
		}
	}

	void editor_panel_widget_editor_t::rebuild_preview()
	{
		_preview_dirty = false;

		if (!_preview_ui_initialized)
			return;

		clear_preview_widgets();
		build_preview_subtree(_preview_ui.get_tree().get_root(), _widget_def.get_first_root_guid());
	}

	void editor_panel_widget_editor_t::tick_preview(f32 dt_seconds)
	{
		if (!_preview_ui_initialized)
			return;

		const vec2u16_t res = get_stage_resolution();
		_preview_ui.tick({0.0f, 0.0f, static_cast<f32>(res.x), static_cast<f32>(res.y)}, 1.0f, dt_seconds);
		_preview_ui.publish_frame();
	}

	ui::widget_id_t editor_panel_widget_editor_t::find_preview_widget(sid_t node_guid) const
	{
		const auto it = _preview_guid_to_widget.find(node_guid);
		return it != _preview_guid_to_widget.end() ? it->second : NULL_WIDGET;
	}

	sid_t editor_panel_widget_editor_t::find_preview_node_guid(ui::widget_id_t wid) const
	{
		const auto it = _preview_widget_to_guid.find(wid);
		return it != _preview_widget_to_guid.end() ? it->second : NULL_SID;
	}

	void editor_panel_widget_editor_t::commit_edit(const widget_def_t& previous, sid_t previous_selected, sid_t post_selected)
	{
		if (_widget_guid == NULL_SID)
			return;

		editor_command_widget_edit_t::edit(this, _widget_guid, previous, _widget_def, previous_selected, post_selected);
		sync_required_resources();
		_preview_dirty = true;
	}

	void editor_panel_widget_editor_t::begin_property_edit()
	{
		clear_property_edit();
		_edit_previous			= _widget_def;
		_edit_previous_selected = _selected_node_guid;
		_edit_active			= true;
	}

	void editor_panel_widget_editor_t::submit_property_edit()
	{
		if (!_edit_active)
			return;

		commit_edit(_edit_previous, _edit_previous_selected, _selected_node_guid);
		clear_property_edit();
	}

	void editor_panel_widget_editor_t::clear_property_edit()
	{
		_edit_previous.nodes.resize(0);
		_edit_previous_selected = NULL_SID;
		_edit_active			= false;
	}

	bool editor_panel_widget_editor_t::is_node_selected(sid_t node_guid) const
	{
		if (node_guid == NULL_SID)
			return false;

		return std::find(_selected_node_guids.begin(), _selected_node_guids.end(), node_guid) != _selected_node_guids.end();
	}

	void editor_panel_widget_editor_t::select_node(sid_t node_guid, bool focus_hierarchy)
	{
		_hierarchy_focused = focus_hierarchy;

		const bool same_selection = (_selected_node_guid == node_guid) && ((node_guid == NULL_SID && _selected_node_guids.empty()) || (_selected_node_guids.size() == 1 && _selected_node_guids[0] == node_guid));

		if (same_selection)
		{
			refresh_hierarchy_selection_visuals();
			return;
		}

		clear_property_edit();
		_selected_node_guid	   = node_guid;
		_selection_anchor_guid = node_guid;
		_selected_node_guids.resize(0);

		if (node_guid != NULL_SID)
			_selected_node_guids.push_back(node_guid);

		refresh_hierarchy_selection_visuals();
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::toggle_node_selection(sid_t node_guid, bool focus_hierarchy)
	{
		if (node_guid == NULL_SID)
			return;

		clear_property_edit();
		_hierarchy_focused = focus_hierarchy;

		const auto it = std::find(_selected_node_guids.begin(), _selected_node_guids.end(), node_guid);

		if (it != _selected_node_guids.end())
		{
			_selected_node_guids.erase(it);

			if (_selected_node_guid == node_guid)
				_selected_node_guid = _selected_node_guids.empty() ? NULL_SID : _selected_node_guids.back();
		}
		else
		{
			_selected_node_guids.push_back(node_guid);
			_selected_node_guid	   = node_guid;
			_selection_anchor_guid = node_guid;
		}

		refresh_hierarchy_selection_visuals();
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::select_node_range(sid_t target_node_guid, bool focus_hierarchy)
	{
		if (target_node_guid == NULL_SID)
			return;

		clear_property_edit();
		_hierarchy_focused = focus_hierarchy;

		i64 anchor_idx = -1;
		i64 target_idx = -1;

		for (size_t i = 0; i < _hierarchy_items.size(); ++i)
		{
			if (_hierarchy_items[i].node_guid == _selection_anchor_guid)
				anchor_idx = static_cast<i64>(i);

			if (_hierarchy_items[i].node_guid == target_node_guid)
				target_idx = static_cast<i64>(i);
		}

		if (target_idx < 0)
		{
			select_node(target_node_guid, focus_hierarchy);
			return;
		}

		if (anchor_idx < 0)
		{
			anchor_idx			   = target_idx;
			_selection_anchor_guid = target_node_guid;
		}

		const size_t lo = static_cast<size_t>(math::min(anchor_idx, target_idx));
		const size_t hi = static_cast<size_t>(math::max(anchor_idx, target_idx));

		_selected_node_guids.resize(0);

		for (size_t i = lo; i <= hi; ++i)
			_selected_node_guids.push_back(_hierarchy_items[i].node_guid);

		_selected_node_guid = target_node_guid;

		refresh_hierarchy_selection_visuals();
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::select_all_nodes()
	{
		if (_hierarchy_items.empty())
			return;

		clear_property_edit();
		_hierarchy_focused = true;
		_selected_node_guids.resize(0);
		_selected_node_guids.reserve(_hierarchy_items.size());

		for (const hierarchy_item_t& item : _hierarchy_items)
			_selected_node_guids.push_back(item.node_guid);

		_selected_node_guid	   = _selected_node_guids.back();
		_selection_anchor_guid = _selected_node_guids.front();

		refresh_hierarchy_selection_visuals();
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::create_node(widget_node_type_e type, sid_t parent_node_guid)
	{
		if (_widget_guid == NULL_SID)
			return;

		const u32 requested_total = static_cast<u32>(_widget_def.nodes.size()) + get_template_node_count(type);

		if (requested_total > WIDGET_MAX_USER_NODES)
		{
			notify_widget_limit_exceeded(requested_total);
			return;
		}

		const widget_def_t previous			 = _widget_def;
		const sid_t		   previous_selected = _selected_node_guid;

		if (parent_node_guid != NULL_SID)
			_expanded_nodes[parent_node_guid] = true;

		_selected_node_guid	   = _widget_def.add_template_node(type, parent_node_guid);
		_selection_anchor_guid = _selected_node_guid;
		_selected_node_guids.resize(0);

		if (_selected_node_guid != NULL_SID)
			_selected_node_guids.push_back(_selected_node_guid);

		commit_edit(previous, previous_selected, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::duplicate_node(sid_t node_guid)
	{
		if (_widget_guid == NULL_SID || node_guid == NULL_SID)
			return;

		const u32 requested_total = static_cast<u32>(_widget_def.nodes.size()) + count_subtree_nodes(_widget_def, node_guid);

		if (requested_total > WIDGET_MAX_USER_NODES)
		{
			notify_widget_limit_exceeded(requested_total);
			return;
		}

		const widget_def_t previous			 = _widget_def;
		const sid_t		   previous_selected = _selected_node_guid;
		const sid_t		   new_guid			 = _widget_def.duplicate_subtree(node_guid);

		if (new_guid == NULL_SID)
			return;

		_selected_node_guid	   = new_guid;
		_selection_anchor_guid = new_guid;
		_selected_node_guids.resize(0);
		_selected_node_guids.push_back(new_guid);

		commit_edit(previous, previous_selected, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::duplicate_selected_nodes()
	{
		if (_widget_guid == NULL_SID || _selected_node_guids.empty())
			return;

		if (_selected_node_guids.size() == 1)
		{
			duplicate_node(_selected_node_guids[0]);
			return;
		}

		frame_vector_t<sid_t> targets = {};
		targets.reserve(_selected_node_guids.size());

		for (const sid_t g : _selected_node_guids)
		{
			bool has_selected_ancestor = false;

			for (const sid_t other : _selected_node_guids)
			{
				if (other != g && _widget_def.is_descendant_of(g, other))
				{
					has_selected_ancestor = true;
					break;
				}
			}

			if (!has_selected_ancestor)
				targets.push_back(g);
		}

		if (targets.empty())
			return;

		u32 additional_nodes = 0;

		for (const sid_t g : targets)
			additional_nodes += count_subtree_nodes(_widget_def, g);

		const u32 requested_total = static_cast<u32>(_widget_def.nodes.size()) + additional_nodes;

		if (requested_total > WIDGET_MAX_USER_NODES)
		{
			notify_widget_limit_exceeded(requested_total);
			return;
		}

		const widget_def_t previous			 = _widget_def;
		const sid_t		   previous_selected = _selected_node_guid;
		vector_t<sid_t>	   new_guids		 = {};
		new_guids.reserve(targets.size());

		for (const sid_t g : targets)
		{
			const sid_t new_g = _widget_def.duplicate_subtree(g);

			if (new_g != NULL_SID)
				new_guids.push_back(new_g);
		}

		if (new_guids.empty())
			return;

		_selected_node_guids   = std::move(new_guids);
		_selected_node_guid	   = _selected_node_guids.back();
		_selection_anchor_guid = _selected_node_guids.front();

		commit_edit(previous, previous_selected, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::delete_node(sid_t node_guid)
	{
		if (_widget_guid == NULL_SID || node_guid == NULL_SID)
			return;

		const widget_def_t previous			 = _widget_def;
		const sid_t		   previous_selected = _selected_node_guid;

		if (!_widget_def.delete_subtree(node_guid))
			return;

		if (_selected_node_guid == node_guid || _widget_def.find_node(_selected_node_guid) == nullptr)
			_selected_node_guid = _widget_def.get_first_root_guid();

		_selection_anchor_guid = _selected_node_guid;
		_selected_node_guids.resize(0);

		if (_selected_node_guid != NULL_SID)
			_selected_node_guids.push_back(_selected_node_guid);

		if (_hovered_node_guid == node_guid)
			_hovered_node_guid = NULL_SID;

		commit_edit(previous, previous_selected, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::delete_selected_nodes()
	{
		if (_widget_guid == NULL_SID || _selected_node_guids.empty())
			return;

		if (_selected_node_guids.size() == 1)
		{
			delete_node(_selected_node_guids[0]);
			return;
		}

		const widget_def_t previous			 = _widget_def;
		const sid_t		   previous_selected = _selected_node_guid;
		bool			   any_deleted		 = false;

		for (const sid_t g : _selected_node_guids)
		{
			if (_widget_def.delete_subtree(g))
				any_deleted = true;
		}

		if (!any_deleted)
			return;

		_selected_node_guid	   = _widget_def.get_first_root_guid();
		_selection_anchor_guid = _selected_node_guid;
		_selected_node_guids.resize(0);

		if (_selected_node_guid != NULL_SID)
			_selected_node_guids.push_back(_selected_node_guid);

		_hovered_node_guid = NULL_SID;

		commit_edit(previous, previous_selected, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::move_node_sibling(sid_t node_guid, i32 delta)
	{
		if (_widget_guid == NULL_SID || node_guid == NULL_SID)
			return;

		const widget_def_t previous = _widget_def;

		if (!_widget_def.move_sibling(node_guid, delta))
			return;

		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_hierarchy_dirty = true;
	}

	void editor_panel_widget_editor_t::reparent_node(sid_t node_guid, sid_t new_parent_guid)
	{
		if (_widget_guid == NULL_SID || node_guid == NULL_SID || node_guid == new_parent_guid)
			return;

		if (new_parent_guid != NULL_SID && _widget_def.is_descendant_of(new_parent_guid, node_guid))
			return;

		const widget_def_t previous = _widget_def;

		if (new_parent_guid != NULL_SID)
			_expanded_nodes[new_parent_guid] = true;

		_widget_def.attach_node(node_guid, new_parent_guid);

		if (previous == _widget_def)
			return;

		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::reparent_selected_nodes(sid_t dragged_node_guid, sid_t new_parent_guid)
	{
		if (_widget_guid == NULL_SID || dragged_node_guid == NULL_SID)
			return;

		if (!is_node_selected(dragged_node_guid) || _selected_node_guids.size() <= 1)
		{
			reparent_node(dragged_node_guid, new_parent_guid);
			return;
		}

		frame_vector_t<sid_t> targets = {};
		targets.reserve(_selected_node_guids.size());

		for (const sid_t g : _selected_node_guids)
		{
			if (g == new_parent_guid)
				continue;

			if (new_parent_guid != NULL_SID && _widget_def.is_descendant_of(new_parent_guid, g))
				continue;

			bool has_selected_ancestor = false;

			for (const sid_t other : _selected_node_guids)
			{
				if (other != g && _widget_def.is_descendant_of(g, other))
				{
					has_selected_ancestor = true;
					break;
				}
			}

			if (!has_selected_ancestor)
				targets.push_back(g);
		}

		if (targets.empty())
			return;

		const widget_def_t previous = _widget_def;

		if (new_parent_guid != NULL_SID)
			_expanded_nodes[new_parent_guid] = true;

		for (const sid_t g : targets)
			_widget_def.attach_node(g, new_parent_guid);

		if (previous == _widget_def)
			return;

		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::toggle_node_visibility(sid_t node_guid)
	{
		widget_node_def_t* node = _widget_def.find_node(node_guid);

		if (node == nullptr)
			return;

		const widget_def_t previous = _widget_def;

		if ((node->layout.flags & ui::wf_visible) != 0)
			node->layout.flags &= static_cast<u16>(~ui::wf_visible);
		else
			node->layout.flags |= ui::wf_visible;

		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_hierarchy_dirty = true;

		if (node_guid == _selected_node_guid)
			_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::toggle_selected_visibility(sid_t fallback_node_guid)
	{
		if (!is_node_selected(fallback_node_guid) || _selected_node_guids.size() <= 1)
		{
			toggle_node_visibility(fallback_node_guid);
			return;
		}

		const widget_node_def_t* primary = _widget_def.find_node(fallback_node_guid);

		if (primary == nullptr)
			return;

		const bool		   target_visible = (primary->layout.flags & ui::wf_visible) == 0;
		const widget_def_t previous		  = _widget_def;

		for (const sid_t g : _selected_node_guids)
		{
			widget_node_def_t* node = _widget_def.find_node(g);

			if (node == nullptr)
				continue;

			if (target_visible)
				node->layout.flags |= ui::wf_visible;
			else
				node->layout.flags &= static_cast<u16>(~ui::wf_visible);
		}

		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_hierarchy_dirty = true;
		_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::rename_node(sid_t node_guid, const char* new_name)
	{
		if (new_name == nullptr || new_name[0] == '\0')
			return;

		widget_node_def_t* node = _widget_def.find_node(node_guid);

		if (node == nullptr || std::strcmp(node->name, new_name) == 0)
			return;

		const widget_def_t previous = _widget_def;
		widget_def_t::set_node_name(*node, new_name);
		commit_edit(previous, _selected_node_guid, _selected_node_guid);
		_hierarchy_dirty = true;

		if (node_guid == _selected_node_guid)
			_inspector_dirty = true;
	}

	void editor_panel_widget_editor_t::on_panel_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);

		if (panel._hierarchy_dirty)
			panel.rebuild_hierarchy();

		if (panel._inspector_dirty)
			panel.rebuild_inspector();

		if (panel._preview_dirty)
			panel.rebuild_preview();

		panel.tick_preview(dt_seconds);
	}

	void editor_panel_widget_editor_t::on_split_border_drag(editor_split_border_t& border, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_panel_widget_editor_t& panel	   = *static_cast<editor_panel_widget_editor_t*>(user_data);
		const ui::layout_out_t&		  root_out = panel._ui->get_tree().out(panel._root);

		if (root_out.size.x <= 1.0f)
			return;

		const f32 ratio_delta = delta.x / root_out.size.x;

		if (&border == &panel._left_split_border)
			panel._left_split = math::clamp(panel._left_split + ratio_delta, WIDGET_EDITOR_SIDE_MIN, panel._right_split - WIDGET_EDITOR_MID_MIN);
		else if (&border == &panel._right_split_border)
			panel._right_split = math::clamp(panel._right_split + ratio_delta, panel._left_split + WIDGET_EDITOR_MID_MIN, 1.0f - WIDGET_EDITOR_SIDE_MIN);

		panel.apply_pane_splits();
	}

	void editor_panel_widget_editor_t::on_assets_action(editor_asset_manager_t& manager, editor_asset_action_e action, span_t<const sid_t> asset_ids, void* user_data)
	{
		editor_panel_widget_editor_t& panel = *static_cast<editor_panel_widget_editor_t*>(user_data);

		if (action == editor_asset_action_e::deleted)
		{
			for (size_t i = 0; i < asset_ids.size; ++i)
			{
				if (asset_ids.data[i] == panel._widget_guid)
				{
					editor_surface_controller_t::get().request_close_panel(&panel);
					return;
				}
			}
		}
		else if (action == editor_asset_action_e::cooked)
		{
			bool any_tracked = false;

			for (size_t i = 0; i < asset_ids.size; ++i)
			{
				const sid_t id = asset_ids.data[i];

				for (const tracked_resource_t& loaded : panel._loaded_resources)
				{
					if (loaded.handle == id)
					{
						resource_manager_t::get().reload_resource(id);
						any_tracked = true;
						break;
					}
				}
			}

			if (any_tracked)
				panel._preview_dirty = true;
		}
	}
}
