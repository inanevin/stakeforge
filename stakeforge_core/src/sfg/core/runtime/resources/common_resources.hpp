// Copyright (c) 2025 Inan Evin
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
#define DEFAULT_FONT_ASSET_GUID							 1054
#define DEFAULT_ALBEDO_TEXTURE_ASSET_GUID				 1002
#define DEFAULT_ORM_TEXTURE_ASSET_GUID					 1003
#define DEFAULT_NORMAL_TEXTURE_ASSET_GUID				 1004
#define DEFAULT_EMISSIVE_TEXTURE_ASSET_GUID				 1005
#define DEFAULT_PHYSICAL_MATERIAL_ASSET_GUID			 1008
#define DEFAULT_LINEAR_SAMPLER_ASSET_GUID				 1009
#define DEFAULT_NEAREST_SAMPLER_ASSET_GUID				 1010
#define DEFAULT_ANISOTROPIC_SAMPLER_ASSET_GUID			 1011
#define DEFAULT_QWANTANI_DUSK_CUBEMAP_ASSET_GUID		 1012
#define DEFAULT_LINEAR_SAMPLER_REPEAT_ASSET_GUID		 1013
#define DEFAULT_NEAREST_SAMPLER_REPEAT_ASSET_GUID		 1014
#define DEFAULT_MESH_CUBE_GUID							 1015
#define DEFAULT_MESH_SPHERE_GUID						 1016
#define DEFAULT_MESH_CYLINDER_GUID						 1017
#define DEFAULT_MESH_CAPSULE_GUID						 1018
#define DEFAULT_ANISOTROPIC_SAMPLER_REPEAT_ASSET_GUID	 1019
#define GIZMO_MESH_TRANSLATION							 1020
#define GIZMO_MESH_ROTATION								 1021
#define GIZMO_MESH_SCALE								 1022
#define DEFAULT_CUBE_SKYBOX_SHADER_ASSET_GUID			 1025
#define DEFAULT_GRADIENT_SKYBOX_SHADER_ASSET_GUID		 1026
#define DEFAULT_CUBE_SKYBOX_MATERIAL_ASSET_GUID			 1027
#define DEFAULT_GRADIENT_SKYBOX_MATERIAL_ASSET_GUID		 1028
#define DEFAULT_LIT_SHADER_ASSET_GUID					 1029
#define DEFAULT_OBJECT_UNLIT_SHADER_ASSET_GUID			 1030
#define DEFAULT_OPAQUE_MATERIAL_ASSET_GUID				 1031
#define DEFAULT_OPAQUE_UNLIT_MATERIAL_ASSET_GUID		 1032
#define DEFAULT_TRANSPARENT_MATERIAL_ASSET_GUID			 1033
#define DEFAULT_TRANSPARENT_UNLIT_MATERIAL_ASSET_GUID	 1034
#define DEFAULT_GRID_DARK_TEXTURE_ASSET_GUID			 1035
#define DEFAULT_GRID_GREEN_TEXTURE_ASSET_GUID			 1036
#define DEFAULT_GRID_LIGHT_TEXTURE_ASSET_GUID			 1037
#define DEFAULT_GRID_ORANGE_TEXTURE_ASSET_GUID			 1038
#define DEFAULT_GRID_PURPLE_TEXTURE_ASSET_GUID			 1039
#define DEFAULT_GRID_RED_TEXTURE_ASSET_GUID				 1040
#define DEFAULT_SPRITE_LIT_SHADER_ASSET_GUID			 1041
#define DEFAULT_SPRITE_LIT_MATERIAL_ASSET_GUID			 1042
#define DEFAULT_SPRITE_UNLIT_SHADER_ASSET_GUID			 1043
#define DEFAULT_SPRITE_UNLIT_MATERIAL_ASSET_GUID		 1044
#define DEFAULT_PARTICLE_SHADER_ASSET_GUID				 1045
#define DEFAULT_PARTICLE_MATERIAL_ASSET_GUID			 1046
#define DEFAULT_MESH_PLANE_GUID							 1047
#define DEFAULT_GRID_MATERIAL_ASSET_GUID				 1048
#define DEFAULT_SPRITE_CIRCLE_ASSET_GUID				 1049
#define DEFAULT_LINE_SHADER_ASSET_GUID					 1050
#define DEFAULT_LINE_MATERIAL_ASSET_GUID				 1051
#define DEFAULT_GRID_DARK_MATERIAL_ASSET_GUID			 1052
#define DEFAULT_GRADIENT_DARK_SKYBOX_MATERIAL_ASSET_GUID 1053

#define DEFAULT_CANVAS_UI_SHADER_ASSET_GUID			1055
#define DEFAULT_CANVAS_UI_TEXT_SHADER_ASSET_GUID	1056
#define DEFAULT_CANVAS_UI_TEXTURE_SHADER_ASSET_GUID 1057

#define DEFAULT_DECAL_SHADER_ASSET_GUID	  1060
#define DEFAULT_DECAL_TEXTURE_ASSET_GUID  1061
#define DEFAULT_DECAL_MATERIAL_ASSET_GUID 1062

	class resource_manager_t;
	class istream_t;
	class ostream_t;
	class resource_file_system_t;

#define MAX_DEBUG_NAME_SIZE 128
#define MAX_SKELETON_BONES	192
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
		resource_handle_t handle;
		resource_type_e	  type;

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
