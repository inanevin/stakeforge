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
#include "editor/ui/widgets/editor_widget_world_view.hpp"
#include "editor/editor_settings.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"

#include <sfg/core/gfx/util/render_util.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/rectf.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/ui/vg/vg_canvas.hpp>

namespace sfg
{
#define EDITOR_WORLD_VIEW_AXIS_WIDGET_SCALE			 7.0f
#define EDITOR_WORLD_VIEW_AXIS_LENGTH_SCALE			 1.5f
#define EDITOR_WORLD_VIEW_AXIS_NEGATIVE_LENGTH_SCALE 0.5f
#define EDITOR_WORLD_VIEW_AXIS_FRAME_SIZE			 16.0f
#define EDITOR_WORLD_VIEW_AXIS_LABEL_SCALE			 1.0f
#define EDITOR_WORLD_VIEW_AXIS_LABEL_OFFSET			 9.0f
#define EDITOR_WORLD_VIEW_AXIS_LINE_THICKNESS		 1.0f
#define EDITOR_WORLD_VIEW_TOAST_FADE_IN_SECONDS		 0.12f
#define EDITOR_WORLD_VIEW_TOAST_FADE_OUT_SECONDS	 0.35f
#define EDITOR_WORLD_VIEW_TOAST_PADDING_X			 14.0f
#define EDITOR_WORLD_VIEW_TOAST_PADDING_Y			 6.0f
#define EDITOR_WORLD_VIEW_TOAST_TOP_MARGIN			 14.0f
#define EDITOR_WORLD_VIEW_TOAST_SLIDE_OFFSET		 6.0f

	namespace
	{
		ui::ui_resource_ref_t make_null_world_texture_ref()
		{
			ui::ui_resource_ref_t ref = {
				.handle = NULL_RESOURCE_HANDLE,
				.type	= ui::ui_resource_type_e::gpu_index_fof,
			};
			for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
				ref.gpu_indices[i] = NULL_GPU_INDEX;
			return ref;
		}
	}

