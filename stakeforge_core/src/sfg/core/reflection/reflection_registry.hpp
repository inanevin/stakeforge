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
#include "core/data/bitmask.hpp"
#include "core/data/span.hpp"
#include "core/data/vector.hpp"
#include "core/memory/text_allocator.hpp"
#include "core/vendor/nhlohmann/json_fwd.hpp"

namespace sfg
{
	class istream_t;
	class ostream_t;

#define REFLECTION_SUB_TYPE_IDENTIFIER_ENTITY_GUID			"reflection_subtype_entity_guid"_hs
#define REFLECTION_SUB_TYPE_IDENTIFIER_DIRECTORY			"reflection_subtype_directory"_hs
#define REFLECTION_SUB_TYPE_IDENTIFIER_PATH					"reflection_subtype_path"_hs
#define REFLECTION_SUB_TYPE_IDENTIFIER_COLLISION_LAYER		"reflection_subtype_collision_layer"_hs
#define REFLECTION_SUB_TYPE_IDENTIFIER_COLLISION_LAYER_MASK "reflection_subtype_collision_layer_mask"_hs

	/// <summary>
	/// Primitive or structural value category of a reflected field.
	/// </summary>
	enum class reflected_value_type_e : u8
	{
		invalid,
		f32,
		u64,
		i64,
		u32,
		i32,
		u16,
		i16,
		u8,
		i8,
		boolean,
		string,
		object,
		container,
		char_array,
		bitmask,
	};

	/// <summary>
	/// Named bit entry returned by a bitmask reflection provider for inspector display.
	/// </summary>
	struct bitmask_option_t
	{
		const char* name  = nullptr;
		u64			value = 0;
	};

	typedef u32 (*fn_bitmask_get_option_count)(void* user_data);
	typedef bitmask_option_t (*fn_bitmask_get_option)(u32 index, void* user_data);
	typedef const char* (*fn_bitmask_build_title)(u64 value, void* user_data);

	/// <summary>
	/// Callbacks supplying inspector option labels and summary titles for a <see cref="reflected_value_type_e::bitmask"/> field.
	/// </summary>
	struct bitmask_opts_t
	{
		fn_bitmask_get_option_count get_option_count_fn = nullptr;
		fn_bitmask_get_option		get_option_fn		= nullptr;
		fn_bitmask_build_title		build_title_fn		= nullptr;
		void*						user_data			= nullptr;
	};

	/// <summary>
	/// Bit flags controlling inspector visibility, serialization, and numeric clamping for a reflected field.
	/// </summary>
	enum reflected_field_flags_e
	{
		reflected_field_flag_none			  = 1 << 0,
		reflected_field_flag_no_ui			  = 1 << 1,
		reflected_field_flag_no_serialization = 1 << 2,
		reflected_field_flag_clamped		  = 1 << 3,
	};

	typedef u8* (*fn_container_get_element_ptr)(void* obj, u32 index);
	typedef u8* (*fn_container_add_element_ptr)(void* obj);
	typedef size_t (*fn_container_get_element_size)(const void* obj);
	typedef void (*fn_container_reset)(void* obj);
	typedef void (*fn_container_remove_index)(void* obj, u32 index);

	/// <summary>
	/// Underlying storage layout of a reflected container field.
	/// </summary>
	enum class reflected_container_storage_e : u8
	{
		dynamic,
		fixed_array,
		sized_array,
	};

	/// <summary>
	/// Type-erased element access and mutation callbacks for a reflected container field.
	/// Prefer constructing instances via <see cref="reflection_container_ops_t"/> helpers.
	/// </summary>
	struct reflected_field_container_ops_t
	{
		fn_container_add_element_ptr  add_element_ptr_fn  = nullptr;
		fn_container_reset			  reset_fn			  = nullptr;
		fn_container_remove_index	  remove_index_fn	  = nullptr;
		fn_container_get_element_ptr  get_element_ptr_fn  = nullptr;
		fn_container_get_element_size get_element_size_fn = nullptr;
		reflected_value_type_e		  element_value_type  = reflected_value_type_e::invalid;
		sid_t						  element_sub_type_id = 0;
		size_t						  element_value_size  = 0;
		u32							  element_offset	  = 0;
		u32							  count_offset		  = 0;
		u32							  capacity			  = 0;
		reflected_container_storage_e storage			  = reflected_container_storage_e::dynamic;
	};

