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
#include "core/data/span.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec4f.hpp"
#include "core/runtime/ui/ui_common.hpp"

namespace sfg::ui
{
	/// <summary>Sizing rule along an individual layout axis (X or Y).</summary>
	enum class axis_mode_e : u8
	{
		fixed,
		parent_relative,
		fill,
		sum_children,
		max_children,
		copy_other,
	};

	/// <summary>Positioning rule along an individual layout axis (X or Y).</summary>
	enum class pos_mode_e : u8
	{
		flow,
		offset_in_parent,
		relative_in_parent,
		absolute_screen,
	};

	/// <summary>Alignment anchor within the parent content box or flow lane.</summary>
	enum class anchor_e : u8
	{
		start,
		center,
		end,
	};

	/// <summary>Child stacking direction inside a container widget.</summary>
	enum class flow_e : u8
	{
		none,
		row,
		column,
	};

	/// <summary>Bitflags controlling widget visibility, input eligibility, focusability, scrolling, overlay layering, and custom layout solving.</summary>
	enum widget_flag_e : u16
	{
		wf_visible		= 1 << 0,
		wf_overlay		= 1 << 1,
		wf_focusable	= 1 << 2,
		wf_input		= 1 << 3,
		wf_scroll_x		= 1 << 4,
		wf_scroll_y		= 1 << 5,
		wf_custom_solve = 1 << 6,
		wf_disabled		= 1 << 7,
		wf_key_click	= 1 << 8,
	};

	/// <summary>Author-specified layout constraints, padding/margins, scroll offset, flow rules, and flags for a single widget.</summary>
	struct layout_in_t
	{
		vec2f_t size_value = {0.0f, 0.0f};
		vec2f_t pos_value  = {0.0f, 0.0f};

		/// <summary>Inner padding applied to child layout in (top, right, bottom, left) order.</summary>
		vec4f_t child_margins = {0.0f, 0.0f, 0.0f, 0.0f};

		vec2f_t		scroll_offset = {0.0f, 0.0f};
		f32			child_spacing = 0.0f;
		axis_mode_e size_mode_x	  = axis_mode_e::fixed;
		axis_mode_e size_mode_y	  = axis_mode_e::fixed;
		pos_mode_e	pos_mode_x	  = pos_mode_e::flow;
		pos_mode_e	pos_mode_y	  = pos_mode_e::flow;
		anchor_e	anchor_x	  = anchor_e::start;
		anchor_e	anchor_y	  = anchor_e::start;
		flow_e		flow		  = flow_e::none;

		/// <summary>Bitmask of <see cref="widget_flag_e"/>.</summary>
		u16 flags = wf_visible;

		clip_mode_e child_clip_mode = clip_mode_e::none;
	};

	/// <summary>Solved pixel-space screen position, size, intersected ancestor clip rectangle (x, y, w, h), and scroll bounds for a widget.</summary>
	struct layout_out_t
	{
		vec2f_t pos	 = {0.0f, 0.0f};
		vec2f_t size = {0.0f, 0.0f};

		/// <summary>Effective clip rectangle (x, y, w, h) intersected with all ancestor clip rects.</summary>
		vec4f_t clip = {0.0f, 0.0f, 0.0f, 0.0f};

		vec2f_t max_scroll = {0.0f, 0.0f};
	};

	/// <summary>Intrusive hierarchy links, draw order, tree depth, and liveness metadata for a single node in <see cref="layout_tree_t"/>.</summary>
	struct tree_node_t
	{
		widget_id_t parent		 = NULL_WIDGET;
		widget_id_t first_child	 = NULL_WIDGET;
		widget_id_t last_child	 = NULL_WIDGET;
		widget_id_t next_sibling = NULL_WIDGET;
		widget_id_t prev_sibling = NULL_WIDGET;
		u16			child_count	 = 0;
		u32			draw_order	 = 0;
		u8			depth		 = 0;
		u8			alive		 = 0;
		bool		disabled	 = false;
	};

