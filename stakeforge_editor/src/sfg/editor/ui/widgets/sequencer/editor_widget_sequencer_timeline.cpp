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

#include "editor/ui/widgets/sequencer/editor_widget_sequencer.hpp"
#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_world_controller.hpp"
#include "editor/ui/editor_action_menu_controller.hpp"
#include "editor/ui/editor_popup_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"
#include "editor/world/editor_world.hpp"
#include "editor/world/editor_world_edit_context.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/frame_vector.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/memory/memory.hpp>
#include <sfg/core/platform/common_window.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/runtime/resources/animation.hpp>
#include <sfg/core/runtime/resources/audio.hpp>
#include <sfg/core/runtime/resources/font.hpp>
#include <sfg/core/runtime/resources/resource_manager.hpp>
#include <sfg/core/runtime/resources/resource_type.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/runtime/world/ecs.hpp>
#include <sfg/core/runtime/world/engine_components.hpp>
#include <sfg/core/runtime/world/world.hpp>

namespace sfg
{
#define SEQUENCER_KEY_RADIUS			   4.5f
#define SEQUENCER_KEY_HIT_RADIUS		   8.0f
#define SEQUENCER_TIMELINE_PAD			   14.0f
#define SEQUENCER_DURATION_NOTCH_WIDTH	   11.0f
#define SEQUENCER_DURATION_NOTCH_HIT_LEFT  4.0f
#define SEQUENCER_DURATION_NOTCH_HIT_RIGHT 13.0f
#define SEQUENCER_SCALE_HANDLE_HIT_HALF_W  7.0f
#define SEQUENCER_CTRL_SNAP_PX			   10.0f
#define SEQUENCER_MIN_DURATION			   0.1f
#define SEQUENCER_MAX_DURATION			   3600.0f
#define SEQUENCER_ADD_TRACK_BASE		   1000
#define SEQUENCER_ADD_TRANSFORM_ALL_ID	   999
#define SEQUENCER_SLOT_BIND_SEL_CMD		   997
#define SEQUENCER_SLOT_CLEAR_BIND_CMD	   998
#define SEQUENCER_KEY_DELETE_CMD		   303
#define SEQUENCER_KEY_ADD_AT_CUR_CMD	   304
#define SEQUENCER_KEY_LOOK_AT_SEL_CMD	   306
#define SEQUENCER_KEY_LOOK_AT_REL_CMD	   307
#define SEQUENCER_KEY_ANIM_ADD_CMD		   310
#define SEQUENCER_CLIP_EDGE_HIT_HALF_W	   6.0f
#define SEQUENCER_CAM_CUT_RELEASE_CMD	   398
#define SEQUENCER_CAM_CUT_DELETE_CMD	   399
#define SEQUENCER_CAM_CUT_BASE_CMD		   400
#define SEQUENCER_EVENT_ADD_CMD			   500
#define SEQUENCER_EVENT_DELETE_CMD		   502
#define SEQUENCER_KEY_LOOK_AT_SLOT_BASE	   600

	namespace
	{
		f32 choose_ruler_step_seconds(f32 pixels_per_second)
		{
			const f32 candidates[] = {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f};

			for (f32 step : candidates)
			{
				if (step * pixels_per_second >= 64.0f)
					return step;
			}

			return 30.0f;
		}
	}

	bool editor_widget_sequencer_t::is_key_selected(u32 track_index, u32 key_index) const
	{
		const selected_key_t target{.track_index = track_index, .key_index = key_index};
		return std::find(_selected_keys.begin(), _selected_keys.end(), target) != _selected_keys.end();
	}

	bool editor_widget_sequencer_t::is_cut_selected(u32 cut_index) const
	{
		return std::find(_selected_cuts.begin(), _selected_cuts.end(), cut_index) != _selected_cuts.end();
	}

	bool editor_widget_sequencer_t::is_event_selected(u32 event_index) const
	{
		return std::find(_selected_events.begin(), _selected_events.end(), event_index) != _selected_events.end();
	}

	void editor_widget_sequencer_t::clear_selection()
	{
		_selected_keys.resize(0);
		_selected_cuts.resize(0);
		_selected_events.resize(0);
	}

	u32 editor_widget_sequencer_t::get_total_selection_count() const
	{
		return static_cast<u32>(_selected_keys.size() + _selected_cuts.size() + _selected_events.size());
	}

	bool editor_widget_sequencer_t::get_selection_time_bounds(f32& out_min_t, f32& out_max_t) const
	{
		out_min_t  = 0.0f;
		out_max_t  = 0.0f;
		bool found = false;

		for (const selected_key_t& sel : _selected_keys)
		{
			if (sel.track_index >= _sequence.tracks.size() || sel.key_index >= _sequence.tracks[sel.track_index].keys.size())
				continue;

			const f32 t = _sequence.tracks[sel.track_index].keys[sel.key_index].time;

			if (!found)
			{
				out_min_t = t;
				out_max_t = t;
				found	  = true;
			}
			else
			{
				out_min_t = math::min(out_min_t, t);
				out_max_t = math::max(out_max_t, t);
			}
		}

		for (u32 idx : _selected_cuts)
		{
			if (idx >= _sequence.camera_cuts.size())
				continue;

			const f32 t = _sequence.camera_cuts[idx].time;

			if (!found)
			{
				out_min_t = t;
				out_max_t = t;
				found	  = true;
			}
			else
			{
				out_min_t = math::min(out_min_t, t);
				out_max_t = math::max(out_max_t, t);
			}
		}

		for (u32 idx : _selected_events)
		{
			if (idx >= _sequence.events.size())
				continue;

			const f32 t = _sequence.events[idx].time;

			if (!found)
			{
				out_min_t = t;
				out_max_t = t;
				found	  = true;
			}
			else
			{
				out_min_t = math::min(out_min_t, t);
				out_max_t = math::max(out_max_t, t);
			}
		}

		return found;
	}

	editor_widget_sequencer_t::scale_handle_e editor_widget_sequencer_t::hit_test_selection_scale_handle(f32 local_x) const
	{
		if (_active_sequence_guid == NULL_SID || get_total_selection_count() < 2)
			return scale_handle_e::none;

		f32 min_t = 0.0f;
		f32 max_t = 0.0f;

		if (!get_selection_time_bounds(min_t, max_t) || (max_t - min_t) <= 0.005f)
			return scale_handle_e::none;

		const f32 left_x  = time_to_local_x(min_t);
		const f32 right_x = time_to_local_x(max_t);
		const f32 d_left  = math::abs(local_x - left_x);
		const f32 d_right = math::abs(local_x - right_x);

		if (d_right <= SEQUENCER_SCALE_HANDLE_HIT_HALF_W && d_right <= d_left)
			return scale_handle_e::right;

		if (d_left <= SEQUENCER_SCALE_HANDLE_HIT_HALF_W)
			return scale_handle_e::left;

		return scale_handle_e::none;
	}

	void editor_widget_sequencer_t::begin_selection_drag(f32 start_local_x, f32 anchor_initial_time)
	{
		_dragging_keys			  = get_total_selection_count() > 0;
		_drag_start_x			  = start_local_x;
		_drag_anchor_initial_time = anchor_initial_time;
		_drag_indicator_time	  = anchor_initial_time;
		_drag_snapped_to_element  = false;
		_drag_moved				  = false;
		_drag_before_sequence	  = _sequence;

		_drag_initial_times.resize(0);
		_drag_initial_times.reserve(_selected_keys.size());

		for (const selected_key_t& sel : _selected_keys)
		{
			const f32 t = (sel.track_index < _sequence.tracks.size() && sel.key_index < _sequence.tracks[sel.track_index].keys.size()) ? _sequence.tracks[sel.track_index].keys[sel.key_index].time : 0.0f;
			_drag_initial_times.push_back(t);
		}

		_drag_initial_cut_times.resize(0);
		_drag_initial_cut_times.reserve(_selected_cuts.size());

		for (u32 idx : _selected_cuts)
			_drag_initial_cut_times.push_back(idx < _sequence.camera_cuts.size() ? _sequence.camera_cuts[idx].time : 0.0f);

		_drag_initial_event_times.resize(0);
		_drag_initial_event_times.reserve(_selected_events.size());

		for (u32 idx : _selected_events)
			_drag_initial_event_times.push_back(idx < _sequence.events.size() ? _sequence.events[idx].time : 0.0f);
	}

	f32 editor_widget_sequencer_t::snap_drag_time(f32 raw_time, bool clamp_to_duration, bool exclude_selection, bool include_playhead, bool include_duration, u32 exclude_edge_track, u32 exclude_edge_key, bool& out_snapped_to_element) const
	{
		out_snapped_to_element = false;

		const f32  max_t   = clamp_to_duration ? math::max(_sequence.duration, 0.0f) : SEQUENCER_MAX_DURATION;
		const f32  clamped = math::clamp(raw_time, 0.0f, max_t);
		const bool ctrl	   = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		if (!ctrl)
		{
			if (!_snap)
				return clamped;

			const f32 fps = math::max(_sequence.fps, 1.0f);
			return math::clamp(math::round(clamped * fps) / fps, 0.0f, max_t);
		}

		const f32 threshold = SEQUENCER_CTRL_SNAP_PX / math::max(_pixels_per_second, 1.0f);
		f32		  best_dist = threshold;
		f32		  best_time = clamped;

		const auto consider = [&](f32 candidate) {
			if (candidate < 0.0f || candidate > max_t)
				return;

			const f32 dist = math::abs(candidate - clamped);

			if (dist <= best_dist)
			{
				best_dist			   = dist;
				best_time			   = candidate;
				out_snapped_to_element = true;
			}
		};

		if (include_playhead)
			consider(_cursor_time);

		if (include_duration)
			consider(_sequence.duration);

		for (u32 i = 0; i < static_cast<u32>(_sequence.camera_cuts.size()); ++i)
		{
			if (exclude_selection && is_cut_selected(i))
				continue;

			consider(_sequence.camera_cuts[i].time);
		}

		for (u32 i = 0; i < static_cast<u32>(_sequence.events.size()); ++i)
		{
			if (exclude_selection && is_event_selected(i))
				continue;

			consider(_sequence.events[i].time);
		}

		for (u32 track_idx = 0; track_idx < static_cast<u32>(_sequence.tracks.size()); ++track_idx)
		{
			const sequence_track_def_t& track	= _sequence.tracks[track_idx];
			const bool					is_clip = track.kind == sequence_track_kind_e::animation_clip || track.kind == sequence_track_kind_e::audio_trigger;

			for (u32 k = 0; k < static_cast<u32>(track.keys.size()); ++k)
			{
				const bool key_excluded = exclude_selection && is_key_selected(track_idx, k);

				if (!key_excluded)
					consider(track.keys[k].time);

				if (is_clip && !key_excluded && !(track_idx == exclude_edge_track && k == exclude_edge_key))
				{
					const f32 dur = track.kind == sequence_track_kind_e::animation_clip ? resolve_anim_clip_duration(track.keys[k]) : resolve_audio_clip_duration(track, track.keys[k]);
					consider(track.keys[k].time + dur);
				}
			}
		}

		if (out_snapped_to_element)
			return best_time;

		// no timeline element nearby: snap to visible ruler sub-interval ticks
		const f32 sub_step = math::max(choose_ruler_step_seconds(_pixels_per_second) * 0.25f, 0.01f);
		return math::clamp(math::round(clamped / sub_step) * sub_step, 0.0f, max_t);
	}

	void editor_widget_sequencer_t::sort_and_remap_selection()
	{
		// sort each track via an index permutation and remap selected key indices exactly
		for (u32 track_idx = 0; track_idx < static_cast<u32>(_sequence.tracks.size()); ++track_idx)
		{
			vector_t<sequence_key_t>& keys = _sequence.tracks[track_idx].keys;

			if (keys.size() <= 1)
				continue;

			frame_vector_t<u32> order = {};
			order.resize(keys.size());

			for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
				order[i] = i;

			std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) { return keys[a].time < keys[b].time; });

			frame_vector_t<u32>			   inv	  = {};
			frame_vector_t<sequence_key_t> sorted = {};
			inv.resize(keys.size());
			sorted.reserve(keys.size());

			for (u32 new_idx = 0; new_idx < static_cast<u32>(order.size()); ++new_idx)
			{
				inv[order[new_idx]] = new_idx;
				sorted.push_back(keys[order[new_idx]]);
			}

			for (size_t i = 0; i < keys.size(); ++i)
				keys[i] = sorted[i];

