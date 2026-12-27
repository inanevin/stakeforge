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

#include "core/runtime/resources/resource_handle.hpp"
#include "core/runtime/resources/resource_type.hpp"
#include "core/common/size_definitions.hpp"
#include "core/memory/chunk_handle.hpp"
#include "core/memory/pool_handle.hpp"
#include <cstddef>

namespace sfg
{
	static inline constexpr resource_handle_t DEFAULT_FONT_ASSET_GUID						   = 1054;
	static inline constexpr resource_handle_t DEFAULT_ALBEDO_TEXTURE_ASSET_GUID				   = 1002;
	static inline constexpr resource_handle_t DEFAULT_ORM_TEXTURE_ASSET_GUID				   = 1003;
	static inline constexpr resource_handle_t DEFAULT_NORMAL_TEXTURE_ASSET_GUID				   = 1004;
	static inline constexpr resource_handle_t DEFAULT_EMISSIVE_TEXTURE_ASSET_GUID			   = 1005;
	static inline constexpr resource_handle_t DEFAULT_PHYSICAL_MATERIAL_ASSET_GUID			   = 1008;
	static inline constexpr resource_handle_t DEFAULT_LINEAR_SAMPLER_ASSET_GUID				   = 1009;
	static inline constexpr resource_handle_t DEFAULT_NEAREST_SAMPLER_ASSET_GUID			   = 1010;
	static inline constexpr resource_handle_t DEFAULT_ANISOTROPIC_SAMPLER_ASSET_GUID		   = 1011;
	static inline constexpr resource_handle_t DEFAULT_QWANTANI_DUSK_CUBEMAP_ASSET_GUID		   = 1012;
	static inline constexpr resource_handle_t DEFAULT_LINEAR_SAMPLER_REPEAT_ASSET_GUID		   = 1013;
	static inline constexpr resource_handle_t DEFAULT_NEAREST_SAMPLER_REPEAT_ASSET_GUID		   = 1014;
	static inline constexpr resource_handle_t DEFAULT_MESH_CUBE_GUID						   = 1015;
	static inline constexpr resource_handle_t DEFAULT_MESH_SPHERE_GUID						   = 1016;
	static inline constexpr resource_handle_t DEFAULT_MESH_CYLINDER_GUID					   = 1017;
	static inline constexpr resource_handle_t DEFAULT_MESH_CAPSULE_GUID						   = 1018;
	static inline constexpr resource_handle_t DEFAULT_ANISOTROPIC_SAMPLER_REPEAT_ASSET_GUID	   = 1019;
	static inline constexpr resource_handle_t GIZMO_MESH_TRANSLATION						   = 1020;
	static inline constexpr resource_handle_t GIZMO_MESH_ROTATION							   = 1021;
	static inline constexpr resource_handle_t GIZMO_MESH_SCALE								   = 1022;
	static inline constexpr resource_handle_t DEFAULT_CUBE_SKYBOX_SHADER_ASSET_GUID			   = 1025;
	static inline constexpr resource_handle_t DEFAULT_GRADIENT_SKYBOX_SHADER_ASSET_GUID		   = 1026;
	static inline constexpr resource_handle_t DEFAULT_CUBE_SKYBOX_MATERIAL_ASSET_GUID		   = 1027;
	static inline constexpr resource_handle_t DEFAULT_GRADIENT_SKYBOX_MATERIAL_ASSET_GUID	   = 1028;
	static inline constexpr resource_handle_t DEFAULT_LIT_SHADER_ASSET_GUID					   = 1029;
	static inline constexpr resource_handle_t DEFAULT_OBJECT_UNLIT_SHADER_ASSET_GUID		   = 1030;
	static inline constexpr resource_handle_t DEFAULT_OPAQUE_MATERIAL_ASSET_GUID			   = 1031;
	static inline constexpr resource_handle_t DEFAULT_OPAQUE_UNLIT_MATERIAL_ASSET_GUID		   = 1032;
	static inline constexpr resource_handle_t DEFAULT_TRANSPARENT_MATERIAL_ASSET_GUID		   = 1033;
	static inline constexpr resource_handle_t DEFAULT_TRANSPARENT_UNLIT_MATERIAL_ASSET_GUID	   = 1034;
	static inline constexpr resource_handle_t DEFAULT_GRID_DARK_TEXTURE_ASSET_GUID			   = 1035;
	static inline constexpr resource_handle_t DEFAULT_GRID_GREEN_TEXTURE_ASSET_GUID			   = 1036;
	static inline constexpr resource_handle_t DEFAULT_GRID_LIGHT_TEXTURE_ASSET_GUID			   = 1037;
	static inline constexpr resource_handle_t DEFAULT_GRID_ORANGE_TEXTURE_ASSET_GUID		   = 1038;
	static inline constexpr resource_handle_t DEFAULT_GRID_PURPLE_TEXTURE_ASSET_GUID		   = 1039;
	static inline constexpr resource_handle_t DEFAULT_GRID_RED_TEXTURE_ASSET_GUID			   = 1040;
	static inline constexpr resource_handle_t DEFAULT_SPRITE_LIT_SHADER_ASSET_GUID			   = 1041;
	static inline constexpr resource_handle_t DEFAULT_SPRITE_LIT_MATERIAL_ASSET_GUID		   = 1042;
	static inline constexpr resource_handle_t DEFAULT_SPRITE_UNLIT_SHADER_ASSET_GUID		   = 1043;
	static inline constexpr resource_handle_t DEFAULT_SPRITE_UNLIT_MATERIAL_ASSET_GUID		   = 1044;
	static inline constexpr resource_handle_t DEFAULT_PARTICLE_SHADER_ASSET_GUID			   = 1045;
	static inline constexpr resource_handle_t DEFAULT_PARTICLE_MATERIAL_ASSET_GUID			   = 1046;
	static inline constexpr resource_handle_t DEFAULT_MESH_PLANE_GUID						   = 1047;
	static inline constexpr resource_handle_t DEFAULT_GRID_MATERIAL_ASSET_GUID				   = 1048;
	static inline constexpr resource_handle_t DEFAULT_SPRITE_CIRCLE_ASSET_GUID				   = 1049;
	static inline constexpr resource_handle_t DEFAULT_LINE_SHADER_ASSET_GUID				   = 1050;
	static inline constexpr resource_handle_t DEFAULT_LINE_MATERIAL_ASSET_GUID				   = 1051;
	static inline constexpr resource_handle_t DEFAULT_GRID_DARK_MATERIAL_ASSET_GUID			   = 1052;
	static inline constexpr resource_handle_t DEFAULT_GRADIENT_DARK_SKYBOX_MATERIAL_ASSET_GUID = 1053;

