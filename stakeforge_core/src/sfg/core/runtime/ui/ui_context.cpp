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

#include "core/runtime/ui/ui_context.hpp"
#include "core/common/hashing.hpp"
#include "core/data/char_util.hpp"
#include "core/io/assert.hpp"
#include "core/io/log.hpp"
#include "core/math/math.hpp"
#include "core/memory/memory.hpp"
#include "core/runtime/engine/engine_threads.hpp"
#include "core/runtime/resources/font.hpp"
#include "core/runtime/resources/resource_manager.hpp"
#include <tracy/Tracy.hpp>

namespace sfg::ui
{
#define SNAPSHOT_SLOT_COUNT			  3
#define SNAPSHOT_SLOT_MASK			  0x3
#define SNAPSHOT_FRESH_FLAG			  0x80
#define DEBUG_TEXT_POINT_SIZE		  12.0f
#define DEBUG_TEXT_PADDING			  2.0f
#define DEBUG_HOVER_TEXT_CAPACITY	  256
#define DEBUG_HOVER_RECT_TEXT_RESERVE 64

	namespace
	{
		bool point_in_rect(const vec4f_t& rect, const vec2f_t& point)
		{
			return point.x >= rect.x && point.x <= rect.x + rect.z && point.y >= rect.y && point.y <= rect.y + rect.w;
		}
	}

	ui_context_t::~ui_context_t()
	{
		if (_is_init)
			uninit();
	}

	void ui_context_t::init(const ui_config_t& cfg)
	{
		if (cfg.render_snapshots_enabled)
		{
			SFG_ASSERT(cfg.snapshot_vertex_max_bytes != 0);
			SFG_ASSERT(cfg.snapshot_index_max_bytes != 0);
			SFG_ASSERT(cfg.snapshot_vertex_max_bytes <= cfg.canvas.vertex_pool_budget_bytes);
			SFG_ASSERT(cfg.snapshot_index_max_bytes <= cfg.canvas.index_pool_budget_bytes);
		}

		_user_ui_scale			= get_valid_scale(cfg.user_ui_scale);
		_dpi_scale				= get_valid_scale(cfg.dpi_scale);
		_ui_scale				= _dpi_scale * _user_ui_scale;
		_pipeline_variant_flags = cfg.pipeline_variant_flags;

		_tree.init(cfg.max_widgets);
		_paint.init(cfg.max_widgets);
		_input.init(cfg.input, cfg.max_widgets);

		vg_canvas_config_t canvas_config	   = cfg.canvas;
		canvas_config.vertex_pool_budget_bytes = math::min(canvas_config.vertex_pool_budget_bytes, static_cast<u64>(cfg.snapshot_vertex_max_bytes));
		canvas_config.index_pool_budget_bytes  = math::min(canvas_config.index_pool_budget_bytes, static_cast<u64>(cfg.snapshot_index_max_bytes));

		_canvas.init(canvas_config);
		_text_pool.init(cfg.text_pool_budget_bytes);
		_pre_layout_tick_defs.init(cfg.max_widgets);
		_pre_layout_tick_widgets.init(cfg.max_widgets);
		_pre_layout_tick_defs.resize(cfg.max_widgets);
		_post_layout_tick_defs.init(cfg.max_widgets);
		_post_layout_tick_widgets.init(cfg.max_widgets);
		_post_layout_tick_defs.resize(cfg.max_widgets);
		_debug_hover_text.ptr = _text_pool.allocate(DEBUG_HOVER_TEXT_CAPACITY);
		_debug_hover_text.len = 0;

		const u32 snap_vtx_cap = cfg.snapshot_vertex_max_bytes / static_cast<u32>(sizeof(vg_vertex_t));
		const u32 snap_idx_cap = cfg.snapshot_index_max_bytes / static_cast<u32>(sizeof(vg_index_t));

		for (snapshot_slot_t& slot : _snapshot_slots)
			allocate_snapshot_slot(slot, cfg.canvas.draw_capacity, snap_vtx_cap, snap_idx_cap);

		_producer_slot = 0;
		_consumer_slot = 1;
		_snapshot_mailbox.store(2, std::memory_order_relaxed);
		_is_init = true;
	}

