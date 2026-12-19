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

#include "core/common/sfg_exports.hpp"

#include "core/common/size_definitions.hpp"
#include "core/data/fixed_vector.hpp"
#include "core/runtime/ui/ui_common.hpp"

namespace sfg::ui
{
	class input_router_t;
	class paint_layer_t;
	class layout_tree_t;

	/// <summary>Default shader resource handles used by <see cref="paint_layer_t"/> when a widget's <see cref="ui_render_state_t"/> omits a custom pipeline.</summary>
	struct paint_pipelines_t
	{
		resource_handle_t default_pipeline = 0;
		resource_handle_t text_pipeline	   = 0;
		resource_handle_t texture_pipeline = 0;
	};

	/// <summary>Selects how <see cref="paint_layer_t"/> paints a widget node.</summary>
	enum class paint_kind_e : u8
	{
		none,
		rect,
		text,
		custom,
	};

	/// <summary>Bitflags indicating which interactive state color overrides are active on a <see cref="paint_def_t"/>.</summary>
	enum paint_state_flag_e : u8
	{
		psf_has_hover	 = 1 << 0,
		psf_has_press	 = 1 << 1,
		psf_has_focus	 = 1 << 2,
		psf_has_disabled = 1 << 3,
	};

	class vg_canvas_t;

	/// <summary>Custom draw callback invoked during <see cref="paint_layer_t::paint_all"/> for widgets with <c>paint_kind_e::custom</c>.</summary>
	using paint_custom_fn = void (*)(paint_layer_t& paint, widget_id_t id, vg_canvas_t& canvas, void* user_data);

	/// <summary>Per-widget visual definition storing rect/text/custom draw settings, cached text run, and interactive state color overrides.</summary>
	struct paint_def_t
	{
		paint_kind_e		 kind		  = paint_kind_e::none;
		u8					 state_flags  = 0;
		vg_rect_paint_t		 rect		  = {};
		vg_text_style_t		 text		  = {};
		ui_render_state_t	 render_state = {};
		vg_text_run_handle_t text_run	  = {};

		/// <summary>Non-owning pointer to UTF-8 text bytes (caller/ui_context_t must keep memory alive while painted).</summary>
		const char* text_data = nullptr;

		u32 text_len = 0;

		vec4f_t hover_color	   = {0, 0, 0, 0};
		vec4f_t press_color	   = {0, 0, 0, 0};
		vec4f_t focus_color	   = {0, 0, 0, 0};
		vec4f_t disabled_color = {0, 0, 0, 0};

		/// <summary>Optional widget ID whose hover/press/focus/disabled state drives this widget's state color overrides (<c>NULL_WIDGET</c> uses self).</summary>
		widget_id_t state_source = NULL_WIDGET;

		paint_custom_fn custom_fn = nullptr;
		void*			custom_ud = nullptr;
	};

