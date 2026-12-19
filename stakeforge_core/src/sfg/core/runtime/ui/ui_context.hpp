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
#include "core/data/atomic.hpp"
#include "core/data/fixed_vector.hpp"
#include "core/data/hash_map.hpp"
#include "core/memory/text_allocator.hpp"
#include "core/runtime/ui/layout/layout_tree.hpp"
#include "core/runtime/ui/input/input_router.hpp"
#include "core/runtime/ui/paint/paint.hpp"
#include "core/runtime/ui/vg/vg_canvas.hpp"

namespace sfg::ui
{
	class ui_context_t;

	/// <summary>Per-widget callback invoked before layout solving each frame.</summary>
	using ui_pre_layout_tick_fn = void (*)(ui_context_t& ui, widget_id_t id, f32 dt_seconds, void* user_data);

	/// <summary>Per-widget callback invoked after layout solving and before painting each frame.</summary>
	using ui_post_layout_tick_fn = void (*)(ui_context_t& ui, widget_id_t id, f32 dt_seconds, void* user_data);

	/// <summary>Startup budgets, input timing settings, scaling, and render-snapshot configuration for <see cref="ui_context_t"/>.</summary>
	struct ui_config_t
	{
		vg_canvas_config_t canvas					 = {};
		input_config_t	   input					 = {};
		f32				   user_ui_scale			 = 1.0f;
		f32				   dpi_scale				 = 1.0f;
		u32				   max_widgets				 = 1024;
		u32				   text_pool_budget_bytes	 = 64 * 1024;
		u32				   snapshot_vertex_max_bytes = 1u << 20;
		u32				   snapshot_index_max_bytes	 = 1u << 20;
		u32				   pipeline_variant_flags	 = 0;
		bool			   render_snapshots_enabled	 = true;
	};

	/// <summary>[Engine Internal] Non-owning string slice pointing into <see cref="ui_context_t"/>'s internal text pool.</summary>
	struct widget_text_ref_t
	{
		const char* ptr = nullptr;
		u32			len = 0;
	};

	/// <summary>[Engine Internal] Non-owning widget name slice paired with its precomputed <see cref="sid_t"/> hash.</summary>
	struct widget_name_ref_t
	{
		const char* ptr	 = nullptr;
		sid_t		hash = NULL_SID;
		u32			len	 = 0;
	};