	void ui_context_t::uninit()
	{
		if (!_is_init)
			return;

		_is_init = false;
		for (snapshot_slot_t& slot : _snapshot_slots)
		{
			slot.snapshot.release_resources();

			SFG_FREE(slot.batches);
			SFG_FREE(slot.vertices);
			SFG_FREE(slot.indices);
			SFG_FREE(slot.parameters);
			slot = {};
		}

		_snapshot_mailbox.store(0, std::memory_order_relaxed);
		_producer_slot = 0;
		_consumer_slot = 0;

		_guid_to_widget.clear();
		_widget_guids.clear();
		_widget_names.clear();
		_widget_debug_names.clear();
		_widget_texts.clear();
		_debug_hover_text = {};
		_post_layout_tick_widgets.uninit();
		_post_layout_tick_defs.uninit();
		_pre_layout_tick_widgets.uninit();
		_pre_layout_tick_defs.uninit();
		_text_pool.uninit();
		_canvas.uninit();
		_input.uninit();
		_paint.uninit();
		_tree.uninit();
		_debug_font				= NULL_RESOURCE_HANDLE;
		_pipeline_variant_flags = 0;
	}

	void ui_context_t::allocate_snapshot_slot(snapshot_slot_t& slot, u32 draw_capacity, u32 vertex_capacity, u32 index_capacity)
	{
		slot.batches		 = static_cast<vg_draw_batch_t*>(SFG_MALLOC(sizeof(vg_draw_batch_t) * draw_capacity));
		slot.vertices		 = static_cast<vg_vertex_t*>(SFG_MALLOC(sizeof(vg_vertex_t) * vertex_capacity));
		slot.indices		 = static_cast<vg_index_t*>(SFG_MALLOC(sizeof(vg_index_t) * index_capacity));
		slot.parameters		 = static_cast<ui_draw_parameters_t*>(SFG_MALLOC(sizeof(ui_draw_parameters_t) * draw_capacity));
		slot.vertex_capacity = vertex_capacity;
		slot.index_capacity	 = index_capacity;
		slot.snapshot		 = {};
	}

	void ui_context_t::tick(const vec4f_t& screen_rect, f32 dpi_scale, f32 dt_seconds)
	{
		ZoneScoped;

		_dpi_scale = dpi_scale > 0.0f ? dpi_scale : 1.0f;
		_ui_scale  = _dpi_scale * _user_ui_scale;

		_tree.set_topology_mutation_allowed(true);
		_input.begin_frame(_tree, dt_seconds);
		run_pre_layout_ticks(dt_seconds);
		_input.prepare_layout(_tree);

		_tree.set_topology_mutation_allowed(false);
		_paint.update_text_layout(_tree, _canvas, _ui_scale, _dpi_scale);

		_tree.solve(screen_rect, _ui_scale);

		run_post_layout_ticks(dt_seconds);
		_input.finalize_frame(_tree);
		_canvas.frame_begin(screen_rect);
		_paint.paint_all(_tree, _input, _canvas, _ui_scale, _dpi_scale);

		if (_debug_draw)
			draw_debug_hovered_widget();

		_canvas.frame_end();
		_tree.set_topology_mutation_allowed(true);
	}

	void ui_context_t::set_debug_draw(bool enabled)
	{
		_debug_draw = enabled;
	}

	void ui_context_t::set_debug_font(resource_handle_t font)
	{
		_debug_font = font;
	}

	widget_id_t ui_context_t::allocate_widget()
	{
		return _tree.allocate();
	}

