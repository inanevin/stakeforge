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

#include "editor/editor_exports.hpp"

#include <sfg/core/common/size_definitions.hpp>
#include <sfg/core/math/color.hpp>
#include <sfg/core/math/color_utils.hpp>
#include <sfg/core/math/vec4f.hpp>

namespace sfg
{
	struct SFG_EDITOR_API editor_theme_t
	{
		inline static editor_theme_t& get()
		{
			static editor_theme_t instance = {};

			return instance;
		}

		vec4f_t color_frame_dark   = color_utils_t::srgb_to_linear(color_t::from255(5, 5, 5, 255.0f)).to_vector();
		vec4f_t color_frame		   = color_utils_t::srgb_to_linear(color_t::from255(14, 14, 14, 255.0f)).to_vector();
		vec4f_t color_frame_light  = color_utils_t::srgb_to_linear(color_t::from255(20, 20, 20, 255.0f)).to_vector();
		vec4f_t color_panel		   = color_utils_t::srgb_to_linear(color_t::from255(28, 28, 28, 255.0f)).to_vector();
		vec4f_t color_panel_light  = color_utils_t::srgb_to_linear(color_t::from255(38.0f, 38.0f, 38.0f, 255.0f)).to_vector();
		vec4f_t color_panel_light1 = color_utils_t::srgb_to_linear(color_t::from255(55.0f, 55.0f, 55.0f, 255.0f)).to_vector();
		vec4f_t color_panel_light2 = color_utils_t::srgb_to_linear(color_t::from255(80.0f, 80.0f, 80.0f, 255.0f)).to_vector();
		vec4f_t color_light		   = color_utils_t::srgb_to_linear(color_t::from255(48.0f, 48.0f, 48.0f, 255.0f)).to_vector();

		vec4f_t color_text2			= color_utils_t::srgb_to_linear(color_t::from255(107.0f, 107.0f, 107.0f, 255.0f)).to_vector();
		vec4f_t color_text1			= color_utils_t::srgb_to_linear(color_t::from255(143.0f, 143.0f, 143.0f, 255.0f)).to_vector();
		vec4f_t color_text_label	= color_utils_t::srgb_to_linear(color_t::from255(168.0f, 168.0f, 168.0f, 255.0f)).to_vector();
		vec4f_t color_text0			= color_utils_t::srgb_to_linear(color_t::from255(218.0f, 218.0f, 218.0f, 255.0f)).to_vector();
		vec4f_t color_text_disabled = color_text2;

