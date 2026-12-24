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

#include "core/runtime/resources/common_resources.hpp"
#include "core/runtime/resources/resource_reload_listener.hpp"
#include "core/runtime/resources/texture_streamer.hpp"
#include "core/data/hash_map.hpp"
#include "core/data/ostream.hpp"
#include "core/data/vector.hpp"
#include "core/io/assert.hpp"
#include "core/memory/chunk_allocator.hpp"
#include "core/memory/dynamic_gen_pool.hpp"
#include "core/runtime/ui/glyph_atlas.hpp"

namespace sfg
{
	class istream_t;
	class resource_file_system_t;
	struct vec2f_t;
	struct vec4f_t;
	enum class shader_param_type_e : u8;

	/// <summary>
	/// Memory pool and table capacity settings for <see cref="resource_manager_t"/>.
	/// </summary>
	struct resource_manager_config_t
	{
		size_t memory_page_size_bytes	 = 16ull * 1024ull * 1024ull;
		u32	   resource_initial_capacity = 128;
	};

	/// <summary>
	/// Global singleton managing reference-counted asset loading, hot-reloading, runtime material parameter updates, glyph atlas storage, and texture streaming.
	/// </summary>
	class SFG_API resource_manager_t final
	{
	public:
		/// <summary>Returns the global <see cref="resource_manager_t"/> singleton instance.</summary>
		static resource_manager_t& get();