	void ui_context_t::deallocate_widget(widget_id_t id)
	{
		SFG_ASSERT(id != _tree.get_root());
		clear_widget_state_recursive(id);
		_tree.deallocate(id);
	}

	void ui_context_t::set_pre_layout_tick(widget_id_t id, ui_pre_layout_tick_fn fn, void* user_data)
	{
		pre_layout_tick_def_t& def = _pre_layout_tick_defs[id];
		if (def.fn == nullptr)
			_pre_layout_tick_widgets.push_back(id);
		def.fn		  = fn;
		def.user_data = user_data;
	}

	void ui_context_t::clear_pre_layout_tick(widget_id_t id)
	{
		SFG_ASSERT(id < _pre_layout_tick_defs.size());

		pre_layout_tick_def_t& def = _pre_layout_tick_defs[id];
		if (def.fn == nullptr)
			return;

		def = {};
		for (auto it = _pre_layout_tick_widgets.begin(); it != _pre_layout_tick_widgets.end(); ++it)
		{
			if (*it == id)
			{
				_pre_layout_tick_widgets.erase(it);
				return;
			}
		}
	}

	void ui_context_t::set_post_layout_tick(widget_id_t id, ui_post_layout_tick_fn fn, void* user_data)
	{
		SFG_ASSERT(_tree.is_alive(id));

		post_layout_tick_def_t& def = _post_layout_tick_defs[id];
		if (def.fn == nullptr)
			_post_layout_tick_widgets.push_back(id);
		def.fn		  = fn;
		def.user_data = user_data;
	}

	void ui_context_t::clear_post_layout_tick(widget_id_t id)
	{
		SFG_ASSERT(id < _post_layout_tick_defs.size());

		post_layout_tick_def_t& def = _post_layout_tick_defs[id];
		if (def.fn == nullptr)
			return;

		def = {};
		for (auto it = _post_layout_tick_widgets.begin(); it != _post_layout_tick_widgets.end(); ++it)
		{
			if (*it == id)
			{
				_post_layout_tick_widgets.erase(it);
				return;
			}
		}
	}

	void ui_context_t::clear_widget_state_recursive(widget_id_t id)
	{
		widget_id_t child = _tree.node(id).first_child;
		while (child != NULL_WIDGET)
		{
			const widget_id_t next = _tree.node(child).next_sibling;
			clear_widget_state_recursive(child);
			child = next;
		}

		_input.clear_widget_state(id);
		clear_pre_layout_tick(id);
		clear_post_layout_tick(id);
		clear_widget_text(id);
		clear_widget_guid(id);
		clear_widget_name(id);
		clear_widget_debug_name(id);
		_paint.clear(id);
	}

	void ui_context_t::run_pre_layout_ticks(f32 dt_seconds)
	{
		for (size_t i = 0; i < _pre_layout_tick_widgets.size();)
		{
			const widget_id_t id = _pre_layout_tick_widgets[i];
			if (!_tree.is_alive(id))
			{
				_pre_layout_tick_widgets.erase(_pre_layout_tick_widgets.begin() + i);
				continue;
			}

			pre_layout_tick_def_t& def		 = _pre_layout_tick_defs[id];
			ui_pre_layout_tick_fn  fn		 = def.fn;
			void*				   user_data = def.user_data;
			if (fn == nullptr)
			{
				_pre_layout_tick_widgets.erase(_pre_layout_tick_widgets.begin() + i);
				continue;
			}

			fn(*this, id, dt_seconds, user_data);
			if (i < _pre_layout_tick_widgets.size() && _pre_layout_tick_widgets[i] == id)
				++i;
		}
	}

