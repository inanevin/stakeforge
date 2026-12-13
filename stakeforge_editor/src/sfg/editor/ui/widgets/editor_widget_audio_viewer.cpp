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

#include "editor/ui/widgets/editor_widget_audio_viewer.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_audio.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/audio.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/ui/vg/vg_canvas.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_widget_audio_viewer_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		_ui = &ui;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_root = ui.allocate_widget();
		ui.set_widget_debug_name(_root, "audio_viewer");
		tree.attach(parent, _root);

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		root_in.size_mode_y		 = ui::axis_mode_e::sum_children;
		root_in.size_value		 = {1.0f, 1.0f};
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = theme.item_spacing;
		root_in.child_margins	 = {theme.margin_vertical, 0.0f, theme.margin_vertical, 0.0f};

		_audio_fold.init(ui, _root, {.label = "Audio", .folded = false});

		_transport = ui.allocate_widget();
		ui.set_widget_debug_name(_transport, "audio_transport");
		tree.attach(_audio_fold.get_body(), _transport);

		ui::layout_in_t& transport_in = tree.in(_transport);
		transport_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		transport_in.size_mode_y	  = ui::axis_mode_e::fixed;
		transport_in.size_value		  = {1.0f, theme.action_button_height + theme.margin_vertical * 2.0f};
		transport_in.child_margins	  = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};
		transport_in.child_spacing	  = theme.item_spacing;
		transport_in.flow			  = ui::flow_e::row;

		_play_button.init(ui,
						  _transport,
						  {
							  .icon			  = ICON_PLAY,
							  .toggled_icon	  = ICON_PAUSE,
							  .tooltip		  = "Play or pause",
							  .on_clicked	  = on_play_clicked,
							  .user_data	  = this,
							  .size			  = theme.action_button_height,
							  .icon_size	  = theme.icon_default_px_size,
							  .style		  = editor_icon_button_style_e::toolbar_accent,
							  .toggle_enabled = true,
						  });

		_reset_button.init(ui,
						   _transport,
						   {
							   .icon	   = ICON_RESET,
							   .tooltip	   = "Return to start",
							   .on_clicked = on_reset_clicked,
							   .user_data  = this,
							   .size	   = theme.action_button_height,
							   .icon_size  = theme.icon_default_px_size,
							   .style	   = editor_icon_button_style_e::toolbar,
						   });

		_scrub_bar = ui.allocate_widget();
		ui.set_widget_debug_name(_scrub_bar, "audio_scrub_bar");
		tree.attach(_transport, _scrub_bar);

		ui::layout_in_t& scrub_in = tree.in(_scrub_bar);
		scrub_in.flags			  = ui::wf_visible | ui::wf_input | ui::wf_disabled;
		scrub_in.size_mode_x	  = ui::axis_mode_e::fill;
		scrub_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		scrub_in.size_value		  = {1.0f, 1.0f};

		paint.set_custom(_scrub_bar, draw_scrub_bar, this);
		ui.get_input().set_listener(_scrub_bar, {.on_press = on_scrub_press, .on_drag = on_scrub_drag, .user_data = this});

		_time_label = ui.allocate_widget();
		ui.set_widget_debug_name(_time_label, "audio_time_label");
		tree.attach(_transport, _time_label);

		ui::layout_in_t& time_label_in = tree.in(_time_label);
		time_label_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		time_label_in.pos_value.y	   = 0.5f;
		time_label_in.anchor_y		   = ui::anchor_e::center;

		_cook_fold.init(ui, _root, {.label = "Cook Options", .folded = false});
		_reflection.init(ui, _cook_fold.get_body(), {});

		ui.set_pre_layout_tick(_root, on_tick, this);
		_play_button.set_disabled(true);
		_reset_button.set_disabled(true);
		update_time_label();
	}

	void editor_widget_audio_viewer_t::uninit()
	{
		clear_audio();
		_ui->clear_pre_layout_tick(_root);
		_reflection.uninit();
		_cook_fold.uninit();
		_reset_button.uninit();
		_play_button.uninit();
		_audio_fold.uninit();
		_ui->deallocate_widget(_root);

		_ui			  = nullptr;
		_root		  = NULL_WIDGET;
		_transport	  = NULL_WIDGET;
		_scrub_bar	  = NULL_WIDGET;
		_time_label	  = NULL_WIDGET;
		_time_text[0] = '\0';
	}

	void editor_widget_audio_viewer_t::set_audio(sid_t audio_id)
	{
		clear_audio();

		const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(audio_id);

		if (asset == nullptr || asset->descriptor != "audio"_hs)
			return;

		audio_cook_config_t config = {};

		if (!asset->cook_options.empty())
		{
			const nlohmann::json cook_options = nlohmann::json::parse(asset->cook_options, nullptr, false);

			if (cook_options.is_discarded() || !cook_options.is_object())
			{
				SFG_ERR("invalid audio cook options JSON for asset {0}", audio_id);
				return;
			}

			if (!reflection_registry_t::get().type_from_json(type_id_t<audio_cook_config_t>::value, &config, nullptr, cook_options))
			{
				SFG_ERR("failed to deserialize audio cook options for asset {0}", audio_id);
				return;
			}
		}

		_config	  = config;
		_audio_id = audio_id;

		void* config_objects[] = {
			&_config,
		};

		editor_widget_callbacks_t callbacks = {};

		callbacks.edit_begin	 = on_config_edit_begin;
		callbacks.edit_submitted = on_config_edit_submitted;
		callbacks.user_data		 = this;

		_reflection.set_reflection({
			.callbacks	 = callbacks,
			.objects	 = {.data = config_objects, .size = std::size(config_objects)},
			.type_id	 = type_id_t<audio_cook_config_t>::value,
			.block_edits = asset->runtime.is_engine_asset,
		});

		_resource_loaded			   = resource_manager_t::get().load_resource(audio_id, resource_type_e::audio) != resource_state_e::failed;
		const audio_runtime_t* runtime = resource_manager_t::get().find_runtime<audio_runtime_t>(audio_id);

		if (runtime != nullptr && runtime->header.sample_rate != 0)
			_duration_seconds = static_cast<f32>(runtime->header.frame_count) / static_cast<f32>(runtime->header.sample_rate);

		const bool has_audio = runtime != nullptr;

		_play_button.set_disabled(!has_audio);
		_reset_button.set_disabled(!has_audio);

		if (has_audio)
			_ui->get_tree().in(_scrub_bar).flags &= ~ui::wf_disabled;
		else
			_ui->get_tree().in(_scrub_bar).flags |= ui::wf_disabled;

		update_time_label();
	}

	void editor_widget_audio_viewer_t::clear_audio()
	{
		stop_preview();

		if (_resource_loaded)
			resource_manager_t::get().unload_resource(_audio_id, false);

		_config			  = {};
		_previous_config  = {};
		_audio_id		  = NULL_SID;
		_duration_seconds = 0.0f;
		_scrub_ratio	  = 0.0f;
		_resource_loaded  = false;

		if (_ui != nullptr)
		{
			_reflection.set_reflection({});
			_play_button.set_disabled(true);
			_reset_button.set_disabled(true);
			_ui->get_tree().in(_scrub_bar).flags |= ui::wf_disabled;
			update_time_label();
		}
	}

	void editor_widget_audio_viewer_t::start_preview()
	{
		const audio_runtime_t* runtime = resource_manager_t::get().find_runtime<audio_runtime_t>(_audio_id);

		if (runtime == nullptr)
			return;

		if (!audio_engine_t::get().is_voice_valid(_voice))
		{
			const audio_voice_create_desc_t desc{
				.settings =
					{
						.volume		 = 1.0f,
						.pitch		 = 1.0f,
						.attenuation = audio_attenuation_e::none,
						.bus		 = audio_bus_e::ui,
						.spatialized = false,
						.looping	 = false,
					},
				.resource = _audio_id,
				.preview  = true,
			};

			_voice = audio_engine_t::get().create_voice(*runtime, desc);

			if (audio_engine_t::get().is_voice_valid(_voice) && _scrub_ratio > 0.0f && _duration_seconds > 0.0f)
				audio_engine_t::get().seek_voice(_voice, _scrub_ratio * _duration_seconds);
		}

		if (audio_engine_t::get().is_voice_valid(_voice))
			audio_engine_t::get().start_voice(_voice);
	}

	void editor_widget_audio_viewer_t::stop_preview()
	{
		if (audio_engine_t::get().is_voice_valid(_voice))
			audio_engine_t::get().destroy_voice(_voice);

		_voice = {};

		if (_ui != nullptr)
			_play_button.set_toggled(false);
	}

	void editor_widget_audio_viewer_t::submit_config_edit()
	{
		editor_command_audio_edit_t::edit(_audio_id, _previous_config, _config);
	}

	void editor_widget_audio_viewer_t::seek_from_pos(const vec2f_t& pos)
	{
		if (_duration_seconds <= 0.0f)
			return;

		const ui::layout_out_t& out = _ui->get_tree().out(_scrub_bar);

		if (out.size.x <= 0.0f)
			return;

		_scrub_ratio = math::clamp((pos.x - out.pos.x) / out.size.x, 0.0f, 1.0f);

		if (audio_engine_t::get().is_voice_valid(_voice))
			audio_engine_t::get().seek_voice(_voice, _scrub_ratio * _duration_seconds);

		update_time_label();
	}

	void editor_widget_audio_viewer_t::update_time_label()
	{
		if (_ui == nullptr || _time_label == NULL_WIDGET)
			return;

		const f32 cursor_seconds = _scrub_ratio * _duration_seconds;
		char	  next_text[32]	 = {};

		std::snprintf(next_text, sizeof(next_text), "%.2fs / %.2fs", cursor_seconds, _duration_seconds);

		if (std::strcmp(_time_text, next_text) == 0)
			return;

		SFG_MEMCPY(_time_text, next_text, sizeof(_time_text));

		const editor_theme_t& theme = editor_theme_t::get();

		_ui->set_widget_text(_time_label, _time_text);

		_ui->get_paint().set_text(_time_label,
								  _ui->widget_text(_time_label),
								  _ui->widget_text_len(_time_label),
								  {
									  .font		   = theme.font_default_mono,
									  .color	   = theme.color_text0,
									  .point_size  = theme.text_small_px_size,
									  .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
								  });
	}

	void editor_widget_audio_viewer_t::on_play_clicked(bool toggled, void* user_data)
	{
		editor_widget_audio_viewer_t& viewer = *static_cast<editor_widget_audio_viewer_t*>(user_data);

		if (toggled)
			viewer.start_preview();
		else if (audio_engine_t::get().is_voice_valid(viewer._voice))
			audio_engine_t::get().pause_voice(viewer._voice);
	}

	void editor_widget_audio_viewer_t::on_reset_clicked(bool toggled, void* user_data)
	{
		editor_widget_audio_viewer_t& viewer = *static_cast<editor_widget_audio_viewer_t*>(user_data);

		if (audio_engine_t::get().is_voice_valid(viewer._voice))
			audio_engine_t::get().seek_voice(viewer._voice, 0.0f);

		viewer._scrub_ratio = 0.0f;
		viewer.update_time_label();
	}

	void editor_widget_audio_viewer_t::on_scrub_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_widget_audio_viewer_t*>(user_data)->seek_from_pos(pos);
	}

	void editor_widget_audio_viewer_t::on_scrub_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		static_cast<editor_widget_audio_viewer_t*>(user_data)->seek_from_pos(pos);
	}

	void editor_widget_audio_viewer_t::draw_scrub_bar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_audio_viewer_t& viewer = *static_cast<const editor_widget_audio_viewer_t*>(user_data);
		const ui::layout_tree_t&			tree   = viewer._ui->get_tree();
		const ui::layout_out_t&				out	   = tree.out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const editor_theme_t&		theme	   = editor_theme_t::get();
		const ui::input_router_t&	input	   = viewer._ui->get_input();
		const bool					disabled   = (tree.in_const(id).flags & ui::wf_disabled) != 0;
		const bool					hovered	   = !disabled && input.get_hovered() == id;
		const bool					pressed	   = !disabled && input.is_pressed(ui::mouse_button_e::left) == id;
		const f32					scale	   = ui::get_valid_scale(viewer._ui->get_ui_scale());
		const u32					draw_order = tree.draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};
		const f32					bar_h	 = 6.0f * scale;
		const f32					y0		 = out.pos.y + (out.size.y - bar_h) * 0.5f;
		const f32					y1		 = y0 + bar_h;
		const f32					rounding = 2.0f * scale;

		const ui::vg_rect_paint_t track_rect{
			.fill_color_a	   = theme.color_frame,
			.fill_color_b	   = theme.color_frame,
			.outline_color	   = hovered || pressed ? theme.color_panel_light2 : theme.color_outline_light,
			.rounding		   = rounding,
			.outline_thickness = theme.outline_thickness * scale,
			.rounding_segs	   = 4,
		};

		canvas.add_rect({out.pos.x, y0}, {out.pos.x + out.size.x, y1}, track_rect, state, draw_order);

		const f32 ratio = math::clamp(viewer._scrub_ratio, 0.0f, 1.0f);

		if (ratio <= 0.0f)
			return;

		const f32 fill_x = out.pos.x + out.size.x * ratio;

		const ui::vg_rect_paint_t fill_rect{
			.fill_color_a  = theme.color_accent0_dim,
			.fill_color_b  = theme.color_accent0_light,
			.rounding	   = rounding,
			.rounding_segs = 4,
			.gradient	   = ui::vg_gradient_e::horizontal,
		};

		canvas.add_rect({out.pos.x, y0}, {fill_x, y1}, fill_rect, state, draw_order);

		const f32	   cap_w   = 2.0f * scale;
		const f32	   cap_pad = hovered || pressed ? 2.0f * scale : 0.0f;
		const vec4f_t& cap_col = hovered || pressed ? theme.color_text0 : theme.color_accent0_light;

		const ui::vg_rect_paint_t cap_rect{
			.fill_color_a = cap_col,
			.fill_color_b = cap_col,
		};

		canvas.add_rect({math::max(out.pos.x, fill_x - cap_w), y0 - cap_pad}, {fill_x, y1 + cap_pad}, cap_rect, state, draw_order);
	}

	void editor_widget_audio_viewer_t::on_config_edit_begin(void* user_data)
	{
		editor_widget_audio_viewer_t& viewer = *static_cast<editor_widget_audio_viewer_t*>(user_data);
		viewer._previous_config				 = viewer._config;
	}

	void editor_widget_audio_viewer_t::on_config_edit_submitted(void* user_data)
	{
		static_cast<editor_widget_audio_viewer_t*>(user_data)->submit_config_edit();
	}

	void editor_widget_audio_viewer_t::on_tick(ui::ui_context& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_audio_viewer_t& viewer = *static_cast<editor_widget_audio_viewer_t*>(user_data);

		if (!audio_engine_t::get().is_voice_valid(viewer._voice))
		{
			if (!viewer._voice.is_null())
			{
				viewer._voice = {};
				viewer._play_button.set_toggled(false);
			}

			return;
		}

		const f32 cursor_seconds = audio_engine_t::get().get_voice_cursor_seconds(viewer._voice);
		viewer._scrub_ratio		 = viewer._duration_seconds > 0.0f ? math::clamp(cursor_seconds / viewer._duration_seconds, 0.0f, 1.0f) : 0.0f;
		viewer.update_time_label();

		if (audio_engine_t::get().is_voice_at_end(viewer._voice))
			viewer._play_button.set_toggled(false);
	}
}
