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

#include "editor/world/editor_world_view_settings.hpp"

#include <sfg/core/reflection/reflection_registry.hpp>

namespace sfg
{
	editor_world_view_settings_reflection_t g_reflect_editor_world_view_settings = {};

	editor_world_view_settings_reflection_t::editor_world_view_settings_reflection_t()
	{
		reflection_registry_t& registry = reflection_registry_t::get();

		registry.register_type({
			.name		  = "editor_framing_aspect_e",
			.display_name = "Aspect Frame",
			.fields =
				{
					{.name = "none", .display_name = "None"},
					{.name = "aspect_16_9", .display_name = "16:9"},
					{.name = "aspect_16_10", .display_name = "16:10"},
					{.name = "aspect_239_1", .display_name = "2.39:1 (Scope)"},
					{.name = "aspect_4_3", .display_name = "4:3"},
					{.name = "aspect_1_1", .display_name = "1:1"},
				},
			.type_id   = type_id_t<editor_framing_aspect_e>::value,
			.size	   = sizeof(editor_framing_aspect_e),
			.alignment = alignof(editor_framing_aspect_e),
			.flags	   = reflected_type_flag_enum,
		});

		registry.register_type({
			.name		  = "editor_framing_guides_settings_t",
			.display_name = "Framing Guides",
			.fields =
				{
					{
						.name		  = "aspect",
						.display_name = "Aspect Frame",
						.sub_type_id  = type_id_t<editor_framing_aspect_e>::value,
						.offset		  = offsetof(editor_framing_guides_settings_t, aspect),
						.size		  = sizeof(editor_framing_aspect_e),
						.flags		  = reflected_field_flag_no_ui,
						.type		  = reflected_value_type_e::u8,
					},
					{
						.name			   = "mask_opacity",
						.display_name	   = "Mask Opacity",
						.offset			   = offsetof(editor_framing_guides_settings_t, mask_opacity),
						.size			   = sizeof(f32),
						.flags			   = reflected_field_flag_clamped,
						.min_clamp		   = 0.0f,
						.max_clamp		   = 1.0f,
						.clamp_granularity = 0.05f,
						.type			   = reflected_value_type_e::f32,
					},
					{
						.name		  = "rule_of_thirds",
						.display_name = "Rule of Thirds",
						.offset		  = offsetof(editor_framing_guides_settings_t, rule_of_thirds),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "crosshair",
						.display_name = "Center Crosshair",
						.offset		  = offsetof(editor_framing_guides_settings_t, crosshair),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "safe_frames",
						.display_name = "Safe Frames",
						.tooltip	  = "Shows 90% action-safe and 80% title-safe inner margins.",
						.offset		  = offsetof(editor_framing_guides_settings_t, safe_frames),
						.size		  = sizeof(bool),
						.type		  = reflected_value_type_e::boolean,
					},
				},
			.type_id   = type_id_t<editor_framing_guides_settings_t>::value,
			.size	   = sizeof(editor_framing_guides_settings_t),
			.alignment = alignof(editor_framing_guides_settings_t),
		});

		registry.register_type({
			.name		  = "editor_world_view_settings_t",
			.display_name = "World View Settings",
			.fields =
				{
					{.name				= "grid_scale",
					 .display_name		= "Grid Scale",
					 .offset			= offsetof(editor_world_view_settings_t, grid_scale),
					 .size				= sizeof(f32),
					 .flags				= reflected_field_flag_clamped,
					 .min_clamp			= 0.01f,
					 .max_clamp			= 100.0f,
					 .clamp_granularity = 0.1f,
					 .type				= reflected_value_type_e::f32},
					{.name				= "snap_translate",
					 .display_name		= "Snap Translate",
					 .offset			= offsetof(editor_world_view_settings_t, snap_translate),
					 .size				= sizeof(f32),
					 .flags				= reflected_field_flag_clamped,
					 .min_clamp			= 0.0f,
					 .max_clamp			= 100.0f,
					 .clamp_granularity = 1.0f,
					 .type				= reflected_value_type_e::f32},
					{.name				= "snap_rotate",
					 .display_name		= "Snap Rotate",
					 .offset			= offsetof(editor_world_view_settings_t, snap_rotate),
					 .size				= sizeof(f32),
					 .flags				= reflected_field_flag_clamped,
					 .min_clamp			= 0.0f,
					 .max_clamp			= 100.0f,
					 .clamp_granularity = 1.0f,
					 .type				= reflected_value_type_e::f32},
					{.name				= "snap_scale",
					 .display_name		= "Snap Scale",
					 .offset			= offsetof(editor_world_view_settings_t, snap_scale),
					 .size				= sizeof(f32),
					 .flags				= reflected_field_flag_clamped,
					 .min_clamp			= 0.0f,
					 .max_clamp			= 100.0f,
					 .clamp_granularity = 1.0f,
					 .type				= reflected_value_type_e::f32},
					{
						.name			   = "camera_speed",
						.display_name	   = "Camera Speed",
						.tooltip		   = "Fly camera movement speed in world units per second. Hold Shift to boost it.",
						.offset			   = offsetof(editor_world_view_settings_t, camera_speed),
						.size			   = sizeof(f32),
						.flags			   = reflected_field_flag_clamped,
						.min_clamp		   = editor_world_view_settings_t::CAMERA_SPEED_MIN,
						.max_clamp		   = editor_world_view_settings_t::CAMERA_SPEED_MAX,
						.clamp_granularity = 0.1f,
						.type			   = reflected_value_type_e::f32,
					},
					{
						.name			   = "camera_pan_multiplier",
						.display_name	   = "Pan Multiplier",
						.tooltip		   = "Multiplier for Shift + left-drag panning in fly and orbit cameras.",
						.offset			   = offsetof(editor_world_view_settings_t, camera_pan_multiplier),
						.size			   = sizeof(f32),
						.flags			   = reflected_field_flag_clamped,
						.min_clamp		   = 0.0f,
						.max_clamp		   = 100.0f,
						.clamp_granularity = 0.1f,
						.type			   = reflected_value_type_e::f32,
					},
					{
						.name			   = "camera_wheel_speed",
						.display_name	   = "Fly Camera Wheel Speed",
						.tooltip		   = "World units moved along the view direction per mouse wheel step. Only affects the fly camera.",
						.offset			   = offsetof(editor_world_view_settings_t, camera_wheel_speed),
						.size			   = sizeof(f32),
						.flags			   = reflected_field_flag_clamped,
						.min_clamp		   = 0.0f,
						.max_clamp		   = 100.0f,
						.clamp_granularity = 0.1f,
						.type			   = reflected_value_type_e::f32,
					},
					{
						.name		  = "snapping_enabled",
						.display_name = "Snapping",
						.offset		  = offsetof(editor_world_view_settings_t, snapping_enabled),
						.size		  = sizeof(bool),
						.flags		  = reflected_field_flag_no_ui,
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "grid_enabled",
						.display_name = "Grid",
						.offset		  = offsetof(editor_world_view_settings_t, grid_enabled),
						.size		  = sizeof(bool),
						.flags		  = reflected_field_flag_no_ui,
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "aabb_enabled",
						.display_name = "AABB",
						.offset		  = offsetof(editor_world_view_settings_t, aabb_enabled),
						.size		  = sizeof(bool),
						.flags		  = reflected_field_flag_no_ui,
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "physics_debug_enabled",
						.display_name = "Physics Debug",
						.offset		  = offsetof(editor_world_view_settings_t, physics_debug_enabled),
						.size		  = sizeof(bool),
						.flags		  = reflected_field_flag_no_ui,
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "perf_metrics_enabled",
						.display_name = "Performance Metrics",
						.offset		  = offsetof(editor_world_view_settings_t, perf_metrics_enabled),
						.size		  = sizeof(bool),
						.flags		  = reflected_field_flag_no_ui,
						.type		  = reflected_value_type_e::boolean,
					},
					{
						.name		  = "framing_guides",
						.display_name = "Framing Guides",
						.sub_type_id  = type_id_t<editor_framing_guides_settings_t>::value,
						.offset		  = offsetof(editor_world_view_settings_t, framing_guides),
						.size		  = sizeof(editor_framing_guides_settings_t),
						.flags		  = reflected_field_flag_no_ui,
						.type		  = reflected_value_type_e::object,
					},
				},
			.type_id   = type_id_t<editor_world_view_settings_t>::value,
			.size	   = sizeof(editor_world_view_settings_t),
			.alignment = alignof(editor_world_view_settings_t),
		});
	}
}