	/// <summary>
	/// Retained-mode UI scene container coordinating a <see cref="layout_tree_t"/>, <see cref="input_router_t"/>, <see cref="paint_layer_t"/>, <see cref="vg_canvas_t"/>, widget text/identity maps, and triple-buffered render snapshots.
	/// </summary>
	class SFG_API ui_context_t final
	{
	public:
		ui_context_t() = default;
		~ui_context_t();
		ui_context_t(const ui_context_t&)			 = delete;
		ui_context_t& operator=(const ui_context_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>Initializes layout, input, paint, canvas, text pool, and optional triple-buffered render snapshot slots from <paramref name="cfg"/>.</summary>
		void init(const ui_config_t& cfg);

		/// <summary>Releases all snapshot buffers, widget pools, canvas memory, and retained render resources.</summary>
		void uninit();

		/// <summary>Runs pre-layout ticks, solves layout for <paramref name="screen_rect"/> (x, y, w, h) at <paramref name="dpi_scale"/>, runs post-layout ticks, updates input state, and paints into the canvas.</summary>
		void tick(const vec4f_t& screen_rect, f32 dpi_scale, f32 dt_seconds);

		/// <summary>Copies the resolved canvas frame into the next triple-buffered snapshot slot and publishes it for the render thread.</summary>
		void publish_frame();

		/// <summary>Enables or disables the hovered-widget debug overlay.</summary>
		void set_debug_draw(bool enabled);

		/// <summary>Sets the font resource used to draw the debug hover overlay.</summary>
		void set_debug_font(resource_handle_t font);

		// -----------------------------------------------------------------------------
		// widgets
		// -----------------------------------------------------------------------------

		/// <summary>Allocates a new widget node ID in the layout tree.</summary>
		widget_id_t allocate_widget();

		/// <summary>Recursively clears callbacks, listeners, paint state, text, names, and GUIDs for <paramref name="id"/> and its descendants, then deallocates them.</summary>
		void deallocate_widget(widget_id_t id);

		/// <summary>Registers a per-frame callback invoked on <paramref name="id"/> before layout solving.</summary>
		void set_pre_layout_tick(widget_id_t id, ui_pre_layout_tick_fn fn, void* user_data);

		/// <summary>Removes any pre-layout tick callback registered on <paramref name="id"/>.</summary>
		void clear_pre_layout_tick(widget_id_t id);

		/// <summary>Registers a per-frame callback invoked on <paramref name="id"/> after layout solving and before painting.</summary>
		void set_post_layout_tick(widget_id_t id, ui_post_layout_tick_fn fn, void* user_data);

		/// <summary>Removes any post-layout tick callback registered on <paramref name="id"/>.</summary>
		void clear_post_layout_tick(widget_id_t id);

		// -----------------------------------------------------------------------------
		// render-thread snapshot
		// -----------------------------------------------------------------------------

		/// <summary>Acquires the latest published <see cref="vg_draw_snapshot_t"/> on the render thread (lock-free mailbox swap).</summary>
		vg_draw_snapshot_t acquire_render_snapshot();

		// -----------------------------------------------------------------------------
		// events
		// -----------------------------------------------------------------------------

		/// <summary>Forwards a pointer move event in UI pixel coordinates to the input router.</summary>
		void on_mouse_move(const vec2f_t& pos, bool hover_enabled = true);

		/// <summary>Forwards a mouse button press/release event to the input router.</summary>
		void on_mouse_button(mouse_button_e btn, bool pressed);

		/// <summary>Forwards a mouse wheel scroll delta to the input router.</summary>
		void on_wheel(f32 delta);

		/// <summary>Forwards a keyboard event to the focused widget via the input router.</summary>
		void on_key(const key_event_t& ev);

		// -----------------------------------------------------------------------------
		// text
		// -----------------------------------------------------------------------------

		/// <summary>Copies null-terminated UTF-8 <paramref name="text"/> into the internal text pool and associates it with <paramref name="id"/>.</summary>
		void set_widget_text(widget_id_t id, const char* text);

		/// <summary>Copies <paramref name="len"/> bytes of UTF-8 <paramref name="text"/> into the internal text pool and associates it with <paramref name="id"/>.</summary>
		void set_widget_text(widget_id_t id, const char* text, u32 len);

		/// <summary>Clears and frees any text string associated with <paramref name="id"/>.</summary>
		void clear_widget_text(widget_id_t id);

		/// <summary>Returns the UTF-8 text string stored for <paramref name="id"/>, or empty string / nullptr if unset.</summary>
		const char* widget_text(widget_id_t id) const;

		/// <summary>Returns the byte length of the text stored for <paramref name="id"/> (0 if unset).</summary>
		u32 widget_text_len(widget_id_t id) const;

		// -----------------------------------------------------------------------------
		// identity
		// -----------------------------------------------------------------------------

		/// <summary>Assigns a unique <paramref name="guid"/> to <paramref name="id"/> for lookup via <see cref="find_widget_by_guid"/>.</summary>
		void set_widget_guid(widget_id_t id, sid_t guid);

		/// <summary>Removes any GUID mapping associated with <paramref name="id"/>.</summary>
		void clear_widget_guid(widget_id_t id);

		/// <summary>Returns the GUID assigned to <paramref name="id"/>, or <c>NULL_SID</c> if none.</summary>
		sid_t get_widget_guid(widget_id_t id) const;

		/// <summary>Returns the widget ID bound to <paramref name="guid"/>, or <c>NULL_WIDGET</c> if not found.</summary>
		widget_id_t find_widget_by_guid(sid_t guid) const;

		/// <summary>Assigns a searchable name string to <paramref name="id"/>.</summary>
		void set_widget_name(widget_id_t id, const char* name);

		/// <summary>Removes any name assigned to <paramref name="id"/>.</summary>
		void clear_widget_name(widget_id_t id);

		/// <summary>Returns the name assigned to <paramref name="id"/>, or nullptr if unset.</summary>
		const char* get_widget_name(widget_id_t id) const;

		/// <summary>Searches for a widget whose name matches <paramref name="name"/>, returning <c>NULL_WIDGET</c> if not found.</summary>
		widget_id_t find_widget_by_name(const char* name) const;

		/// <summary>Searches for a widget whose name hash matches <paramref name="name_hash"/>, returning <c>NULL_WIDGET</c> if not found.</summary>
		widget_id_t find_widget_by_name(sid_t name_hash) const;

		// -----------------------------------------------------------------------------
		// debug
		// -----------------------------------------------------------------------------

		/// <summary>Sets an optional human-readable debug label for <paramref name="id"/> displayed by the debug overlay.</summary>
		void set_widget_debug_name(widget_id_t id, const char* text);

		/// <summary>Clears the debug label assigned to <paramref name="id"/>.</summary>
		void clear_widget_debug_name(widget_id_t id);

		/// <summary>Returns the debug label assigned to <paramref name="id"/>, or nullptr if unset.</summary>
		const char* widget_debug_name(widget_id_t id) const;

		/// <summary>Returns the byte length of the debug label assigned to <paramref name="id"/>.</summary>
		u32 widget_debug_name_len(widget_id_t id) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns true if the hovered-widget debug overlay is enabled.</summary>
		inline bool is_debug_draw_enabled() const
		{
			return _debug_draw;
		}

		/// <summary>Returns the last DPI scale factor passed to <see cref="tick"/>.</summary>
		inline f32 get_dpi_scale() const
		{
			return _dpi_scale;
		}

		/// <summary>Returns the effective UI layout scale (<c>dpi_scale * user_ui_scale</c>).</summary>
		inline f32 get_ui_scale() const
		{
			return _ui_scale;
		}

		/// <summary>Sets the user-configurable UI scale multiplier (non-positive values fall back to 1.0f).</summary>
		inline void set_user_ui_scale(f32 f)
		{
			_user_ui_scale = get_valid_scale(f);
		}

		/// <summary>Sets shader variant bitflags applied when resolving UI pipelines (e.g., 3D world-space canvas variants).</summary>
		inline void set_pipeline_variant_flags(u32 flags)
		{
			_pipeline_variant_flags = flags;
		}

		/// <summary>Returns the active shader pipeline variant bitflags.</summary>
		inline u32 get_pipeline_variant_flags() const
		{
			return _pipeline_variant_flags;
		}

		/// <summary>Returns the owned <see cref="layout_tree_t"/>.</summary>
		inline layout_tree_t& get_tree()
		{
			return _tree;
		}

		/// <summary>Returns a const reference to the owned <see cref="layout_tree_t"/>.</summary>
		inline const layout_tree_t& get_tree() const
		{
			return _tree;
		}

		/// <summary>Returns the owned <see cref="paint_layer_t"/>.</summary>
		inline paint_layer_t& get_paint()
		{
			return _paint;
		}

		/// <summary>Returns the owned <see cref="input_router_t"/>.</summary>
		inline input_router_t& get_input()
		{
			return _input;
		}

		/// <summary>Returns the owned <see cref="vg_canvas_t"/>.</summary>
		inline vg_canvas_t& get_canvas()
		{
			return _canvas;
		}

		/// <summary>Returns the root widget ID of the layout tree.</summary>
		inline widget_id_t get_root() const
		{
			return _tree.get_root();
		}

		/// <summary>Returns the per-slot vertex buffer byte capacity of the render snapshots.</summary>
		inline u32 get_snapshot_vertex_max_bytes() const
		{
			return _snapshot_slots[0].vertex_capacity * static_cast<u32>(sizeof(vg_vertex_t));
		}

		/// <summary>Returns the per-slot index buffer byte capacity of the render snapshots.</summary>
		inline u32 get_snapshot_index_max_bytes() const
		{
			return _snapshot_slots[0].index_capacity * static_cast<u32>(sizeof(vg_index_t));
		}

	private:
		struct snapshot_slot_t
		{
			vg_draw_snapshot_t	  snapshot		  = {};
			vg_draw_batch_t*	  batches		  = nullptr;
			vg_vertex_t*		  vertices		  = nullptr;
			vg_index_t*			  indices		  = nullptr;
			ui_draw_parameters_t* parameters	  = nullptr;
			u32					  vertex_capacity = 0;
			u32					  index_capacity  = 0;
		};

		struct pre_layout_tick_def_t
		{
			ui_pre_layout_tick_fn fn		= nullptr;
			void*				  user_data = nullptr;
		};

		struct post_layout_tick_def_t
		{
			ui_post_layout_tick_fn fn		 = nullptr;
			void*				   user_data = nullptr;
		};

		void allocate_snapshot_slot(snapshot_slot_t& slot, u32 draw_capacity, u32 vertex_capacity, u32 index_capacity);
		void clear_widget_state_recursive(widget_id_t id);
		void run_pre_layout_ticks(f32 dt_seconds);
		void run_post_layout_ticks(f32 dt_seconds);
		void draw_debug_hovered_widget();

	private:
		vg_canvas_t								   _canvas;
		input_router_t							   _input;
		layout_tree_t							   _tree;
		snapshot_slot_t							   _snapshot_slots[3] = {};
		paint_layer_t							   _paint;
		fixed_vector_t<widget_id_t>				   _pre_layout_tick_widgets;
		fixed_vector_t<widget_id_t>				   _post_layout_tick_widgets;
		hash_map_t<widget_id_t, widget_text_ref_t> _widget_texts;
		hash_map_t<widget_id_t, widget_text_ref_t> _widget_debug_names;
		hash_map_t<widget_id_t, widget_name_ref_t> _widget_names;
		hash_map_t<widget_id_t, sid_t>			   _widget_guids;
		hash_map_t<sid_t, widget_id_t>			   _guid_to_widget;
		text_allocator_t						   _text_pool;
		widget_text_ref_t						   _debug_hover_text;
		atomic_t<u8>							   _snapshot_mailbox	   = {};
		u8										   _producer_slot		   = 0;
		u8										   _consumer_slot		   = 0;
		f32										   _user_ui_scale		   = 1.0f;
		f32										   _ui_scale			   = 1.0f;
		f32										   _dpi_scale			   = 1.0f;
		resource_handle_t						   _debug_font			   = NULL_RESOURCE_HANDLE;
		u32										   _pipeline_variant_flags = 0;
		bool									   _debug_draw			   = false;
		bool									   _is_init				   = false;
		fixed_vector_t<pre_layout_tick_def_t>	   _pre_layout_tick_defs;
		fixed_vector_t<post_layout_tick_def_t>	   _post_layout_tick_defs;
	};
}