	void ui_context_t::run_post_layout_ticks(f32 dt_seconds)
	{
		for (size_t i = 0; i < _post_layout_tick_widgets.size();)
		{
			const widget_id_t id = _post_layout_tick_widgets[i];
			if (!_tree.is_alive(id))
			{
				_post_layout_tick_widgets.erase(_post_layout_tick_widgets.begin() + i);
				continue;
			}

			post_layout_tick_def_t& def		  = _post_layout_tick_defs[id];
			ui_post_layout_tick_fn	fn		  = def.fn;
			void*					user_data = def.user_data;
			if (fn == nullptr)
			{
				_post_layout_tick_widgets.erase(_post_layout_tick_widgets.begin() + i);
				continue;
			}

			fn(*this, id, dt_seconds, user_data);
			if (i < _post_layout_tick_widgets.size() && _post_layout_tick_widgets[i] == id)
				++i;
		}
	}

	void ui_context_t::draw_debug_hovered_widget()
	{
		const span_t<const widget_id_t> dfs				= _tree.get_dfs();
		const span_t<const u32>			dfs_descendants = _tree.get_dfs_descendants();
		const vec2f_t&					mouse			= _input.get_mouse_position();
		widget_id_t						target			= NULL_WIDGET;

		for (size_t i = 0; i < dfs.size; ++i)
		{
			const widget_id_t id = dfs.data[i];

			const layout_in_t& in = _tree.in_const(id);
			if ((in.flags & wf_visible) == 0)
			{
				i += dfs_descendants.data[i];
				continue;
			}
			if (id == _tree.get_root())
				continue;
			if (in.flags & wf_overlay)
				continue;

			const layout_out_t& out = _tree.out(id);
			if (out.clip.z <= 0.0f || out.clip.w <= 0.0f)
				continue;
			if (point_in_rect(out.clip, mouse))
				target = id;
		}

		if (target == NULL_WIDGET)
			return;

		const layout_out_t& out = _tree.out(target);

		vg_rect_paint_t rect   = {};
		rect.filled			   = false;
		rect.outline_color	   = {1.0f, 0.0f, 1.0f, 1.0f};
		rect.outline_thickness = 1.0f;

		ui_render_state_t state = {};
		state.pipeline			= _paint.get_pipelines().default_pipeline;
		_canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, rect, state, 0xFFFFFFFFu);

		const char* name = widget_debug_name(target);
		u32			len	 = widget_debug_name_len(target);

		if (name == nullptr || len == 0)
		{
			const auto name_it = _widget_names.find(target);

			if (name_it != _widget_names.end())
			{
				name = name_it->second.ptr;
				len	 = name_it->second.len;
			}
		}

		if (name == nullptr || len == 0)
			return;

		char* debug_text = const_cast<char*>(_debug_hover_text.ptr);
		char* cur		 = debug_text;
		char* end		 = debug_text + DEBUG_HOVER_TEXT_CAPACITY;
		u32	  name_len	 = len;
		if (name_len > DEBUG_HOVER_TEXT_CAPACITY - DEBUG_HOVER_RECT_TEXT_RESERVE)
			name_len = DEBUG_HOVER_TEXT_CAPACITY - DEBUG_HOVER_RECT_TEXT_RESERVE;

		if (!char_util::append(cur, end, name, name_len))
			return;
		if (!char_util::append(cur, end, " ["))
			return;
		if (!char_util::append_i32(cur, end, static_cast<i32>(math::round(out.pos.x))))
			return;
		if (!char_util::append(cur, end, ", "))
			return;
		if (!char_util::append_i32(cur, end, static_cast<i32>(math::round(out.pos.y))))
			return;
		if (!char_util::append(cur, end, ", "))
			return;
		if (!char_util::append_i32(cur, end, static_cast<i32>(math::round(out.size.x))))
			return;
		if (!char_util::append(cur, end, ", "))
			return;
		if (!char_util::append_i32(cur, end, static_cast<i32>(math::round(out.size.y))))
			return;
		if (!char_util::append(cur, end, "]"))
			return;
		_debug_hover_text.len = static_cast<u32>(cur - debug_text);