		vec4f_t color_row_alt				 = color_utils_t::srgb_to_linear(color_t::from255(74.0f, 74.0f, 74.0f, 56.0f)).to_vector();
		vec4f_t color_row_border			 = color_utils_t::srgb_to_linear(color_t::from255(92.0f, 92.0f, 92.0f, 44.0f)).to_vector();
		vec4f_t color_tree_row_alt			 = color_utils_t::srgb_to_linear(color_t::from255(74.0f, 74.0f, 74.0f, 34.0f)).to_vector();
		vec4f_t color_tree_row_border		 = color_utils_t::srgb_to_linear(color_t::from255(92.0f, 92.0f, 92.0f, 26.0f)).to_vector();
		vec4f_t color_tree_selected_a		 = color_utils_t::srgb_to_linear(color_t::from255(151.0f, 0.0f, 119.0f, 82.0f)).to_vector();
		vec4f_t color_tree_selected_b		 = color_utils_t::srgb_to_linear(color_t::from255(91.0f, 0.0f, 72.0f, 42.0f)).to_vector();
		vec4f_t color_tree_selected_hover	 = color_utils_t::srgb_to_linear(color_t::from255(151.0f, 0.0f, 119.0f, 108.0f)).to_vector();
		vec4f_t color_tree_unfocused_a		 = color_utils_t::srgb_to_linear(color_t::from255(78.0f, 78.0f, 78.0f, 72.0f)).to_vector();
		vec4f_t color_tree_unfocused_b		 = color_utils_t::srgb_to_linear(color_t::from255(52.0f, 52.0f, 52.0f, 40.0f)).to_vector();
		vec4f_t color_slider_fill_a			 = color_utils_t::srgb_to_linear(color_t::from255(91.0f, 0.0f, 72.0f, 115.0f)).to_vector();
		vec4f_t color_slider_fill_b			 = color_utils_t::srgb_to_linear(color_t::from255(151.0f, 0.0f, 119.0f, 138.0f)).to_vector();
		vec4f_t color_fold_header_a			 = color_utils_t::srgb_to_linear(color_t::from255(66.0f, 22.0f, 56.0f, 255.0f)).to_vector();
		vec4f_t color_fold_header_b			 = color_utils_t::srgb_to_linear(color_t::from255(34.0f, 34.0f, 34.0f, 255.0f)).to_vector();
		vec4f_t color_fold_header_hover		 = color_utils_t::srgb_to_linear(color_t::from255(92.0f, 26.0f, 76.0f, 255.0f)).to_vector();
		vec4f_t color_fold_icon				 = color_utils_t::srgb_to_linear(color_t::from255(216.0f, 136.0f, 198.0f, 255.0f)).to_vector();
		vec4f_t color_subgroup_header		 = color_utils_t::srgb_to_linear(color_t::from255(33.0f, 33.0f, 33.0f, 255.0f)).to_vector();
		vec4f_t color_subgroup_body			 = color_utils_t::srgb_to_linear(color_t::from255(21.0f, 21.0f, 21.0f, 255.0f)).to_vector();
		vec4f_t color_subgroup_rail			 = color_utils_t::srgb_to_linear(color_t::from255(72.0f, 42.0f, 66.0f, 255.0f)).to_vector();
		vec4f_t color_button_accent_bg		 = color_utils_t::srgb_to_linear(color_t::from255(151.0f, 0.0f, 119.0f, 36.0f)).to_vector();
		vec4f_t color_button_accent_hover	 = color_utils_t::srgb_to_linear(color_t::from255(151.0f, 0.0f, 119.0f, 68.0f)).to_vector();
		vec4f_t color_button_accent_press	 = color_utils_t::srgb_to_linear(color_t::from255(91.0f, 0.0f, 72.0f, 92.0f)).to_vector();
		vec4f_t color_button_accent_outline	 = color_utils_t::srgb_to_linear(color_t::from255(180.0f, 0.0f, 119.0f, 145.0f)).to_vector();
		vec4f_t color_button_accent_text	 = color_utils_t::srgb_to_linear(color_t::from255(236.0f, 206.0f, 230.0f, 255.0f)).to_vector();
		vec4f_t color_button_warm_text		 = color_utils_t::srgb_to_linear(color_t::from255(255.0f, 198.0f, 153.0f, 255.0f)).to_vector();
		vec4f_t color_button_primary_a		 = color_utils_t::srgb_to_linear(color_t::from255(23.0f, 144.0f, 222.0f, 255.0f)).to_vector();
		vec4f_t color_button_primary_b		 = color_utils_t::srgb_to_linear(color_t::from255(10.0f, 112.0f, 181.0f, 255.0f)).to_vector();
		vec4f_t color_button_primary_hover	 = color_utils_t::srgb_to_linear(color_t::from255(46.0f, 166.0f, 242.0f, 255.0f)).to_vector();
		vec4f_t color_button_primary_press	 = color_utils_t::srgb_to_linear(color_t::from255(7.0f, 94.0f, 156.0f, 255.0f)).to_vector();
		vec4f_t color_button_primary_outline = color_utils_t::srgb_to_linear(color_t::from255(90.0f, 190.0f, 255.0f, 255.0f)).to_vector();
		vec4f_t color_icon_btn_accent_bg	 = color_utils_t::srgb_to_linear(color_t::from255(255.0f, 102.0f, 0.0f, 36.0f)).to_vector();
		vec4f_t color_icon_btn_accent_hover	 = color_utils_t::srgb_to_linear(color_t::from255(255.0f, 102.0f, 0.0f, 68.0f)).to_vector();
		vec4f_t color_icon_btn_accent_border = color_utils_t::srgb_to_linear(color_t::from255(255.0f, 102.0f, 0.0f, 120.0f)).to_vector();
		vec4f_t color_playhead_fill			 = color_utils_t::srgb_to_linear(color_t::from255(26.0f, 136.0f, 82.0f, 255.0f)).to_vector();
		vec4f_t color_playhead_tint			 = color_utils_t::srgb_to_linear(color_t::from255(90.0f, 210.0f, 125.0f, 18.0f)).to_vector();
		vec4f_t color_badge_accent_bg		 = color_utils_t::srgb_to_linear(color_t::from255(90.0f, 190.0f, 255.0f, 26.0f)).to_vector();
		vec4f_t color_badge_accent_border	 = color_utils_t::srgb_to_linear(color_t::from255(90.0f, 190.0f, 255.0f, 70.0f)).to_vector();
		vec4f_t color_picker_selected_bg	 = color_utils_t::srgb_to_linear(color_t::from255(7.0f, 131.0f, 214.0f, 52.0f)).to_vector();
		vec4f_t color_picker_selected_border = color_utils_t::srgb_to_linear(color_t::from255(90.0f, 190.0f, 255.0f, 150.0f)).to_vector();

		vec4f_t color_divider_dark	= color_frame;
		vec4f_t color_editor_border = color_utils_t::srgb_to_linear(color_t::from255(4, 4, 4, 255.0f)).to_vector();

