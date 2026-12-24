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
#include "core/audio/audio_engine.hpp"
#include "core/data/vector.hpp"
#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/world/ecs_defs.hpp"

namespace sfg
{
	class world_t;

	/// <summary>Transient timed sound, independent of the entity's persistent audio source.</summary>
	struct audio_clip_t
	{
		resource_handle_t resource = NULL_RESOURCE_HANDLE;
		f32				  volume   = 1.0f;
		f32				  pitch	   = 1.0f;
		bool			  looping  = false;
	};

	/// <summary>
	/// Manages audio playback, voice lifecycles, and listener synchronization for a <see cref="world_t"/>.
	/// </summary>
	class SFG_API world_audio_controller_t final
	{
	public:
		world_audio_controller_t()											 = default;
		~world_audio_controller_t()											 = default;
		world_audio_controller_t(const world_audio_controller_t&)			 = delete;
		world_audio_controller_t& operator=(const world_audio_controller_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Binds this controller to <paramref name="world"/>.</summary>
		void init(world_t& world);

		/// <summary>[Engine Internal] Detaches from the world and resets controller state. Must not be called while play mode is active.</summary>
		void uninit();

		/// <summary>[Engine Internal] Destroys all active audio voices owned by entities in the world.</summary>
		void clear();

		/// <summary>[Engine Internal] Enters play mode and starts auto-playing audio sources.</summary>
		void begin_play();

		/// <summary>[Engine Internal] Exits play mode and stops/destroys all active audio voices.</summary>
		void end_play();

		/// <summary>[Engine Internal] Destroys any active audio voice associated with <paramref name="entity"/>.</summary>
		void destroy_entity(entity_id_t entity);

		/// <summary>[Engine Internal] Updates spatial audio source positions, velocities, and listener transforms for the frame.</summary>
		/// <param name="delta_time">Elapsed frame time in seconds.</param>
		void tick(f32 delta_time);

		/// <summary>[Engine Internal] Updates the world time scale used to pause voices at zero scale and modulate pitch.</summary>
		void set_time_scale(f32 time_scale);

		// -----------------------------------------------------------------------------
		// playback
		// -----------------------------------------------------------------------------

		/// <summary>Starts or restarts audio playback on an entity with a <see cref="component_audio_source_t"/>.</summary>
		/// <param name="entity">Target entity ID.</param>
		/// <returns><c>true</c> if playback started successfully; <c>false</c> if play mode is inactive or the voice could not be created.</returns>
		bool play(entity_id_t entity);

		/// <summary>Pauses the active audio voice on <paramref name="entity"/> without destroying it.</summary>
		void pause(entity_id_t entity);

		/// <summary>Stops and destroys the active audio voice on <paramref name="entity"/>.</summary>
		void stop(entity_id_t entity);

		/// <summary>[Engine Internal] Starts or updates an independent voice at the source, seeking in clip seconds on entry.</summary>
		void update_clip(audio_voice_handle_t& voice, entity_id_t entity, const audio_clip_t& clip, f32 elapsed, f32 speed, bool preview);

		/// <summary>[Engine Internal] Releases a timed sound and clears its handle.</summary>
		void stop_clip(audio_voice_handle_t& voice);

		/// <summary>Explicitly pauses all active audio voices in the world.</summary>
		void pause_all();

		/// <summary>Resumes all active audio voices in the world if not paused by zero time scale.</summary>
		void resume_all();

	private:
		bool		create_voice(entity_id_t entity, bool start);
		void		destroy_voice(entity_id_t entity);
		void		pause_voices();
		void		resume_voices();
		void		sync_sources(f32 delta_time);
		void		sync_listener(f32 delta_time);
		inline bool is_paused() const
		{
			return _is_explicitly_paused || _is_time_scale_paused;
		}

		inline bool is_playback_paused() const
		{
			return is_paused() || _time_scale == 0.0f;
		}

	private:
		vector_t<audio_voice_handle_t> _clips				 = {};
		world_t*					   _world				 = nullptr;
		f32							   _time_scale			 = 1.0f;
		bool						   _is_playing			 = false;
		bool						   _is_explicitly_paused = false;
		bool						   _is_time_scale_paused = false;
	};
}