		const font_runtime_t* font = resource_manager_t::get().find_runtime<font_runtime_t>(_debug_font);
		if (font == nullptr || font->face == nullptr)
		{
			const paint_def_t& pd = _paint.def(target);
			if (pd.kind != paint_kind_e::text)
				return;
			font = resource_manager_t::get().find_runtime<font_runtime_t>(pd.text.font);
			if (font == nullptr || font->face == nullptr)
				return;
		}

		const f32 scale = get_valid_scale(_ui_scale);

		vg_text_paint_t text_paint = {};
		text_paint.font			   = font;
		text_paint.color		   = {1.0f, 0.0f, 1.0f, 1.0f};
		text_paint.size_px		   = DEBUG_TEXT_POINT_SIZE * scale;
		text_paint.raster_px	   = get_text_raster_px(text_paint.size_px);
		text_paint.raster_mode	   = glyph_raster_mode_e::grayscale;

		const vec2f_t text_size = vg_canvas_t::measure_text(_debug_hover_text.ptr, _debug_hover_text.len, text_paint);
		if (text_size.x <= 0.0f || text_size.y <= 0.0f)
			return;

		const layout_out_t& root_out  = _tree.out(_tree.get_root());
		const f32			screen_x0 = root_out.clip.x;
		const f32			screen_y0 = root_out.clip.y;
		const f32			screen_x1 = root_out.clip.x + root_out.clip.z;
		const f32			screen_y1 = root_out.clip.y + root_out.clip.w;

		const f32 x0 = out.pos.x;
		const f32 y0 = out.pos.y;
		const f32 x1 = out.pos.x + out.size.x;
		const f32 y1 = out.pos.y + out.size.y;
		const f32 w	 = text_size.x;
		const f32 h	 = text_size.y;
		const f32 p	 = DEBUG_TEXT_PADDING;

		vec2f_t candidates[8] = {
			{x0, y0 - h - p},
			{x1 - w, y0 - h - p},
			{x0, y1 + p},
			{x1 - w, y1 + p},
			{x0 + p, y0 + p},
			{x1 - w - p, y0 + p},
			{x0 + p, y1 - h - p},
			{x1 - w - p, y1 - h - p},
		};

		vec2f_t text_pos = candidates[0];
		bool	found	 = false;
		for (const vec2f_t& c : candidates)
		{
			if (c.x >= screen_x0 && c.y >= screen_y0 && c.x + w <= screen_x1 && c.y + h <= screen_y1)
			{
				text_pos = c;
				found	 = true;
				break;
			}
		}

		if (!found)
		{
			text_pos.x = math::clamp(x0 + p, screen_x0, math::max(screen_x0, screen_x1 - w));
			text_pos.y = math::clamp(y0 + p, screen_y0, math::max(screen_y0, screen_y1 - h));
		}

		ui_render_state_t text_state = {};
		text_state.pipeline			 = _paint.get_pipelines().text_pipeline;
		if (text_state.pipeline == NULL_RESOURCE_HANDLE)
			return;

