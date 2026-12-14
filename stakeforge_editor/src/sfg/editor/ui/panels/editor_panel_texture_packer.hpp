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

#include "editor/ui/panels/editor_panel.hpp"
#include "editor/ui/widgets/editor_widget_button.hpp"
#include "editor/ui/widgets/editor_widget_checkbox.hpp"
#include "editor/ui/widgets/editor_widget_fold.hpp"
#include "editor/ui/widgets/editor_widget_input_field.hpp"
#include "editor/ui/widgets/editor_widgets_dropdown.hpp"
#include "editor/ui/widgets/editor_widgets_misc.hpp"
#include "editor/ui/widgets/editor_widgets_scrollbar.hpp"
#include <sfg/core/data/string.hpp>
#include <sfg/core/math/vec2i16.hpp>
#include <sfg/core/math/vec2u16.hpp>
#include <sfg/core/runtime/resources/texture_compression.hpp>

namespace sfg
{
	struct editor_payload_t;
	enum class editor_notification_severity_e : u8;

	namespace ui
	{
		class input_router_t;
		class paint_layer_t;
		class vg_canvas_t;
		enum class mouse_button_e : u8;
	}

	class SFG_EDITOR_API editor_panel_texture_packer_t final : public editor_panel_t
	{
	public:
		static constexpr u32 CHANNEL_COUNT = 4;

		editor_panel_texture_packer_t();
		~editor_panel_texture_packer_t() override											 = default;
		editor_panel_texture_packer_t(const editor_panel_texture_packer_t& other)			 = delete;
		editor_panel_texture_packer_t& operator=(const editor_panel_texture_packer_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		void init(ui::ui_context& ui, ui::widget_id_t parent) override;
		void uninit() override;

	private:
		enum class source_channel_e : u8
		{
			r,
			g,
			b,
			a,
			luma,
		};

		enum class resolution_mode_e : u8
		{
			auto_max,
			res_256,
			res_512,
			res_1024,
			res_2048,
			res_4096,
		};

		enum class output_channels_e : u8
		{
			rgb,
			rgba,
		};

		struct channel_slot_t
		{
			editor_panel_texture_packer_t* panel		   = nullptr;
			editor_input_field_t		   source_input	   = {};
			editor_dropdown_t			   src_dropdown	   = {};
			editor_checkbox_t			   invert_checkbox = {};
			editor_input_field_t		   fill_input	   = {};
			string_t					   source_path	   = {};
			string_t					   display_text	   = {};
			ui::widget_id_t				   root			   = NULL_WIDGET;
			ui::widget_id_t				   res_label	   = NULL_WIDGET;
			ui::widget_id_t				   browse_button   = NULL_WIDGET;
			ui::widget_id_t				   clear_button	   = NULL_WIDGET;
			ui::widget_id_t				   src_controls	   = NULL_WIDGET;
			ui::widget_id_t				   fill_controls   = NULL_WIDGET;
			vec2u16_t					   source_size	   = vec2u16_t::zero;
			f32							   fill_value	   = 1.0f;
			source_channel_e			   source_channel  = source_channel_e::r;
			u8							   invert		   = 0;
			u8							   channel_index   = 0;
			bool						   has_source	   = false;
		};

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		void	  init_channel_slot(ui::ui_context& ui, ui::widget_id_t parent, u8 index);
		void	  refresh_channel_ui(u8 index);
		void	  refresh_size_warning();
		void	  assign_channel_file(u8 index, const char* full_path, const char* display_override = nullptr);
		void	  clear_channel(u8 index);
		void	  reset_all();
		void	  pack_and_create();
		void	  push_notification(const char* message, editor_notification_severity_e severity) const;
		bool	  resolve_output_folder(string_t& out_relative_to_assets, string_t& out_full_dir) const;
		vec2u16_t resolve_target_resolution() const;

		// -----------------------------------------------------------------------------
		// handlers
		// -----------------------------------------------------------------------------

		static void on_channel_browse_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_channel_clear_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_channel_path_submitted(void* user_data);
		static u16	get_channel_source(void* user_data);
		static void on_channel_source_selected(u16 value, void* user_data);
		static void on_output_folder_browse_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_output_folder_submitted(void* user_data);
		static u16	get_resolution_mode(void* user_data);
		static void on_resolution_mode_selected(u16 value, void* user_data);
		static u16	get_output_channels(void* user_data);
		static void on_output_channels_selected(u16 value, void* user_data);
		static u16	get_compression(void* user_data);
		static void on_compression_selected(u16 value, void* user_data);
		static void on_reset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static void on_create_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data);
		static bool on_payload_drop(const editor_payload_t& payload, void* user_data);
		static void on_payload_tick(const editor_payload_t& payload, const vec2i16_t& abs_mouse_pos, void* user_data);
		static void on_payload_end(const editor_payload_t& payload, void* user_data);
		static void draw_channel_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);
		static void draw_footer_bar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data);

	private:
		editor_scrollbar_t	   _scrollbar				= {};
		editor_widget_fold_t   _channels_fold			= {};
		editor_widget_fold_t   _output_fold				= {};
		channel_slot_t		   _channels[CHANNEL_COUNT] = {};
		editor_notice_box_t	   _warning_notice			= {};
		editor_input_field_t   _asset_name_input		= {};
		editor_input_field_t   _output_folder_input		= {};
		editor_dropdown_t	   _resolution_dropdown		= {};
		editor_dropdown_t	   _channels_dropdown		= {};
		editor_checkbox_t	   _linear_checkbox			= {};
		editor_checkbox_t	   _mipmaps_checkbox		= {};
		editor_dropdown_t	   _compression_dropdown	= {};
		editor_widget_button_t _reset_button			= {};
		editor_widget_button_t _create_button			= {};
		string_t			   _asset_name				= {};
		string_t			   _output_folder			= {};
		ui::widget_id_t		   _scroll_area				= NULL_WIDGET;
		ui::widget_id_t		   _content					= NULL_WIDGET;
		ui::widget_id_t		   _output_browse_button	= NULL_WIDGET;
		ui::widget_id_t		   _footer					= NULL_WIDGET;
		resolution_mode_e	   _resolution_mode			= resolution_mode_e::auto_max;
		output_channels_e	   _output_channels			= output_channels_e::rgb;
		texture_compression_e  _compression				= texture_compression_e::block;
		u8					   _is_linear				= 1;
		u8					   _generate_mipmaps		= 1;
		i8					   _hovered_drop_channel	= -1;
	};
}