		resource_manager_t()									 = default;
		~resource_manager_t()									 = default;
		resource_manager_t(const resource_manager_t&)			 = delete;
		resource_manager_t& operator=(const resource_manager_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Initializes the resource memory pool, binds <paramref name="resource_file_system"/>, and starts the texture streamer.</summary>
		void init(resource_file_system_t& resource_file_system, const resource_manager_config_t& config = {});

		/// <summary>[Engine Internal] Initializes the shared UI/debug font glyph atlas with <paramref name="glyph_atlas_config"/>.</summary>
		void init_atlases(const ui::glyph_atlas_config_t& glyph_atlas_config = {});

		/// <summary>[Engine Internal] Destroys the shared font glyph atlas.</summary>
		void uninit_atlases();

		/// <summary>[Engine Internal] Unloads all remaining resources, stops texture streaming, and frees resource pool memory.</summary>
		void uninit();

		/// <summary>[Engine Internal] Unloads all currently resident resources and clears the resource table without tearing down the manager.</summary>
		void unload_all();

		/// <summary>[Engine Internal] Applies completed asynchronous texture stream results to resident textures.</summary>
		void flush();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>Loads resource <paramref name="hash"/> of type <paramref name="type"/> from the resource file system (or increments its reference count if already loaded).</summary>
		/// <returns><see cref="resource_state_e::ready"/> on success, or <see cref="resource_state_e::failed"/> on error.</returns>
		resource_state_e load_resource(sid_t hash, resource_type_e type);

		/// <summary>Loads an in-memory cooked resource payload from <paramref name="stream"/> under <paramref name="hash"/> without reading from disk.</summary>
		/// <param name="dependency_count">Number of dependency records preceding the resource body in the stream.</param>
		resource_state_e load_resource_runtime(sid_t hash, resource_type_e type, istream_t& stream, u32 dependency_count = 0);

		/// <summary>Re-reads and replaces an already-loaded resource from the resource file system and notifies all reload listeners.</summary>
		resource_state_e reload_resource(sid_t hash);

		/// <summary>Replaces an already-loaded resource from an in-memory payload <paramref name="stream"/> and notifies all reload listeners.</summary>
		/// <param name="dependency_count">Number of dependency records preceding the replacement body in the stream.</param>
		resource_state_e reload_resource_runtime(sid_t hash, istream_t& stream, u32 dependency_count = 0);

		/// <summary>Decrements the reference count of <paramref name="hash"/> and unloads it (and its dependencies) when the count reaches zero.</summary>
		/// <param name="force">If <c>true</c>, unloads immediately regardless of remaining reference count.</param>
		void unload_resource(sid_t hash, bool force = false);

		/// <summary>Registers a callback invoked whenever any resource finishes reloading.</summary>
		/// <returns>Handle used to unregister the listener via <see cref="remove_reload_listener"/>.</returns>
		resource_reload_listener_handle_t add_reload_listener(resource_reload_listener_fn fn, void* user_data);

		/// <summary>Unregisters a previously added resource reload listener.</summary>
		void remove_reload_listener(resource_reload_listener_handle_t handle);

		/// <summary>Sets a scalar <c>f32</c> shader parameter on <paramref name="material"/> and queues the material for GPU upload.</summary>
		void update_material_parameter(resource_handle_t material, sid_t parameter_name, f32 value);

		/// <summary>Sets a <see cref="vec2f_t"/> shader parameter on <paramref name="material"/> and queues the material for GPU upload.</summary>
		void update_material_parameter(resource_handle_t material, sid_t parameter_name, const vec2f_t& value);

		/// <summary>Sets a <see cref="vec4f_t"/> shader parameter on <paramref name="material"/> and queues the material for GPU upload.</summary>
		void update_material_parameter(resource_handle_t material, sid_t parameter_name, const vec4f_t& value);

		/// <summary>Sets a <c>u32</c> shader parameter on <paramref name="material"/> and queues the material for GPU upload.</summary>
		void update_material_parameter(resource_handle_t material, sid_t parameter_name, u32 value);

		/// <summary>Rebinds a named texture slot on <paramref name="material"/> to <paramref name="texture"/> and queues the material for GPU upload.</summary>
		void update_material_texture(resource_handle_t material, sid_t texture_name, resource_handle_t texture);

		/// <summary>Rebinds a named sampler slot on <paramref name="material"/> to <paramref name="sampler"/> and queues the material for GPU upload.</summary>
		void update_material_sampler(resource_handle_t material, sid_t sampler_name, resource_handle_t sampler);

		/// <summary>[Engine Internal] Flushes queued material parameter, texture, and sampler edits to the render thread.</summary>
		void flush_material_updates();

		/// <summary>[Engine Internal] Returns the bookkeeping <see cref="resource_entry_t"/> for <paramref name="hash"/>, or <c>nullptr</c> if not loaded.</summary>
		const resource_entry_t* find_entry(u64 hash) const;

		// -----------------------------------------------------------------------------
		// queries
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Returns a typed pointer to the loader internals struct for <paramref name="hash"/>, or <c>nullptr</c> if unavailable.</summary>
		template <typename T> inline const T* find_internals(u64 hash) const
		{
			const resource_entry_t* entry = find_entry(hash);
			if (entry == nullptr || entry->internals.size == 0)
				return nullptr;

			return _memory.get<T>(entry->internals);
		}

		/// <summary>Returns a typed pointer to the loaded runtime payload for <paramref name="hash"/>, or <c>nullptr</c> if missing or failed.</summary>
		template <typename T> inline const T* find_runtime(u64 hash) const
		{
			const resource_entry_t* entry = find_entry(hash);

			if (entry == nullptr || entry->state == resource_state_e::failed || entry->runtime.size == 0)
				return nullptr;

			return _memory.get<T>(entry->runtime);
		}

		/// <summary>Returns <c>true</c> if <paramref name="hash"/> is loaded and in the <see cref="resource_state_e::ready"/> state.</summary>
		inline bool is_ready(u64 hash) const
		{
			const resource_entry_t* entry = find_entry(hash);
			return entry != nullptr && entry->state != resource_state_e::failed;
		}

		/// <summary>Returns the current <see cref="resource_state_e"/> for <paramref name="hash"/> (or <see cref="resource_state_e::failed"/> if not loaded).</summary>
		inline resource_state_e get_entry_state(u64 hash) const
		{
			const resource_entry_t* entry = find_entry(hash);
			return entry != nullptr ? entry->state : resource_state_e::failed;
		}

		/// <summary>Returns <c>true</c> if <paramref name="material"/> is loaded and exposes a parameter named <paramref name="parameter_name"/> of type <paramref name="parameter_type"/>.</summary>
		bool is_material_parameter_valid(resource_handle_t material, sid_t parameter_name, shader_param_type_e parameter_type) const;

		/// <summary>Returns <c>true</c> if <paramref name="material"/> exposes texture slot <paramref name="texture_name"/> and <paramref name="texture"/> is a valid compatible asset.</summary>
		bool is_material_texture_valid(resource_handle_t material, sid_t texture_name, resource_handle_t texture) const;

		/// <summary>Returns <c>true</c> if <paramref name="material"/> exposes sampler slot <paramref name="sampler_name"/> and <paramref name="sampler"/> is a valid sampler asset.</summary>
		bool is_material_sampler_valid(resource_handle_t material, sid_t sampler_name, resource_handle_t sampler) const;

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Returns the mutable chunk allocator backing all resource runtime and internals storage.</summary>
		inline chunk_allocator_t& get_memory()
		{
			return _memory;
		}

		/// <summary>[Engine Internal] Returns the const chunk allocator backing all resource runtime and internals storage.</summary>
		inline const chunk_allocator_t& get_memory() const
		{
			return _memory;
		}

		/// <summary>[Engine Internal] Returns the mutable shared UI/debug font glyph atlas.</summary>
		inline ui::glyph_atlas_t& get_glyph_atlas()
		{
			return _glyph_atlas;
		}

		/// <summary>[Engine Internal] Returns the const shared UI/debug font glyph atlas.</summary>
		inline const ui::glyph_atlas_t& get_glyph_atlas() const
		{
			return _glyph_atlas;
		}

		/// <summary>Returns a monotonically increasing counter bumped whenever resources are loaded, reloaded, or unloaded.</summary>
		inline u64 get_generation() const
		{
			return _generation;
		}

		/// <summary>[Engine Internal] Returns the read-only map of all currently tracked <see cref="resource_entry_t"/> records.</summary>
		inline const hash_map_t<sid_t, resource_entry_t>& get_entries() const
		{
			return _entries;
		}

		/// <summary>[Engine Internal] Returns the bound <see cref="resource_file_system_t"/> used to read cooked asset payloads.</summary>
		inline resource_file_system_t& get_resource_file_system()
		{
			SFG_ASSERT(_resource_file_system != nullptr);
			return *_resource_file_system;
		}

		/// <summary>[Engine Internal] Returns the const bound <see cref="resource_file_system_t"/> used to read cooked asset payloads.</summary>
		inline const resource_file_system_t& get_resource_file_system() const
		{
			SFG_ASSERT(_resource_file_system != nullptr);
			return *_resource_file_system;
		}

		/// <summary>[Engine Internal] Returns the texture mip-streaming controller owned by this manager.</summary>
		inline texture_streamer_t& get_texture_streamer()
		{
			return _texture_streamer;
		}

		/// <summary>[Engine Internal] Returns the const texture mip-streaming controller owned by this manager.</summary>
		inline const texture_streamer_t& get_texture_streamer() const
		{
			return _texture_streamer;
		}

	private:
		struct resource_reload_listener_t
		{
			resource_reload_listener_fn fn		  = nullptr;
			void*						user_data = nullptr;
		};

		bool load_dependencies(resource_entry_t& entry, istream_t& stream, u32 count);
		void unload_dependencies(resource_entry_t& entry);
		void unload_entry(resource_entry_t& entry);
		void free_entry(resource_entry_t& entry);
		void notify_reload(sid_t resource_id, resource_type_e resource_type);
		void update_material_parameter_data(resource_handle_t material, sid_t parameter_name, shader_param_type_e type, const void* data, size_t data_size);

	private:
		chunk_allocator_t																	_memory;
		hash_map_t<sid_t, resource_entry_t>													_entries;
		dynamic_gen_pool_t<resource_reload_listener_t, u32, resource_reload_listener_tag_t> _reload_listeners;
		ui::glyph_atlas_t																	_glyph_atlas;
		texture_streamer_t																	_texture_streamer;
		vector_t<resource_handle_t>															_dirty_materials;
		resource_file_system_t*																_resource_file_system = nullptr;
		u64																					_generation			  = 0;
	};
}
