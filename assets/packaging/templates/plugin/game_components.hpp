#pragma once

#include <sfg/core/common/type_id.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/quat.hpp>
#include <sfg/core/math/vec2f.hpp>
#include <sfg/core/math/vec2u16.hpp>
#include <sfg/core/math/vec3f.hpp>
#include <sfg/core/math/vec4f.hpp>
#include <sfg/core/runtime/resources/resource_handle.hpp>
#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace game
{
	/*
		Example game components and reflected helper types.

		Requirements for any type registered in game_plugin_type_registry_t:
		- Must be trivially copyable (std::is_trivially_copyable_v<T>).
		- Must be standard layout (std::is_standard_layout_v<T>).
		- Must declare SFG_DEFINE_TYPE_ID(...) inside namespace sfg (see bottom of this file).
	*/

	using sfg::entity_guid_t;

	/// <summary>
	/// Example reflected enum displayed as a dropdown in the editor inspector.
	/// </summary>
	enum class example_mode_e : u32
	{
		idle,
		patrol,
		chase,
	};

	/// <summary>
	/// Example bitflag enum stored in a <c>u32</c> field and exposed via <see cref="sfg::reflected_value_type_e::bitmask"/>.
	/// </summary>
	enum class example_ability_e : u32
	{
		move = 1 << 0,
		jump = 1 << 1,
	};

	/// <summary>
	/// Example nested POD struct embedded directly inside a component or fixed-size array.
	/// </summary>
	struct example_settings_t
	{
		f32	 strength = 1.0f;
		bool enabled  = true;
	};

	/// <summary>
	/// Example variable-length inline array backed by fixed storage, compatible with <see cref="sfg::reflection_container_ops_t::sized_array_ops"/>.
	/// </summary>
	struct example_integer_list_t
	{
		static inline constexpr size_t CAPACITY = 8;

		size_t count			= 3;
		i32	   values[CAPACITY] = {1, 2, 3};
	};

	/// <summary>
	/// Example ECS component demonstrating every supported reflected field kind:
	/// primitives, fixed strings, math types, enums, bitmasks, nested structs, entity/resource references, and fixed/sized arrays.
	/// </summary>
	struct component_example_t
	{
		static inline constexpr size_t SAMPLE_COUNT = 4;
		static inline constexpr size_t PRESET_COUNT = 2;

		example_integer_list_t integers				 = {};
		u64					   unsigned_64			 = 64;
		i64					   signed_64			 = -64;
		entity_guid_t		   target				 = sfg::NULL_ENTITY_GUID;
		sfg::resource_handle_t mesh					 = sfg::NULL_RESOURCE_HANDLE;
		sfg::quat_t			   rotation				 = sfg::quat_t::identity;
		sfg::vec4f_t		   vector_4				 = sfg::vec4f_t::zero;
		sfg::color_t		   tint					 = sfg::color_t::white;
		sfg::vec3f_t		   vector_3				 = sfg::vec3f_t::zero;
		sfg::vec2f_t		   vector_2				 = sfg::vec2f_t::zero;
		example_settings_t	   settings				 = {};
		example_settings_t	   presets[PRESET_COUNT] = {};
		i32					   samples[SAMPLE_COUNT] = {10, 20, 30, 40};
		u32					   unsigned_32			 = 32;
		i32					   signed_32			 = -32;
		f32					   amount				 = 0.5f;
		example_mode_e		   mode					 = example_mode_e::idle;
		u32					   abilities			 = static_cast<u32>(example_ability_e::move);
		sfg::vec2u16_t		   grid					 = sfg::vec2u16_t::zero;
		u16					   unsigned_16			 = 16;
		i16					   signed_16			 = -16;
		u8					   unsigned_8			 = 8;
		i8					   signed_8				 = -8;
		bool				   enabled				 = true;
		char				   label[64]			 = "Example";
	};
}

// Every reflected enum, nested struct, and ECS component must define its stable type ID in namespace sfg.
namespace sfg
{
	SFG_DEFINE_TYPE_ID(game::example_mode_e);
	SFG_DEFINE_TYPE_ID(game::example_settings_t);
	SFG_DEFINE_TYPE_ID(game::component_example_t);
}
