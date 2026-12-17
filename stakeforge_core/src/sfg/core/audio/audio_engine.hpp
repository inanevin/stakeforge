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
#include "core/common/type_id.hpp"
#include "core/math/vec3f.hpp"
#include "core/memory/pool_handle.hpp"
#include "core/runtime/resources/resource_handle.hpp"

namespace sfg
{
	class resource_file_system_t;
	struct audio_runtime_t;

	/// <summary>
	/// Logical mix bus used to group audio voices for independent volume control.
	/// </summary>
	enum class audio_bus_e : u8
	{
		sfx,
		music,
		voice,
		ui,
		count,
	};

	/// <summary>
	/// Distance-based volume falloff curve used for spatialized 3D audio voices.
	/// </summary>
	enum class audio_attenuation_e : u8
	{
		none,
		inverse,
		linear,
		exponential,
	};

	SFG_DEFINE_TYPE_ID(audio_bus_e);
	SFG_DEFINE_TYPE_ID(audio_attenuation_e);

	struct audio_voice_tag_t;

	/// <summary>
	/// Generational handle referencing a live voice owned by <see cref="audio_engine_t"/>.
	/// </summary>
	using audio_voice_handle_t = pool_handle_t<u32, audio_voice_tag_t>;

	/// <summary>
	/// [Engine Internal] Startup configuration for <see cref="audio_engine_t::init"/>.
	/// </summary>
	struct audio_engine_config_t
	{
		u32 voice_max_count			 = 256;
		u32 streamed_voice_max_count = 16;
		u32 stream_worker_count		 = 1;
		/// <summary>Initializes the audio engine without opening a hardware playback device (headless/test mode).</summary>
		bool no_device = false;
	};

	/// <summary>
	/// Playback, mix bus, and 3D spatialization parameters for an audio voice (distances in meters, linear gain where 1.0 is unity).
	/// </summary>
	struct audio_voice_settings_t
	{
		vec3f_t				position	   = vec3f_t::zero;
		vec3f_t				direction	   = {0.0f, 0.0f, -1.0f};
		vec3f_t				velocity	   = vec3f_t::zero;
		f32					volume		   = 1.0f;
		f32					pitch		   = 1.0f;
		f32					min_distance   = 1.0f;
		f32					max_distance   = 100.0f;
		f32					rolloff		   = 1.0f;
		f32					doppler_factor = 1.0f;
		audio_attenuation_e attenuation	   = audio_attenuation_e::inverse;
		/// <summary>Target mix bus. Applied only at voice creation; ignored by <see cref="audio_engine_t::set_voice_settings"/>.</summary>
		audio_bus_e bus			= audio_bus_e::sfx;
		bool		spatialized = true;
		bool		looping		= false;
	};

	/// <summary>
	/// Creation descriptor passed to <see cref="audio_engine_t::create_voice"/>.
	/// </summary>
	struct audio_voice_create_desc_t
	{
		audio_voice_settings_t settings = {};
		/// <summary>Owning audio resource handle (must not be <c>NULL_RESOURCE_HANDLE</c>; used to auto-destroy voices when the resource unloads).</summary>
		resource_handle_t resource = NULL_RESOURCE_HANDLE;
		/// <summary>[Engine Internal] Routes the voice to the isolated editor preview bus, bypassing normal mix bus volumes.</summary>
		bool preview = false;
		/// <summary>Automatically destroys the voice during <see cref="audio_engine_t::tick"/> once playback reaches the end.</summary>
		bool auto_destroy = false;
	};

	/// <summary>
	/// Process-wide low-level audio playback and mixing singleton backed by miniaudio.
	/// Game code should use <see cref="set_bus_volume"/> / <see cref="get_bus_volume"/> for mix control and prefer world audio components for gameplay sounds;
	/// direct voice and listener APIs are intended for advanced/custom audio control.
	/// </summary>
	class SFG_API audio_engine_t final
	{
	public:
		audio_engine_t()								 = default;
		~audio_engine_t()								 = default;
		audio_engine_t(const audio_engine_t&)			 = delete;
		audio_engine_t& operator=(const audio_engine_t&) = delete;

		/// <summary>Returns the process-wide <see cref="audio_engine_t"/> singleton.</summary>
		static audio_engine_t& get();

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>
		/// [Engine Internal] Initializes the audio device, streaming resource manager, mix buses, and voice pools.
		/// Managed by the engine runtime; do not call from game code. Asserts if already initialized.
		/// </summary>
		/// <param name="resource_file_system">Resource filesystem used to open streamed audio payloads; must outlive the audio engine.</param>
		/// <param name="config">Pool capacities, worker count, and device mode.</param>
		/// <returns><c>true</c> on success; <c>false</c> if backend initialization fails.</returns>
		bool init(resource_file_system_t& resource_file_system, const audio_engine_config_t& config = {});

		/// <summary>
		/// [Engine Internal] Destroys all live voices and shuts down the audio backend. Safe to call when uninitialized.
		/// Managed by the engine runtime; do not call from game code.
		/// </summary>
		void uninit();