	/// <summary>
	/// Retained visual layer pairing each widget in a <see cref="layout_tree_t"/> with a <see cref="paint_def_t"/> (rect, cached text, or custom callback) and painting them into a <see cref="vg_canvas_t"/>.
	/// </summary>
	class SFG_API paint_layer_t final
	{
	public:
		paint_layer_t()								   = default;
		~paint_layer_t()							   = default;
		paint_layer_t(const paint_layer_t&)			   = delete;
		paint_layer_t& operator=(const paint_layer_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Allocates per-widget paint definitions and text-dirty tracking for up to <paramref name="max_widgets"/> widgets.</summary>
		void init(u32 max_widgets);

		/// <summary>[Engine Internal] Clears all paint definitions and internal tracking buffers.</summary>
		void uninit();

		/// <summary>[Engine Internal] Re-measures dirty text widgets, updates their cached text runs in <paramref name="canvas"/>, and writes intrinsic text sizes into <paramref name="tree"/>.</summary>
		void update_text_layout(layout_tree_t& tree, vg_canvas_t& canvas, f32 ui_scale, f32 dpi_scale);

		/// <summary>[Engine Internal] Traverses visible widgets in <paramref name="tree"/>, manages clip stacks, resolves interactive state colors from <paramref name="input"/>, and emits draw calls into <paramref name="canvas"/>.</summary>
		void paint_all(const layout_tree_t& tree, const input_router_t& input, vg_canvas_t& canvas, f32 ui_scale, f32 dpi_scale);

		// -----------------------------------------------------------------------------
		// widget
		// -----------------------------------------------------------------------------

		/// <summary>Returns a mutable reference to widget <paramref name="id"/>'s <see cref="paint_def_t"/>.</summary>
		paint_def_t& def(widget_id_t id);

		/// <summary>Returns a read-only reference to widget <paramref name="id"/>'s <see cref="paint_def_t"/>.</summary>
		const paint_def_t& def(widget_id_t id) const;

		/// <summary>Resets widget <paramref name="id"/>'s paint definition back to <c>paint_kind_e::none</c>.</summary>
		void clear(widget_id_t id);

		// -----------------------------------------------------------------------------
		// draw
		// -----------------------------------------------------------------------------

		/// <summary>Configures widget <paramref name="id"/> to paint a styled rectangle using <paramref name="p"/> and optional custom <paramref name="state"/>.</summary>
		void set_rect(widget_id_t id, const vg_rect_paint_t& p, const ui_render_state_t& state = {});

		/// <summary>Configures widget <paramref name="id"/> to paint non-owning UTF-8 <paramref name="text"/> (<paramref name="len"/> bytes) with <paramref name="s"/> and marks its text layout dirty.</summary>
		void set_text(widget_id_t id, const char* text, u32 len, const vg_text_style_t& s, const ui_render_state_t& state = {});

		/// <summary>Marks widget <paramref name="id"/>'s cached text run dirty so it is re-shaped on the next <see cref="update_text_layout"/>.</summary>
		void mark_text_layout_dirty(widget_id_t id);

		/// <summary>Updates the <see cref="glyph_raster_mode_e"/> on all text widgets and marks all text layouts dirty.</summary>
		void set_text_raster_mode(glyph_raster_mode_e raster_mode);

		/// <summary>Configures widget <paramref name="id"/> to invoke custom draw callback <paramref name="fn"/> during painting.</summary>
		void set_custom(widget_id_t id, paint_custom_fn fn, void* user_data, const ui_render_state_t& state = {});

		/// <summary>Sets the hovered fill/text color override for widget <paramref name="id"/>.</summary>
		void set_hover_color(widget_id_t id, const vec4f_t& c);

		/// <summary>Sets the pressed fill/text color override for widget <paramref name="id"/>.</summary>
		void set_press_color(widget_id_t id, const vec4f_t& c);

		/// <summary>Sets the focused fill/text color override for widget <paramref name="id"/>.</summary>
		void set_focus_color(widget_id_t id, const vec4f_t& c);

		/// <summary>Sets the disabled fill/text color override for widget <paramref name="id"/>.</summary>
		void set_disabled_color(widget_id_t id, const vec4f_t& c);

		/// <summary>Redirects widget <paramref name="id"/> to mirror hover/press/focus/disabled color states from <paramref name="source"/>.</summary>
		void set_state_source(widget_id_t id, widget_id_t source);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Sets the default shader pipelines used for rect, text, and textured widgets.</summary>
		inline void set_pipelines(const paint_pipelines_t& pipelines)
		{
			_pipelines = pipelines;
		}

		/// <summary>Returns the currently configured default paint pipelines.</summary>
		inline const paint_pipelines_t& get_pipelines() const
		{
			return _pipelines;
		}

	private:
		struct clip_stack_entry_t
		{
			clip_mode_e mode  = clip_mode_e::none;
			u8			depth = 0;
		};

		void mark_all_text_layout_dirty();

		fixed_vector_t<paint_def_t>		   _defs;
		fixed_vector_t<clip_stack_entry_t> _clip_stack;
		fixed_vector_t<widget_id_t>		   _dirty_text_layout;
		fixed_vector_t<u8>				   _text_layout_dirty;
		paint_pipelines_t				   _pipelines			  = {};
		f32								   _text_layout_ui_scale  = 0.0f;
		f32								   _text_layout_dpi_scale = 0.0f;
		u32								   _text_run_generation	  = 0;
	};
}