	static inline constexpr resource_handle_t DEFAULT_CANVAS_UI_SHADER_ASSET_GUID		  = 1055;
	static inline constexpr resource_handle_t DEFAULT_CANVAS_UI_TEXT_SHADER_ASSET_GUID	  = 1056;
	static inline constexpr resource_handle_t DEFAULT_CANVAS_UI_TEXTURE_SHADER_ASSET_GUID = 1057;

	static inline constexpr resource_handle_t DEFAULT_DECAL_SHADER_ASSET_GUID		   = 1060;
	static inline constexpr resource_handle_t DEFAULT_DECAL_TEXTURE_ASSET_GUID		   = 1061;
	static inline constexpr resource_handle_t DEFAULT_DECAL_MATERIAL_ASSET_GUID		   = 1062;
	static inline constexpr resource_handle_t DEFAULT_PARTICLE_LIT_SHADER_ASSET_GUID   = 1063;
	static inline constexpr resource_handle_t DEFAULT_PARTICLE_LIT_MATERIAL_ASSET_GUID = 1064;

	class resource_manager_t;
	class istream_t;
	class ostream_t;
	class resource_file_system_t;

	static inline constexpr u32 MAX_DEBUG_NAME_SIZE = 128;
	static inline constexpr u32 MAX_SKELETON_BONES	= 192;
	static_assert(MAX_SKELETON_BONES != 0);