	/// <summary>Returns the axis-aligned intersection of two (x, y, width, height) clip rectangles (or {0, 0, 0, 0} if disjoint).</summary>
	inline vec4f_t intersect_clip_rect(const vec4f_t& a, const vec4f_t& b)
	{
		const f32 x = a.x > b.x ? a.x : b.x;
		const f32 y = a.y > b.y ? a.y : b.y;
		const f32 r = a.x + a.z < b.x + b.z ? a.x + a.z : b.x + b.z;
		const f32 t = a.y + a.w < b.y + b.w ? a.y + a.w : b.y + b.w;
		if (r < x || t < y)
			return {0, 0, 0, 0};
		return {x, y, r - x, t - y};
	}

	class layout_tree_t;

	/// <summary>Custom layout callback invoked during <see cref="layout_tree_t::solve"/> for widgets with <c>wf_custom_solve</c> set.</summary>
	using custom_solve_fn = void (*)(layout_tree_t& tree, widget_id_t id, void* user_data);

	/// <summary>
	/// Flat-array hierarchical UI layout solver supporting fixed, relative, fill, content-sized, flow, scroll, clip, and custom-solved widget subtrees.
	/// </summary>
	class SFG_API layout_tree_t final
	{
	public:
		layout_tree_t()								   = default;
		layout_tree_t(const layout_tree_t&)			   = delete;
		layout_tree_t& operator=(const layout_tree_t&) = delete;
		~layout_tree_t();

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Allocates node/input/output arrays for up to <paramref name="max_widgets"/> widgets and creates the root node.</summary>
		void init(u32 max_widgets);

		/// <summary>[Engine Internal] Releases all node storage and resets tree state.</summary>
		void uninit();

		/// <summary>[Engine Internal] Flattens DFS traversal order if needed and solves widget sizes, positions, scroll bounds, and clips for <paramref name="screen_rect"/> at <paramref name="ui_scale"/>.</summary>
		void solve(const vec4f_t& screen_rect, f32 ui_scale = 1.0f);

		// -----------------------------------------------------------------------------
		// widgets
		// -----------------------------------------------------------------------------

		/// <summary>Allocates a free widget slot and marks it alive.</summary>
		widget_id_t allocate();

		/// <summary>Detaches and recursively deallocates <paramref name="id"/> and all of its descendants.</summary>
		void deallocate(widget_id_t id);

		/// <summary>Attaches <paramref name="child"/> as the last child of <paramref name="parent"/>, detaching it from any previous parent first.</summary>
		void attach(widget_id_t parent, widget_id_t child);

		/// <summary>Detaches <paramref name="child"/> from its current parent without deallocating it.</summary>
		void detach(widget_id_t child);

		/// <summary>Registers a <see cref="custom_solve_fn"/> callback for widget <paramref name="id"/> (requires <c>wf_custom_solve</c> flag to run).</summary>
		void set_custom_solve(widget_id_t id, custom_solve_fn fn, void* user_data);

		/// <summary>Returns the hierarchy metadata node for <paramref name="id"/>.</summary>
		const tree_node_t& node(widget_id_t id) const;

		/// <summary>Returns a mutable reference to <paramref name="id"/>'s draw order. Keep children on the same draw order as their parent unless layering requires an offset.</summary>
		u32& draw_order(widget_id_t id);

		/// <summary>Returns the draw order of widget <paramref name="id"/>.</summary>
		u32 draw_order(widget_id_t id) const;

		/// <summary>Returns mutable layout inputs for <paramref name="id"/> and marks layout dirty.</summary>
		layout_in_t& in(widget_id_t id);

		/// <summary>Returns read-only layout inputs for <paramref name="id"/> without dirtying layout.</summary>
		const layout_in_t& in(widget_id_t id) const;