		/// <summary>
		/// [Engine Internal] Reclaims voices created with <see cref="audio_voice_create_desc_t::auto_destroy"/> that have reached the end of playback.
		/// Called once per frame by the engine runtime; do not call from game code.
		/// </summary>
		void tick();

		// -----------------------------------------------------------------------------
		// voices
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Allocates a new voice in the stopped state backed by <paramref name="audio"/>.
		/// Prefer world audio components for standard gameplay audio.
		/// Resident audio buffers are referenced directly without copying; unloading the resource automatically destroys associated voices.
		/// </summary>
		/// <param name="audio">Loaded runtime audio payload (resident PCM or streamed metadata).</param>
		/// <param name="desc">Voice creation settings, owning resource handle (must not be null), and lifetime flags.</param>
		/// <returns>Valid voice handle, or a null handle if the voice/stream pool is full or initialization fails.</returns>
		audio_voice_handle_t create_voice(const audio_runtime_t& audio, const audio_voice_create_desc_t& desc);

		/// <summary>
		/// Stops and destroys a voice, releasing its pool slot.
		/// Asserts that the engine is initialized and <paramref name="handle"/> is currently valid (check <see cref="is_voice_valid"/> first if the voice may have auto-destroyed or been torn down on resource unload).
		/// </summary>
		void destroy_voice(audio_voice_handle_t handle);

		/// <summary>
		/// [Engine Internal] Destroys every active voice associated with <paramref name="resource"/>.
		/// Called by the resource system before unloading an audio resource.
		/// </summary>
		void destroy_voices_for_resource(resource_handle_t resource);

		/// <summary>
		/// Starts or resumes playback of <paramref name="handle"/> from its current cursor position.
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		/// <returns><c>true</c> if playback started successfully.</returns>
		bool start_voice(audio_voice_handle_t handle);

		/// <summary>
		/// Pauses playback of <paramref name="handle"/> without resetting its cursor position.
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		/// <returns><c>true</c> if playback paused successfully.</returns>
		bool pause_voice(audio_voice_handle_t handle);

		/// <summary>
		/// Stops playback of <paramref name="handle"/> and rewinds its cursor to the beginning (frame 0).
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		/// <returns><c>true</c> if both stopping and rewinding succeeded.</returns>
		bool stop_voice(audio_voice_handle_t handle);

		/// <summary>
		/// Seeks <paramref name="handle"/> to <paramref name="seconds"/> from the start of the audio clip.
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		/// <returns><c>true</c> if the seek succeeded.</returns>
		bool seek_voice(audio_voice_handle_t handle, f32 seconds);

		/// <summary>
		/// Updates live playback and spatialization settings on <paramref name="handle"/>.
		/// Note: <see cref="audio_voice_settings_t::bus"/> cannot be reassigned after voice creation and is ignored here.
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		void set_voice_settings(audio_voice_handle_t handle, const audio_voice_settings_t& settings);

		// -----------------------------------------------------------------------------
		// buses
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Sets the linear volume gain of mix bus <paramref name="bus"/> (<c>0.0f</c> = muted, <c>1.0f</c> = unity gain).
		/// Asserts that the engine is initialized and <paramref name="bus"/> &lt; <see cref="audio_bus_e::count"/>.
		/// </summary>
		void set_bus_volume(audio_bus_e bus, f32 volume);

		// -----------------------------------------------------------------------------
		// listener
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Updates the 3D audio listener (index 0) with world up fixed to <c>(0, 1, 0)</c>.
		/// Note: when a world is ticking, its audio controller overwrites listener 0 each frame from the active world audio listener/camera.
		/// </summary>
		/// <param name="position">Listener world-space position in meters.</param>
		/// <param name="direction">Listener world-space forward direction.</param>
		/// <param name="velocity">Listener world-space velocity in meters/second for Doppler shift.</param>
		void set_listener(const vec3f_t& position, const vec3f_t& direction, const vec3f_t& velocity);

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Returns <c>true</c> if the audio engine is initialized and <paramref name="handle"/> refers to a live voice.
		/// Safe to call with null, expired, or uninitialized state.
		/// </summary>
		bool is_voice_valid(audio_voice_handle_t handle) const;

		/// <summary>
		/// Returns <c>true</c> if <paramref name="handle"/> is currently playing.
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		bool is_voice_playing(audio_voice_handle_t handle) const;

		/// <summary>
		/// Returns <c>true</c> if <paramref name="handle"/> has reached the end of its audio data.
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		bool is_voice_at_end(audio_voice_handle_t handle) const;

		/// <summary>
		/// Returns the current playback cursor of <paramref name="handle"/> in seconds.
		/// Asserts that <paramref name="handle"/> is valid.
		/// </summary>
		f32 get_voice_cursor_seconds(audio_voice_handle_t handle) const;

		/// <summary>
		/// Returns the current linear volume gain of mix bus <paramref name="bus"/>.
		/// Asserts that the engine is initialized and <paramref name="bus"/> &lt; <see cref="audio_bus_e::count"/>.
		/// </summary>
		f32 get_bus_volume(audio_bus_e bus) const;

		/// <summary>Returns <c>true</c> if the audio engine is currently initialized.</summary>
		bool is_init() const;

	private:
		void* _internals = nullptr;
	};
}
