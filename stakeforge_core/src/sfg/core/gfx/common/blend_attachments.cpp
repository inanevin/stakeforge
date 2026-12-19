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

#include "core/gfx/common/blend_attachments.hpp"
#include "core/gfx/common/shader_description.hpp"

namespace sfg
{
	color_blend_attachment_t blend_attachments_t::get_none()
	{
		return {
			.blend_enabled	  = false,
			.color_comp_flags = ccf_rgba,
		};
	}

	color_blend_attachment_t blend_attachments_t::get_alpha_blend()
	{
		return {
			.blend_enabled			= true,
			.src_color_blend_factor = blend_factor_e::src_alpha,
			.dst_color_blend_factor = blend_factor_e::one_minus_src_alpha,
			.color_blend_op			= blend_op_e::add,
			.src_alpha_blend_factor = blend_factor_e::one,
			.dst_alpha_blend_factor = blend_factor_e::one_minus_src_alpha,
			.alpha_blend_op			= blend_op_e::add,
			.color_comp_flags		= ccf_rgba,
		};
	}

	color_blend_attachment_t blend_attachments_t::get_lcd_text()
	{
		return get_premultiplied_alpha();
	}

	color_blend_attachment_t blend_attachments_t::get_premultiplied_alpha()
	{
		return {
			.blend_enabled			= true,
			.src_color_blend_factor = blend_factor_e::one,
			.dst_color_blend_factor = blend_factor_e::one_minus_src_alpha,
			.color_blend_op			= blend_op_e::add,
			.src_alpha_blend_factor = blend_factor_e::one,
			.dst_alpha_blend_factor = blend_factor_e::one_minus_src_alpha,
			.alpha_blend_op			= blend_op_e::add,
			.color_comp_flags		= ccf_rgba,
		};
	}

	color_blend_attachment_t blend_attachments_t::get_additive()
	{
		return {
			.blend_enabled			= true,
			.src_color_blend_factor = blend_factor_e::src_alpha,
			.dst_color_blend_factor = blend_factor_e::one,
			.color_blend_op			= blend_op_e::add,
			.src_alpha_blend_factor = blend_factor_e::zero,
			.dst_alpha_blend_factor = blend_factor_e::one,
			.alpha_blend_op			= blend_op_e::add,
			.color_comp_flags		= ccf_rgba,
		};
	}

	color_blend_attachment_t blend_attachments_t::get_multiply()
	{
		return {
			.blend_enabled			= true,
			.src_color_blend_factor = blend_factor_e::dst_color,
			.dst_color_blend_factor = blend_factor_e::zero,
			.color_blend_op			= blend_op_e::add,
			.src_alpha_blend_factor = blend_factor_e::dst_alpha,
			.dst_alpha_blend_factor = blend_factor_e::zero,
			.alpha_blend_op			= blend_op_e::add,
			.color_comp_flags		= ccf_rgba,
		};
	}

	color_blend_attachment_t blend_attachments_t::get_screen()
	{
		return {
			.blend_enabled			= true,
			.src_color_blend_factor = blend_factor_e::one,
			.dst_color_blend_factor = blend_factor_e::one_minus_src_color,
			.color_blend_op			= blend_op_e::add,
			.src_alpha_blend_factor = blend_factor_e::one,
			.dst_alpha_blend_factor = blend_factor_e::one_minus_src_alpha,
			.alpha_blend_op			= blend_op_e::add,
			.color_comp_flags		= ccf_rgba,
		};
	}
}