		vec4f_t color_accent0_light	   = color_utils_t::srgb_to_linear(color_t::from255(180.0f, 0.0f, 119.0f, 255.0f)).to_vector();
		vec4f_t color_accent0		   = color_utils_t::srgb_to_linear(color_t::from255(151.0f, 0.0f, 119.0f, 255.0f)).to_vector();
		vec4f_t color_accent0_dim	   = color_utils_t::srgb_to_linear(color_t::from255(91.0f, 0.0f, 72.0f, 255.0f)).to_vector();
		vec4f_t color_accent1		   = color_utils_t::srgb_to_linear(color_t::from255(90, 190, 255, 255.0f)).to_vector();
		vec4f_t color_accent1_dim	   = color_utils_t::srgb_to_linear(color_t::from255(7, 131, 214, 200.0f)).to_vector();
		vec4f_t color_accent_green	   = color_utils_t::srgb_to_linear(color_t::from255(90.0f, 210.0f, 125.0f, 255.0f)).to_vector();
		vec4f_t color_accent_green_dim = color_utils_t::srgb_to_linear(color_t::from255(90.0f, 210.0f, 125.0f, 100.0f)).to_vector();
		vec4f_t color_accent2		   = color_utils_t::srgb_to_linear(color_t::from255(255.0f, 102.0f, 0.0f, 255.0f)).to_vector();
		vec4f_t color_accent2_dim	   = color_utils_t::srgb_to_linear(color_t::from255(255.0f, 102.0f, 0.0f, 125.0f)).to_vector();
		vec4f_t color_accent2_dark	   = color_utils_t::srgb_to_linear(color_t::from255(160.0f, 64.0f, 0.0f, 255.0f)).to_vector();
		vec4f_t color_highlight		   = color_utils_t::srgb_to_linear(color_t::from255(245.0f, 194.0f, 82.0f, 255.0f)).to_vector();
		vec4f_t color_accent_warn	   = color_utils_t::srgb_to_linear(color_t::from255(245.0f, 194.0f, 82.0f, 255.0f)).to_vector();
		vec4f_t color_accent_err	   = color_utils_t::srgb_to_linear(color_t::from255(214.0f, 65.0f, 57.0f, 255.0f)).to_vector();
		vec4f_t color_outline		   = color_utils_t::srgb_to_linear(color_t::from255(14.0f, 14.0f, 14.0f, 255.0f)).to_vector();
		vec4f_t color_outline_light	   = color_utils_t::srgb_to_linear(color_t::from255(45.f, 45.f, 45.f, 255.0f)).to_vector();

		sid_t font_default		 = "editor/resources/fonts/IBMPlexSans/IBMPlexSans-Regular.ttf"_hs;
		sid_t font_default_mono	 = "editor/resources/fonts/IBMPlex-Mono/IBMPlexMono-Regular.ttf"_hs;
		sid_t font_sfg			 = "editor/resources/fonts/Orbitron/static/Orbitron-Bold.ttf"_hs;
		sid_t font_title		 = "editor/resources/fonts/Play/Play-Regular.ttf"_hs;
		sid_t font_title_bold	 = "editor/resources/fonts/Play/Play-Bold.ttf"_hs;
		sid_t font_icons		 = "editor/resources/fonts/icons.ttf"_hs;
		sid_t shader_glitch_text = "shaders/editor/editor_ui_text_glitch.hlsl"_hs;
		sid_t shader_glitch_rect = "shaders/editor/editor_ui_glitch_rect.hlsl"_hs;

		f32 aa_thickness			 = 2.0f;
		f32 text_big_px_size		 = 15.0f;
		f32 text_default_px_size	 = 12.0f;
		f32 text_small_px_size		 = 10.0f;
		f32 text_med_title_px_size	 = 14.0f;
		f32 text_small_title_px_size = 10.0f;
		f32 icon_default_px_size	 = 12.0f;
		f32 item_area_height		 = 28.0f;
		f32 fold_header_height		 = 24.0f;
		f32 fold_accent_width		 = 3.0f;
		f32 tree_accent_width		 = 3.0f;
		f32 subgroup_rail_width		 = 2.0f;
		f32 input_accent_width		 = 3.0f;
		f32 slider_edge_width		 = 2.0f;
		f32 checkbox_size			 = 16.0f;
		f32 action_button_height	 = 26.0f;
		f32 item_height				 = 20.0f;
		f32 item_width				 = item_height * 5.0f;
		f32 item_spacing			 = 6.0f;
		f32 item_rounding			 = 2.0f;
		f32 indent_horizontal		 = 8.0f;
		f32 margin_horizontal		 = 8.0f;
		f32 margin_vertical			 = 4.0f;
		f32 outline_thickness		 = 1.0f;
		f32 divider_thickness		 = 1.0f;
		f32 border_thickness		 = 2.0f;
	};
}