	typedef void (*fn_field_custom_to_stream)(void* obj, void* user_data, ostream_t& out_stream);
	typedef void (*fn_field_custom_to_json)(void* obj, void* user_data, nlohmann::json& out_json);
	typedef void (*fn_field_custom_from_stream)(void* obj, void* user_data, istream_t& in_stream);
	typedef void (*fn_field_custom_from_json)(void* obj, void* user_data, const nlohmann::json& in_json);

	/// <summary>
	/// Optional per-field binary and JSON serialization overrides invoked instead of generic reflection serialization.
	/// </summary>
	struct reflected_field_custom_serialization_t
	{
		fn_field_custom_to_stream	to_stream_fn   = nullptr;
		fn_field_custom_to_json		to_json_fn	   = nullptr;
		fn_field_custom_from_stream from_stream_fn = nullptr;
		fn_field_custom_from_json	from_json_fn   = nullptr;
	};

	/// <summary>
	/// Comparison mode used by <see cref="reflected_field_ui_definition_t"/> to conditionally show or hide an inspector field based on a sibling field's value.
	/// </summary>
	enum class reflected_field_dependency_type_e : u8
	{
		show_if_equals,
		show_if_not_equal,
	};

	/// <summary>
	/// Inspector clamping and conditional visibility rules for a reflected field.
	/// </summary>
	struct reflected_field_ui_definition_t
	{
		f32 min_clamp		  = 0.0f;
		f32 max_clamp		  = 0.0f;
		f32 clamp_granularity = 0.1f;
		/// <summary><see cref="sid_t"/> of a sibling field whose value controls whether this field is displayed (<c>0</c> = always visible).</summary>
		sid_t							  dependency_field			 = 0;
		u32								  dependency_value			 = 0;
		reflected_field_dependency_type_e dependency_type			 = reflected_field_dependency_type_e::show_if_equals;
		sid_t							  secondary_dependency_field = 0;
		u32								  secondary_dependency_value = 0;
		reflected_field_dependency_type_e secondary_dependency_type	 = reflected_field_dependency_type_e::show_if_equals;
	};

	/// <summary>
	/// Stored runtime reflection metadata for a single field inside <see cref="reflection_registry_t"/>.
	/// </summary>
	struct reflected_field_t
	{
		reflected_field_container_ops_t		   container_ops		= {};
		reflected_field_custom_serialization_t custom_serialization = {};
		reflected_field_ui_definition_t		   ui_definition		= {};
		const char*							   name					= nullptr;
		const char*							   display_name			= nullptr;
		const char*							   tooltip				= nullptr;
		sid_t								   field_identifier		= 0;
		sid_t								   sub_type_id			= 0;
		sid_t								   filter_type_id		= 0;
		size_t								   offset				= 0;
		size_t								   size					= 0;
		bitmask32							   flags				= 0;
		reflected_value_type_e				   value_type			= reflected_value_type_e::invalid;
	};

	/// <summary>
	/// Input descriptor used to declare a field on a <see cref="reflected_type_descriptor_t"/>.
	/// </summary>
	struct reflected_field_descriptor_t
	{
		reflected_field_container_ops_t		   container_ops		= {};
		reflected_field_custom_serialization_t custom_serialization = {};
		/// <summary>Inspector dependency settings. Note: <c>min_clamp</c>, <c>max_clamp</c>, and <c>clamp_granularity</c> are overwritten from the top-level fields on this struct during registration.</summary>
		reflected_field_ui_definition_t ui_definition = {};
		const char*						name		  = "";
		const char*						display_name  = nullptr;
		const char*						tooltip		  = "";
		/// <summary>Stable field identifier; automatically hashed from <see cref="name"/> if left as <c>0</c>.</summary>
		sid_t field_identifier = 0;
		/// <summary>Referenced nested type ID, enum type ID, resource subtype, or <c>REFLECTION_SUB_TYPE_IDENTIFIER_*</c> semantic tag.</summary>
		sid_t sub_type_id = 0;
		/// <summary>Optional secondary filter type ID (e.g., component filter on entity references).</summary>
		sid_t				   filter_type_id	 = 0;
		size_t				   offset			 = 0;
		size_t				   size				 = 0;
		bitmask32			   flags			 = 0;
		f32					   min_clamp		 = 0.0f;
		f32					   max_clamp		 = 0.0f;
		f32					   clamp_granularity = 0.1f;
		reflected_value_type_e type				 = reflected_value_type_e::invalid;
		reflected_value_type_e sub_type			 = reflected_value_type_e::invalid;
	};

