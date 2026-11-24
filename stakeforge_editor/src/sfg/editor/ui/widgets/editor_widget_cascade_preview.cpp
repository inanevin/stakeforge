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

#include "editor/ui/widgets/editor_widget_cascade_preview.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/world/editor_world.hpp"
#include <sfg/core/data/char_util.hpp>
#include <sfg/core/gfx/util/shadow_util.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/runtime/engine/engine_runtime.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world_util.hpp>

namespace sfg
{
	void editor_widget_cascade_preview_t::init(ui::ui_context& ui, ui::widget_id_t parent, span_t<directional_shadow_settings_t*> settings, editor_world_handle_t world, f32 indentation)
	{
		_ui	   = &ui;
		_world = world;
		_settings.assign(settings.begin(), settings.end());

		ui::layout_tree_t&			 tree	  = ui.get_tree();
		ui::paint_layer_t&			 paint	  = ui.get_paint();
		const editor_theme_t&		 theme	  = editor_theme_t::get();
		editor_tooltip_controller_t& tooltips = *editor_tooltip_controller_t::find(ui);

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "cascade_preview");
		tree.attach(parent, _root);
		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value.x	 = 1.0f;
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = theme.margin_vertical;
		root_in.child_margins	 = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, indentation};

		_bar = ui.allocate_widget();
		ui.set_widget_debug_name(_bar, "cascade_preview_bar");
		tree.attach(_root, _bar);
		ui::layout_in_t& bar_in = tree.in(_bar);
		bar_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		bar_in.size_value		= {1.0f, theme.item_height};

		const vec4f_t colors[] = {
			theme.color_accent1,
			theme.color_accent_green,
			theme.color_accent_warn,
			theme.color_accent2,
			theme.color_accent0_light,
			theme.color_accent1_dim,
			theme.color_accent_err,
			theme.color_accent2_dark,
		};

		for (u8 i = 0; i < directional_shadow_settings_t::MAX_CASCADES; ++i)
		{
			segment_t& segment = _segments[i];
			segment.widget	   = ui.allocate_widget();
			ui.set_widget_debug_name(segment.widget, "cascade_preview_segment");
			tree.attach(_bar, segment.widget);
			ui::layout_in_t& segment_in = tree.in(segment.widget);
			segment_in.flags			= ui::wf_visible | ui::wf_input;
			segment_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
			segment_in.size_mode_x		= ui::axis_mode_e::parent_relative;
			segment_in.size_mode_y		= ui::axis_mode_e::parent_relative;
			segment_in.size_value.y		= 1.0f;

			paint.set_rect(segment.widget,
						   {
							   .fill_color_a	  = colors[i],
							   .fill_color_b	  = colors[i],
							   .outline_color	  = theme.color_frame,
							   .outline_thickness = theme.divider_thickness,
						   });

			tooltips.set_tooltip(segment.widget, {.text = segment.tooltip});
		}

		_label = ui.allocate_widget();
		ui.set_widget_debug_name(_label, "cascade_preview_range");
		tree.attach(_root, _label);
		ui::layout_in_t& label_in = tree.in(_label);
		label_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		label_in.size_value		  = {1.0f, theme.text_small_px_size + theme.margin_vertical};

		paint.set_text(_label,
					   nullptr,
					   0,
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text1,
						   .point_size	= theme.text_small_px_size,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		refresh();
		ui.set_pre_layout_tick(_root, on_pre_layout_tick, this);
	}

	void editor_widget_cascade_preview_t::uninit()
	{
		editor_tooltip_controller_t& tooltips = *editor_tooltip_controller_t::find(*_ui);

		for (const segment_t& segment : _segments)
			tooltips.clear_tooltip(segment.widget);

		_ui->deallocate_widget(_root);
		_settings.resize(0);
		_ui			   = nullptr;
		_world		   = {};
		_root		   = NULL_WIDGET;
		_bar		   = NULL_WIDGET;
		_label		   = NULL_WIDGET;
		_cascade_count = 0;
	}

	void editor_widget_cascade_preview_t::show_message(const char* text)
	{
		_ui->get_tree().set_visible(_bar, false);
		_ui->set_widget_text(_label, text);
		_cascade_count = 0;
	}

	void editor_widget_cascade_preview_t::refresh()
	{
		ui::layout_tree_t& tree = _ui->get_tree();

		for (ui::widget_id_t ancestor = _root; ancestor != NULL_WIDGET; ancestor = tree.node(ancestor).parent)
			if ((tree.in_const(ancestor).flags & ui::wf_visible) == 0)
				return;

		const world_t&	  world			= editor_world_controller_t::get().get_editor_world(_world)->get_world();
		const entity_id_t camera_entity = world_util_t::get_active_camera(world);

		if (camera_entity == NULL_ENTITY_ID)
		{
			show_message("Cascade preview requires an active camera.");
			return;
		}

		const component_camera_t& camera		= world.get_component_table(type_id_t<component_camera_t>::value).get_as_const<component_camera_t>(camera_entity);
		const project_settings_t& project		= engine_runtime_t::get().get_project_settings();
		f32						  quality_scale = 1.0f;

		switch (project.quality_level)
		{
		case engine_quality_level_e::low:
			quality_scale = 0.5f;
			break;
		case engine_quality_level_e::medium:
			quality_scale = 0.75f;
			break;
		case engine_quality_level_e::high:
			break;
		case engine_quality_level_e::ultra:
			quality_scale = 2.0f;
			break;
		}

		const f32  near_plane  = camera.near_plane;
		const f32  far_plane   = math::min(camera.far_plane, project.shadows.shadow_distance * quality_scale);
		const bool valid_range = std::isfinite(near_plane) && std::isfinite(far_plane) && near_plane > 0.0f && far_plane > near_plane;

		if (!valid_range)
		{
			show_message("No valid camera-to-shadow depth range.");
			return;
		}

		const u8 cascade_count = math::min<u8>(_settings.front()->cascade_count, directional_shadow_settings_t::MAX_CASCADES);

		if (cascade_count == 0)
		{
			show_message("No shadow cascades.");
			return;
		}

		const directional_shadow_settings_t& settings													   = *_settings.front();
		f32									 split_depths[directional_shadow_settings_t::MAX_CASCADES + 1] = {};

		for (u8 i = 0; i <= cascade_count; ++i)
			split_depths[i] = shadow_util_t::get_directional_split_depth(settings, near_plane, far_plane, i, cascade_count);

		for (size_t light_index = 1; light_index < _settings.size(); ++light_index)
		{
			const directional_shadow_settings_t& light_settings = *_settings[light_index];

			if (math::min<u8>(light_settings.cascade_count, directional_shadow_settings_t::MAX_CASCADES) != cascade_count)
			{
				show_message("Multiple cascade distributions.");
				return;
			}

			for (u8 i = 1; i < cascade_count; ++i)
			{
				const f32 depth = shadow_util_t::get_directional_split_depth(light_settings, near_plane, far_plane, i, cascade_count);

				if (depth != split_depths[i])
				{
					show_message("Multiple cascade distributions.");
					return;
				}
			}
		}

		bool changed = _cascade_count != cascade_count;

		for (u8 i = 0; i <= cascade_count; ++i)
			changed |= _split_depths[i] != split_depths[i];

		if (!changed)
			return;

		_cascade_count = cascade_count;
		SFG_MEMCPY(_split_depths, split_depths, sizeof(split_depths));
		tree.set_visible(_bar, true);

		for (u8 i = 0; i < directional_shadow_settings_t::MAX_CASCADES; ++i)
		{
			segment_t& segment = _segments[i];
			tree.set_visible(segment.widget, i < cascade_count);

			if (i >= cascade_count)
				continue;

			const f32		 start		= (split_depths[i] - near_plane) / (far_plane - near_plane);
			const f32		 end		= (split_depths[i + 1] - near_plane) / (far_plane - near_plane);
			ui::layout_in_t& segment_in = tree.in(segment.widget);
			segment_in.pos_value.x		= start;
			segment_in.size_value.x		= end - start;

			char* cursor	 = segment.tooltip;
			char* buffer_end = segment.tooltip + sizeof(segment.tooltip);
			char_util::append(cursor, buffer_end, "Cascade ");
			char_util::append_u32(cursor, buffer_end, i);
			char_util::append(cursor, buffer_end, ": ");
			char_util::append_double(cursor, buffer_end, split_depths[i], 2);
			char_util::append(cursor, buffer_end, " - ");
			char_util::append_double(cursor, buffer_end, split_depths[i + 1], 2);
			char_util::append(cursor, buffer_end, " world units (");
			char_util::append_double(cursor, buffer_end, (end - start) * 100.0f, 1);
			char_util::append(cursor, buffer_end, "%)");
		}

		char  text[128]	 = {};
		char* cursor	 = text;
		char* buffer_end = text + sizeof(text);
		char_util::append(cursor, buffer_end, "Camera depth: ");
		char_util::append_double(cursor, buffer_end, near_plane, 2);
		char_util::append(cursor, buffer_end, " - ");
		char_util::append_double(cursor, buffer_end, far_plane, 2);
		char_util::append(cursor, buffer_end, " world units");
		_ui->set_widget_text(_label, text);
	}

	void editor_widget_cascade_preview_t::on_pre_layout_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		static_cast<editor_widget_cascade_preview_t*>(user_data)->refresh();
	}
}