	void editor_widget_world_view_t::init(ui::ui_context_t& ui, ui::widget_id_t parent)
	{
		_ui	  = &ui;
		_root = parent;

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_container = ui.allocate_widget();
		ui.set_widget_debug_name(_container, "world_view_container");
		tree.attach(_root, _container);

		ui::layout_in_t& container_in = tree.in(_container);
		container_in.size_mode_x	  = ui::axis_mode_e::parent_relative;
		container_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		container_in.size_value		  = {1.0f, 1.0f};
		container_in.flow			  = ui::flow_e::column;
		container_in.child_spacing	  = 0.0f;

		_toolbars.init(ui, _container);

		_world_view = ui.allocate_widget();
		ui.set_widget_debug_name(_world_view, "world_view");
		tree.attach(_container, _world_view);

		ui::layout_in_t& in = tree.in(_world_view);
		in.size_mode_x		= ui::axis_mode_e::parent_relative;
		in.size_mode_y		= ui::axis_mode_e::fill;
		in.size_value		= {1.0f, 1.0f};
		in.flags |= ui::wf_input | ui::wf_focusable;

		ui::vg_rect_paint_t rect = {};
		rect.fill_color_a		 = {1.0f, 1.0f, 1.0f, 1.0f};
		rect.fill_color_b		 = rect.fill_color_a;
		rect.filled				 = true;

		ui::ui_render_state_t state = {};
		state.pipeline				= "shaders/editor/editor_ui_texture.hlsl"_hs;
		state.constants[0]			= make_null_world_texture_ref();

		paint.set_rect(_world_view, rect, state);
		ui.set_pre_layout_tick(_world_view, on_world_view_tick, this);

		_framing_guides_overlay = ui.allocate_widget();
		ui.set_widget_debug_name(_framing_guides_overlay, "world_view_framing_guides");
		tree.attach(_world_view, _framing_guides_overlay);
		tree.draw_order(_framing_guides_overlay) = tree.draw_order(_world_view) + 1;

		ui::layout_in_t& guides_in = tree.in(_framing_guides_overlay);
		guides_in.pos_mode_x	   = ui::pos_mode_e::relative_in_parent;
		guides_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		guides_in.pos_value		   = {0.0f, 0.0f};
		guides_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		guides_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		guides_in.size_value	   = {1.0f, 1.0f};
		guides_in.flags |= ui::wf_overlay;

		paint.set_custom(_framing_guides_overlay, draw_framing_guides_overlay, this);
		tree.set_visible(_framing_guides_overlay, false);

		_box_select_overlay = ui.allocate_widget();
		ui.set_widget_debug_name(_box_select_overlay, "world_view_box_select");
		tree.attach(_world_view, _box_select_overlay);
		tree.draw_order(_box_select_overlay) = tree.draw_order(_world_view) + 1;

		ui::layout_in_t& box_in = tree.in(_box_select_overlay);
		box_in.pos_mode_x		= ui::pos_mode_e::relative_in_parent;
		box_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		box_in.pos_value		= {0.0f, 0.0f};
		box_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		box_in.size_mode_y		= ui::axis_mode_e::parent_relative;
		box_in.size_value		= {1.0f, 1.0f};
		box_in.flags |= ui::wf_overlay;

		paint.set_custom(_box_select_overlay, draw_box_select_overlay, this);
		tree.set_visible(_box_select_overlay, false);

		_toast_frame = ui.allocate_widget();
		ui.set_widget_debug_name(_toast_frame, "world_view_toast");
		tree.attach(_world_view, _toast_frame);
		tree.draw_order(_toast_frame) = tree.draw_order(_world_view) + 2;

		ui::layout_in_t& toast_in = tree.in(_toast_frame);
		toast_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		toast_in.pos_mode_y		  = ui::pos_mode_e::offset_in_parent;
		toast_in.pos_value		  = {0.5f, EDITOR_WORLD_VIEW_TOAST_TOP_MARGIN};
		toast_in.anchor_x		  = ui::anchor_e::center;
		toast_in.size_mode_x	  = ui::axis_mode_e::max_children;
		toast_in.size_mode_y	  = ui::axis_mode_e::max_children;
		toast_in.child_margins	  = {EDITOR_WORLD_VIEW_TOAST_PADDING_Y, EDITOR_WORLD_VIEW_TOAST_PADDING_X, EDITOR_WORLD_VIEW_TOAST_PADDING_Y, EDITOR_WORLD_VIEW_TOAST_PADDING_X};
		toast_in.flags |= ui::wf_overlay;

		const ui::vg_rect_paint_t toast_rect = {
			.fill_color_a	   = theme.color_frame,
			.fill_color_b	   = theme.color_frame,
			.outline_color	   = theme.color_accent2,
			.rounding		   = 0.0f,
			.outline_thickness = theme.outline_thickness,
			.aa_thickness	   = theme.aa_thickness,
			.filled			   = true,
		};

		paint.set_rect(_toast_frame, toast_rect);

		_toast_label = ui.allocate_widget();
		ui.set_widget_debug_name(_toast_label, "world_view_toast_label");
		tree.attach(_toast_frame, _toast_label);
		tree.draw_order(_toast_label) = tree.draw_order(_toast_frame) + 1;

		ui::layout_in_t& toast_label_in = tree.in(_toast_label);
		toast_label_in.pos_mode_x		= ui::pos_mode_e::flow;
		toast_label_in.pos_mode_y		= ui::pos_mode_e::flow;

		ui.set_widget_text(_toast_label, "");
		paint.set_text(_toast_label,
					   ui.widget_text(_toast_label),
					   ui.widget_text_len(_toast_label),
					   {.font = theme.font_title_bold, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		tree.set_visible(_toast_frame, false);

		_blockout_rail.init(ui, _world_view);

		_world_axes = ui.allocate_widget();
		ui.set_widget_debug_name(_world_axes, "world_view_axes");
		tree.attach(_world_view, _world_axes);
		tree.draw_order(_world_axes) = tree.draw_order(_world_view) + 1;

		ui::layout_in_t& axes_in = tree.in(_world_axes);
		axes_in.pos_mode_x		 = ui::pos_mode_e::relative_in_parent;
		axes_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		axes_in.pos_value		 = {0.0f, 1.0f};
		axes_in.anchor_y		 = ui::anchor_e::end;
		axes_in.size_mode_x		 = ui::axis_mode_e::fixed;
		axes_in.size_mode_y		 = ui::axis_mode_e::fixed;
		axes_in.size_value		 = {theme.item_height * EDITOR_WORLD_VIEW_AXIS_WIDGET_SCALE, theme.item_height * EDITOR_WORLD_VIEW_AXIS_WIDGET_SCALE};
		axes_in.flags |= ui::wf_overlay;

		paint.set_custom(_world_axes, draw_world_axes, this);

		const vec4f_t axis_colors[] = {theme.color_accent0, theme.color_accent_green, theme.color_accent1};
		const char*	  axis_labels[] = {"X", "Y", "Z"};
		for (u32 i = 0; i < std::size(_axis_frames); ++i)
		{
			const ui::widget_id_t frame = ui.allocate_widget();
			_axis_frames[i]				= frame;
			ui.set_widget_debug_name(frame, "world_axis_frame");
			tree.attach(_world_axes, frame);
			tree.draw_order(frame) = tree.draw_order(_world_axes);

			ui::layout_in_t& frame_in = tree.in(frame);
			frame_in.size_mode_x	  = ui::axis_mode_e::fixed;
			frame_in.size_mode_y	  = ui::axis_mode_e::fixed;
			frame_in.size_value		  = {EDITOR_WORLD_VIEW_AXIS_FRAME_SIZE, EDITOR_WORLD_VIEW_AXIS_FRAME_SIZE};
			frame_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
			frame_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			frame_in.anchor_x		  = ui::anchor_e::center;
			frame_in.anchor_y		  = ui::anchor_e::center;
			frame_in.child_margins	  = {theme.margin_horizontal * 0.5f, theme.margin_horizontal * 0.5f, theme.margin_horizontal * 0.5f, theme.margin_horizontal * 0.5f};
			frame_in.flags |= ui::wf_input | ui::wf_overlay;

			vec4f_t color = axis_colors[i % 3];
			color.w		  = 0.4f;
			paint.set_rect(frame, {.fill_color_a = color, .fill_color_b = color, .rounding = theme.item_rounding});
			color.w = 1.0f;
			paint.set_hover_color(frame, color);
			paint.set_press_color(frame, color);
			ui.get_input().set_listener(frame, {.on_press = on_world_axis_press, .user_data = this});

			if (i >= std::size(axis_labels))
				continue;

			const ui::widget_id_t label = ui.allocate_widget();
			ui.set_widget_debug_name(label, "world_axis_label");
			tree.attach(frame, label);
			tree.draw_order(label) = tree.draw_order(frame);

			ui::layout_in_t& label_in = tree.in(label);
			label_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
			label_in.pos_value		  = {0.5f, 0.5f};
			label_in.anchor_x		  = ui::anchor_e::center;
			label_in.anchor_y		  = ui::anchor_e::center;

			ui.set_widget_text(label, axis_labels[i]);
			paint.set_text(label,
						   ui.widget_text(label),
						   ui.widget_text_len(label),
						   {.font = theme.font_title_bold, .color = theme.color_text1, .point_size = theme.text_default_px_size * EDITOR_WORLD_VIEW_AXIS_LABEL_SCALE, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});
		}

		ui::listener_bundle_t listener = {};
		listener.on_press			   = on_world_view_press;
		listener.on_release			   = on_world_view_release;
		listener.on_hover_move		   = on_world_view_hover_move;
		listener.on_hover_exit		   = on_world_view_hover_exit;
		listener.on_drag			   = on_world_view_drag;
		listener.on_focus_gain		   = on_world_view_focus_gained;
		listener.on_focus_lose		   = on_world_view_focus_lost;
		listener.on_key				   = on_world_view_key;
		listener.on_wheel			   = on_world_view_wheel;
		listener.user_data			   = this;
		ui.get_input().set_listener(_world_view, listener);

		_empty_label = ui.allocate_widget();
		ui.set_widget_debug_name(_empty_label, "empty_label");
		tree.attach(_root, _empty_label);

		ui::layout_in_t& label_in = tree.in(_empty_label);
		label_in.pos_mode_x		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		label_in.pos_value		  = {0.5f, 0.5f};
		label_in.anchor_x		  = ui::anchor_e::center;
		label_in.anchor_y		  = ui::anchor_e::center;

		ui.set_widget_text(_empty_label, "NO WORLD AVAILABLE");
		paint.set_text(_empty_label,
					   ui.widget_text(_empty_label),
					   ui.widget_text_len(_empty_label),
					   {.font = theme.font_title_bold, .color = theme.color_text2, .point_size = theme.text_big_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		editor_payload_controller_t::get().register_listener(on_payload_drop, on_payload_tick, on_payload_end, this);
		clear_world();
	}

	void editor_widget_world_view_t::uninit()
	{
		if (!_edit_world.is_null())
		{
			editor_world_input_controller_t& input = editor_world_controller_t::get().get_editor_world(_edit_world)->get_input_controller();
			input.set_toast_callback(nullptr, nullptr);
			input.deactivate();
		}

		editor_payload_controller_t::get().unregister_listener(this);
		_blockout_rail.uninit();
		_toolbars.uninit();

		_ui->deallocate_widget(_empty_label);
		_ui->deallocate_widget(_world_axes);
		_ui->deallocate_widget(_toast_frame);
		_ui->deallocate_widget(_box_select_overlay);
		_ui->deallocate_widget(_framing_guides_overlay);
		_ui->deallocate_widget(_world_view);
		_ui->deallocate_widget(_container);

		for (ui::widget_id_t& frame : _axis_frames)
			frame = NULL_WIDGET;

		_toast_text.clear();
		_edit_world				= {};
		_toast_elapsed			= 0.0f;
		_toast_hold_duration	= 0.0f;
		_toast_alpha			= 0.0f;
		_last_resize_request	= vec2u16_t::zero;
		_empty_label			= NULL_WIDGET;
		_world_axes				= NULL_WIDGET;
		_toast_frame			= NULL_WIDGET;
		_toast_label			= NULL_WIDGET;
		_box_select_overlay		= NULL_WIDGET;
		_framing_guides_overlay = NULL_WIDGET;
		_world_view				= NULL_WIDGET;
		_container				= NULL_WIDGET;
		_root					= NULL_WIDGET;
		_resize_ticks			= 0;
		_toast_active			= false;
		_ui						= nullptr;
	}

	void editor_widget_world_view_t::set_edit_world(editor_world_handle_t world)
	{
		if (!_edit_world.is_null())
		{
			editor_world_input_controller_t& input = editor_world_controller_t::get().get_editor_world(_edit_world)->get_input_controller();
			input.set_toast_callback(nullptr, nullptr);
			input.deactivate();
		}

		clear_toast();

		if (world.is_null())
		{
			_toolbars.set_edit_world(world, editor_world_edit_type_e::view_only);
			_blockout_rail.set_edit_world(world);
			_last_blockout_gen = UINT32_MAX;
			_edit_world		   = world;
			clear_world();
			return;
		}

		_edit_world		   = world;
		_last_blockout_gen = UINT32_MAX;
		_blockout_rail.set_edit_world(world);

		editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(world);
		editor_world->get_input_controller().set_toast_callback(on_world_toast, this);

		const editor_world_edit_type_e edit_type = editor_world->get_edit_context().get_edit_type();

		_toolbars.set_edit_world(world, edit_type);

		request_world_resize(true);
		refresh_world_texture();

		ui::layout_tree_t& tree = _ui->get_tree();

		tree.set_visible(_container, true);
		tree.set_visible(_empty_label, false);
	}

	void editor_widget_world_view_t::show_toast(const char* text, f32 hold_seconds)
	{
		if (_ui == nullptr || _toast_frame == NULL_WIDGET || text == nullptr || text[0] == '\0')
			return;

		_toast_text			 = text;
		_toast_hold_duration = math::max(0.2f, hold_seconds);

		if (_toast_active)
			_toast_elapsed = EDITOR_WORLD_VIEW_TOAST_FADE_IN_SECONDS;
		else
		{
			_toast_elapsed = 0.0f;
			_toast_alpha   = 0.0f;
			_toast_active  = true;
		}

		_ui->set_widget_text(_toast_label, _toast_text.c_str());

		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		paint.set_text(_toast_label,
					   _ui->widget_text(_toast_label),
					   _ui->widget_text_len(_toast_label),
					   {.font = theme.font_title_bold, .color = theme.color_text0, .point_size = theme.text_default_px_size, .spacing = 0, .raster_mode = editor_text_rasterization_t::get_rasterization_type()});

		apply_toast_visuals(_toast_active && _toast_elapsed >= EDITOR_WORLD_VIEW_TOAST_FADE_IN_SECONDS ? 1.0f : _toast_alpha);
		_ui->get_tree().set_visible(_toast_frame, true);
	}

	void editor_widget_world_view_t::clear_toast()
	{
		_toast_active		 = false;
		_toast_elapsed		 = 0.0f;
		_toast_hold_duration = 0.0f;
		_toast_alpha		 = 0.0f;
		_toast_text.resize(0);

		if (_ui != nullptr && _toast_frame != NULL_WIDGET)
			_ui->get_tree().set_visible(_toast_frame, false);
	}

	vec2i16_t editor_widget_world_view_t::get_center() const
	{
		const ui::layout_out_t& out = _ui->get_tree().out(_world_view);
		return {
			static_cast<i16>(out.pos.x + out.size.x * 0.5f),
			static_cast<i16>(out.pos.y + out.size.y * 0.5f),
		};
	}

	bool editor_widget_world_view_t::on_window_event(window_runtime_t& runtime, const window_event_t& ev)
	{
		return editor_world_input_controller_t::on_window_event(runtime, ev);
	}

	void editor_widget_world_view_t::reset_camera_input(window_runtime_t& runtime)
	{
		editor_world_input_controller_t::reset_camera_input(runtime);
	}

	void editor_widget_world_view_t::clear_world()
	{
		ui::paint_def_t& def		  = _ui->get_paint().def(_world_view);
		def.render_state.pipeline	  = "shaders/editor/editor_ui_texture.hlsl"_hs;
		def.render_state.constants[0] = make_null_world_texture_ref();

		ui::layout_tree_t& tree = _ui->get_tree();
		tree.set_visible(_container, false);
		tree.set_visible(_empty_label, true);
	}

	void editor_widget_world_view_t::request_world_resize(bool force)
	{
		if (_edit_world.is_null())
			return;

		const ui::layout_out_t& out = _ui->get_tree().out(_world_view);

		vec2u16_t resolution{
			.x = static_cast<u16>(math::clamp(out.size.x, 0.0f, 65535.0f) + 0.5f),
			.y = static_cast<u16>(math::clamp(out.size.y, 0.0f, 65535.0f) + 0.5f),
		};

		render_util_t::ensure_world_resolution(resolution);
		if (!force && _last_resize_request == resolution)
			return;

		_last_resize_request = resolution;
		editor_world_controller_t::get().resize_world(_edit_world, resolution);
	}

	vec2f_t editor_widget_world_view_t::calculate_relative_position(const vec2f_t& position) const
	{
		const ui::layout_out_t& out = _ui->get_tree().out(_world_view);
		return {
			(position.x - out.pos.x) / out.size.x,
			(position.y - out.pos.y) / out.size.y,
		};
	}

	void editor_widget_world_view_t::refresh_world_texture()
	{
		ui::ui_resource_ref_t texture_ref = {
			.handle = NULL_RESOURCE_HANDLE,
			.type	= ui::ui_resource_type_e::gpu_index_fof,
		};

		editor_world_t* const world = editor_world_controller_t::get().get_editor_world(_edit_world);

		for (u8 i = 0; i < BACK_BUFFER_COUNT; ++i)
			texture_ref.gpu_indices[i] = world->get_render_context().get_world_texture_index(i);

		ui::paint_def_t& def		  = _ui->get_paint().def(_world_view);
		def.render_state.pipeline	  = "shaders/editor/editor_ui_texture.hlsl"_hs;
		def.render_state.constants[0] = texture_ref;
	}

	void editor_widget_world_view_t::on_world_view_tick(ui::ui_context_t& ui, ui::widget_id_t id, f32 dt_seconds, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return;

		++widget._resize_ticks;

		if (widget._resize_ticks >= 5)
		{
			widget._resize_ticks = 0;
			widget.request_world_resize(false);
		}

		const bool				hovered			  = widget._ui->get_input().get_hovered() == widget._world_view;
		const vec2f_t			relative_position = hovered ? widget.calculate_relative_position(widget._ui->get_input().get_mouse_position()) : vec2f_t::zero;
		const ui::layout_out_t& out				  = widget._ui->get_tree().out(widget._world_view);
		editor_world_t* const	editor_world	  = editor_world_controller_t::get().get_editor_world(widget._edit_world);
		const bool				editor_controls	  = editor_world->is_editor_control_enabled();
		const bool				game_view		  = editor_world->get_edit_context().is_game_view_enabled();
		ui::layout_tree_t&		tree			  = widget._ui->get_tree();

		tree.set_visible(widget._framing_guides_overlay, editor_controls && editor_settings_t::get().configurable.world_view_settings.framing_guides.is_any_enabled());
		tree.set_visible(widget._box_select_overlay, editor_controls && editor_world->get_input_controller().is_box_select_active());
		tree.set_visible(widget._world_axes, editor_controls && !game_view);

		if (editor_controls && !game_view)
			widget.update_world_axes();

		widget.tick_toast(dt_seconds);
		widget._blockout_rail.sync();

		const u32 blockout_gen = editor_world->get_blockout_tool().get_state_generation();

		if (blockout_gen != widget._last_blockout_gen)
		{
			widget._last_blockout_gen = blockout_gen;
			widget._toolbars.refresh();
		}

		tree.set_visible(widget._toolbars.get_root(), editor_controls && editor_world->get_edit_context().get_edit_type() != editor_world_edit_type_e::view_only);

		if (out.size.x > 0.0f && out.size.y > 0.0f)
		{
			editor_world->get_world().get_screen().set_viewport({out.pos.x, out.pos.y, out.size.x, out.size.y}, editor_world->get_render_context().get_size(), widget._ui->get_dpi_scale());
		}

		editor_world->get_input_controller().tick(relative_position, hovered);
		widget.refresh_world_texture();

		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();
		editor_surface_t&			 surface  = surfaces.get_surface_by_ui(ui);

		surfaces.get_input_router().update_game_cursor(widget._edit_world, surfaces.get_surface_handle_by_runtime(*surface.runtime));
	}

	void editor_widget_world_view_t::on_world_view_press(ui::input_router_t&, ui::widget_id_t, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return;

		editor_world_input_controller_t& input = editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller();

		if (btn == ui::mouse_button_e::left)
			input.pointer_press(widget.calculate_relative_position(pos), editor_world_input_pointer_button_e::left);
		else if (btn == ui::mouse_button_e::right)
			input.pointer_press(widget.calculate_relative_position(pos), editor_world_input_pointer_button_e::right);
	}

	void editor_widget_world_view_t::on_world_view_release(ui::input_router_t& router, ui::widget_id_t, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return;

		editor_world_input_controller_t& input			   = editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller();
		const vec2f_t					 relative_position = widget.calculate_relative_position(pos);

		if (btn == ui::mouse_button_e::left)
			input.pointer_release(relative_position, editor_world_input_pointer_button_e::left, router.get_hovered() == widget._world_view);
		else if (btn == ui::mouse_button_e::right)
			input.pointer_release(relative_position, editor_world_input_pointer_button_e::right, router.get_hovered() == widget._world_view);
	}

	void editor_widget_world_view_t::on_world_view_hover_move(ui::input_router_t&, ui::widget_id_t, const vec2f_t& pos, const vec2f_t&, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (!widget._edit_world.is_null())
			editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller().pointer_hover_move(widget.calculate_relative_position(pos));
	}

	void editor_widget_world_view_t::on_world_view_hover_exit(ui::input_router_t&, ui::widget_id_t, const vec2f_t&, const vec2f_t&, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (!widget._edit_world.is_null())
			editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller().pointer_hover_exit();
	}

	void editor_widget_world_view_t::on_world_view_drag(ui::input_router_t&, ui::widget_id_t, const vec2f_t& pos, const vec2f_t&, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (!widget._edit_world.is_null())
			editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller().pointer_drag(widget.calculate_relative_position(pos));
	}

	void editor_widget_world_view_t::on_world_view_focus_gained(ui::input_router_t& router, ui::widget_id_t id, bool from_nav, void* user_data)
	{
		editor_widget_world_view_t&	 widget	  = *static_cast<editor_widget_world_view_t*>(user_data);
		editor_surface_controller_t& surfaces = editor_surface_controller_t::get();
		editor_surface_t&			 surface  = surfaces.get_surface_by_ui(*widget._ui);

		surfaces.get_input_router().resume_game_cursor(widget._edit_world, surfaces.get_surface_handle_by_runtime(*surface.runtime));
	}

	void editor_widget_world_view_t::on_world_view_focus_lost(ui::input_router_t&, ui::widget_id_t, bool, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (!widget._edit_world.is_null())
			editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller().focus_lost();
	}

	bool editor_widget_world_view_t::key_press(u16 key)
	{
		if (_edit_world.is_null())
			return false;

		const bool consumed = editor_world_controller_t::get().get_editor_world(_edit_world)->get_input_controller().key_press(key);

		if (consumed)
			_toolbars.refresh();

		return consumed;
	}

	void editor_widget_world_view_t::on_world_view_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (ev.action != ui::key_action_e::press || widget._edit_world.is_null())
			return;

		widget.key_press(ev.key);
	}

	void editor_widget_world_view_t::on_world_view_wheel(ui::input_router_t&, ui::widget_id_t, f32 delta, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (!widget._edit_world.is_null())
			editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller().wheel(delta);
	}

	void editor_widget_world_view_t::tick_toast(f32 dt_seconds)
	{
		if (!_toast_active)
			return;

		_toast_elapsed += dt_seconds;

		const f32 fade_in_end  = EDITOR_WORLD_VIEW_TOAST_FADE_IN_SECONDS;
		const f32 hold_end	   = fade_in_end + _toast_hold_duration;
		const f32 fade_out_end = hold_end + EDITOR_WORLD_VIEW_TOAST_FADE_OUT_SECONDS;

		if (_toast_elapsed < fade_in_end)
		{
			const f32 t	 = math::clamp(_toast_elapsed / fade_in_end, 0.0f, 1.0f);
			_toast_alpha = t * t * (3.0f - 2.0f * t);
		}
		else if (_toast_elapsed < hold_end)
			_toast_alpha = 1.0f;
		else if (_toast_elapsed < fade_out_end)
		{
			const f32 t	 = math::clamp(1.0f - (_toast_elapsed - hold_end) / EDITOR_WORLD_VIEW_TOAST_FADE_OUT_SECONDS, 0.0f, 1.0f);
			_toast_alpha = t * t * (3.0f - 2.0f * t);
		}
		else
		{
			clear_toast();
			return;
		}

		apply_toast_visuals(_toast_alpha);
		_ui->get_tree().set_visible(_toast_frame, _toast_alpha > 0.001f);
	}

	void editor_widget_world_view_t::apply_toast_visuals(f32 alpha)
	{
		const editor_theme_t& theme = editor_theme_t::get();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		ui::layout_tree_t&	  tree	= _ui->get_tree();

		ui::paint_def_t& frame_def	 = paint.def(_toast_frame);
		frame_def.rect.fill_color_a	 = {theme.color_frame.x, theme.color_frame.y, theme.color_frame.z, 0.92f * alpha};
		frame_def.rect.fill_color_b	 = frame_def.rect.fill_color_a;
		frame_def.rect.outline_color = {theme.color_accent2.x, theme.color_accent2.y, theme.color_accent2.z, 0.80f * alpha};

		ui::paint_def_t& label_def = paint.def(_toast_label);
		label_def.text.color	   = {theme.color_text0.x, theme.color_text0.y, theme.color_text0.z, alpha};

		tree.in(_toast_frame).pos_value.y = EDITOR_WORLD_VIEW_TOAST_TOP_MARGIN - (1.0f - alpha) * EDITOR_WORLD_VIEW_TOAST_SLIDE_OFFSET;
	}

	void editor_widget_world_view_t::on_world_toast(const char* text, f32 hold_seconds, void* user_data)
	{
		static_cast<editor_widget_world_view_t*>(user_data)->show_toast(text, hold_seconds);
	}

	void editor_widget_world_view_t::update_world_axes()
	{
		const editor_world_t& world	  = *editor_world_controller_t::get().get_editor_world(_edit_world);
		const quat_t		  inverse = world.get_view_rotation().inverse();
		const vec3f_t		  axes[]  = {vec3f_t::right, vec3f_t::up, vec3f_t::forward};
		const editor_theme_t& theme	  = editor_theme_t::get();
		const f32			  length  = theme.item_height * EDITOR_WORLD_VIEW_AXIS_LENGTH_SCALE;
		const f32			  size	  = theme.item_height * EDITOR_WORLD_VIEW_AXIS_WIDGET_SCALE;

		for (u32 i = 0; i < std::size(_axis_frames); ++i)
		{
			const f32	  axis_scale  = i < 3 ? 1.0f : -EDITOR_WORLD_VIEW_AXIS_NEGATIVE_LENGTH_SCALE;
			const vec3f_t camera_axis = inverse * axes[i % 3] * axis_scale;
			const vec2f_t direction	  = {camera_axis.x, -camera_axis.y};
			vec2f_t		  offset	  = direction * length;
			if (!direction.is_zero())
				offset += direction.normalized() * EDITOR_WORLD_VIEW_AXIS_LABEL_OFFSET;

			_ui->get_tree().in(_axis_frames[i]).pos_value = vec2f_t(0.5f, 0.5f) + offset / size;
		}
	}

	void editor_widget_world_view_t::on_world_axis_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);
		for (u32 i = 0; i < std::size(widget._axis_frames); ++i)
		{
			if (widget._axis_frames[i] != id)
				continue;

			editor_world_controller_t::get().get_editor_world(widget._edit_world)->request_camera_axis(static_cast<editor_world_camera_axis_e>(i));
			return;
		}
	}

	void editor_widget_world_view_t::draw_world_axes(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_world_view_t& widget	   = *static_cast<editor_widget_world_view_t*>(user_data);
		const editor_world_t* const		  editor_world = editor_world_controller_t::get().get_editor_world(widget._edit_world);

		if (!editor_world->is_editor_control_enabled())
			return;

		const ui::layout_out_t& out		   = widget._ui->get_tree().out(id);
		const editor_theme_t&	theme	   = editor_theme_t::get();
		const f32				scale	   = ui::get_valid_scale(widget._ui->get_ui_scale());
		const vec2f_t			center	   = {out.pos.x + out.size.x * 0.5f, out.pos.y + out.size.y * 0.5f};
		const f32				length	   = theme.item_height * EDITOR_WORLD_VIEW_AXIS_LENGTH_SCALE * scale;
		const u32				draw_order = widget._ui->get_tree().draw_order(id);

		const quat_t  view_inverse = editor_world->get_view_rotation().inverse();
		const vec3f_t world_axes[] = {vec3f_t::right, vec3f_t::up, vec3f_t::forward};
		const vec4f_t colors[]	   = {theme.color_accent0, theme.color_accent_green, theme.color_accent1};

		ui::ui_render_state_t line_state = {};
		line_state.pipeline				 = paint.get_pipelines().default_pipeline;

		for (u32 i = 0; i < 3; ++i)
		{
			const vec3f_t			  camera_axis = view_inverse * world_axes[i];
			const vec2f_t			  direction	  = {camera_axis.x, -camera_axis.y};
			const vec2f_t			  endpoint	  = center + direction * length;
			const ui::vg_line_paint_t line_paint  = {
				.color		  = colors[i],
				.thickness	  = EDITOR_WORLD_VIEW_AXIS_LINE_THICKNESS * scale,
				.aa_thickness = theme.aa_thickness * scale,
			};

			canvas.add_line(center, endpoint, line_paint, line_state, draw_order);
		}
	}

	void editor_widget_world_view_t::draw_framing_guides_overlay(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_world_view_t& widget = *static_cast<const editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return;

		const editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(widget._edit_world);

		if (!editor_world->is_editor_control_enabled())
			return;

		const editor_framing_guides_settings_t& guides = editor_settings_t::get().configurable.world_view_settings.framing_guides;

		if (!guides.is_any_enabled())
			return;

		const ui::layout_out_t& out = widget._ui->get_tree().out(id);

		if (out.size.x <= 1.0f || out.size.y <= 1.0f)
			return;

		const editor_theme_t& theme		 = editor_theme_t::get();
		const f32			  scale		 = ui::get_valid_scale(widget._ui->get_ui_scale());
		const u32			  draw_order = widget._ui->get_tree().draw_order(id);
		ui::ui_render_state_t state		 = {};
		state.pipeline					 = paint.get_pipelines().default_pipeline;

		vec2f_t frame_pos  = out.pos;
		vec2f_t frame_size = out.size;

		// aspect ratio crop mask + frame border
		if (guides.aspect != editor_framing_aspect_e::none)
		{
			f32 target_aspect = 16.0f / 9.0f;

			switch (guides.aspect)
			{
			case editor_framing_aspect_e::aspect_16_10:
				target_aspect = 16.0f / 10.0f;
				break;
			case editor_framing_aspect_e::aspect_239_1:
				target_aspect = 2.39f;
				break;
			case editor_framing_aspect_e::aspect_4_3:
				target_aspect = 4.0f / 3.0f;
				break;
			case editor_framing_aspect_e::aspect_1_1:
				target_aspect = 1.0f;
				break;
			default:
				break;
			}

			const f32 view_aspect = out.size.x / out.size.y;

			if (view_aspect > target_aspect)
			{
				frame_size.y = out.size.y;
				frame_size.x = frame_size.y * target_aspect;
				frame_pos.x	 = out.pos.x + (out.size.x - frame_size.x) * 0.5f;
				frame_pos.y	 = out.pos.y;
			}
			else
			{
				frame_size.x = out.size.x;
				frame_size.y = frame_size.x / target_aspect;
				frame_pos.x	 = out.pos.x;
				frame_pos.y	 = out.pos.y + (out.size.y - frame_size.y) * 0.5f;
			}

			const vec4f_t			  mask_col{0.0f, 0.0f, 0.0f, math::clamp(guides.mask_opacity, 0.0f, 1.0f)};
			const ui::vg_rect_paint_t mask_paint{.fill_color_a = mask_col, .fill_color_b = mask_col, .filled = true};

			if (mask_col.w > MATH_EPS)
			{
				if (frame_pos.x > out.pos.x + 0.5f)
				{
					canvas.add_rect(out.pos, {frame_pos.x, out.pos.y + out.size.y}, mask_paint, state, draw_order);
					canvas.add_rect({frame_pos.x + frame_size.x, out.pos.y}, out.pos + out.size, mask_paint, state, draw_order);
				}

				if (frame_pos.y > out.pos.y + 0.5f)
				{
					canvas.add_rect(out.pos, {out.pos.x + out.size.x, frame_pos.y}, mask_paint, state, draw_order);
					canvas.add_rect({out.pos.x, frame_pos.y + frame_size.y}, out.pos + out.size, mask_paint, state, draw_order);
				}
			}

			const ui::vg_rect_paint_t border_paint{
				.outline_color	   = {1.0f, 1.0f, 1.0f, 0.48f},
				.outline_thickness = 1.0f * scale,
				.aa_thickness	   = theme.aa_thickness * scale,
				.filled			   = false,
			};
			canvas.add_rect(frame_pos, frame_pos + frame_size, border_paint, state, draw_order);
		}

		// rule of thirds (3x3 grid)
		if (guides.rule_of_thirds)
		{
			const ui::vg_line_paint_t grid_paint{
				.color		  = {1.0f, 1.0f, 1.0f, 0.28f},
				.thickness	  = 1.0f * scale,
				.aa_thickness = theme.aa_thickness * scale,
			};

			const f32 x1 = frame_pos.x + frame_size.x * (1.0f / 3.0f);
			const f32 x2 = frame_pos.x + frame_size.x * (2.0f / 3.0f);
			const f32 y1 = frame_pos.y + frame_size.y * (1.0f / 3.0f);
			const f32 y2 = frame_pos.y + frame_size.y * (2.0f / 3.0f);

			canvas.add_line({x1, frame_pos.y}, {x1, frame_pos.y + frame_size.y}, grid_paint, state, draw_order);
			canvas.add_line({x2, frame_pos.y}, {x2, frame_pos.y + frame_size.y}, grid_paint, state, draw_order);
			canvas.add_line({frame_pos.x, y1}, {frame_pos.x + frame_size.x, y1}, grid_paint, state, draw_order);
			canvas.add_line({frame_pos.x, y2}, {frame_pos.x + frame_size.x, y2}, grid_paint, state, draw_order);
		}

		// action-safe (90%) and title-safe (80%) inner margins
		if (guides.safe_frames)
		{
			const vec2f_t			  action_inset = frame_size * 0.05f;
			const ui::vg_rect_paint_t action_paint{
				.outline_color	   = {1.0f, 1.0f, 1.0f, 0.30f},
				.outline_thickness = 1.0f * scale,
				.aa_thickness	   = theme.aa_thickness * scale,
				.filled			   = false,
			};
			canvas.add_rect(frame_pos + action_inset, frame_pos + frame_size - action_inset, action_paint, state, draw_order);

			vec4f_t title_col					  = theme.color_accent1_light;
			title_col.w							  = 0.38f;
			const vec2f_t			  title_inset = frame_size * 0.10f;
			const ui::vg_rect_paint_t title_paint{
				.outline_color	   = title_col,
				.outline_thickness = 1.0f * scale,
				.aa_thickness	   = theme.aa_thickness * scale,
				.filled			   = false,
			};
			canvas.add_rect(frame_pos + title_inset, frame_pos + frame_size - title_inset, title_paint, state, draw_order);
		}

		// center crosshair
		if (guides.crosshair)
		{
			const vec2f_t			  center = frame_pos + frame_size * 0.5f;
			const f32				  arm	 = 10.0f * scale;
			const f32				  gap	 = 3.0f * scale;
			const ui::vg_line_paint_t cross_paint{
				.color		  = {1.0f, 1.0f, 1.0f, 0.55f},
				.thickness	  = 1.0f * scale,
				.aa_thickness = theme.aa_thickness * scale,
			};

			canvas.add_line({center.x - arm, center.y}, {center.x - gap, center.y}, cross_paint, state, draw_order);
			canvas.add_line({center.x + gap, center.y}, {center.x + arm, center.y}, cross_paint, state, draw_order);
			canvas.add_line({center.x, center.y - arm}, {center.x, center.y - gap}, cross_paint, state, draw_order);
			canvas.add_line({center.x, center.y + gap}, {center.x, center.y + arm}, cross_paint, state, draw_order);
		}
	}

	void editor_widget_world_view_t::draw_box_select_overlay(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return;

		const editor_world_t* const editor_world = editor_world_controller_t::get().get_editor_world(widget._edit_world);

		if (!editor_world->is_editor_control_enabled())
			return;

		const editor_world_input_controller_t& input = editor_world->get_input_controller();

		if (!input.is_box_select_active())
			return;

		const ui::layout_out_t& out		= widget._ui->get_tree().out(id);
		const vec2f_t&			start	= input.get_box_select_start();
		const vec2f_t&			end		= input.get_box_select_current();
		const vec2f_t			min_rel = {math::min(start.x, end.x), math::min(start.y, end.y)};
		const vec2f_t			max_rel = {math::max(start.x, end.x), math::max(start.y, end.y)};
		const vec2f_t			min_pt	= {out.pos.x + min_rel.x * out.size.x, out.pos.y + min_rel.y * out.size.y};
		const vec2f_t			max_pt	= {out.pos.x + max_rel.x * out.size.x, out.pos.y + max_rel.y * out.size.y};

		if (max_pt.x - min_pt.x < 1.0f || max_pt.y - min_pt.y < 1.0f)
			return;

		const editor_theme_t& theme		 = editor_theme_t::get();
		const f32			  scale		 = ui::get_valid_scale(widget._ui->get_ui_scale());
		const u32			  draw_order = widget._ui->get_tree().draw_order(id);

		vec4f_t fill_color	  = theme.color_accent0;
		fill_color.w		  = 0.16f;
		vec4f_t outline_color = theme.color_accent0;
		outline_color.w		  = 0.9f;

		const ui::vg_rect_paint_t rect_paint = {
			.fill_color_a	   = fill_color,
			.fill_color_b	   = fill_color,
			.outline_color	   = outline_color,
			.rounding		   = 0.0f,
			.outline_thickness = 1.5f * scale,
			.aa_thickness	   = theme.aa_thickness * scale,
			.filled			   = true,
		};

		ui::ui_render_state_t state = {};
		state.pipeline				= paint.get_pipelines().default_pipeline;

		canvas.add_rect(min_pt, max_pt, rect_paint, state, draw_order);
	}

	bool editor_widget_world_view_t::on_payload_drop(const editor_payload_t& payload, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return false;

		if (widget._edit_world != editor_world_controller_t::get().get_main_world_handle() || widget._ui->get_input().get_hovered() != widget._world_view)
			return false;

		const ui::layout_out_t& out	  = widget._ui->get_tree().out(widget._world_view);
		const vec2f_t&			mouse = widget._ui->get_input().get_mouse_position();

		if (!rectf_t{out.pos.x, out.pos.y, out.size.x, out.size.y}.contains(mouse))
			return false;

		return editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller().payload_drop(payload, widget.calculate_relative_position(mouse));
	}

	void editor_widget_world_view_t::on_payload_tick(const editor_payload_t& payload, const vec2i16_t& abs_mouse_pos, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return;

		editor_world_input_controller_t& input = editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller();

		if (widget._edit_world != editor_world_controller_t::get().get_main_world_handle() || widget._ui->get_input().get_hovered() != widget._world_view)
		{
			input.payload_hover_end();
			return;
		}

		const ui::layout_out_t& out	  = widget._ui->get_tree().out(widget._world_view);
		const vec2f_t&			mouse = widget._ui->get_input().get_mouse_position();

		if (!rectf_t{out.pos.x, out.pos.y, out.size.x, out.size.y}.contains(mouse))
		{
			input.payload_hover_end();
			return;
		}

		input.payload_hover(payload, widget.calculate_relative_position(mouse));
	}

	void editor_widget_world_view_t::on_payload_end(const editor_payload_t& payload, void* user_data)
	{
		editor_widget_world_view_t& widget = *static_cast<editor_widget_world_view_t*>(user_data);

		if (widget._edit_world.is_null())
			return;

		editor_world_controller_t::get().get_editor_world(widget._edit_world)->get_input_controller().payload_hover_end();
	}
}