		/// <summary>Returns read-only layout inputs for <paramref name="id"/> without dirtying layout, usable on mutable tree references where non-const <see cref="in"/> would set <see cref="layout_dirty"/>.</summary>
		const layout_in_t& in_const(widget_id_t id) const;

		/// <summary>Returns mutable solved layout outputs for <paramref name="id"/> (intended for custom solvers).</summary>
		layout_out_t& out(widget_id_t id);

		/// <summary>Returns read-only solved layout outputs for <paramref name="id"/>.</summary>
		const layout_out_t& out(widget_id_t id) const;

		/// <summary>Returns the solved screen-space bounding rect (pos.x, pos.y, size.x, size.y) of <paramref name="id"/>.</summary>
		vec4f_t bounds(widget_id_t id) const;

		/// <summary>Returns true if <paramref name="id"/> is in bounds and currently allocated.</summary>
		bool is_alive(widget_id_t id) const;

		/// <summary>Returns true if <paramref name="id"/> or any ancestor has <c>wf_disabled</c> set.</summary>
		bool is_disabled(widget_id_t id) const;

		/// <summary>Sets or clears <c>wf_visible</c> on <paramref name="id"/> and marks layout dirty if changed.</summary>
		void set_visible(widget_id_t id, bool vis);

		/// <summary>Sets or clears both <c>wf_visible</c> and <c>wf_input</c> on <paramref name="id"/>.</summary>
		void set_visible(widget_id_t id, bool vis, bool input);

		/// <summary>[Engine Internal] Enables or disables debug assertions guarding against topology mutations during layout/paint passes.</summary>
		void set_topology_mutation_allowed(bool allowed);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the root widget ID of the tree.</summary>
		inline widget_id_t get_root() const
		{
			return _root;
		}

		/// <summary>Returns true if the tree hierarchy has changed since the last DFS flatten.</summary>
		inline bool topology_dirty() const
		{
			return _topology_dirty;
		}

		/// <summary>Returns true if layout inputs or scale have changed since the last <see cref="solve"/>.</summary>
		inline bool layout_dirty() const
		{
			return _layout_dirty;
		}

		/// <summary>Marks layout dirty so the next <see cref="solve"/> recomputes sizes and positions.</summary>
		inline void mark_layout_dirty()
		{
			_layout_dirty = true;
		}

		/// <summary>Returns the flattened depth-first pre-order widget traversal list.</summary>
		inline span_t<const widget_id_t> get_dfs() const
		{
			return {_dfs.data(), _dfs.size()};
		}

		/// <summary>Returns the subtree descendant count corresponding to each entry in <see cref="get_dfs"/>.</summary>
		inline span_t<const u32> get_dfs_descendants() const
		{
			return {_dfs_descendants.data(), _dfs_descendants.size()};
		}

	private:
		void flatten();
		void resolve_child_sizes(f32 scale);
		void resolve_positions(f32 scale);

	private:
		struct custom_cb_t
		{
			custom_solve_fn fn		  = nullptr;
			void*			user_data = nullptr;
		};

	private:
		fixed_vector_t<tree_node_t>	 _nodes;
		fixed_vector_t<layout_in_t>	 _layout_ins;
		fixed_vector_t<layout_out_t> _layout_outs;
		fixed_vector_t<custom_cb_t>	 _custom_cbs;
		fixed_vector_t<widget_id_t>	 _free_list;
		fixed_vector_t<widget_id_t>	 _dfs;
		fixed_vector_t<u32>			 _dfs_descendants;
		widget_id_t					 _root						= NULL_WIDGET;
		u32							 _max_widgets				= 0;
		u32							 _alive_count				= 0;
		f32							 _last_solve_scale			= 0.0f;
		bool						 _topology_dirty			= true;
		bool						 _layout_dirty				= true;
		bool						 _topology_mutation_allowed = true;
		bool						 _disabled_cache_valid		= false;
	};
}