	/// <summary>
	/// Bit flags categorizing a reflected type (ECS component, resource, enum, inspector/serialization exclusions).
	/// </summary>
	enum reflected_type_flags_e
	{
		reflected_type_flag_component		 = 1 << 0,
		reflected_type_flag_resource		 = 1 << 1,
		reflected_type_flag_no_ui			 = 1 << 3,
		reflected_type_flag_no_serialization = 1 << 4,
		reflected_type_flag_enum			 = 1 << 5,
		reflected_type_flag_system_component = 1 << 6,
		reflected_type_flag_tag_component	 = 1 << 7,
		reflected_type_flag_renderable		 = 1 << 8,
	};

	/// <summary>
	/// Identifies whether a reflected type is registered by engine core or a hot-reloadable game plugin.
	/// </summary>
	enum class reflection_owner_e : u8
	{
		engine,
		game_plugin,
	};

	/// <summary>
	/// Half-open index range <c>[start, end)</c> into <see cref="reflection_registry_t::get_field"/>.
	/// Indices with the high bit (<c>0x80000000</c>) set refer to game-plugin fields.
	/// </summary>
	struct reflected_field_span_t
	{
		u32 start = 0;
		u32 end	  = 0;
	};

	typedef void (*fn_default_init)(void* obj);

	/// <summary>
	/// Stored runtime reflection metadata for a registered type inside <see cref="reflection_registry_t"/>.
	/// </summary>
	struct reflected_type_t
	{
		reflected_field_span_t fields		   = {};
		bitmask_opts_t		   bitmask_opts	   = {};
		const char*			   name			   = nullptr;
		const char*			   display_name	   = nullptr;
		const char*			   category		   = nullptr;
		const char*			   tooltip		   = nullptr;
		char				   icon[8]		   = {};
		fn_default_init		   default_init_fn = nullptr;
		sid_t				   type_id		   = 0;
		size_t				   size			   = 0;
		size_t				   alignment	   = 0;
		bitmask32			   flags		   = 0;
		reflection_owner_e	   owner		   = reflection_owner_e::engine;
	};

	/// <summary>
	/// Input descriptor passed to <see cref="plugin_type_schema_t::register_type"/> or <see cref="reflection_registry_t::register_type"/> to declare a reflected type.
	/// </summary>
	struct reflected_type_descriptor_t
	{
		const char* name		 = "";
		const char* display_name = nullptr;
		const char* category	 = nullptr;
		const char* tooltip		 = "";
		/// <summary>Optional UTF-8 icon glyph (e.g., from <c>reflection_icons.hpp</c>).</summary>
		char								   icon[8]		   = {};
		fn_default_init						   default_init_fn = nullptr;
		vector_t<reflected_field_descriptor_t> fields;
		bitmask_opts_t						   bitmask_opts = {};
		sid_t								   type_id		= 0;
		size_t								   size			= 0;
		size_t								   alignment	= 0;
		bitmask32							   flags		= 0;
		reflection_owner_e					   owner		= reflection_owner_e::engine;
	};

	/// <summary>
	/// Process-wide reflection registry storing engine and game-plugin type metadata and driving generic binary/JSON serialization.
	/// Game plugins should register types through <see cref="plugin_type_schema_t::register_type"/> rather than mutating this registry directly.
	/// </summary>
	class SFG_API reflection_registry_t
	{
	public:
		// size_t reflected as u64 from most users atm.
		static_assert(sizeof(size_t) == sizeof(u64));
		static inline constexpr u32 PLUGIN_TYPE_CAPACITY  = 1024;
		static inline constexpr u32 PLUGIN_FIELD_CAPACITY = 8192;
		static inline constexpr u32 PLUGIN_TEXT_CAPACITY  = 256 * 1024;

		/// <summary>Returns the process-wide <see cref="reflection_registry_t"/> singleton.</summary>
		static inline reflection_registry_t& get()
		{
			static reflection_registry_t instance = {};

			return instance;
		}

		reflection_registry_t();
		~reflection_registry_t();

		/// <summary>[Engine Internal] Allocates internal type/field/text storage pools. Managed by the engine runtime.</summary>
		void init();