	/// <summary>
	/// Fixed-size bitmask over skeleton joint indices (up to <see cref="MAX_SKELETON_BONES"/> joints), used to filter animation layers and blending.
	/// </summary>
	struct skeleton_mask_t
	{
		static constexpr size_t SZ		  = (MAX_SKELETON_BONES + 63) / 64;
		u64						masks[SZ] = {0};

		/// <summary>Returns the bitwise union of this joint mask and <paramref name="other"/>.</summary>
		inline skeleton_mask_t operator|(const skeleton_mask_t& other) const
		{
			skeleton_mask_t m = {};

			for (u32 i = 0; i < SZ; i++)
			{
				m.masks[i] = masks[i] | other.masks[i];
			}

			return m;
		}

		/// <summary>Merges all enabled joints from <paramref name="other"/> into this mask in place.</summary>
		inline skeleton_mask_t& operator|=(const skeleton_mask_t& other)
		{
			for (u32 i = 0; i < SZ; i++)
			{
				this->masks[i] |= other.masks[i];
			}

			return *this;
		}

		/// <summary>Returns <c>true</c> if the bit for <paramref name="joint_index"/> is set.</summary>
		inline bool masked(u32 joint_index) const
		{
			const u32 idx	= joint_index / 64;
			const u32 local = joint_index % 64;

			return (masks[idx] & (1llu << local)) != 0;
		}

		/// <summary>Returns <c>true</c> if no joint bits are set in this mask.</summary>
		inline bool empty() const
		{
			for (u32 i = 0; i < SZ; i++)
			{
				if (masks[i] != 0)
					return false;
			}
			return true;
		}
	};

	/// <summary>[Engine Internal] Packs four ASCII characters into a big-endian 32-bit binary resource magic value.</summary>
	inline constexpr u32 make_resource_wire_magic(char c0, char c1, char c2, char c3)
	{
		const u32 b0 = static_cast<u32>(static_cast<u8>(c0)) << 24;
		const u32 b1 = static_cast<u32>(static_cast<u8>(c1)) << 16;
		const u32 b2 = static_cast<u32>(static_cast<u8>(c2)) << 8;
		const u32 b3 = static_cast<u32>(static_cast<u8>(c3));
		return b0 | b1 | b2 | b3;
	}

#pragma pack(push, 1)
	/// <summary>
	/// [Engine Internal] Serialized dependency reference stored in a cooked resource header.
	/// </summary>
	struct SFG_API resource_dependency_t
	{
		resource_handle_t handle = NULL_RESOURCE_HANDLE;
		resource_type_e	  type	 = resource_type_e::invalid;

		/// <summary>[Engine Internal] Writes this dependency reference to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>[Engine Internal] Reads this dependency reference from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);
	};

	/// <summary>
	/// [Engine Internal] Binary header prefixed to every cooked resource file, recording type, wire version, content fingerprint, and dependency count.
	/// </summary>
	struct SFG_API resource_header_t
	{
		char			debug_name[MAX_DEBUG_NAME_SIZE] = {};
		resource_type_e type							= resource_type_e::invalid;
		u32				magic							= 0;
		u32				version							= 0;
		u64				fingerprint						= 0;
		u32				dependency_count				= 0;

		/// <summary>[Engine Internal] Copies <paramref name="name"/> into the fixed-size <see cref="debug_name"/> buffer, truncating if necessary.</summary>
		void set_debug_name(const char* name);

		/// <summary>[Engine Internal] Extracts a debug name from <paramref name="full_path"/> and stores it in <see cref="debug_name"/>.</summary>
		void set_debug_name_from_path(const char* full_path);