			for (selected_key_t& sel : _selected_keys)
			{
				if (sel.track_index == track_idx && sel.key_index < inv.size())
					sel.key_index = inv[sel.key_index];
			}
		}

		// sort camera cuts via index permutation and remap selected cut indices
		if (_sequence.camera_cuts.size() > 1)
		{
			vector_t<sequence_camera_cut_t>& cuts  = _sequence.camera_cuts;
			frame_vector_t<u32>				 order = {};
			order.resize(cuts.size());

			for (u32 i = 0; i < static_cast<u32>(cuts.size()); ++i)
				order[i] = i;

			std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) { return cuts[a].time < cuts[b].time; });

			frame_vector_t<u32>					  inv	 = {};
			frame_vector_t<sequence_camera_cut_t> sorted = {};
			inv.resize(cuts.size());
			sorted.reserve(cuts.size());

			for (u32 new_idx = 0; new_idx < static_cast<u32>(order.size()); ++new_idx)
			{
				inv[order[new_idx]] = new_idx;
				sorted.push_back(cuts[order[new_idx]]);
			}

			for (size_t i = 0; i < cuts.size(); ++i)
				cuts[i] = sorted[i];

			for (u32& sel : _selected_cuts)
			{
				if (sel < inv.size())
					sel = inv[sel];
			}
		}

		// sort events via index permutation and remap selected event indices
		if (_sequence.events.size() > 1)
		{
			vector_t<sequence_event_t>& events = _sequence.events;
			frame_vector_t<u32>			order  = {};
			order.resize(events.size());

			for (u32 i = 0; i < static_cast<u32>(events.size()); ++i)
				order[i] = i;

			std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) { return events[a].time < events[b].time; });

			frame_vector_t<u32>				 inv	= {};
			frame_vector_t<sequence_event_t> sorted = {};
			inv.resize(events.size());
			sorted.reserve(events.size());

			for (u32 new_idx = 0; new_idx < static_cast<u32>(order.size()); ++new_idx)
			{
				inv[order[new_idx]] = new_idx;
				sorted.push_back(events[order[new_idx]]);
			}

			for (size_t i = 0; i < events.size(); ++i)
				events[i] = sorted[i];

			for (u32& sel : _selected_events)
			{
				if (sel < inv.size())
					sel = inv[sel];
			}
		}
	}

	void editor_widget_sequencer_t::select_all_visible()
	{
		if (_active_sequence_guid == NULL_SID)
			return;

		clear_selection();

		for (const row_t& r : _rows)
		{
			if (r.kind == row_kind_e::camera_cuts)
			{
				for (u32 i = 0; i < static_cast<u32>(_sequence.camera_cuts.size()); ++i)
					_selected_cuts.push_back(i);
			}
			else if (r.kind == row_kind_e::events)
			{
				for (u32 i = 0; i < static_cast<u32>(_sequence.events.size()); ++i)
					_selected_events.push_back(i);
			}
			else if (r.kind == row_kind_e::track && r.track_index < _sequence.tracks.size())
			{
				const u32 count = static_cast<u32>(_sequence.tracks[r.track_index].keys.size());

				for (u32 k = 0; k < count; ++k)
					_selected_keys.push_back({.track_index = r.track_index, .key_index = k});
			}
		}

		refresh_inspector();
	}

	bool editor_widget_sequencer_t::hit_test_track_key(u32 track_index, const vec2f_t& local_pos, u32& out_key_index) const
	{
		out_key_index = UINT32_MAX;

		if (track_index >= _sequence.tracks.size())
			return false;

		const sequence_track_def_t&		track	  = _sequence.tracks[track_index];
		const vector_t<sequence_key_t>& keys	  = track.keys;
		f32								best_dist = SEQUENCER_KEY_HIT_RADIUS;

		for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
		{
			const f32 kx   = time_to_local_x(keys[i].time);
			const f32 dist = math::abs(local_pos.x - kx);

			if (dist <= best_dist)
			{
				best_dist	  = dist;
				out_key_index = i;
			}
		}

		if (out_key_index != UINT32_MAX)
			return true;

		// allow clicking anywhere on an animation clip or audio clip bar
		if (track.kind == sequence_track_kind_e::animation_clip || track.kind == sequence_track_kind_e::audio_trigger)
		{
			for (size_t i = keys.size(); i > 0; --i)
			{
				const sequence_key_t& key = keys[i - 1];
				const f32			  dur = track.kind == sequence_track_kind_e::animation_clip ? resolve_anim_clip_duration(key) : resolve_audio_clip_duration(track, key);
				const f32			  x0  = time_to_local_x(key.time);
				const f32			  x1  = time_to_local_x(key.time + dur);

				if (local_pos.x >= x0 && local_pos.x <= x1)
				{
					out_key_index = static_cast<u32>(i - 1);
					return true;
				}
			}
		}

		return false;
	}

	bool editor_widget_sequencer_t::hit_test_clip_right_edge(u32 track_index, const vec2f_t& local_pos, u32& out_key_index) const
	{
		out_key_index = UINT32_MAX;

		if (track_index >= _sequence.tracks.size())
			return false;

		const sequence_track_def_t& track = _sequence.tracks[track_index];

		if (track.kind != sequence_track_kind_e::animation_clip && track.kind != sequence_track_kind_e::audio_trigger)
			return false;

		f32 best_dist = SEQUENCER_CLIP_EDGE_HIT_HALF_W;

		for (u32 i = 0; i < static_cast<u32>(track.keys.size()); ++i)
		{
			const f32 dur  = track.kind == sequence_track_kind_e::animation_clip ? resolve_anim_clip_duration(track.keys[i]) : resolve_audio_clip_duration(track, track.keys[i]);
			const f32 x1   = time_to_local_x(track.keys[i].time + dur);
			const f32 dist = math::abs(local_pos.x - x1);

			if (dist <= best_dist)
			{
				best_dist	  = dist;
				out_key_index = i;
			}
		}

		return out_key_index != UINT32_MAX;
	}

	u32 editor_widget_sequencer_t::hit_test_camera_cut(const vec2f_t& local_pos) const
	{
		f32 best_dist = SEQUENCER_KEY_HIT_RADIUS + 4.0f;
		u32 best_idx  = UINT32_MAX;

		for (u32 i = 0; i < static_cast<u32>(_sequence.camera_cuts.size()); ++i)
		{
			const f32 cx   = time_to_local_x(_sequence.camera_cuts[i].time);
			const f32 dist = math::abs(local_pos.x - cx);

			if (dist <= best_dist)
			{
				best_dist = dist;
				best_idx  = i;
			}
		}

		return best_idx;
	}

	u32 editor_widget_sequencer_t::hit_test_event(const vec2f_t& local_pos) const
	{
		f32 best_dist = SEQUENCER_KEY_HIT_RADIUS + 4.0f;
		u32 best_idx  = UINT32_MAX;

		for (u32 i = 0; i < static_cast<u32>(_sequence.events.size()); ++i)
		{
			const f32 ex   = time_to_local_x(_sequence.events[i].time);
			const f32 dist = math::abs(local_pos.x - ex);

			if (dist <= best_dist)
			{
				best_dist = dist;
				best_idx  = i;
			}
		}

		return best_idx;
	}

	void editor_widget_sequencer_t::delete_selected_keys()
	{
		if (_active_sequence_guid == NULL_SID || get_total_selection_count() == 0)
			return;

		const sequence_def_t previous = _sequence;

		if (!_selected_keys.empty())
		{
			vector_t<selected_key_t> sorted = _selected_keys;
			std::sort(sorted.begin(), sorted.end(), [](const selected_key_t& a, const selected_key_t& b) {
				if (a.track_index != b.track_index)
					return a.track_index > b.track_index;
				return a.key_index > b.key_index;
			});

			for (const selected_key_t& sel : sorted)
			{
				if (sel.track_index >= _sequence.tracks.size())
					continue;

				vector_t<sequence_key_t>& keys = _sequence.tracks[sel.track_index].keys;

				if (sel.key_index < keys.size())
					keys.erase(keys.begin() + static_cast<ptrdiff_t>(sel.key_index));
			}
		}

		if (!_selected_cuts.empty())
		{
			vector_t<u32> sorted = _selected_cuts;
			std::sort(sorted.begin(), sorted.end(), [](u32 a, u32 b) { return a > b; });

			for (u32 idx : sorted)
			{
				if (idx < _sequence.camera_cuts.size())
					_sequence.camera_cuts.erase(_sequence.camera_cuts.begin() + static_cast<ptrdiff_t>(idx));
			}
		}

		if (!_selected_events.empty())
		{
			vector_t<u32> sorted = _selected_events;
			std::sort(sorted.begin(), sorted.end(), [](u32 a, u32 b) { return a > b; });

			for (u32 idx : sorted)
			{
				if (idx < _sequence.events.size())
					_sequence.events.erase(_sequence.events.begin() + static_cast<ptrdiff_t>(idx));
			}
		}

		const char* cmd_name = "Delete Selection";

		if (_selected_keys.empty() && _selected_events.empty())
			cmd_name = _selected_cuts.size() == 1 ? "Delete Camera Cut" : "Delete Camera Cuts";
		else if (_selected_keys.empty() && _selected_cuts.empty())
			cmd_name = _selected_events.size() == 1 ? "Delete Sequence Event" : "Delete Sequence Events";
		else if (_selected_cuts.empty() && _selected_events.empty())
			cmd_name = "Delete Keyframes";

		clear_selection();
		commit_sequence_edit(previous, cmd_name);
		apply_preview_state();
		refresh_inspector();
	}

	void editor_widget_sequencer_t::copy_selected_keys()
	{
		f32 min_time = 0.0f;
		f32 max_time = 0.0f;

		if (!get_selection_time_bounds(min_time, max_time))
			return;

		_copied_keys.resize(0);
		_copied_keys.reserve(_selected_keys.size());

		for (const selected_key_t& sel : _selected_keys)
		{
			if (sel.track_index >= _sequence.tracks.size() || sel.key_index >= _sequence.tracks[sel.track_index].keys.size())
				continue;

			const sequence_key_t& k = _sequence.tracks[sel.track_index].keys[sel.key_index];
			_copied_keys.push_back({
				.key		 = k,
				.time_offset = k.time - min_time,
				.track_index = sel.track_index,
			});
		}

		_copied_cuts.resize(0);
		_copied_cuts.reserve(_selected_cuts.size());

		for (u32 idx : _selected_cuts)
		{
			if (idx >= _sequence.camera_cuts.size())
				continue;

			const sequence_camera_cut_t& cut = _sequence.camera_cuts[idx];
			_copied_cuts.push_back({
				.cut		 = cut,
				.time_offset = cut.time - min_time,
			});
		}

		_copied_events.resize(0);
		_copied_events.reserve(_selected_events.size());

		for (u32 idx : _selected_events)
		{
			if (idx >= _sequence.events.size())
				continue;

			const sequence_event_t& ev = _sequence.events[idx];
			_copied_events.push_back({
				.event		 = ev,
				.time_offset = ev.time - min_time,
			});
		}
	}

	void editor_widget_sequencer_t::paste_copied_keys()
	{
		if ((_copied_keys.empty() && _copied_cuts.empty() && _copied_events.empty()) || _active_sequence_guid == NULL_SID)
			return;

		const sequence_def_t previous = _sequence;
		bool				 any	  = false;

		vector_t<u32> pasted_tracks = {};
		vector_t<f32> pasted_times	= {};
		pasted_tracks.reserve(_copied_keys.size());
		pasted_times.reserve(_copied_keys.size());

		for (const copied_key_t& copied : _copied_keys)
		{
			if (copied.track_index >= _sequence.tracks.size())
				continue;

			sequence_key_t k = copied.key;
			k.time			 = snap_time(_cursor_time + copied.time_offset);
			upsert_key_on_track(copied.track_index, k);
			pasted_tracks.push_back(copied.track_index);
			pasted_times.push_back(k.time);
			any = true;
		}

		const u32 old_cut_count = static_cast<u32>(_sequence.camera_cuts.size());

		for (const copied_cut_t& copied : _copied_cuts)
		{
			sequence_camera_cut_t cut = copied.cut;
			cut.time				  = snap_time(_cursor_time + copied.time_offset);
			_sequence.camera_cuts.push_back(cut);
			any = true;
		}

		const u32 old_event_count = static_cast<u32>(_sequence.events.size());

		for (const copied_event_t& copied : _copied_events)
		{
			sequence_event_t ev = copied.event;
			ev.time				= snap_time(_cursor_time + copied.time_offset);
			_sequence.events.push_back(ev);
			any = true;
		}

		if (!any)
			return;

		clear_selection();

		for (size_t i = 0; i < pasted_tracks.size(); ++i)
		{
			const vector_t<sequence_key_t>& keys = _sequence.tracks[pasted_tracks[i]].keys;

			for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
			{
				if (math::abs(keys[k].time - pasted_times[i]) <= 0.005f)
				{
					const selected_key_t sel{.track_index = pasted_tracks[i], .key_index = k};

					if (std::find(_selected_keys.begin(), _selected_keys.end(), sel) == _selected_keys.end())
						_selected_keys.push_back(sel);

					break;
				}
			}
		}

		for (u32 i = old_cut_count; i < static_cast<u32>(_sequence.camera_cuts.size()); ++i)
			_selected_cuts.push_back(i);

		for (u32 i = old_event_count; i < static_cast<u32>(_sequence.events.size()); ++i)
			_selected_events.push_back(i);

		sort_and_remap_selection();
		commit_sequence_edit(previous, "Paste Selection");
		apply_preview_state();
		refresh_inspector();
	}

	void editor_widget_sequencer_t::duplicate_selected_keys()
	{
		if (get_total_selection_count() == 0 || _active_sequence_guid == NULL_SID)
			return;

		const sequence_def_t previous = _sequence;
		const f32			 step	  = _snap ? (1.0f / math::max(_sequence.fps, 1.0f)) : 0.1f;

		vector_t<copied_key_t> dupes = {};
		dupes.reserve(_selected_keys.size());

		for (const selected_key_t& sel : _selected_keys)
		{
			if (sel.track_index >= _sequence.tracks.size() || sel.key_index >= _sequence.tracks[sel.track_index].keys.size())
				continue;

			sequence_key_t k = _sequence.tracks[sel.track_index].keys[sel.key_index];
			k.time			 = snap_time(k.time + step);
			dupes.push_back({.key = k, .time_offset = k.time, .track_index = sel.track_index});
		}

		const u32 old_cut_count = static_cast<u32>(_sequence.camera_cuts.size());

		for (u32 idx : _selected_cuts)
		{
			if (idx >= old_cut_count)
				continue;

			sequence_camera_cut_t cut = _sequence.camera_cuts[idx];
			cut.time				  = snap_time(cut.time + step);
			_sequence.camera_cuts.push_back(cut);
		}

		const u32 old_event_count = static_cast<u32>(_sequence.events.size());

		for (u32 idx : _selected_events)
		{
			if (idx >= old_event_count)
				continue;

			sequence_event_t ev = _sequence.events[idx];
			ev.time				= snap_time(ev.time + step);
			_sequence.events.push_back(ev);
		}

		const bool any_new_cuts	  = _sequence.camera_cuts.size() > old_cut_count;
		const bool any_new_events = _sequence.events.size() > old_event_count;

		if (dupes.empty() && !any_new_cuts && !any_new_events)
			return;

		for (const copied_key_t& d : dupes)
			upsert_key_on_track(d.track_index, d.key);

		clear_selection();

		for (const copied_key_t& d : dupes)
		{
			const vector_t<sequence_key_t>& keys = _sequence.tracks[d.track_index].keys;

			for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
			{
				if (math::abs(keys[k].time - d.time_offset) <= 0.005f)
				{
					const selected_key_t sel{.track_index = d.track_index, .key_index = k};

					if (std::find(_selected_keys.begin(), _selected_keys.end(), sel) == _selected_keys.end())
						_selected_keys.push_back(sel);

					break;
				}
			}
		}

		for (u32 i = old_cut_count; i < static_cast<u32>(_sequence.camera_cuts.size()); ++i)
			_selected_cuts.push_back(i);

		for (u32 i = old_event_count; i < static_cast<u32>(_sequence.events.size()); ++i)
			_selected_events.push_back(i);

		sort_and_remap_selection();
		commit_sequence_edit(previous, "Duplicate Selection");
		apply_preview_state();
		refresh_inspector();
	}

	void editor_widget_sequencer_t::frame_all_timeline()
	{
		if (_ui == nullptr || _right_body == NULL_WIDGET)
			return;

		ui::layout_tree_t&		tree   = _ui->get_tree();
		const ui::layout_out_t& out	   = tree.out(_right_body);
		const f32				scale  = ui::get_valid_scale(_ui->get_ui_scale());
		const f32				view_w = math::max(out.size.x / scale - SEQUENCER_TIMELINE_PAD * 2.0f - 32.0f, 64.0f);
		const f32				dur	   = math::max(_sequence.duration, 0.1f);

		_pixels_per_second = math::clamp(view_w / dur, 24.0f, 600.0f);
		update_timeline_content_width();
		tree.in(_right_body).scroll_offset.x = 0.0f;
	}

	void editor_widget_sequencer_t::begin_timeline_pan(const vec2f_t& screen_pos)
	{
		if (_ui == nullptr || _right_body == NULL_WIDGET)
			return;

		_panning		  = true;
		_pan_start_mouse  = screen_pos;
		_pan_start_scroll = _ui->get_tree().in_const(_right_body).scroll_offset;
	}

	void editor_widget_sequencer_t::update_timeline_pan(const vec2f_t& screen_pos)
	{
		if (!_panning || _ui == nullptr || _right_body == NULL_WIDGET)
			return;

		ui::layout_tree_t&		tree		= _ui->get_tree();
		const ui::layout_out_t& body_out	= tree.out(_right_body);
		const ui::layout_out_t& content_out = tree.out(_right_content);
		const f32				scale		= ui::get_valid_scale(_ui->get_ui_scale());
		const vec2f_t			delta		= {(screen_pos.x - _pan_start_mouse.x) / scale, (screen_pos.y - _pan_start_mouse.y) / scale};

		const f32 max_scroll_x = math::max((content_out.size.x - body_out.size.x) / scale, 0.0f);
		const f32 max_scroll_y = math::max((content_out.size.y - body_out.size.y) / scale, 0.0f);
		const f32 next_x	   = math::clamp(_pan_start_scroll.x + delta.x, -max_scroll_x, 0.0f);
		const f32 next_y	   = math::clamp(_pan_start_scroll.y + delta.y, -max_scroll_y, 0.0f);

		tree.in(_right_body).scroll_offset.x = next_x;
		_right_scrollbar.set_scroll_y_immediate(next_y);
	}

	void editor_widget_sequencer_t::end_timeline_pan()
	{
		_panning = false;
	}

	void editor_widget_sequencer_t::close_context_menu()
	{
		if (!_context_menu_open || _ui == nullptr)
			return;

		_context_menu_open = false;
		_menu_kind		   = context_menu_kind_e::none;

		if (editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui))
			menu->close_action_menu();
	}

	void editor_widget_sequencer_t::open_keyframe_context_menu(u32 track_index, u32 key_index, const vec2f_t& pos)
	{
		if (track_index >= _sequence.tracks.size())
			return;

		close_context_menu();
		_menu_kind		  = context_menu_kind_e::keyframe;
		_menu_track_index = track_index;
		_menu_key_index	  = key_index;
		_menu_root_rows.resize(0);
		_menu_child_rows.resize(0);

		const sequence_track_def_t& track = _sequence.tracks[track_index];

		if (key_index < track.keys.size())
		{
			if (!is_key_selected(track_index, key_index))
			{
				clear_selection();
				_selected_keys.push_back({.track_index = track_index, .key_index = key_index});
				refresh_inspector();
			}

			const u32	total_sel	 = get_total_selection_count();
			const char* delete_label = total_sel > 1 ? "Delete Selected" : "Delete Key";

			if (track.kind == sequence_track_kind_e::animation_clip && total_sel <= 1)
				delete_label = "Delete Clip";
			else if (track.kind == sequence_track_kind_e::audio_trigger && total_sel <= 1)
				delete_label = "Delete Audio";

			_menu_root_rows.push_back({.text = delete_label, .command = SEQUENCER_KEY_DELETE_CMD});
		}
		else if (track.kind == sequence_track_kind_e::animation_clip)
		{
			_menu_root_rows.push_back({.text = "Add Animation Clip Here...", .command = SEQUENCER_KEY_ANIM_ADD_CMD});
		}
		else if (track.kind == sequence_track_kind_e::look_at)
		{
			_menu_camera_options.resize(0);

			for (u16 s = 0; s < static_cast<u16>(_sequence.slots.size()); ++s)
			{
				if (s == track.slot_index)
					continue;

				string_t lbl = "Look At: ";
				lbl += _sequence.slots[s].name[0] != '\0' ? _sequence.slots[s].name : "Slot";
				_menu_camera_options.push_back({.label = std::move(lbl), .entity = NULL_ENTITY_ID, .slot = s});
			}

			_menu_root_rows.push_back({.text = "Look At: Selected Entity", .command = SEQUENCER_KEY_LOOK_AT_SEL_CMD});

			for (size_t i = 0; i < _menu_camera_options.size(); ++i)
			{
				_menu_root_rows.push_back({
					.text	 = _menu_camera_options[i].label.c_str(),
					.command = static_cast<u16>(SEQUENCER_KEY_LOOK_AT_SLOT_BASE + i),
				});
			}

			_menu_root_rows.push_back({.text = "Release Look-At", .command = SEQUENCER_KEY_LOOK_AT_REL_CMD});
		}
		else
		{
			_menu_root_rows.push_back({.text = "Add Keyframe Here", .command = SEQUENCER_KEY_ADD_AT_CUR_CMD});
		}

		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_context_menu_open = true;
		menu->request_action_menu({
			.style			   = make_default_action_menu_style(editor_theme_t::get()),
			.rows			   = _menu_root_rows.data(),
			.command_fn		   = on_context_menu_command,
			.command_user_data = this,
			.closed_fn		   = on_context_menu_closed,
			.closed_user_data  = this,
			.pos			   = pos,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::open_camera_cut_context_menu(u32 cut_index, f32 click_time, const vec2f_t& pos)
	{
		close_context_menu();
		_menu_kind		 = context_menu_kind_e::camera_cut;
		_menu_cut_index	 = cut_index;
		_menu_click_time = click_time;
		_menu_camera_options.resize(0);
		_menu_root_rows.resize(0);

		if (cut_index < _sequence.camera_cuts.size())
		{
			if (!is_cut_selected(cut_index))
			{
				clear_selection();
				_selected_cuts.push_back(cut_index);
				refresh_inspector();
			}

			const char* delete_label = get_total_selection_count() > 1 ? "Delete Selected" : "Delete Camera Cut";
			_menu_root_rows.push_back({.text = delete_label, .command = SEQUENCER_CAM_CUT_DELETE_CMD});
		}
		else
		{
			world_t* world = get_world();

			if (world != nullptr)
			{
				const ecs_component_table_t&	alive_table = world->get_component_table<component_alive_t>();
				const ecs_component_table_t&	cam_table	= world->get_component_table<component_camera_t>();
				const ecs_component_table_t&	no_ser		= world->get_component_table<component_no_serialize_t>();
				const ecs_component_table_ref_t refs[]		= {alive_table.ref(), cam_table.ref(), !no_ser.ref()};

				for (const ecs_query_row_t& row : ecs_t::inner_join({.data = refs, .size = std::size(refs)}))
				{
					const char* name = world->get_entity_name(row.id);
					string_t	lbl	 = "Cut To: ";
					lbl += (name != nullptr && name[0] != '\0') ? name : "Camera";

					_menu_camera_options.push_back({
						.label	= std::move(lbl),
						.entity = row.id,
					});
				}
			}

			for (size_t i = 0; i < _menu_camera_options.size(); ++i)
			{
				_menu_root_rows.push_back({
					.text	 = _menu_camera_options[i].label.c_str(),
					.command = static_cast<u16>(SEQUENCER_CAM_CUT_BASE_CMD + i),
				});
			}

			_menu_root_rows.push_back({.text = "Cut To: Gameplay Camera (Release)", .command = SEQUENCER_CAM_CUT_RELEASE_CMD});
		}

		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_context_menu_open = true;
		menu->request_action_menu({
			.style			   = make_default_action_menu_style(editor_theme_t::get()),
			.rows			   = _menu_root_rows.data(),
			.command_fn		   = on_context_menu_command,
			.command_user_data = this,
			.closed_fn		   = on_context_menu_closed,
			.closed_user_data  = this,
			.pos			   = pos,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::open_event_context_menu(u32 event_index, f32 click_time, const vec2f_t& pos)
	{
		close_context_menu();
		_menu_kind		  = context_menu_kind_e::event;
		_menu_event_index = event_index;
		_menu_click_time  = click_time;
		_menu_root_rows.resize(0);

		if (event_index < _sequence.events.size())
		{
			if (!is_event_selected(event_index))
			{
				clear_selection();
				_selected_events.push_back(event_index);
				refresh_inspector();
			}

			const char* delete_label = get_total_selection_count() > 1 ? "Delete Selected" : "Delete Event";
			_menu_root_rows.push_back({.text = delete_label, .command = SEQUENCER_EVENT_DELETE_CMD});
		}
		else
			_menu_root_rows.push_back({.text = "Add Custom Event Here", .command = SEQUENCER_EVENT_ADD_CMD});

		editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*_ui);

		if (menu == nullptr)
			return;

		_context_menu_open = true;
		menu->request_action_menu({
			.style			   = make_default_action_menu_style(editor_theme_t::get()),
			.rows			   = _menu_root_rows.data(),
			.command_fn		   = on_context_menu_command,
			.command_user_data = this,
			.closed_fn		   = on_context_menu_closed,
			.closed_user_data  = this,
			.pos			   = pos,
			.row_count		   = static_cast<u16>(_menu_root_rows.size()),
		});
	}

	void editor_widget_sequencer_t::open_resource_picker_for_key(u32 track_index, u32 key_index)
	{
		if (_ui == nullptr || track_index >= _sequence.tracks.size() || key_index >= _sequence.tracks[track_index].keys.size())
			return;

		_picker_track_index		  = track_index;
		_picker_key_index		  = key_index;
		_picker_resource_sub_type = _sequence.tracks[track_index].resource_sub_type_id;

		if (_picker_resource_sub_type == NULL_SID && _sequence.tracks[track_index].kind == sequence_track_kind_e::audio_trigger)
			_picker_resource_sub_type = SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_AUDIO;
		else if (_picker_resource_sub_type == NULL_SID && _sequence.tracks[track_index].kind == sequence_track_kind_e::animation_clip)
			_picker_resource_sub_type = SFG_REFLECTION_RESOURCE_SUB_TYPE_ID_ANIMATION;

		editor_popup_controller_t* popup = editor_popup_controller_t::find(*_ui);

		if (popup == nullptr)
			return;

		const ui::layout_out_t& body_out = _ui->get_tree().out(_right_body);
		popup->request_custom_popup({
			.install   = on_resource_picker_install,
			.uninstall = on_resource_picker_uninstall,
			.user_data = this,
			.pos	   = {body_out.pos.x + 24.0f, body_out.pos.y + 24.0f},
		});
	}

	void editor_widget_sequencer_t::on_resource_picker_install(ui::ui_context_t& ui, ui::widget_id_t parent, void* user_data)
	{
		editor_widget_sequencer_t& self		  = *static_cast<editor_widget_sequencer_t*>(user_data);
		const resource_type_e	   res_type	  = resource_type_from_reflection_sub_type_id(self._picker_resource_sub_type);
		const sid_t				   descriptor = editor_asset_descriptor_from_resource_type(res_type);
		sid_t					   current	  = NULL_SID;

		if (self._picker_track_index < self._sequence.tracks.size() && self._picker_key_index < self._sequence.tracks[self._picker_track_index].keys.size())
			current = static_cast<sid_t>(self._sequence.tracks[self._picker_track_index].keys[self._picker_key_index].raw_value);

		self._resource_picker.init(ui,
								   parent,
								   {
									   .pressed					= on_resource_picker_selected,
									   .user_data				= &self,
									   .selected				= current,
									   .asset_type				= descriptor,
									   .allow_any_resource_type = descriptor == NULL_SID,
								   });
	}

	void editor_widget_sequencer_t::on_resource_picker_uninstall(ui::ui_context_t& ui, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->_resource_picker.uninit();
	}

	void editor_widget_sequencer_t::on_resource_picker_selected(sid_t guid, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._picker_track_index >= self._sequence.tracks.size() || self._picker_key_index >= self._sequence.tracks[self._picker_track_index].keys.size())
			return;

		const sequence_def_t  previous = self._sequence;
		sequence_track_def_t& track	   = self._sequence.tracks[self._picker_track_index];
		sequence_key_t&		  key	   = track.keys[self._picker_key_index];
		key.raw_value				   = guid;

		if (track.kind == sequence_track_kind_e::animation_clip && guid != NULL_SID)
		{
			self.ensure_preview_resource_loaded(guid, resource_type_e::animation);
			key.float_value.x = 0.0f;
			key.float_value.x = self.resolve_anim_clip_duration(key);
		}
		else if (track.kind == sequence_track_kind_e::audio_trigger && guid != NULL_SID)
		{
			self.ensure_preview_resource_loaded(guid, resource_type_e::audio);
			key.float_value.x = 0.0f;
			key.float_value.x = self.resolve_audio_clip_duration(track, key);
		}

		self.commit_sequence_edit(previous, "Pick Sequence Resource");
		self.apply_preview_state();
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_context_menu_closed(void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._context_menu_open			= false;
	}

	void editor_widget_sequencer_t::on_context_menu_command(u16 command, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		const context_menu_kind_e  kind = self._menu_kind;
		self._context_menu_open			= false;

		if (self._ui != nullptr)
		{
			if (editor_action_menu_controller_t* menu = editor_action_menu_controller_t::find(*self._ui))
				menu->close_action_menu();
		}

		if (kind == context_menu_kind_e::add_track)
		{
			if (command == SEQUENCER_SLOT_BIND_SEL_CMD)
			{
				if (editor_world_t* ew = editor_world_controller_t::get().get_editor_world(self._edit_world))
				{
					const span_t<const entity_id_t> selected = ew->get_edit_context().get_selected_entities();

					if (selected.size > 0)
						self.bind_slot_to_entity(self._menu_slot_index, selected.data[0]);
				}

				return;
			}

			if (command == SEQUENCER_SLOT_CLEAR_BIND_CMD)
			{
				self.bind_slot_to_entity(self._menu_slot_index, NULL_ENTITY_ID);
				return;
			}

			const entity_id_t target = self.resolve_slot_entity(self._menu_slot_index);

			if (command == SEQUENCER_ADD_TRANSFORM_ALL_ID)
			{
				if (target != NULL_ENTITY_ID)
					self.key_entity_transform(target, true, true, true);

				return;
			}

			if (command >= SEQUENCER_ADD_TRACK_BASE)
			{
				const u32 idx = static_cast<u32>(command - SEQUENCER_ADD_TRACK_BASE);

				if (idx >= self._menu_add_track_options.size())
					return;

				const add_track_option_t& opt	   = self._menu_add_track_options[idx];
				const sequence_def_t	  previous = self._sequence;

				u32 track_idx = self.find_track(self._menu_slot_index, opt.kind, opt.component_type_id, opt.field_path, opt.field_path_depth);

				if (track_idx == UINT32_MAX)
				{
					sequence_track_def_t track = {};
					track.slot_index		   = self._menu_slot_index;
					track.kind				   = opt.kind;
					track.value_type		   = opt.value_type;
					track.component_type_id	   = opt.component_type_id;
					track.resource_sub_type_id = opt.resource_sub_type_id;
					track.field_path_depth	   = opt.field_path_depth;

					if (opt.field_path_depth > 0)
						SFG_MEMCPY(track.field_path, opt.field_path, sizeof(sid_t) * opt.field_path_depth);

					self.capture_base_state_for_track(track, target);
					track_idx = static_cast<u32>(self._sequence.tracks.size());
					self._sequence.tracks.push_back(std::move(track));
				}

				if (target != NULL_ENTITY_ID)
				{
					sequence_key_t key = {};
					key.time		   = self.snap_time(self._cursor_time);
					key.ease		   = (opt.value_type == sequence_value_type_e::boolean || opt.value_type == sequence_value_type_e::resource_handle || opt.kind == sequence_track_kind_e::audio_trigger || opt.kind == sequence_track_kind_e::particle_trigger)
											 ? sequence_ease_e::step
											 : sequence_ease_e::linear;

					if (self.read_live_key_for_track(self._sequence.tracks[track_idx], target, key))
						self.upsert_key_on_track(track_idx, key);
				}

				self.commit_sequence_edit(previous, "Add Sequence Track");
				self.rebuild_rows();
				self.apply_preview_state();
			}

			return;
		}

		if (kind == context_menu_kind_e::keyframe)
		{
			if (self._menu_track_index >= self._sequence.tracks.size())
				return;

			if (command == SEQUENCER_KEY_DELETE_CMD)
			{
				if (self.get_total_selection_count() == 0 && self._menu_key_index < self._sequence.tracks[self._menu_track_index].keys.size())
					self._selected_keys.push_back({.track_index = self._menu_track_index, .key_index = self._menu_key_index});

				self.delete_selected_keys();
				return;
			}

			if (command == SEQUENCER_KEY_LOOK_AT_SEL_CMD || command == SEQUENCER_KEY_LOOK_AT_REL_CMD || (command >= SEQUENCER_KEY_LOOK_AT_SLOT_BASE && command < SEQUENCER_KEY_LOOK_AT_SLOT_BASE + 128))
			{
				const sequence_def_t previous	 = self._sequence;
				u16					 target_slot = SEQUENCE_CAMERA_CUT_NONE_SLOT;

				if (command == SEQUENCER_KEY_LOOK_AT_SEL_CMD)
				{
					if (editor_world_t* ew = editor_world_controller_t::get().get_editor_world(self._edit_world))
					{
						const span_t<const entity_id_t> selected = ew->get_edit_context().get_selected_entities();

						if (selected.size > 0)
						{
							bool modified = false;
							target_slot	  = self.ensure_slot_for_entity(selected.data[0], modified);
						}
					}

					if (target_slot == UINT16_MAX)
						return;
				}
				else if (command >= SEQUENCER_KEY_LOOK_AT_SLOT_BASE)
				{
					const u32 opt_idx = static_cast<u32>(command - SEQUENCER_KEY_LOOK_AT_SLOT_BASE);

					if (opt_idx >= self._menu_camera_options.size())
						return;

					target_slot = self._menu_camera_options[opt_idx].slot;
				}

				const f32	   add_time = self.snap_time(self._menu_click_time);
				sequence_key_t key{
					.float_value = {0.0f, 0.0f, 0.0f, 1.0f},
					.raw_value	 = target_slot,
					.time		 = add_time,
					.ease		 = sequence_ease_e::linear,
				};
				self.upsert_key_on_track(self._menu_track_index, key);

				const vector_t<sequence_key_t>& keys = self._sequence.tracks[self._menu_track_index].keys;
				self.clear_selection();

				for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
				{
					if (math::abs(keys[i].time - add_time) <= 0.005f)
					{
						self._selected_keys.push_back({.track_index = self._menu_track_index, .key_index = i});
						break;
					}
				}

				self.commit_sequence_edit(previous, "Set Look-At Target");
				self.rebuild_rows();
				self.apply_preview_state();
				self.refresh_inspector();
				return;
			}

			if (command == SEQUENCER_KEY_ANIM_ADD_CMD)
			{
				const sequence_def_t previous = self._sequence;
				sequence_key_t		 key{
					.float_value = {1.0f, 1.0f, 0.15f, 0.15f},
					.raw_value	 = NULL_RESOURCE_HANDLE,
					.time		 = self.snap_time(self._menu_click_time),
					.param_ms	 = 0,
					.ease		 = sequence_ease_e::linear,
					.flags		 = SEQUENCE_ANIM_CLIP_FLAG_IN_PLACE,
				};

				self.upsert_key_on_track(self._menu_track_index, key);
				self.commit_sequence_edit(previous, "Add Animation Clip");

				const vector_t<sequence_key_t>& keys	= self._sequence.tracks[self._menu_track_index].keys;
				u32								new_idx = UINT32_MAX;

				for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
				{
					if (math::abs(keys[i].time - key.time) <= 0.005f)
					{
						new_idx = i;
						break;
					}
				}

				if (new_idx != UINT32_MAX)
				{
					self.clear_selection();
					self._selected_keys.push_back({.track_index = self._menu_track_index, .key_index = new_idx});
					self.refresh_inspector();
					self.open_resource_picker_for_key(self._menu_track_index, new_idx);
				}

				return;
			}

			if (command == SEQUENCER_KEY_ADD_AT_CUR_CMD)
			{
				const sequence_track_def_t& track  = self._sequence.tracks[self._menu_track_index];
				const entity_id_t			target = self.resolve_slot_entity(track.slot_index);

				if (target != NULL_ENTITY_ID)
				{
					const sequence_def_t previous = self._sequence;
					sequence_key_t		 key	  = {};
					key.time					  = self.snap_time(self._menu_click_time);
					key.ease = (track.value_type == sequence_value_type_e::boolean || track.value_type == sequence_value_type_e::resource_handle || track.kind == sequence_track_kind_e::audio_trigger || track.kind == sequence_track_kind_e::particle_trigger)
								   ? sequence_ease_e::step
								   : sequence_ease_e::linear;

					if (self.read_live_key_for_track(track, target, key))
					{
						self.upsert_key_on_track(self._menu_track_index, key);

						const vector_t<sequence_key_t>& keys = self._sequence.tracks[self._menu_track_index].keys;
						self.clear_selection();

						for (u32 i = 0; i < static_cast<u32>(keys.size()); ++i)
						{
							if (math::abs(keys[i].time - key.time) <= 0.005f)
							{
								self._selected_keys.push_back({.track_index = self._menu_track_index, .key_index = i});
								break;
							}
						}

						self.commit_sequence_edit(previous, "Add Keyframe");
						self.apply_preview_state();
						self.refresh_inspector();
					}
				}

				return;
			}

			return;
		}

		if (kind == context_menu_kind_e::camera_cut)
		{
			const sequence_def_t previous = self._sequence;

			if (command == SEQUENCER_CAM_CUT_DELETE_CMD)
			{
				if (self.get_total_selection_count() == 0 && self._menu_cut_index < self._sequence.camera_cuts.size())
					self._selected_cuts.push_back(self._menu_cut_index);

				self.delete_selected_keys();
				return;
			}

			if (command == SEQUENCER_CAM_CUT_RELEASE_CMD)
			{
				const f32 add_time = self.snap_time(self._menu_click_time);
				self._sequence.camera_cuts.push_back({.time = add_time, .slot_index = SEQUENCE_CAMERA_CUT_NONE_SLOT});
				self.clear_selection();
				self._selected_cuts.push_back(static_cast<u32>(self._sequence.camera_cuts.size() - 1));
				self.sort_and_remap_selection();

				self.commit_sequence_edit(previous, "Add Camera Release");
				self.apply_preview_state();
				self.refresh_inspector();
				return;
			}

			if (command >= SEQUENCER_CAM_CUT_BASE_CMD && command < SEQUENCER_EVENT_ADD_CMD)
			{
				const u32 cam_idx = static_cast<u32>(command - SEQUENCER_CAM_CUT_BASE_CMD);

				if (cam_idx < self._menu_camera_options.size())
				{
					bool	  modified = false;
					const u16 slot_idx = self.ensure_slot_for_entity(self._menu_camera_options[cam_idx].entity, modified);

					if (slot_idx != UINT16_MAX)
					{
						const f32 add_time = self.snap_time(self._menu_click_time);
						self._sequence.camera_cuts.push_back({.time = add_time, .slot_index = slot_idx});
						self.clear_selection();
						self._selected_cuts.push_back(static_cast<u32>(self._sequence.camera_cuts.size() - 1));
						self.sort_and_remap_selection();

						self.commit_sequence_edit(previous, "Add Camera Cut");
						self.rebuild_rows();
						self.apply_preview_state();
						self.refresh_inspector();
					}
				}
			}

			return;
		}

		if (kind == context_menu_kind_e::event)
		{
			if (command == SEQUENCER_EVENT_ADD_CMD)
			{
				const sequence_def_t previous							= self._sequence;
				sequence_event_t	 ev									= {};
				char				 name[SEQUENCE_EVENT_NAME_CAPACITY] = {};
				std::snprintf(name, sizeof(name), "Event_%zu", self._sequence.events.size() + 1);
				SFG_MEMCPY(ev.name, name, std::strlen(name) + 1);
				ev.event_id = hashing_t::to_sid(static_cast<const char*>(ev.name));
				ev.time		= self.snap_time(self._menu_click_time);

				self._sequence.events.push_back(ev);
				self.clear_selection();
				self._selected_events.push_back(static_cast<u32>(self._sequence.events.size() - 1));
				self.sort_and_remap_selection();

				self.commit_sequence_edit(previous, "Add Sequence Event");
				self.refresh_inspector();
				return;
			}

			if (command == SEQUENCER_EVENT_DELETE_CMD)
			{
				if (self.get_total_selection_count() == 0 && self._menu_event_index < self._sequence.events.size())
					self._selected_events.push_back(self._menu_event_index);

				self.delete_selected_keys();
				return;
			}
		}
	}

	bool editor_widget_sequencer_t::is_over_duration_notch(f32 local_x) const
	{
		if (_active_sequence_guid == NULL_SID)
			return false;

		const f32 end_local_x = time_to_local_x(_sequence.duration);
		return local_x >= (end_local_x - SEQUENCER_DURATION_NOTCH_HIT_LEFT) && local_x <= (end_local_x + SEQUENCER_DURATION_NOTCH_HIT_RIGHT);
	}

	void editor_widget_sequencer_t::on_ruler_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self		= *static_cast<editor_widget_sequencer_t*>(user_data);
		const ui::layout_tree_t&   tree		= self._ui->get_tree();
		const ui::layout_out_t&	   out		= tree.out(id);
		const f32				   scale	= ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				   scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				   local_x	= (pos.x - out.pos.x) / scale - scroll_x;
		const bool				   hovering = self.is_over_duration_notch(local_x);
		const scale_handle_e	   s_handle = hovering ? scale_handle_e::none : self.hit_test_selection_scale_handle(local_x);

		self._hovering_duration_notch = hovering;
		self._hover_scale_handle	  = s_handle;

		if (hovering || self._dragging_duration || s_handle != scale_handle_e::none || self._drag_scale_handle != scale_handle_e::none)
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
		else
			process_t::set_cursor_state(window_cursor_state_e::arrow);
	}

	void editor_widget_sequencer_t::on_ruler_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		self._hovering_duration_notch	= false;
		self._hover_scale_handle		= scale_handle_e::none;

		if (!self._dragging_duration && self._drag_scale_handle == scale_handle_e::none)
			process_t::set_cursor_state(window_cursor_state_e::arrow);
	}

	void editor_widget_sequencer_t::on_ruler_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (btn == ui::mouse_button_e::middle)
		{
			self.begin_timeline_pan(pos);
			return;
		}

		if (btn != ui::mouse_button_e::left)
			return;

		const ui::layout_tree_t& tree	  = self._ui->get_tree();
		const ui::layout_out_t&	 out	  = tree.out(id);
		const f32				 scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				 scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				 local_x  = (pos.x - out.pos.x) / scale - scroll_x;

		if (self.is_over_duration_notch(local_x))
		{
			self._dragging_duration		  = true;
			self._drag_snapped_to_element = false;
			self._drag_indicator_time	  = self._sequence.duration;
			self._drag_before_sequence	  = self._sequence;
			self.set_playing(false);
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
			router.set_focus(self._right_body, false);
			return;
		}

		const scale_handle_e hit_scale = self.hit_test_selection_scale_handle(local_x);

		if (hit_scale != scale_handle_e::none)
		{
			f32 min_t = 0.0f;
			f32 max_t = 0.0f;

			if (self.get_selection_time_bounds(min_t, max_t) && (max_t - min_t) > 0.005f)
			{
				const f32 handle_t = hit_scale == scale_handle_e::right ? max_t : min_t;
				self.begin_selection_drag(local_x, handle_t);
				self._dragging_keys		   = false;
				self._drag_scale_handle	   = hit_scale;
				self._scale_anchor_time	   = hit_scale == scale_handle_e::right ? min_t : max_t;
				self._scale_initial_span   = max_t - min_t;
				self._scale_current_factor = 1.0f;
				self.set_playing(false);
				process_t::set_cursor_state(window_cursor_state_e::resize_hr);
				router.set_focus(self._right_body, false);
				return;
			}
		}

		self._scrubbing = true;
		self.set_playing(false);

		bool	  snapped_elem		  = false;
		const f32 next_cursor		  = self.snap_drag_time(self.local_x_to_time(local_x), true, false, false, true, UINT32_MAX, UINT32_MAX, snapped_elem);
		self._drag_indicator_time	  = next_cursor;
		self._drag_snapped_to_element = snapped_elem;
		self.set_cursor_time(next_cursor);
		router.set_focus(self._right_body, false);
	}

	void editor_widget_sequencer_t::on_ruler_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._panning)
		{
			self.update_timeline_pan(pos);
			return;
		}

		if (!self._scrubbing && !self._dragging_duration && self._drag_scale_handle == scale_handle_e::none)
			return;

		const ui::layout_tree_t& tree	  = self._ui->get_tree();
		const ui::layout_out_t&	 out	  = tree.out(id);
		const f32				 scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				 scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				 local_x  = (pos.x - out.pos.x) / scale - scroll_x;

		if (self._drag_scale_handle != scale_handle_e::none)
		{
			bool	   snapped_elem = false;
			const f32  curr_t		= self.snap_drag_time(self.local_x_to_time(local_x), true, true, true, true, UINT32_MAX, UINT32_MAX, snapped_elem);
			const f32  new_span		= self._drag_scale_handle == scale_handle_e::right ? (curr_t - self._scale_anchor_time) : (self._scale_anchor_time - curr_t);
			const f32  factor		= math::clamp(new_span / math::max(self._scale_initial_span, 0.005f), 0.05f, 20.0f);
			const f32  anchor		= self._scale_anchor_time;
			const bool ctrl			= process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
			const f32  max_dur		= math::max(self._sequence.duration, 0.0f);

			self._scale_current_factor	  = factor;
			self._drag_indicator_time	  = curr_t;
			self._drag_snapped_to_element = snapped_elem;

			for (size_t i = 0; i < self._selected_keys.size() && i < self._drag_initial_times.size(); ++i)
			{
				const selected_key_t& sel = self._selected_keys[i];

				if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
				{
					const f32 scaled_t = math::clamp(anchor + (self._drag_initial_times[i] - anchor) * factor, 0.0f, max_dur);
					const f32 next_t   = ctrl ? scaled_t : self.snap_time(scaled_t);

					if (math::abs(next_t - self._sequence.tracks[sel.track_index].keys[sel.key_index].time) > 0.0001f)
					{
						self._sequence.tracks[sel.track_index].keys[sel.key_index].time = next_t;
						self._drag_moved												= true;
					}
				}
			}

			for (size_t i = 0; i < self._selected_cuts.size() && i < self._drag_initial_cut_times.size(); ++i)
			{
				const u32 idx = self._selected_cuts[i];

				if (idx < self._sequence.camera_cuts.size())
				{
					const f32 scaled_t = math::clamp(anchor + (self._drag_initial_cut_times[i] - anchor) * factor, 0.0f, max_dur);
					const f32 next_t   = ctrl ? scaled_t : self.snap_time(scaled_t);

					if (math::abs(next_t - self._sequence.camera_cuts[idx].time) > 0.0001f)
					{
						self._sequence.camera_cuts[idx].time = next_t;
						self._drag_moved					 = true;
					}
				}
			}

			for (size_t i = 0; i < self._selected_events.size() && i < self._drag_initial_event_times.size(); ++i)
			{
				const u32 idx = self._selected_events[i];

				if (idx < self._sequence.events.size())
				{
					const f32 scaled_t = math::clamp(anchor + (self._drag_initial_event_times[i] - anchor) * factor, 0.0f, max_dur);
					const f32 next_t   = ctrl ? scaled_t : self.snap_time(scaled_t);

					if (math::abs(next_t - self._sequence.events[idx].time) > 0.0001f)
					{
						self._sequence.events[idx].time = next_t;
						self._drag_moved				= true;
					}
				}
			}

			if (self._drag_moved)
				self.apply_preview_state();

			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
			return;
		}

		if (self._dragging_duration)
		{
			bool	  snapped_elem = false;
			const f32 new_duration = math::clamp(self.snap_drag_time(self.local_x_to_time(local_x), false, false, true, false, UINT32_MAX, UINT32_MAX, snapped_elem), SEQUENCER_MIN_DURATION, SEQUENCER_MAX_DURATION);

			self._sequence.duration		  = new_duration;
			self._cursor_time			  = math::clamp(self._cursor_time, 0.0f, self._sequence.duration);
			self._drag_indicator_time	  = new_duration;
			self._drag_snapped_to_element = snapped_elem;
			self.update_timeline_content_width();
			self.update_timecode_label();
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
			return;
		}

		bool	  snapped_elem		  = false;
		const f32 next_cursor		  = self.snap_drag_time(self.local_x_to_time(local_x), true, false, false, true, UINT32_MAX, UINT32_MAX, snapped_elem);
		self._drag_indicator_time	  = next_cursor;
		self._drag_snapped_to_element = snapped_elem;
		self.set_cursor_time(next_cursor);
	}

	void editor_widget_sequencer_t::on_ruler_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._panning)
		{
			self.end_timeline_pan();
			return;
		}

		self._scrubbing				  = false;
		self._drag_snapped_to_element = false;

		if (self._drag_scale_handle != scale_handle_e::none)
		{
			self._drag_scale_handle	   = scale_handle_e::none;
			self._scale_current_factor = 1.0f;

			const ui::layout_tree_t& tree	  = self._ui->get_tree();
			const ui::layout_out_t&	 out	  = tree.out(id);
			const f32				 scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
			const f32				 scroll_x = tree.in_const(self._right_body).scroll_offset.x;
			const f32				 local_x  = (pos.x - out.pos.x) / scale - scroll_x;

			self._hover_scale_handle = self.hit_test_selection_scale_handle(local_x);
			process_t::set_cursor_state(self._hover_scale_handle != scale_handle_e::none ? window_cursor_state_e::resize_hr : window_cursor_state_e::arrow);

			if (self._drag_moved)
			{
				self.sort_and_remap_selection();
				self.commit_sequence_edit(self._drag_before_sequence, "Time-Scale Selection");
				self.apply_preview_state();
			}

			self._drag_moved = false;
			self.refresh_inspector();
			return;
		}

		if (!self._dragging_duration)
			return;

		self._dragging_duration = false;

		const ui::layout_tree_t& tree	  = self._ui->get_tree();
		const ui::layout_out_t&	 out	  = tree.out(id);
		const f32				 scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				 scroll_x = tree.in_const(self._right_body).scroll_offset.x;
		const f32				 local_x  = (pos.x - out.pos.x) / scale - scroll_x;

		self._hovering_duration_notch = self.is_over_duration_notch(local_x);
		process_t::set_cursor_state(self._hovering_duration_notch ? window_cursor_state_e::resize_hr : window_cursor_state_e::arrow);

		self.commit_sequence_edit(self._drag_before_sequence, "Resize Sequence Duration");
		self.update_timeline_content_width();
		self.update_timecode_label();
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_right_body_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);
		router.set_focus(self._right_body, false);

		if (btn == ui::mouse_button_e::middle)
		{
			self.begin_timeline_pan(pos);
			return;
		}

		if (btn != ui::mouse_button_e::left)
			return;

		const bool shift		   = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);
		self._marquee_selecting	   = true;
		self._marquee_additive	   = shift;
		self._marquee_start_screen = pos;
		self._marquee_curr_screen  = pos;

		if (shift)
		{
			self._marquee_base_selection = self._selected_keys;
			self._marquee_base_cuts		 = self._selected_cuts;
			self._marquee_base_events	 = self._selected_events;
		}
		else
		{
			self._marquee_base_selection.resize(0);
			self._marquee_base_cuts.resize(0);
			self._marquee_base_events.resize(0);
			self.clear_selection();
		}

		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_right_body_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._panning)
		{
			self.update_timeline_pan(pos);
			return;
		}

		if (!self._marquee_selecting)
			return;

		self._marquee_curr_screen = pos;
		self._selected_keys		  = self._marquee_base_selection;
		self._selected_cuts		  = self._marquee_base_cuts;
		self._selected_events	  = self._marquee_base_events;

		const ui::layout_tree_t& tree  = self._ui->get_tree();
		const f32				 scale = ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				 min_x = math::min(self._marquee_start_screen.x, self._marquee_curr_screen.x);
		const f32				 max_x = math::max(self._marquee_start_screen.x, self._marquee_curr_screen.x);
		const f32				 min_y = math::min(self._marquee_start_screen.y, self._marquee_curr_screen.y);
		const f32				 max_y = math::max(self._marquee_start_screen.y, self._marquee_curr_screen.y);

		for (const row_t& r : self._rows)
		{
			if (r.right_root == NULL_WIDGET)
				continue;

			const ui::layout_out_t& row_out = tree.out(r.right_root);

			if (row_out.pos.y + row_out.size.y < min_y || row_out.pos.y > max_y)
				continue;

			if (r.kind == row_kind_e::camera_cuts)
			{
				for (u32 c = 0; c < static_cast<u32>(self._sequence.camera_cuts.size()); ++c)
				{
					const f32 cx = row_out.pos.x + self.time_to_local_x(self._sequence.camera_cuts[c].time) * scale;

					if (cx < min_x || cx > max_x)
						continue;

					if (std::find(self._selected_cuts.begin(), self._selected_cuts.end(), c) == self._selected_cuts.end())
						self._selected_cuts.push_back(c);
				}

				continue;
			}

			if (r.kind == row_kind_e::events)
			{
				for (u32 e = 0; e < static_cast<u32>(self._sequence.events.size()); ++e)
				{
					const f32 ex = row_out.pos.x + self.time_to_local_x(self._sequence.events[e].time) * scale;

					if (ex < min_x || ex > max_x)
						continue;

					if (std::find(self._selected_events.begin(), self._selected_events.end(), e) == self._selected_events.end())
						self._selected_events.push_back(e);
				}

				continue;
			}

			if (r.kind != row_kind_e::track || r.track_index >= self._sequence.tracks.size())
				continue;

			const sequence_track_def_t&		track	= self._sequence.tracks[r.track_index];
			const vector_t<sequence_key_t>& keys	= track.keys;
			const bool						is_clip = track.kind == sequence_track_kind_e::animation_clip || track.kind == sequence_track_kind_e::audio_trigger;

			for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
			{
				const f32 kx0 = row_out.pos.x + self.time_to_local_x(keys[k].time) * scale;
				f32		  kx1 = kx0;

				if (is_clip)
				{
					const f32 dur = track.kind == sequence_track_kind_e::animation_clip ? self.resolve_anim_clip_duration(keys[k]) : self.resolve_audio_clip_duration(track, keys[k]);
					kx1			  = row_out.pos.x + self.time_to_local_x(keys[k].time + dur) * scale;
				}

				if (kx1 < min_x || kx0 > max_x)
					continue;

				const selected_key_t sel{.track_index = r.track_index, .key_index = k};

				if (std::find(self._selected_keys.begin(), self._selected_keys.end(), sel) == self._selected_keys.end())
					self._selected_keys.push_back(sel);
			}
		}
	}

	void editor_widget_sequencer_t::on_right_body_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		editor_widget_sequencer_t& self = *static_cast<editor_widget_sequencer_t*>(user_data);

		if (self._panning)
			self.end_timeline_pan();

		self._marquee_selecting = false;
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_lane_hover_move(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		row_t&					   row	   = *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self	   = *row.owner;
		const ui::layout_out_t&	   out	   = self._ui->get_tree().out(id);
		const f32				   scale   = ui::get_valid_scale(self._ui->get_ui_scale());
		const vec2f_t			   local_p = {(pos.x - out.pos.x) / scale, (pos.y - out.pos.y) / scale};
		u32						   edge_k  = UINT32_MAX;
		const bool				   on_edge = row.kind == row_kind_e::track && self.hit_test_clip_right_edge(row.track_index, local_p, edge_k);

		self._hovering_clip_edge = on_edge;

		if (on_edge || self._dragging_clip_edge)
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
		else if (!self._dragging_duration && !self._hovering_duration_notch)
			process_t::set_cursor_state(window_cursor_state_e::arrow);
	}

	void editor_widget_sequencer_t::on_lane_hover_exit(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;
		self._hovering_clip_edge		= false;

		if (!self._dragging_clip_edge && !self._dragging_duration && !self._hovering_duration_notch)
			process_t::set_cursor_state(window_cursor_state_e::arrow);
	}

	void editor_widget_sequencer_t::on_lane_press(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		row_t&					   row	   = *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self	   = *row.owner;
		const ui::layout_out_t&	   out	   = self._ui->get_tree().out(id);
		const f32				   scale   = ui::get_valid_scale(self._ui->get_ui_scale());
		const vec2f_t			   local_p = {(pos.x - out.pos.x) / scale, (pos.y - out.pos.y) / scale};

		router.set_focus(self._right_body, false);

		if (btn == ui::mouse_button_e::middle)
		{
			self.begin_timeline_pan(pos);
			return;
		}

		if (row.kind == row_kind_e::camera_cuts)
		{
			const u32 cut_idx = self.hit_test_camera_cut(local_p);

			if (btn == ui::mouse_button_e::right)
			{
				self.open_camera_cut_context_menu(cut_idx, self.snap_time(self.local_x_to_time(local_p.x)), pos);
				return;
			}

			if (btn == ui::mouse_button_e::left)
			{
				if (cut_idx >= self._sequence.camera_cuts.size())
				{
					on_right_body_press(router, self._right_body, pos, btn, &self);
					return;
				}

				const bool shift = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);
				const auto it	 = std::find(self._selected_cuts.begin(), self._selected_cuts.end(), cut_idx);

				if (shift)
				{
					if (it != self._selected_cuts.end())
						self._selected_cuts.erase(it);
					else
						self._selected_cuts.push_back(cut_idx);
				}
				else if (it == self._selected_cuts.end())
				{
					self.clear_selection();
					self._selected_cuts.push_back(cut_idx);
				}

				self.begin_selection_drag(local_p.x, self._sequence.camera_cuts[cut_idx].time);
				self.refresh_inspector();
			}

			return;
		}

		if (row.kind == row_kind_e::events)
		{
			const u32 ev_idx = self.hit_test_event(local_p);

			if (btn == ui::mouse_button_e::right)
			{
				self.open_event_context_menu(ev_idx, self.snap_time(self.local_x_to_time(local_p.x)), pos);
				return;
			}

			if (btn == ui::mouse_button_e::left)
			{
				if (ev_idx >= self._sequence.events.size())
				{
					on_right_body_press(router, self._right_body, pos, btn, &self);
					return;
				}

				const bool shift = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);
				const auto it	 = std::find(self._selected_events.begin(), self._selected_events.end(), ev_idx);

				if (shift)
				{
					if (it != self._selected_events.end())
						self._selected_events.erase(it);
					else
						self._selected_events.push_back(ev_idx);
				}
				else if (it == self._selected_events.end())
				{
					self.clear_selection();
					self._selected_events.push_back(ev_idx);
				}

				self.begin_selection_drag(local_p.x, self._sequence.events[ev_idx].time);
				self.refresh_inspector();
			}

			return;
		}

		if (row.kind != row_kind_e::track || row.track_index >= self._sequence.tracks.size())
		{
			if (btn == ui::mouse_button_e::left)
				on_right_body_press(router, self._right_body, pos, btn, &self);

			return;
		}

		u32		   hit_key = UINT32_MAX;
		const bool hit	   = self.hit_test_track_key(row.track_index, local_p, hit_key);

		if (btn == ui::mouse_button_e::right)
		{
			if (hit && !self.is_key_selected(row.track_index, hit_key))
			{
				self.clear_selection();
				self._selected_keys.push_back({.track_index = row.track_index, .key_index = hit_key});
				self.refresh_inspector();
			}

			self._menu_click_time = self.snap_time(self.local_x_to_time(local_p.x));
			self.open_keyframe_context_menu(row.track_index, hit ? hit_key : UINT32_MAX, pos);
			return;
		}

		if (btn != ui::mouse_button_e::left)
			return;

		// right-edge trim/loop resize drag on animation and audio clips
		u32 edge_key = UINT32_MAX;

		if (self.hit_test_clip_right_edge(row.track_index, local_p, edge_key))
		{
			const sequence_track_def_t& track = self._sequence.tracks[row.track_index];
			self.clear_selection();
			self._selected_keys.push_back({.track_index = row.track_index, .key_index = edge_key});
			self._dragging_clip_edge	  = true;
			self._drag_edge_snapped_cycle = false;
			self._drag_snapped_to_element = false;
			self._drag_edge_track		  = row.track_index;
			self._drag_edge_key			  = edge_key;
			self._drag_start_x			  = local_p.x;
			self._drag_edge_initial_dur	  = track.kind == sequence_track_kind_e::animation_clip ? self.resolve_anim_clip_duration(track.keys[edge_key]) : self.resolve_audio_clip_duration(track, track.keys[edge_key]);
			self._drag_indicator_time	  = track.keys[edge_key].time + self._drag_edge_initial_dur;
			self._drag_before_sequence	  = self._sequence;
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
			self.refresh_inspector();
			return;
		}

		const bool shift = process_t::is_key_down(input_code_e::key_lshift) || process_t::is_key_down(input_code_e::key_rshift);

		if (!hit)
		{
			on_right_body_press(router, self._right_body, pos, btn, &self);
			return;
		}

		const selected_key_t sel{.track_index = row.track_index, .key_index = hit_key};
		const auto			 it = std::find(self._selected_keys.begin(), self._selected_keys.end(), sel);

		if (shift)
		{
			if (it != self._selected_keys.end())
				self._selected_keys.erase(it);
			else
				self._selected_keys.push_back(sel);
		}
		else if (it == self._selected_keys.end())
		{
			self.clear_selection();
			self._selected_keys.push_back(sel);
		}

		self.begin_selection_drag(local_p.x, self._sequence.tracks[row.track_index].keys[hit_key].time);
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::on_lane_double_click(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		row_t&					   row		  = *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self		  = *row.owner;
		const ui::layout_out_t&	   out		  = self._ui->get_tree().out(id);
		const f32				   scale	  = ui::get_valid_scale(self._ui->get_ui_scale());
		const vec2f_t			   local_p	  = {(pos.x - out.pos.x) / scale, (pos.y - out.pos.y) / scale};
		const f32				   click_time = self.snap_time(self.local_x_to_time(local_p.x));

		if (row.kind != row_kind_e::track || row.track_index >= self._sequence.tracks.size())
			return;

		const sequence_track_def_t& track  = self._sequence.tracks[row.track_index];
		const entity_id_t			target = self.resolve_slot_entity(track.slot_index);

		if (target == NULL_ENTITY_ID)
			return;

		const sequence_def_t previous = self._sequence;
		sequence_key_t		 key	  = {};
		key.time					  = click_time;
		key.ease					  = (track.value_type == sequence_value_type_e::boolean || track.value_type == sequence_value_type_e::resource_handle) ? sequence_ease_e::step : sequence_ease_e::linear;

		if (!self.read_live_key_for_track(track, target, key))
			return;

		self.upsert_key_on_track(row.track_index, key);
		self.commit_sequence_edit(previous, "Insert Keyframe");
		self.apply_preview_state();
	}

	void editor_widget_sequencer_t::on_lane_drag(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, const vec2f_t& delta, void* user_data)
	{
		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (self._panning)
		{
			self.update_timeline_pan(pos);
			return;
		}

		if (self._marquee_selecting)
		{
			on_right_body_drag(router, self._right_body, pos, delta, &self);
			return;
		}

		const ui::layout_out_t& out		= self._ui->get_tree().out(id);
		const f32				scale	= ui::get_valid_scale(self._ui->get_ui_scale());
		const f32				local_x = (pos.x - out.pos.x) / scale;
		const f32				dt		= (local_x - self._drag_start_x) / self._pixels_per_second;

		if (self._dragging_clip_edge && self._drag_edge_track < self._sequence.tracks.size() && self._drag_edge_key < self._sequence.tracks[self._drag_edge_track].keys.size())
		{
			sequence_track_def_t& track		   = self._sequence.tracks[self._drag_edge_track];
			sequence_key_t&		  key		   = track.keys[self._drag_edge_key];
			const f32			  raw_dur	   = math::clamp(self._drag_edge_initial_dur + dt, 0.05f, 3600.0f);
			bool				  snapped_elem = false;
			const f32			  snapped_end  = self.snap_drag_time(key.time + raw_dur, false, false, true, true, self._drag_edge_track, self._drag_edge_key, snapped_elem);
			f32					  new_dur	   = math::clamp(snapped_end - key.time, 0.05f, 3600.0f);

			self._drag_edge_snapped_cycle = false;
			self._drag_snapped_to_element = snapped_elem;

			if (!snapped_elem)
			{
				const f32 snap_sec = 8.0f / math::max(self._pixels_per_second, 1.0f);

				if (track.kind == sequence_track_kind_e::animation_clip)
				{
					f32 first_cycle = 0.0f;
					f32 loop_period = 0.0f;

					if (self.get_anim_clip_cycle_durations(key, first_cycle, loop_period))
					{
						const bool looped	 = (key.flags & SEQUENCE_ANIM_CLIP_FLAG_LOOP) != 0;
						f32		   cycle_dur = first_cycle;

						if (looped && raw_dur > first_cycle)
						{
							const f32 repeat_k = math::max(math::round((raw_dur - first_cycle) / loop_period), 0.0f);
							cycle_dur		   = first_cycle + repeat_k * loop_period;
						}

						if (math::abs(raw_dur - cycle_dur) <= snap_sec)
						{
							new_dur						  = math::clamp(cycle_dur, 0.05f, 3600.0f);
							self._drag_edge_snapped_cycle = true;
						}
					}
				}
				else if (track.kind == sequence_track_kind_e::audio_trigger)
				{
					f32 nat_dur = 0.0f;

					if (self.get_audio_clip_natural_duration(track, key, nat_dur))
					{
						const f32 cycle_k	= math::max(math::round(raw_dur / nat_dur), 1.0f);
						const f32 cycle_dur = cycle_k * nat_dur;

						if (math::abs(raw_dur - cycle_dur) <= snap_sec)
						{
							new_dur						  = math::clamp(cycle_dur, 0.05f, 3600.0f);
							self._drag_edge_snapped_cycle = true;
						}
					}
				}
			}

			key.float_value.x		  = new_dur;
			self._drag_indicator_time = key.time + new_dur;
			process_t::set_cursor_state(window_cursor_state_e::resize_hr);
			self.apply_preview_state();
			self.refresh_inspector();
			return;
		}

		if (!self._dragging_keys)
			return;

		const bool ctrl			  = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);
		const f32  max_dur		  = math::max(self._sequence.duration, 0.0f);
		bool	   snapped_elem	  = false;
		const f32  snapped_anchor = self.snap_drag_time(math::max(self._drag_anchor_initial_time + dt, 0.0f), true, true, true, true, UINT32_MAX, UINT32_MAX, snapped_elem);
		const f32  effective_dt	  = snapped_anchor - self._drag_anchor_initial_time;

		self._drag_indicator_time	  = snapped_anchor;
		self._drag_snapped_to_element = snapped_elem;

		for (size_t i = 0; i < self._selected_keys.size() && i < self._drag_initial_times.size(); ++i)
		{
			const selected_key_t& sel = self._selected_keys[i];

			if (sel.track_index < self._sequence.tracks.size() && sel.key_index < self._sequence.tracks[sel.track_index].keys.size())
			{
				const f32 next_t = ctrl ? math::clamp(self._drag_initial_times[i] + effective_dt, 0.0f, max_dur) : self.snap_time(math::max(self._drag_initial_times[i] + dt, 0.0f));

				if (math::abs(next_t - self._sequence.tracks[sel.track_index].keys[sel.key_index].time) > 0.0001f)
				{
					self._sequence.tracks[sel.track_index].keys[sel.key_index].time = next_t;
					self._drag_moved												= true;
				}
			}
		}

		for (size_t i = 0; i < self._selected_cuts.size() && i < self._drag_initial_cut_times.size(); ++i)
		{
			const u32 idx = self._selected_cuts[i];

			if (idx < self._sequence.camera_cuts.size())
			{
				const f32 next_t = ctrl ? math::clamp(self._drag_initial_cut_times[i] + effective_dt, 0.0f, max_dur) : self.snap_time(math::max(self._drag_initial_cut_times[i] + dt, 0.0f));

				if (math::abs(next_t - self._sequence.camera_cuts[idx].time) > 0.0001f)
				{
					self._sequence.camera_cuts[idx].time = next_t;
					self._drag_moved					 = true;
				}
			}
		}

		for (size_t i = 0; i < self._selected_events.size() && i < self._drag_initial_event_times.size(); ++i)
		{
			const u32 idx = self._selected_events[i];

			if (idx < self._sequence.events.size())
			{
				const f32 next_t = ctrl ? math::clamp(self._drag_initial_event_times[i] + effective_dt, 0.0f, max_dur) : self.snap_time(math::max(self._drag_initial_event_times[i] + dt, 0.0f));

				if (math::abs(next_t - self._sequence.events[idx].time) > 0.0001f)
				{
					self._sequence.events[idx].time = next_t;
					self._drag_moved				= true;
				}
			}
		}

		if (self._drag_moved)
		{
			self.apply_preview_state();

			if (self.get_total_selection_count() == 1)
				self.refresh_inspector();
		}
	}

	void editor_widget_sequencer_t::on_lane_release(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		row_t&					   row	= *static_cast<row_t*>(user_data);
		editor_widget_sequencer_t& self = *row.owner;

		if (self._panning)
		{
			self.end_timeline_pan();
			return;
		}

		if (self._marquee_selecting)
		{
			self._marquee_selecting = false;
			self.refresh_inspector();
			return;
		}

		if (self._dragging_clip_edge)
		{
			const bool is_audio			  = self._drag_edge_track < self._sequence.tracks.size() && self._sequence.tracks[self._drag_edge_track].kind == sequence_track_kind_e::audio_trigger;
			self._dragging_clip_edge	  = false;
			self._drag_edge_snapped_cycle = false;
			self._drag_snapped_to_element = false;
			self._drag_edge_track		  = UINT32_MAX;
			self._drag_edge_key			  = UINT32_MAX;
			process_t::set_cursor_state(window_cursor_state_e::arrow);
			self.commit_sequence_edit(self._drag_before_sequence, is_audio ? "Resize Audio Clip" : "Resize Animation Clip");
			self.apply_preview_state();
			self.refresh_inspector();
			return;
		}

		if (!self._dragging_keys)
			return;

		self._dragging_keys			  = false;
		self._drag_snapped_to_element = false;

		if (self._drag_moved)
		{
			self.sort_and_remap_selection();

			const char* cmd_name = "Move Selection";

			if (self._selected_keys.empty() && self._selected_events.empty())
				cmd_name = self._selected_cuts.size() == 1 ? "Move Camera Cut" : "Move Camera Cuts";
			else if (self._selected_keys.empty() && self._selected_cuts.empty())
				cmd_name = self._selected_events.size() == 1 ? "Move Sequence Event" : "Move Sequence Events";
			else if (self._selected_cuts.empty() && self._selected_events.empty())
				cmd_name = "Move Keyframes";

			self.commit_sequence_edit(self._drag_before_sequence, cmd_name);
			self.apply_preview_state();
		}

		self._drag_moved = false;
		self.refresh_inspector();
	}

	void editor_widget_sequencer_t::handle_timeline_wheel(f32 delta)
	{
		const bool ctrl = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		if (ctrl)
		{
			ui::layout_tree_t&		tree		= _ui->get_tree();
			const ui::layout_out_t& ruler_out	= tree.out(_ruler);
			const ui::layout_out_t& body_out	= tree.out(_right_body);
			const f32				scale		= ui::get_valid_scale(_ui->get_ui_scale());
			const f32				scroll_x	= tree.in_const(_right_body).scroll_offset.x;
			const f32				mouse_x		= _ui->get_input().get_mouse_position().x;
			const f32				mouse_rel_x = (mouse_x - ruler_out.pos.x) / scale;
			const f32				anchor_time = local_x_to_time(mouse_rel_x - scroll_x);

			const f32 factor   = delta > 0.0f ? 1.15f : 0.87f;
			_pixels_per_second = math::clamp(_pixels_per_second * factor, 24.0f, 600.0f);
			update_timeline_content_width();

			const f32 content_w					 = tree.in_const(_right_content).size_value.x;
			const f32 max_scroll_x				 = math::max(content_w - body_out.size.x / scale, 0.0f);
			const f32 desired_x					 = mouse_rel_x - time_to_local_x(anchor_time);
			tree.in(_right_body).scroll_offset.x = math::clamp(desired_x, -max_scroll_x, 0.0f);
			return;
		}

		_right_scrollbar.scroll_y(delta);
	}

	void editor_widget_sequencer_t::on_left_pane_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->_right_scrollbar.scroll_y(delta);
	}

	void editor_widget_sequencer_t::on_left_row_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<row_t*>(user_data)->owner->_right_scrollbar.scroll_y(delta);
	}

	void editor_widget_sequencer_t::on_timeline_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->handle_timeline_wheel(delta);
	}

	void editor_widget_sequencer_t::on_row_wheel(ui::input_router_t& router, ui::widget_id_t id, f32 delta, void* user_data)
	{
		static_cast<row_t*>(user_data)->owner->handle_timeline_wheel(delta);
	}

	void editor_widget_sequencer_t::handle_timeline_key(const ui::key_event_t& ev)
	{
		if (ev.action != ui::key_action_e::press)
			return;

		const bool ctrl = process_t::is_key_down(input_code_e::key_lctrl) || process_t::is_key_down(input_code_e::key_rctrl);

		if (ev.key == static_cast<u16>(input_code_e::key_space))
		{
			set_playing(!_is_playing);
			return;
		}

		if (ev.key == static_cast<u16>(input_code_e::key_delete) || ev.key == static_cast<u16>(input_code_e::key_backspace) || (!ctrl && ev.key == static_cast<u16>(input_code_e::key_x)))
		{
			delete_selected_keys();
			return;
		}

		if (ctrl && ev.key == static_cast<u16>(input_code_e::key_c))
		{
			copy_selected_keys();
			return;
		}

		if (ctrl && ev.key == static_cast<u16>(input_code_e::key_v))
		{
			paste_copied_keys();
			return;
		}

		if (ctrl && ev.key == static_cast<u16>(input_code_e::key_d))
		{
			duplicate_selected_keys();
			return;
		}

		if (ctrl && ev.key == static_cast<u16>(input_code_e::key_a))
		{
			select_all_visible();
			return;
		}

		if (!ctrl && ev.key == static_cast<u16>(input_code_e::key_f))
			frame_all_timeline();
	}

	void editor_widget_sequencer_t::on_timeline_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		static_cast<editor_widget_sequencer_t*>(user_data)->handle_timeline_key(ev);
	}

	void editor_widget_sequencer_t::on_row_key(ui::input_router_t& router, ui::widget_id_t id, const ui::key_event_t& ev, void* user_data)
	{
		static_cast<row_t*>(user_data)->owner->handle_timeline_key(ev);
	}

	void editor_widget_sequencer_t::draw_ruler(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_sequencer_t& self		= *static_cast<const editor_widget_sequencer_t*>(user_data);
		const ui::layout_tree_t&		 tree		= self._ui->get_tree();
		const ui::layout_out_t&			 out		= tree.out(id);
		const f32						 scroll_x	= tree.in_const(self._right_body).scroll_offset.x;
		const editor_theme_t&			 theme		= editor_theme_t::get();
		const f32						 scale		= ui::get_valid_scale(self._ui->get_ui_scale());
		const u32						 draw_order = tree.draw_order(id);
		ui::ui_render_state_t			 state		= {};
		state.pipeline								= paint.get_pipelines().default_pipeline;

		canvas.push_clip(out.clip, ui::clip_mode_e::scissor_rect);
		canvas.add_rect(out.pos, out.pos + out.size, {.fill_color_a = theme.color_frame_light, .fill_color_b = theme.color_frame_light}, state, draw_order);

		const f32			  step_sec		= choose_ruler_step_seconds(self._pixels_per_second);
		const f32			  sub_step		= step_sec * 0.25f;
		const f32			  visible_end_t = self.local_x_to_time(out.size.x / scale - scroll_x);
		const f32			  max_t			= math::max(math::max(self._sequence.duration, visible_end_t), 1.0f) + step_sec;
		const font_runtime_t* mono_font		= resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default_mono);
		const font_runtime_t* ui_font		= resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default);
		const font_runtime_t* font			= mono_font != nullptr && mono_font->face != nullptr ? mono_font : ui_font;

		for (f32 t = 0.0f; t <= max_t; t += sub_step)
		{
			const f32 x = out.pos.x + (SEQUENCER_TIMELINE_PAD + t * self._pixels_per_second + scroll_x) * scale;

			if (x < out.pos.x - 32.0f || x > out.pos.x + out.size.x + 32.0f)
				continue;

			const f32  rem	  = math::fmodf(t + 0.0005f, step_sec);
			const bool major  = rem < 0.002f;
			const f32  tick_h = (major ? 10.0f : 5.0f) * scale;
			canvas.add_line({x, out.pos.y + out.size.y - tick_h}, {x, out.pos.y + out.size.y}, {.color = major ? theme.color_text2 : theme.color_outline_light, .thickness = scale}, state, draw_order);

			if (major && font != nullptr && font->face != nullptr)
			{
				char label[16] = {};
				std::snprintf(label, sizeof(label), "%.1fs", t);

				ui::ui_render_state_t text_state = {};
				text_state.pipeline				 = paint.get_pipelines().text_pipeline;

				const ui::vg_text_paint_t text_paint{
					.font		 = font,
					.color		 = theme.color_text1,
					.size_px	 = theme.text_small_px_size * scale,
					.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
					.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
				};

				canvas.add_text(label, static_cast<u32>(std::strlen(label)), {x + 3.0f * scale, out.pos.y + 3.0f * scale}, text_paint, text_state, draw_order + 1);
			}
		}

		// playhead cap on ruler
		const f32 cursor_x = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._cursor_time * self._pixels_per_second + scroll_x) * scale;
		const f32 cap_w	   = 38.0f * scale;
		const f32 cap_h	   = 16.0f * scale;
		const f32 cap_top  = out.pos.y + 3.0f * scale;

		canvas.add_rect({cursor_x - cap_w * 0.5f, cap_top},
						{cursor_x + cap_w * 0.5f, cap_top + cap_h},
						{
							.fill_color_a	   = theme.color_playhead_fill,
							.fill_color_b	   = theme.color_playhead_fill,
							.outline_color	   = theme.color_accent_green,
							.rounding		   = theme.item_rounding * scale,
							.outline_thickness = scale,
							.rounding_segs	   = 4,
						},
						state,
						draw_order + 1);

		if (font != nullptr && font->face != nullptr)
		{
			char cur_txt[16] = {};
			std::snprintf(cur_txt, sizeof(cur_txt), "%.2fs", self._cursor_time);

			ui::ui_render_state_t text_state = {};
			text_state.pipeline				 = paint.get_pipelines().text_pipeline;

			const ui::vg_text_paint_t cur_paint{
				.font		 = font,
				.color		 = vec4f_t::one,
				.size_px	 = theme.text_small_px_size * scale,
				.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
				.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
			};

			const u32	  len	   = static_cast<u32>(std::strlen(cur_txt));
			const vec2f_t txt_size = ui::vg_canvas_t::measure_text(cur_txt, len, cur_paint);
			canvas.add_text(cur_txt, len, {cursor_x - txt_size.x * 0.5f, cap_top + (cap_h - txt_size.y) * 0.5f}, cur_paint, text_state, draw_order + 2);
		}

		// selection time-scale range bar + left/right retime handles on ruler
		if (self._active_sequence_guid != NULL_SID && self.get_total_selection_count() >= 2)
		{
			f32 min_t = 0.0f;
			f32 max_t = 0.0f;

			if (self.get_selection_time_bounds(min_t, max_t) && (max_t - min_t) > 0.005f)
			{
				const f32 x0	  = out.pos.x + (SEQUENCER_TIMELINE_PAD + min_t * self._pixels_per_second + scroll_x) * scale;
				const f32 x1	  = out.pos.x + (SEQUENCER_TIMELINE_PAD + max_t * self._pixels_per_second + scroll_x) * scale;
				const f32 bar_top = out.pos.y + out.size.y - 6.0f * scale;
				const f32 bar_bot = out.pos.y + out.size.y;
				vec4f_t	  bar_col = theme.color_highlight;
				bar_col.w		  = 0.30f;

				canvas.add_rect({x0, bar_top}, {x1, bar_bot}, {.fill_color_a = bar_col, .fill_color_b = bar_col}, state, draw_order + 2);
				canvas.add_line({x0, bar_top}, {x1, bar_top}, {.color = theme.color_highlight, .thickness = scale}, state, draw_order + 2);

				const f32	  h_half   = 3.0f * scale;
				const f32	  h_top	   = out.pos.y + out.size.y - 11.0f * scale;
				const bool	  l_active = self._drag_scale_handle == scale_handle_e::left || self._hover_scale_handle == scale_handle_e::left;
				const bool	  r_active = self._drag_scale_handle == scale_handle_e::right || self._hover_scale_handle == scale_handle_e::right;
				const vec4f_t l_col	   = l_active ? vec4f_t::one : theme.color_highlight;
				const vec4f_t r_col	   = r_active ? vec4f_t::one : theme.color_highlight;

				canvas.add_rect({x0 - h_half, h_top}, {x0 + h_half, bar_bot}, {.fill_color_a = l_col, .fill_color_b = l_col, .rounding = 2.0f * scale, .rounding_segs = 3}, state, draw_order + 3);
				canvas.add_rect({x1 - h_half, h_top}, {x1 + h_half, bar_bot}, {.fill_color_a = r_col, .fill_color_b = r_col, .rounding = 2.0f * scale, .rounding_segs = 3}, state, draw_order + 3);

				if (self._drag_scale_handle != scale_handle_e::none && font != nullptr && font->face != nullptr)
				{
					char scale_txt[32] = {};
					std::snprintf(scale_txt, sizeof(scale_txt), "%.2fs (%.2fx)", self._drag_indicator_time, self._scale_current_factor);

					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;

					const ui::vg_text_paint_t sp{
						.font		 = font,
						.color		 = vec4f_t::one,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					const u32	  len	   = static_cast<u32>(std::strlen(scale_txt));
					const vec2f_t txt_size = ui::vg_canvas_t::measure_text(scale_txt, len, sp);
					const f32	  pad_x	   = 4.0f * scale;
					const f32	  handle_x = self._drag_scale_handle == scale_handle_e::right ? x1 : x0;
					const f32	  badge_w  = txt_size.x + pad_x * 2.0f;
					const f32	  badge_x  = math::clamp(handle_x - badge_w * 0.5f, out.pos.x + 2.0f * scale, math::max(out.pos.x + out.size.x - badge_w - 2.0f * scale, out.pos.x + 2.0f * scale));
					const f32	  badge_y  = out.pos.y + 2.0f * scale;
					const f32	  badge_h  = 15.0f * scale;
					const vec4f_t edge_col = self._drag_snapped_to_element ? theme.color_accent_green : theme.color_highlight;

					canvas.add_rect({badge_x, badge_y},
									{badge_x + badge_w, badge_y + badge_h},
									{
										.fill_color_a	   = theme.color_frame_dark,
										.fill_color_b	   = theme.color_frame_dark,
										.outline_color	   = edge_col,
										.rounding		   = theme.item_rounding * scale,
										.outline_thickness = scale,
										.rounding_segs	   = 3,
									},
									state,
									draw_order + 4);

					canvas.add_text(scale_txt, len, {badge_x + pad_x, badge_y + (badge_h - txt_size.y) * 0.5f}, sp, text_state, draw_order + 5);
				}
			}
		}

		// live time badge on ruler while dragging keys, cuts, events, or clip edges
		if (self._active_sequence_guid != NULL_SID && (self._dragging_keys || self._dragging_clip_edge) && font != nullptr && font->face != nullptr)
		{
			const f32	  ind_x	   = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._drag_indicator_time * self._pixels_per_second + scroll_x) * scale;
			const vec4f_t edge_col = self._drag_snapped_to_element ? theme.color_accent_green : theme.color_highlight;

			canvas.add_line({ind_x, out.pos.y}, {ind_x, out.pos.y + out.size.y}, {.color = edge_col, .thickness = 1.5f * scale}, state, draw_order + 4);

			char time_txt[16] = {};
			std::snprintf(time_txt, sizeof(time_txt), "%.2fs", self._drag_indicator_time);

			ui::ui_render_state_t text_state = {};
			text_state.pipeline				 = paint.get_pipelines().text_pipeline;

			const ui::vg_text_paint_t tp{
				.font		 = font,
				.color		 = vec4f_t::one,
				.size_px	 = theme.text_small_px_size * scale,
				.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
				.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
			};

			const u32	  len	   = static_cast<u32>(std::strlen(time_txt));
			const vec2f_t txt_size = ui::vg_canvas_t::measure_text(time_txt, len, tp);
			const f32	  pad_x	   = 5.0f * scale;
			const f32	  badge_w  = txt_size.x + pad_x * 2.0f;
			const f32	  badge_x  = math::clamp(ind_x - badge_w * 0.5f, out.pos.x + 2.0f * scale, math::max(out.pos.x + out.size.x - badge_w - 2.0f * scale, out.pos.x + 2.0f * scale));
			const f32	  badge_y  = out.pos.y + 3.0f * scale;
			const f32	  badge_h  = 16.0f * scale;

			canvas.add_rect({badge_x, badge_y},
							{badge_x + badge_w, badge_y + badge_h},
							{
								.fill_color_a	   = theme.color_frame_dark,
								.fill_color_b	   = theme.color_frame_dark,
								.outline_color	   = edge_col,
								.rounding		   = theme.item_rounding * scale,
								.outline_thickness = scale,
								.rounding_segs	   = 3,
							},
							state,
							draw_order + 5);

			canvas.add_text(time_txt, len, {badge_x + pad_x, badge_y + (badge_h - txt_size.y) * 0.5f}, tp, text_state, draw_order + 6);
		}

		// draggable duration end notch on ruler
		if (self._active_sequence_guid != NULL_SID)
		{
			const f32	  end_x		 = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._sequence.duration * self._pixels_per_second + scroll_x) * scale;
			const bool	  active	 = self._dragging_duration || self._hovering_duration_notch;
			const f32	  notch_w	 = SEQUENCER_DURATION_NOTCH_WIDTH * scale;
			const f32	  notch_top	 = out.pos.y + 3.0f * scale;
			const f32	  notch_bot	 = out.pos.y + out.size.y - 2.0f * scale;
			const vec4f_t notch_fill = active ? theme.color_accent2 : theme.color_panel_light1;
			const vec4f_t notch_edge = active ? theme.color_highlight : theme.color_accent2;

			canvas.add_line({end_x, out.pos.y}, {end_x, out.pos.y + out.size.y}, {.color = notch_edge, .thickness = (active ? 2.0f : 1.5f) * scale}, state, draw_order + 3);

			canvas.add_rect({end_x, notch_top},
							{end_x + notch_w, notch_bot},
							{
								.fill_color_a	   = notch_fill,
								.fill_color_b	   = notch_fill,
								.outline_color	   = notch_edge,
								.rounding		   = theme.item_rounding * scale,
								.outline_thickness = scale,
								.rounding_segs	   = 3,
							},
							state,
							draw_order + 3);

			const f32	  grip_top = notch_top + 4.0f * scale;
			const f32	  grip_bot = notch_bot - 4.0f * scale;
			const vec4f_t grip_col = active ? vec4f_t::one : theme.color_text2;
			canvas.add_line({end_x + 4.0f * scale, grip_top}, {end_x + 4.0f * scale, grip_bot}, {.color = grip_col, .thickness = scale}, state, draw_order + 4);
			canvas.add_line({end_x + 7.0f * scale, grip_top}, {end_x + 7.0f * scale, grip_bot}, {.color = grip_col, .thickness = scale}, state, draw_order + 4);

			if (self._dragging_duration && font != nullptr && font->face != nullptr)
			{
				char dur_txt[16] = {};
				std::snprintf(dur_txt, sizeof(dur_txt), "%.2fs", self._sequence.duration);

				ui::ui_render_state_t text_state = {};
				text_state.pipeline				 = paint.get_pipelines().text_pipeline;

				const ui::vg_text_paint_t dur_paint{
					.font		 = font,
					.color		 = vec4f_t::one,
					.size_px	 = theme.text_small_px_size * scale,
					.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
					.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
				};

				const u32	  len	   = static_cast<u32>(std::strlen(dur_txt));
				const vec2f_t txt_size = ui::vg_canvas_t::measure_text(dur_txt, len, dur_paint);
				const f32	  pad_x	   = 5.0f * scale;
				const f32	  badge_w  = txt_size.x + pad_x * 2.0f;
				const f32	  badge_x  = math::clamp(end_x + notch_w + 4.0f * scale, out.pos.x + 2.0f * scale, math::max(out.pos.x + out.size.x - badge_w - 2.0f * scale, out.pos.x + 2.0f * scale));
				const vec4f_t edge_col = self._drag_snapped_to_element ? theme.color_accent_green : theme.color_accent2;

				canvas.add_rect({badge_x, notch_top},
								{badge_x + badge_w, notch_bot},
								{
									.fill_color_a	   = theme.color_frame_dark,
									.fill_color_b	   = theme.color_frame_dark,
									.outline_color	   = edge_col,
									.rounding		   = theme.item_rounding * scale,
									.outline_thickness = scale,
									.rounding_segs	   = 3,
								},
								state,
								draw_order + 4);

				canvas.add_text(dur_txt, len, {badge_x + pad_x, notch_top + (notch_bot - notch_top - txt_size.y) * 0.5f}, dur_paint, text_state, draw_order + 5);
			}
		}

		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}

	void editor_widget_sequencer_t::draw_row_lane(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const row_t&					 row		= *static_cast<const row_t*>(user_data);
		const editor_widget_sequencer_t& self		= *row.owner;
		const ui::layout_tree_t&		 tree		= self._ui->get_tree();
		const ui::layout_out_t&			 out		= tree.out(id);
		const editor_theme_t&			 theme		= editor_theme_t::get();
		const f32						 scale		= ui::get_valid_scale(self._ui->get_ui_scale());
		const u32						 draw_order = tree.draw_order(id);
		ui::ui_render_state_t			 state		= {};
		state.pipeline								= paint.get_pipelines().default_pipeline;

		const vec4f_t bg = row.kind == row_kind_e::slot_header ? theme.color_subgroup_header : (row.is_alt ? theme.color_tree_row_alt : theme.color_frame);
		canvas.add_rect(out.pos, out.pos + out.size, {.fill_color_a = bg, .fill_color_b = bg}, state, draw_order);
		canvas.add_rect({out.pos.x, out.pos.y + out.size.y - scale}, out.pos + out.size, {.fill_color_a = theme.color_tree_row_border, .fill_color_b = theme.color_tree_row_border}, state, draw_order);

		// vertical grid lines
		const f32 step_sec = choose_ruler_step_seconds(self._pixels_per_second);
		const f32 max_t	   = math::max(self._sequence.duration, 1.0f);

		for (f32 t = 0.0f; t <= max_t + step_sec; t += step_sec)
		{
			const f32 x = out.pos.x + (SEQUENCER_TIMELINE_PAD + t * self._pixels_per_second) * scale;
			canvas.add_line({x, out.pos.y}, {x, out.pos.y + out.size.y}, {.color = theme.color_tree_row_border, .thickness = scale}, state, draw_order);
		}

		const f32			  center_y = out.pos.y + out.size.y * 0.5f;
		const font_runtime_t* ui_font  = resource_manager_t::get().find_runtime<font_runtime_t>(theme.font_default);

		if (row.kind == row_kind_e::camera_cuts)
		{
			const f32 sz = SEQUENCER_KEY_RADIUS * scale;

			for (size_t i = 0; i < self._sequence.camera_cuts.size(); ++i)
			{
				const sequence_camera_cut_t& cut	  = self._sequence.camera_cuts[i];
				const bool					 selected = self.is_cut_selected(static_cast<u32>(i));
				const f32					 x		  = out.pos.x + self.time_to_local_x(cut.time) * scale;

				if (selected)
				{
					const f32	  ring	  = sz + 2.0f * scale;
					const vec2f_t rpts[4] = {{x, center_y - ring}, {x + ring, center_y}, {x, center_y + ring}, {x - ring, center_y}};
					canvas.add_convex({rpts, 4}, {.fill_color_a = theme.color_text0, .fill_color_b = theme.color_text0, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
				}

				const vec4f_t cut_col = selected ? theme.color_highlight : (cut.slot_index == SEQUENCE_CAMERA_CUT_NONE_SLOT ? theme.color_accent1_dim : theme.color_accent1);
				const vec2f_t path[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
				canvas.add_convex({path, 4}, {.fill_color_a = cut_col, .fill_color_b = cut_col, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);

				if (ui_font != nullptr && ui_font->face != nullptr)
				{
					const char* cam_name = "Gameplay Cam";

					if (cut.slot_index < self._sequence.slots.size())
						cam_name = self._sequence.slots[cut.slot_index].name[0] != '\0' ? self._sequence.slots[cut.slot_index].name : "Camera";

					char label_buf[96] = {};

					if (cut.blend_duration > MATH_EPS)
						std::snprintf(label_buf, sizeof(label_buf), "%s (%.2fs)", cam_name, cut.blend_duration);
					else
						std::snprintf(label_buf, sizeof(label_buf), "%s", cam_name);

					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;

					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = theme.color_accent1_light,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					const u32	  lbl_len  = static_cast<u32>(std::strlen(label_buf));
					const vec2f_t lbl_size = ui::vg_canvas_t::measure_text(label_buf, lbl_len, tp);
					canvas.add_text(label_buf, lbl_len, {x + sz + theme.margin_vertical * scale, out.pos.y + (out.size.y - lbl_size.y) * 0.5f}, tp, text_state, draw_order + 1);
				}
			}

			return;
		}

		if (row.kind == row_kind_e::events)
		{
			const f32 sz = SEQUENCER_KEY_RADIUS * scale;

			for (size_t i = 0; i < self._sequence.events.size(); ++i)
			{
				const sequence_event_t& ev		 = self._sequence.events[i];
				const bool				selected = self.is_event_selected(static_cast<u32>(i));
				const f32				x		 = out.pos.x + self.time_to_local_x(ev.time) * scale;

				if (selected)
				{
					const f32	  ring	  = sz + 2.0f * scale;
					const vec2f_t rpts[4] = {{x, center_y - ring}, {x + ring, center_y}, {x, center_y + ring}, {x - ring, center_y}};
					canvas.add_convex({rpts, 4}, {.fill_color_a = theme.color_text0, .fill_color_b = theme.color_text0, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
				}

				const vec4f_t ev_col  = selected ? theme.color_highlight : theme.color_accent2;
				const vec2f_t path[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
				canvas.add_convex({path, 4}, {.fill_color_a = ev_col, .fill_color_b = ev_col, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);

				if (ui_font != nullptr && ui_font->face != nullptr && ev.name[0] != '\0')
				{
					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;

					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = theme.color_button_warm_text,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					const u32	  ev_len  = static_cast<u32>(std::strlen(ev.name));
					const vec2f_t ev_size = ui::vg_canvas_t::measure_text(ev.name, ev_len, tp);
					canvas.add_text(ev.name, ev_len, {x + sz + theme.margin_vertical * scale, out.pos.y + (out.size.y - ev_size.y) * 0.5f}, tp, text_state, draw_order + 1);
				}
			}

			return;
		}

		if (row.kind == row_kind_e::slot_header)
		{
			// draw dimmed summary diamonds for all child track keyframes
			const f32 sz  = (SEQUENCER_KEY_RADIUS - 1.0f) * scale;
			vec4f_t	  col = theme.color_fold_icon;
			col.w		  = 0.65f;

			for (const sequence_track_def_t& track : self._sequence.tracks)
			{
				if (track.slot_index != row.slot_index)
					continue;

				for (const sequence_key_t& key : track.keys)
				{
					const f32	  x		  = out.pos.x + self.time_to_local_x(key.time) * scale;
					const vec2f_t path[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
					canvas.add_convex({path, 4}, {.fill_color_a = col, .fill_color_b = col, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
				}
			}

			return;
		}

		if (row.track_index >= self._sequence.tracks.size())
			return;

		const sequence_track_def_t&		track = self._sequence.tracks[row.track_index];
		const vector_t<sequence_key_t>& keys  = track.keys;

		if (keys.empty())
			return;

		const f32 mute_alpha = self.is_track_suppressed(row.track_index) ? 0.35f : 1.0f;

		// draw labeled span bars for look_at tracks
		if (track.kind == sequence_track_kind_e::look_at)
		{
			for (size_t i = 0; i < keys.size(); ++i)
			{
				const u16 target_slot = static_cast<u16>(keys[i].raw_value);

				if (target_slot == SEQUENCE_CAMERA_CUT_NONE_SLOT)
					continue;

				const f32 end_t	 = (i + 1 < keys.size()) ? keys[i + 1].time : self._sequence.duration;
				const f32 x0	 = out.pos.x + self.time_to_local_x(keys[i].time) * scale;
				const f32 x1	 = out.pos.x + self.time_to_local_x(math::max(end_t, keys[i].time + 0.05f)) * scale;
				vec4f_t	  bar_bg = theme.color_playhead_fill;
				bar_bg.w		 = 0.42f * mute_alpha;
				vec4f_t bar_edge = theme.color_accent_green;
				bar_edge.w *= mute_alpha;

				canvas.add_rect({x0, out.pos.y + 2.0f * scale},
								{x1, out.pos.y + out.size.y - 2.0f * scale},
								{.fill_color_a = bar_bg, .fill_color_b = bar_bg, .outline_color = bar_edge, .rounding = theme.item_rounding * scale, .outline_thickness = scale, .rounding_segs = 4},
								state,
								draw_order);

				if (ui_font != nullptr && ui_font->face != nullptr)
				{
					const char* target_name = target_slot < self._sequence.slots.size() ? self._sequence.slots[target_slot].name : "Target";
					char		lbl[80]		= {};
					std::snprintf(lbl, sizeof(lbl), "-> %s", target_name);

					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;
					vec4f_t txt_col					 = theme.color_text0;
					txt_col.w *= mute_alpha;

					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = txt_col,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					const u32	  lbl_len  = static_cast<u32>(std::strlen(lbl));
					const vec2f_t lbl_size = ui::vg_canvas_t::measure_text(lbl, lbl_len, tp);
					canvas.add_text(lbl, lbl_len, {x0 + theme.item_spacing * scale, out.pos.y + (out.size.y - lbl_size.y) * 0.5f}, tp, text_state, draw_order + 1);
				}
			}
		}
		else if (track.kind == sequence_track_kind_e::entity_enabled)
		{
			for (size_t i = 0; i < keys.size(); ++i)
			{
				if (keys[i].raw_value == 0)
					continue;

				const f32 end_t	 = (i + 1 < keys.size()) ? keys[i + 1].time : self._sequence.duration;
				const f32 x0	 = out.pos.x + self.time_to_local_x(keys[i].time) * scale;
				const f32 x1	 = out.pos.x + self.time_to_local_x(math::max(end_t, keys[i].time + 0.05f)) * scale;
				vec4f_t	  bar_bg = theme.color_playhead_fill;
				bar_bg.w		 = 0.45f;

				canvas.add_rect({x0, out.pos.y + 3.0f * scale},
								{x1, out.pos.y + out.size.y - 3.0f * scale},
								{.fill_color_a = bar_bg, .fill_color_b = bar_bg, .outline_color = theme.color_accent_green, .rounding = theme.item_rounding * scale, .outline_thickness = scale, .rounding_segs = 4},
								state,
								draw_order);
			}
		}
		else if (track.kind == sequence_track_kind_e::particle_trigger)
		{
			const f32 sz = SEQUENCER_KEY_RADIUS * scale;

			for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
			{
				const sequence_key_t&			key		 = keys[k];
				const bool						selected = self.is_key_selected(row.track_index, k);
				const f32						x		 = out.pos.x + self.time_to_local_x(key.time) * scale;
				const sequence_trigger_action_e action	 = static_cast<sequence_trigger_action_e>(key.flags);

				if (selected)
				{
					const f32	  ring	  = sz + 2.0f * scale;
					const vec2f_t rpts[4] = {{x, center_y - ring}, {x + ring, center_y}, {x, center_y + ring}, {x - ring, center_y}};
					canvas.add_convex({rpts, 4}, {.fill_color_a = theme.color_text0, .fill_color_b = theme.color_text0, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
				}

				vec4f_t col = selected ? theme.color_highlight : (action == sequence_trigger_action_e::stop ? theme.color_accent0_dim : theme.color_accent0);
				col.w *= mute_alpha;
				const vec2f_t path[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
				canvas.add_convex({path, 4}, {.fill_color_a = col, .fill_color_b = col, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);

				if (ui_font != nullptr && ui_font->face != nullptr)
				{
					char label_buf[32] = {};

					if (action == sequence_trigger_action_e::stop)
						std::snprintf(label_buf, sizeof(label_buf), "Stop");
					else if (action == sequence_trigger_action_e::burst)
					{
						if (key.raw_value > 0)
							std::snprintf(label_buf, sizeof(label_buf), "Burst (%llu)", static_cast<unsigned long long>(key.raw_value));
						else
							std::snprintf(label_buf, sizeof(label_buf), "Burst");
					}
					else
						std::snprintf(label_buf, sizeof(label_buf), "Play");

					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;
					vec4f_t txt_col					 = theme.color_accent0_light;
					txt_col.w *= mute_alpha;

					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = txt_col,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					const u32	  lbl_len  = static_cast<u32>(std::strlen(label_buf));
					const vec2f_t lbl_size = ui::vg_canvas_t::measure_text(label_buf, lbl_len, tp);
					canvas.add_text(label_buf, lbl_len, {x + sz + theme.margin_vertical * scale, out.pos.y + (out.size.y - lbl_size.y) * 0.5f}, tp, text_state, draw_order + 1);
				}
			}

			return;
		}
		else if (track.kind == sequence_track_kind_e::animation_clip)
		{
			const editor_asset_manager_t& assets = editor_asset_manager_t::get();

			for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
			{
				const sequence_key_t& key	   = keys[k];
				const bool			  selected = self.is_key_selected(row.track_index, k);
				const f32			  clip_dur = self.resolve_anim_clip_duration(key);
				const f32			  x0	   = out.pos.x + self.time_to_local_x(key.time) * scale;
				const f32			  x1	   = out.pos.x + self.time_to_local_x(key.time + clip_dur) * scale;
				const f32			  top_y	   = out.pos.y + 2.0f * scale;
				const f32			  bot_y	   = out.pos.y + out.size.y - 2.0f * scale;

				vec4f_t fill = theme.color_accent0_dim;
				fill.w		 = 0.55f * mute_alpha;
				vec4f_t edge = selected ? theme.color_highlight : theme.color_accent0;
				edge.w *= mute_alpha;

				canvas.add_rect(
					{x0, top_y}, {x1, bot_y}, {.fill_color_a = fill, .fill_color_b = fill, .outline_color = edge, .rounding = theme.item_rounding * scale, .outline_thickness = (selected ? 1.5f : 1.0f) * scale, .rounding_segs = 4}, state, draw_order);

				// subtle natural cycle / loop boundary ticks + magnetic snap highlight
				f32 first_cycle = 0.0f;
				f32 loop_period = 0.0f;

				if (self.get_anim_clip_cycle_durations(key, first_cycle, loop_period))
				{
					const bool looped			= (key.flags & SEQUENCE_ANIM_CLIP_FLAG_LOOP) != 0;
					const bool is_dragging_this = self._dragging_clip_edge && self._drag_edge_track == row.track_index && self._drag_edge_key == k;

					vec4f_t tick_col = theme.color_accent0_light;
					tick_col.w		 = 0.45f * mute_alpha;

					const u32 max_ticks = looped ? 64u : 1u;

					for (u32 c = 0; c < max_ticks; ++c)
					{
						const f32 cycle_t = first_cycle + static_cast<f32>(c) * loop_period;

						if (cycle_t >= clip_dur - 0.005f)
							break;

						const f32 tx = out.pos.x + self.time_to_local_x(key.time + cycle_t) * scale;
						canvas.add_line({tx, top_y + scale}, {tx, bot_y - scale}, {.color = tick_col, .thickness = scale}, state, draw_order);
					}

					if (is_dragging_this)
					{
						if (first_cycle > clip_dur + 0.005f)
						{
							const f32 gx = out.pos.x + self.time_to_local_x(key.time + first_cycle) * scale;
							canvas.add_line({gx, top_y}, {gx, bot_y}, {.color = tick_col, .thickness = 1.5f * scale}, state, draw_order);
						}

						if (self._drag_edge_snapped_cycle)
							canvas.add_line({x1, top_y - scale}, {x1, bot_y + scale}, {.color = theme.color_highlight, .thickness = 2.0f * scale}, state, draw_order + 1);
					}
				}

				if (ui_font != nullptr && ui_font->face != nullptr && (x1 - x0) > 4.0f * scale)
				{
					const editor_asset_t* asset = key.raw_value != NULL_RESOURCE_HANDLE ? assets.find_asset(static_cast<sid_t>(key.raw_value)) : nullptr;
					const char*			  name	= "Pick Animation";

					if (asset != nullptr && !asset->runtime.relative_path.empty())
					{
						const char* path = asset->runtime.relative_path.c_str();
						const char* s1	 = std::strrchr(path, '/');
						const char* s2	 = std::strrchr(path, '\\');
						const char* sep	 = s1 > s2 ? s1 : s2;
						name			 = sep != nullptr ? (sep + 1) : path;
					}

					const bool looped	= (key.flags & SEQUENCE_ANIM_CLIP_FLAG_LOOP) != 0;
					const f32  speed	= key.float_value.y > 0.01f ? key.float_value.y : 1.0f;
					char	   lbl[112] = {};

					if (looped && math::abs(speed - 1.0f) > 0.01f)
						std::snprintf(lbl, sizeof(lbl), "%s (%.2fs x%.1f L)", name, clip_dur, speed);
					else if (looped)
						std::snprintf(lbl, sizeof(lbl), "%s (%.2fs L)", name, clip_dur);
					else if (math::abs(speed - 1.0f) > 0.01f)
						std::snprintf(lbl, sizeof(lbl), "%s (%.2fs x%.1f)", name, clip_dur, speed);
					else
						std::snprintf(lbl, sizeof(lbl), "%s (%.2fs)", name, clip_dur);

					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;
					vec4f_t txt_col					 = theme.color_text0;
					txt_col.w *= mute_alpha;

					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = txt_col,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					const u32	  lbl_len  = static_cast<u32>(std::strlen(lbl));
					const vec2f_t lbl_size = ui::vg_canvas_t::measure_text(lbl, lbl_len, tp);
					const vec4f_t bar_clip = {x0 + scale, top_y, math::max(x1 - x0 - 2.0f * scale, 0.0f), math::max(bot_y - top_y, 0.0f)};

					canvas.push_clip(bar_clip, ui::clip_mode_e::scissor_rect);
					canvas.add_text(lbl, lbl_len, {x0 + theme.margin_vertical * scale, out.pos.y + (out.size.y - lbl_size.y) * 0.5f}, tp, text_state, draw_order + 1);
					canvas.pop_clip(ui::clip_mode_e::scissor_rect);
				}
			}

			return;
		}
		else if (track.kind == sequence_track_kind_e::audio_trigger)
		{
			const editor_asset_manager_t& assets = editor_asset_manager_t::get();

			for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
			{
				const sequence_key_t& key	   = keys[k];
				const bool			  selected = self.is_key_selected(row.track_index, k);
				const f32			  clip_dur = self.resolve_audio_clip_duration(track, key);
				const f32			  x0	   = out.pos.x + self.time_to_local_x(key.time) * scale;
				const f32			  x1	   = out.pos.x + self.time_to_local_x(key.time + clip_dur) * scale;
				const f32			  top_y	   = out.pos.y + 2.0f * scale;
				const f32			  bot_y	   = out.pos.y + out.size.y - 2.0f * scale;

				vec4f_t bar_fill = theme.color_accent1_subtle_bg;
				bar_fill.w *= mute_alpha;
				vec4f_t bar_edge = selected ? theme.color_highlight : theme.color_accent1_subtle_border;
				bar_edge.w *= mute_alpha;

				canvas.add_rect({x0, top_y},
								{x1, bot_y},
								{.fill_color_a = bar_fill, .fill_color_b = bar_fill, .outline_color = bar_edge, .rounding = theme.item_rounding * scale, .outline_thickness = (selected ? 1.5f : 1.0f) * scale, .rounding_segs = 4},
								state,
								draw_order);

				// subtle natural cycle / loop boundary ticks + magnetic snap highlight
				f32 nat_dur = 0.0f;

				if (self.get_audio_clip_natural_duration(track, key, nat_dur))
				{
					const bool is_dragging_this = self._dragging_clip_edge && self._drag_edge_track == row.track_index && self._drag_edge_key == k;
					vec4f_t	   tick_col			= theme.color_accent1_light;
					tick_col.w					= 0.45f * mute_alpha;

					for (u32 c = 1; c <= 64u; ++c)
					{
						const f32 cycle_t = static_cast<f32>(c) * nat_dur;

						if (cycle_t >= clip_dur - 0.005f)
							break;

						const f32 tx = out.pos.x + self.time_to_local_x(key.time + cycle_t) * scale;
						canvas.add_line({tx, top_y + scale}, {tx, bot_y - scale}, {.color = tick_col, .thickness = scale}, state, draw_order);
					}

					if (is_dragging_this)
					{
						if (nat_dur > clip_dur + 0.005f)
						{
							const f32 gx = out.pos.x + self.time_to_local_x(key.time + nat_dur) * scale;
							canvas.add_line({gx, top_y}, {gx, bot_y}, {.color = tick_col, .thickness = 1.5f * scale}, state, draw_order);
						}

						if (self._drag_edge_snapped_cycle)
							canvas.add_line({x1, top_y - scale}, {x1, bot_y + scale}, {.color = theme.color_highlight, .thickness = 2.0f * scale}, state, draw_order + 1);
					}
				}

				if (ui_font != nullptr && ui_font->face != nullptr && (x1 - x0) > 4.0f * scale)
				{
					sid_t audio_guid = static_cast<sid_t>(key.raw_value);

					if (audio_guid == NULL_SID)
					{
						if (world_t* world = self.get_world())
						{
							const entity_id_t ent = self.resolve_slot_entity(track.slot_index);

							if (ent != NULL_ENTITY_ID && world->is_alive(ent))
							{
								if (const component_audio_source_t* src = world->get_component_table<component_audio_source_t>().find_as_const<component_audio_source_t>(ent))
									audio_guid = src->audio;
							}
						}
					}

					const editor_asset_t* asset = audio_guid != NULL_SID ? assets.find_asset(audio_guid) : nullptr;
					const char*			  name	= "Audio Clip";

					if (asset != nullptr && !asset->runtime.relative_path.empty())
					{
						const char* path = asset->runtime.relative_path.c_str();
						const char* s1	 = std::strrchr(path, '/');
						const char* s2	 = std::strrchr(path, '\\');
						const char* sep	 = s1 > s2 ? s1 : s2;
						name			 = sep != nullptr ? (sep + 1) : path;
					}

					char lbl[112] = {};
					std::snprintf(lbl, sizeof(lbl), "%s (%.2fs)", name, clip_dur);

					ui::ui_render_state_t text_state = {};
					text_state.pipeline				 = paint.get_pipelines().text_pipeline;
					vec4f_t txt_col					 = theme.color_text0;
					txt_col.w *= mute_alpha;

					const ui::vg_text_paint_t tp{
						.font		 = ui_font,
						.color		 = txt_col,
						.size_px	 = theme.text_small_px_size * scale,
						.raster_px	 = ui::get_text_raster_px(theme.text_small_px_size * scale),
						.raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					};

					const u32	  lbl_len  = static_cast<u32>(std::strlen(lbl));
					const vec2f_t lbl_size = ui::vg_canvas_t::measure_text(lbl, lbl_len, tp);
					const vec4f_t bar_clip = {x0 + scale, top_y, math::max(x1 - x0 - 2.0f * scale, 0.0f), math::max(bot_y - top_y, 0.0f)};

					canvas.push_clip(bar_clip, ui::clip_mode_e::scissor_rect);
					canvas.add_text(lbl, lbl_len, {x0 + theme.margin_vertical * scale, out.pos.y + (out.size.y - lbl_size.y) * 0.5f}, tp, text_state, draw_order + 1);
					canvas.pop_clip(ui::clip_mode_e::scissor_rect);
				}
			}

			return;
		}
		else if (keys.size() > 1)
		{
			// subtle connecting bar between first and last keyframe
			const f32 x0	   = out.pos.x + self.time_to_local_x(keys.front().time) * scale;
			const f32 x1	   = out.pos.x + self.time_to_local_x(keys.back().time) * scale;
			vec4f_t	  span_col = theme.color_accent1;
			span_col.w		   = 0.22f;
			canvas.add_rect({x0, center_y - scale}, {x1, center_y + scale}, {.fill_color_a = span_col, .fill_color_b = span_col}, state, draw_order);
		}

		// draw individual keyframe markers (shape/color encodes easing preset)
		for (u32 k = 0; k < static_cast<u32>(keys.size()); ++k)
		{
			const sequence_key_t& key	   = keys[k];
			const bool			  selected = self.is_key_selected(row.track_index, k);
			const f32			  x		   = out.pos.x + self.time_to_local_x(key.time) * scale;
			const f32			  sz	   = (selected ? SEQUENCER_KEY_RADIUS + 1.0f : SEQUENCER_KEY_RADIUS) * scale;

			vec4f_t col = theme.color_accent1;

			if (selected)
				col = theme.color_highlight;
			else if (key.ease == sequence_ease_e::step)
				col = theme.color_accent2;
			else if (key.ease != sequence_ease_e::linear)
				col = theme.color_accent_green;

			col.w *= mute_alpha;

			if (key.ease == sequence_ease_e::step)
			{
				const f32 half = sz * 0.85f;
				canvas.add_rect({x - half, center_y - half}, {x + half, center_y + half}, {.fill_color_a = col, .fill_color_b = col, .outline_color = selected ? theme.color_text0 : theme.color_frame_dark, .outline_thickness = scale}, state, draw_order);
			}
			else
			{
				if (selected)
				{
					const f32	  ring	  = sz + 1.5f * scale;
					const vec2f_t rpts[4] = {{x, center_y - ring}, {x + ring, center_y}, {x, center_y + ring}, {x - ring, center_y}};
					canvas.add_convex({rpts, 4}, {.fill_color_a = theme.color_text0, .fill_color_b = theme.color_text0, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
				}

				const vec2f_t pts[4] = {{x, center_y - sz}, {x + sz, center_y}, {x, center_y + sz}, {x - sz, center_y}};
				canvas.add_convex({pts, 4}, {.fill_color_a = col, .fill_color_b = col, .aa_thickness = theme.aa_thickness * scale}, state, draw_order);
			}
		}
	}

	void editor_widget_sequencer_t::draw_playhead_overlay(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const editor_widget_sequencer_t& self		= *static_cast<const editor_widget_sequencer_t*>(user_data);
		const ui::layout_tree_t&		 tree		= self._ui->get_tree();
		const ui::layout_out_t&			 out		= tree.out(id);
		const f32						 scroll_x	= tree.in_const(self._right_body).scroll_offset.x;
		const editor_theme_t&			 theme		= editor_theme_t::get();
		const f32						 scale		= ui::get_valid_scale(self._ui->get_ui_scale());
		const u32						 draw_order = tree.draw_order(id);
		ui::ui_render_state_t			 state		= {};
		state.pipeline								= paint.get_pipelines().default_pipeline;

		canvas.push_clip(out.clip, ui::clip_mode_e::scissor_rect);

		// dim area past sequence duration
		const f32	  end_x		 = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._sequence.duration * self._pixels_per_second + scroll_x) * scale;
		const bool	  end_active = self._dragging_duration || self._hovering_duration_notch;
		const f32	  end_thick	 = (end_active ? 2.0f : 1.0f) * scale;
		const vec4f_t end_color	 = end_active ? theme.color_accent2 : theme.color_outline_light;

		if (end_x < out.pos.x + out.size.x)
		{
			const vec4f_t dim = {0.0f, 0.0f, 0.0f, 0.35f};
			canvas.add_rect({end_x, out.pos.y}, out.pos + out.size, {.fill_color_a = dim, .fill_color_b = dim}, state, draw_order);
			canvas.add_line({end_x, out.pos.y}, {end_x, out.pos.y + out.size.y}, {.color = end_color, .thickness = end_thick}, state, draw_order);
		}

		// marquee selection box
		if (self._marquee_selecting)
		{
			const vec2f_t min_p	   = {math::min(self._marquee_start_screen.x, self._marquee_curr_screen.x), math::min(self._marquee_start_screen.y, self._marquee_curr_screen.y)};
			const vec2f_t max_p	   = {math::max(self._marquee_start_screen.x, self._marquee_curr_screen.x), math::max(self._marquee_start_screen.y, self._marquee_curr_screen.y)};
			vec4f_t		  box_fill = theme.color_accent1;
			box_fill.w			   = 0.16f;

			canvas.add_rect(min_p,
							max_p,
							{
								.fill_color_a	   = box_fill,
								.fill_color_b	   = box_fill,
								.outline_color	   = theme.color_accent1,
								.outline_thickness = scale,
							},
							state,
							draw_order + 1);
		}

		// vertical snap alignment guide while holding Ctrl during drag
		const bool any_drag = self._dragging_keys || self._dragging_clip_edge || self._dragging_duration || self._scrubbing || self._drag_scale_handle != scale_handle_e::none;

		if (any_drag && self._drag_snapped_to_element)
		{
			const f32 snap_x   = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._drag_indicator_time * self._pixels_per_second + scroll_x) * scale;
			vec4f_t	  snap_col = theme.color_accent_green;
			snap_col.w		   = 0.75f;
			canvas.add_line({snap_x, out.pos.y}, {snap_x, out.pos.y + out.size.y}, {.color = snap_col, .thickness = scale}, state, draw_order + 1);
		}

		// vertical green playhead line + subtle tint
		const f32 cursor_x = out.pos.x + (SEQUENCER_TIMELINE_PAD + self._cursor_time * self._pixels_per_second + scroll_x) * scale;
		canvas.add_rect({cursor_x - 2.0f * scale, out.pos.y}, {cursor_x + 2.0f * scale, out.pos.y + out.size.y}, {.fill_color_a = theme.color_playhead_tint, .fill_color_b = theme.color_playhead_tint}, state, draw_order);
		canvas.add_line({cursor_x, out.pos.y}, {cursor_x, out.pos.y + out.size.y}, {.color = theme.color_accent_green, .thickness = 1.5f * scale}, state, draw_order);

		canvas.pop_clip(ui::clip_mode_e::scissor_rect);
	}
}