		/// <summary>[Engine Internal] Tears down reflection storage pools. Managed by the engine runtime.</summary>
		void uninit();

		/// <summary>
		/// Serializes an instance <paramref name="obj"/> of reflected type <paramref name="type_id"/> into binary <paramref name="out_stream"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if the type is not found or a field fails to serialize.</returns>
		bool type_to_stream(sid_t type_id, void* obj, void* user_data, ostream_t& out_stream);

		/// <summary>
		/// Serializes an instance <paramref name="obj"/> of reflected type <paramref name="type_id"/> into <paramref name="out_json"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if the type is not found or a field fails to serialize.</returns>
		bool type_to_json(sid_t type_id, void* obj, void* user_data, nlohmann::json& out_json);

		/// <summary>
		/// Deserializes an instance <paramref name="obj"/> of reflected type <paramref name="type_id"/> from binary <paramref name="in_stream"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if the type is not found or a field fails to deserialize.</returns>
		bool type_from_stream(sid_t type_id, void* obj, void* user_data, istream_t& in_stream);

		/// <summary>
		/// Deserializes an instance <paramref name="obj"/> of reflected type <paramref name="type_id"/> from <paramref name="in_json"/>.
		/// </summary>
		/// <returns><c>true</c> on success; <c>false</c> if the type is not found or a field fails to deserialize.</returns>
		bool type_from_json(sid_t type_id, void* obj, void* user_data, const nlohmann::json& in_json);

		/// <summary>
		/// [Engine Internal] Default-initializes uninitialized memory at <paramref name="obj"/> using the registered <c>default_init_fn</c> (or zero-fills if none).
		/// </summary>
		void initialize_type(sid_t type_id, void* obj) const;

		/// <summary>[Engine Internal] Clears all currently registered game-plugin types, fields, and text storage during plugin unload/reload.</summary>
		void remove_plugin_types();

		/// <summary>Looks up a registered engine or game-plugin type by <paramref name="type_id"/>, or returns <c>nullptr</c> if not found.</summary>
		const reflected_type_t* find_type(sid_t type_id) const;

		/// <summary>Resolves a field index from <see cref="reflected_type_t::fields"/> (handling both engine and game-plugin field spans).</summary>
		const reflected_field_t* get_field(u32 index) const;

		/// <summary>Returns all registered engine-owned reflected types.</summary>
		inline const vector_t<reflected_type_t>& get_types() const
		{
			return _types;
		}

		/// <summary>[Engine Internal] Registers a type descriptor directly into the engine or game-plugin table. Game plugins should use <see cref="plugin_type_schema_t::register_type"/>.</summary>
		void register_type(const reflected_type_descriptor_t& descriptor);

		/// <summary>Returns all currently registered game-plugin reflected types.</summary>
		const vector_t<reflected_type_t>& get_game_plugin_types() const
		{
			return _game_plugin_types;
		}

		/// <summary>[Engine Internal] Convenience wrapper registering an engine-owned reflected type <typeparamref name="T"/>.</summary>
		template <typename T> void register_type(const char* name, const char* tooltip, bitmask32 flags, const vector_t<reflected_field_descriptor_t>& fields)
		{
			const reflected_type_descriptor_t desc = {
				.name	   = name,
				.tooltip   = tooltip,
				.fields	   = fields,
				.type_id   = type_id_t<T>::value,
				.size	   = sizeof(T),
				.alignment = alignof(T),
				.flags	   = flags,
			};

			register_type(desc);
		}

	private:
		void type_field_to_stream(sid_t type_id, sid_t field_id, void* obj, void* user_data, ostream_t& out_stream);
		bool type_field_to_json(sid_t type_id, sid_t field_id, void* obj, void* user_data, nlohmann::json& out_json);
		void type_field_from_stream(sid_t type_id, sid_t field_id, void* obj, void* user_data, istream_t& in_stream);
		bool type_field_from_json(sid_t type_id, sid_t field_id, void* obj, void* user_data, const nlohmann::json& in_json);

		vector_t<reflected_type_t>	_game_plugin_types			= {};
		vector_t<reflected_field_t> _game_plugin_fields			= {};
		text_allocator_t			_game_plugin_text_allocator = {};
		vector_t<reflected_type_t>	_types;
		vector_t<reflected_field_t> _fields;
		text_allocator_t			_text_allocator = {};
	};
}