		/// <summary>[Engine Internal] Serializes this header followed by <paramref name="payload"/> into a new output stream.</summary>
		ostream_t make_stream(const ostream_t& payload) const;

		/// <summary>[Engine Internal] Writes this header to <paramref name="stream"/>.</summary>
		void serialize(ostream_t& stream) const;

		/// <summary>[Engine Internal] Reads this header from <paramref name="stream"/>.</summary>
		void deserialize(istream_t& stream);
	};
#pragma pack(pop)

	/// <summary>
	/// Load status of an entry tracked by <see cref="resource_manager_t"/>.
	/// </summary>
	enum class resource_state_e : u8
	{
		failed,
		ready,
	};

	/// <summary>
	/// [Engine Internal] Bookkeeping record stored per loaded resource inside <see cref="resource_manager_t"/>.
	/// </summary>
	struct resource_entry_t
	{
		sid_t			 hash			  = 0;
		u64				 fingerprint	  = 0;
		chunk_handle32_t runtime		  = {};
		chunk_handle32_t internals		  = {};
		chunk_handle32_t debug_name		  = {};
		chunk_handle32_t dependencies	  = {};
		u32				 ref_count		  = 0;
		u32				 dependency_count = 0;
		resource_state_e state			  = resource_state_e::failed;
		resource_type_e	 type			  = resource_type_e::invalid;
	};

	/// <summary>
	/// [Engine Internal] Context passed to resource loader callbacks during load and unload operations.
	/// </summary>
	struct resource_context_t
	{
		resource_manager_t& resource_manager;
	};

	/// <summary>
	/// [Engine Internal] Static descriptor table entry defining storage layout, wire format metadata, and loader/unloader callbacks for a <see cref="resource_type_e"/>.
	/// </summary>
	struct resource_type_desc_t
	{
		using load_fn_t			= bool (*)(resource_entry_t& entry, resource_context_t& ctx, resource_file_system_t& rfs, size_t payload_offset);
		using runtime_load_fn_t = bool (*)(resource_entry_t& entry, resource_context_t& ctx, istream_t& stream);
		using unload_fn_t		= void (*)(resource_entry_t& entry, resource_context_t& ctx);

		resource_type_e type				= resource_type_e::invalid;
		u32				runtime_size		= 0;
		u32				runtime_alignment	= 0;
		u32				internals_size		= 0;
		u32				internals_alignment = 0;
		u32				wire_magic			= 0;
		u32				wire_version		= 0;

		load_fn_t		  load		   = nullptr;
		runtime_load_fn_t runtime_load = nullptr;
		unload_fn_t		  unload	   = nullptr;
	};

	/// <summary>[Engine Internal] Global registry mapping each <see cref="resource_type_e"/> ordinal to its <see cref="resource_type_desc_t"/>.</summary>
	extern SFG_API const resource_type_desc_t* const g_resource_type_descs[RESOURCE_TYPE_MAX];

	/// <summary>Returns a human-readable string literal for <paramref name="state"/>.</summary>
	SFG_API const char* resource_state_to_string(resource_state_e state);

	/// <summary>Returns a human-readable string literal for <paramref name="type"/>.</summary>
	SFG_API const char* resource_type_to_string(resource_type_e type);

	/// <summary>[Engine Internal] Looks up the <see cref="resource_type_desc_t"/> registered for <paramref name="type"/>, or returns <c>nullptr</c> if invalid.</summary>
	inline const resource_type_desc_t* find_resource_type_desc(resource_type_e type)
	{
		const u8 t = static_cast<u8>(type);
		if (t >= RESOURCE_TYPE_MAX)
			return nullptr;
		return g_resource_type_descs[t];
	}

	/// <summary>[Engine Internal] Static reflection registrar for <see cref="resource_type_e"/>.</summary>
	struct resource_type_reflection_t
	{
		resource_type_reflection_t();
	};

}