		_canvas.add_text(_debug_hover_text.ptr, _debug_hover_text.len, text_pos, text_paint, text_state, 0xFFFFFFFFu);
	}

	void ui_context_t::publish_frame()
	{
		ZoneScoped;

		SFG_ASSERT(SFG_IS_MAIN_THREAD());

		snapshot_slot_t& slot = _snapshot_slots[_producer_slot];

		slot.snapshot.release_resources();

		_canvas.resolve(_pipeline_variant_flags);
		slot.snapshot = _canvas.copy_frame(slot.batches, slot.vertices, slot.indices, slot.parameters);
		slot.snapshot.retain_resources();

		const u8 prev  = _snapshot_mailbox.exchange(_producer_slot | SNAPSHOT_FRESH_FLAG, std::memory_order_acq_rel);
		_producer_slot = static_cast<u8>((prev & SNAPSHOT_SLOT_MASK) % SNAPSHOT_SLOT_COUNT);
	}

	vg_draw_snapshot_t ui_context_t::acquire_render_snapshot()
	{
		SFG_ASSERT(SFG_IS_RENDER_THREAD());

		u8 cur = _snapshot_mailbox.load(std::memory_order_acquire);

		while (cur & SNAPSHOT_FRESH_FLAG)
		{
			if (_snapshot_mailbox.compare_exchange_weak(cur, _consumer_slot, std::memory_order_acq_rel, std::memory_order_acquire))
			{
				_consumer_slot = static_cast<u8>((cur & SNAPSHOT_SLOT_MASK) % SNAPSHOT_SLOT_COUNT);
				break;
			}
		}

		return _snapshot_slots[_consumer_slot].snapshot;
	}

	void ui_context_t::on_mouse_move(const vec2f_t& pos, bool hover_enabled)
	{
		_input.on_mouse_move(pos, hover_enabled);
	}

	void ui_context_t::on_mouse_button(mouse_button_e btn, bool pressed)
	{
		_input.on_mouse_button(btn, pressed);
	}

	void ui_context_t::on_wheel(f32 delta)
	{
		_input.on_wheel(delta);
	}

	void ui_context_t::on_key(const key_event_t& ev)
	{
		_input.on_key(ev);
	}

	void ui_context_t::set_widget_text(widget_id_t id, const char* text)
	{
		set_widget_text(id, text, static_cast<u32>(strlen(text)));
	}

	void ui_context_t::set_widget_text(widget_id_t id, const char* text, u32 len)
	{
		const auto existing = _widget_texts.find(id);

		if (existing != _widget_texts.end() && existing->second.len == len && (len == 0 || SFG_MEMCMP(existing->second.ptr, text, len) == 0))
			return;

		auto& e = _widget_texts[id];

		if (e.ptr != nullptr)
			_text_pool.deallocate(e.ptr);

		e.ptr = _text_pool.allocate(len);
		SFG_ASSERT(e.ptr != nullptr);

		SFG_MEMCPY(const_cast<char*>(e.ptr), text, len);
		e.len = len;

		paint_def_t& pd = _paint.def(id);

		if (pd.kind == paint_kind_e::text)
		{
			pd.text_data = e.ptr;
			pd.text_len	 = e.len;
			pd.text_run	 = {};
			_paint.mark_text_layout_dirty(id);
		}
	}

	void ui_context_t::clear_widget_text(widget_id_t id)
	{
		auto it = _widget_texts.find(id);

		if (it == _widget_texts.end())
			return;

		if (it->second.ptr != nullptr)
			_text_pool.deallocate(it->second.ptr);

		_widget_texts.erase(it);

		paint_def_t& pd = _paint.def(id);

		if (pd.kind == paint_kind_e::text)
		{
			pd.text_data = nullptr;
			pd.text_len	 = 0;
			pd.text_run	 = {};
			_paint.mark_text_layout_dirty(id);
		}
	}

	const char* ui_context_t::widget_text(widget_id_t id) const
	{
		auto it = _widget_texts.find(id);
		if (it == _widget_texts.end())
			return nullptr;
		return it->second.ptr;
	}

	u32 ui_context_t::widget_text_len(widget_id_t id) const
	{
		auto it = _widget_texts.find(id);
		if (it == _widget_texts.end())
			return 0;
		return it->second.len;
	}

	void ui_context_t::set_widget_guid(widget_id_t id, sid_t guid)
	{
		if (guid == NULL_SID)
		{
			clear_widget_guid(id);
			return;
		}

		const auto existing = _widget_guids.find(id);

		if (existing != _widget_guids.end())
		{
			if (existing->second == guid)
				return;

			const auto reverse_it = _guid_to_widget.find(existing->second);

			if (reverse_it != _guid_to_widget.end() && reverse_it->second == id)
				_guid_to_widget.erase(reverse_it);

			existing->second = guid;
		}
		else
			_widget_guids[id] = guid;

		_guid_to_widget[guid] = id;
	}

	void ui_context_t::clear_widget_guid(widget_id_t id)
	{
		const auto it = _widget_guids.find(id);

		if (it == _widget_guids.end())
			return;

		const auto reverse_it = _guid_to_widget.find(it->second);

		if (reverse_it != _guid_to_widget.end() && reverse_it->second == id)
			_guid_to_widget.erase(reverse_it);

		_widget_guids.erase(it);
	}

	sid_t ui_context_t::get_widget_guid(widget_id_t id) const
	{
		const auto it = _widget_guids.find(id);

		if (it == _widget_guids.end())
			return NULL_SID;

		return it->second;
	}

	widget_id_t ui_context_t::find_widget_by_guid(sid_t guid) const
	{
		if (guid == NULL_SID)
			return NULL_WIDGET;

		const auto it = _guid_to_widget.find(guid);

		if (it == _guid_to_widget.end() || !_tree.is_alive(it->second))
			return NULL_WIDGET;

		return it->second;
	}

	void ui_context_t::set_widget_name(widget_id_t id, const char* name)
	{
		if (name == nullptr || name[0] == '\0')
		{
			clear_widget_name(id);
			return;
		}

		const u32	len	 = static_cast<u32>(strlen(name));
		const sid_t hash = TO_SID(name);
		auto&		e	 = _widget_names[id];

		if (e.ptr != nullptr)
			_text_pool.deallocate(e.ptr);

		e.ptr = _text_pool.allocate(name, len);
		SFG_ASSERT(e.ptr != nullptr);
		e.hash = hash;
		e.len  = len;
	}

	void ui_context_t::clear_widget_name(widget_id_t id)
	{
		const auto it = _widget_names.find(id);

		if (it == _widget_names.end())
			return;

		if (it->second.ptr != nullptr)
			_text_pool.deallocate(it->second.ptr);

		_widget_names.erase(it);
	}

	const char* ui_context_t::get_widget_name(widget_id_t id) const
	{
		const auto it = _widget_names.find(id);

		if (it == _widget_names.end())
			return nullptr;

		return it->second.ptr;
	}

	widget_id_t ui_context_t::find_widget_by_name(const char* name) const
	{
		if (name == nullptr || name[0] == '\0')
			return NULL_WIDGET;

		return find_widget_by_name(TO_SID(name));
	}

	widget_id_t ui_context_t::find_widget_by_name(sid_t name_hash) const
	{
		if (name_hash == NULL_SID)
			return NULL_WIDGET;

		for (const auto& [id, ref] : _widget_names)
		{
			if (ref.hash == name_hash && _tree.is_alive(id))
				return id;
		}

		return NULL_WIDGET;
	}

	void ui_context_t::set_widget_debug_name(widget_id_t id, const char* text)
	{
		auto& e = _widget_debug_names[id];
		if (e.ptr != nullptr)
			_text_pool.deallocate(e.ptr);
		const u32 len = static_cast<u32>(strlen(text));
		e.ptr		  = _text_pool.allocate(text, len);
		SFG_ASSERT(e.ptr != nullptr);
		e.len = len;
	}

	void ui_context_t::clear_widget_debug_name(widget_id_t id)
	{
		auto it = _widget_debug_names.find(id);
		if (it == _widget_debug_names.end())
			return;
		if (it->second.ptr != nullptr)
			_text_pool.deallocate(it->second.ptr);
		_widget_debug_names.erase(it);
	}

	const char* ui_context_t::widget_debug_name(widget_id_t id) const
	{
		auto it = _widget_debug_names.find(id);
		if (it == _widget_debug_names.end())
			return nullptr;
		return it->second.ptr;
	}

	u32 ui_context_t::widget_debug_name_len(widget_id_t id) const
	{
		auto it = _widget_debug_names.find(id);
		if (it == _widget_debug_names.end())
			return 0;
		return it->second.len;
	}

}
