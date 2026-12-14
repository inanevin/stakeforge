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

#include "editor/ui/panels/editor_panel_texture_packer.hpp"
#include "editor/assets/editor_asset_descriptions.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/editor_directories.hpp"
#include "editor/editor_notification_controller.hpp"
#include "editor/editor_project.hpp"
#include "editor/ui/editor_payload_controller.hpp"
#include "editor/ui/editor_text_rasterization.hpp"
#include "editor/ui/editor_tooltip_controller.hpp"
#include "editor/ui/panels/editor_panel_types.hpp"
#include "editor/ui/panels/editor_theme.hpp"
#include "editor/ui/widgets/editor_widgets_icons.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/data/ostream.hpp>
#include <sfg/core/data/parallel_util.hpp>
#include <sfg/core/data/string_util.hpp>
#include <sfg/core/gfx/common/texture_buffer.hpp>
#include <sfg/core/gfx/util/image_util.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/io/log.hpp>
#include <sfg/core/math/math.hpp>
#include <sfg/core/math/rectf.hpp>
#include <sfg/core/platform/process.hpp>
#include <sfg/core/reflection/reflection_registry.hpp>
#include <sfg/core/runtime/resources/texture_cook.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/core/serialization/serialization.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <cstdio>
#include <filesystem>

namespace sfg
{
#define TEXTURE_PACKER_CHANNEL_ROW_HEIGHT 56.0f
#define TEXTURE_PACKER_FOOTER_HEIGHT	  40.0f
#define TEXTURE_PACKER_PIXELS_PER_CHUNK	  16384u

	namespace
	{
		const char* const CHANNEL_TAGS[editor_panel_texture_packer_t::CHANNEL_COUNT]		= {"R", "G", "B", "A"};
		const char* const CHANNEL_NAMES[editor_panel_texture_packer_t::CHANNEL_COUNT]		= {"Red", "Green", "Blue", "Alpha"};
		constexpr f32	  DEFAULT_FILL_VALUES[editor_panel_texture_packer_t::CHANNEL_COUNT] = {1.0f, 1.0f, 0.0f, 1.0f};

		const editor_dropdown_item_t SOURCE_CHANNEL_ITEMS[] = {
			{.text = "R", .value = 0},
			{.text = "G", .value = 1},
			{.text = "B", .value = 2},
			{.text = "A", .value = 3},
			{.text = "Luma", .value = 4},
		};

		const editor_dropdown_item_t RESOLUTION_ITEMS[] = {
			{.text = "Auto (Max Input)", .value = 0},
			{.text = "256 x 256", .value = 1},
			{.text = "512 x 512", .value = 2},
			{.text = "1024 x 1024", .value = 3},
			{.text = "2048 x 2048", .value = 4},
			{.text = "4096 x 4096", .value = 5},
		};

		const editor_dropdown_item_t OUTPUT_CHANNEL_ITEMS[] = {
			{.text = "RGB (3 Channels)", .value = 0},
			{.text = "RGBA (4 Channels)", .value = 1},
		};

		const editor_dropdown_item_t COMPRESSION_ITEMS[] = {
			{.text = "Block (BC7)", .value = static_cast<u16>(texture_compression_e::block)},
			{.text = "PNG", .value = static_cast<u16>(texture_compression_e::png)},
			{.text = "Uncompressed", .value = static_cast<u16>(texture_compression_e::uncompressed)},
		};

		vec4f_t get_channel_accent_color(const editor_theme_t& theme, u8 channel_index)
		{
			switch (channel_index)
			{
			case 0:
				return theme.color_accent0;
			case 1:
				return theme.color_accent_green;
			case 2:
				return theme.color_accent1;
			default:
				return theme.color_text1;
			}
		}

		bool is_supported_image_extension(const string_t& path)
		{
			string_t ext = file_system_t::get_file_extension(path);
			string_util::to_lower(ext);

			return ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "tga" || ext == "bmp";
		}

		bool probe_image_dimensions(const char* full_path, vec2u16_t& out_size)
		{
			out_size = vec2u16_t::zero;

			if (full_path == nullptr || full_path[0] == '\0' || !file_system_t::exists(full_path))
				return false;

			vec2u16_t size	 = vec2u16_t::zero;
			void*	  pixels = image_util_t::load_from_file_ch(full_path, size, 4);

			if (pixels == nullptr)
				return false;

			image_util_t::free(pixels);

			if (size.x == 0 || size.y == 0)
				return false;

			out_size = size;
			return true;
		}

		bool try_make_relative_inside_assets(const string_t& assets_path, const char* candidate_full_path, string_t& out_rel)
		{
			out_rel.resize(0);

			if (assets_path.empty() || candidate_full_path == nullptr || candidate_full_path[0] == '\0')
				return false;

			std::error_code		  ec		  = {};
			std::filesystem::path assets_norm = std::filesystem::weakly_canonical(std::filesystem::path(assets_path), ec);

			if (ec)
				assets_norm = std::filesystem::path(assets_path).lexically_normal();

			ec.clear();
			std::filesystem::path target_norm = std::filesystem::weakly_canonical(std::filesystem::path(candidate_full_path), ec);

			if (ec)
				target_norm = std::filesystem::path(candidate_full_path).lexically_normal();

			const std::filesystem::path rel_path = target_norm.lexically_relative(assets_norm);

			if (rel_path.empty())
				return false;

			string_t rel = rel_path.generic_string();

			if (rel == ".")
				return true;

			if (rel.starts_with(".."))
				return false;

			while (!rel.empty() && rel.back() == '/')
				rel.pop_back();

			out_rel = std::move(rel);
			return true;
		}

		string_t format_assets_display_folder(const string_t& rel_to_assets)
		{
			if (rel_to_assets.empty())
				return "assets/";

			return "assets/" + rel_to_assets;
		}

		struct decoded_source_t
		{
			string_t	 path	= {};
			vector_t<u8> pixels = {};
			vec2u16_t	 size	= vec2u16_t::zero;
		};

		u8 sample_source_channel(const u8* rgba, u8 src_channel)
		{
			switch (src_channel)
			{
			case 0:
				return rgba[0];
			case 1:
				return rgba[1];
			case 2:
				return rgba[2];
			case 3:
				return rgba[3];
			default: {
				const f32 luma = static_cast<f32>(rgba[0]) * 0.299f + static_cast<f32>(rgba[1]) * 0.587f + static_cast<f32>(rgba[2]) * 0.114f;
				return static_cast<u8>(math::clamp(luma + 0.5f, 0.0f, 255.0f));
			}
			}
		}
	}

	editor_panel_texture_packer_t::editor_panel_texture_packer_t()
	{
		set_type(EDITOR_PANEL_TYPE_TEXTURE_PACKER);
		set_title("Texture Packer");
		set_icon(ICON_FRAME);
	}

	void editor_panel_texture_packer_t::init(ui::ui_context& ui, ui::widget_id_t parent)
	{
		editor_panel_t::init(ui, parent);

		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		_asset_name			  = {};
		_output_folder		  = "assets/";
		_resolution_mode	  = resolution_mode_e::auto_max;
		_output_channels	  = output_channels_e::rgb;
		_compression		  = texture_compression_e::block;
		_is_linear			  = 1;
		_generate_mipmaps	  = 1;
		_hovered_drop_channel = -1;

		ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow			 = ui::flow_e::column;
		root_in.child_spacing	 = 0.0f;
		root_in.child_margins	 = vec4f_t::zero;

		_scroll_area = ui.allocate_widget();
		ui.set_widget_debug_name(_scroll_area, "texture_packer_scroll");
		tree.attach(_root, _scroll_area);

		ui::layout_in_t& scroll_in = tree.in(_scroll_area);
		scroll_in.flags			   = ui::wf_visible | ui::wf_input | ui::wf_scroll_y;
		scroll_in.child_clip_mode  = ui::clip_mode_e::scissor_rect;
		scroll_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		scroll_in.size_mode_y	   = ui::axis_mode_e::fill;
		scroll_in.size_value	   = {1.0f, 1.0f};
		paint.set_rect(_scroll_area, {.fill_color_a = theme.color_frame, .fill_color_b = theme.color_frame});

		_content = ui.allocate_widget();
		ui.set_widget_debug_name(_content, "texture_packer_content");
		tree.attach(_scroll_area, _content);
		tree.draw_order(_content) = tree.draw_order_const(_scroll_area) + 1;

		ui::layout_in_t& content_in = tree.in(_content);
		content_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		content_in.size_mode_y		= ui::axis_mode_e::sum_children;
		content_in.size_value		= {1.0f, 1.0f};
		content_in.flow				= ui::flow_e::column;
		content_in.child_spacing	= theme.item_spacing;
		content_in.child_margins	= {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		_scrollbar.init(ui, {.target = _scroll_area, .axes = editor_scrollbar_axis_y});

		// channels fold
		_channels_fold.init(ui, _content, {.label = "Channels", .folded = false});
		const ui::widget_id_t channels_body	 = _channels_fold.get_body();
		tree.in(channels_body).child_spacing = 0.0f;

		for (u8 i = 0; i < CHANNEL_COUNT; ++i)
			init_channel_slot(ui, channels_body, i);

		// shared size-mismatch warning notice box
		_warning_notice = editor_misc_widgets_t::make_notice_box(ui, _content, "", editor_notice_severity_e::warning, "texture_packer_warning");
		tree.set_visible(_warning_notice.root, false, false);

		// output fold
		_output_fold.init(ui, _content, {.label = "Output", .folded = false});
		const ui::widget_id_t output_body  = _output_fold.get_body();
		tree.in(output_body).child_spacing = 0.0f;

		const editor_property_row_t name_row = editor_misc_widgets_t::make_property_row_with_label(ui, output_body, "Asset Name");
		u8*							name_ptr = reinterpret_cast<u8*>(&_asset_name);

		_asset_name_input.init(ui,
							   name_row.right,
							   {
								   .field =
									   {
										   .fields = {.data = &name_ptr, .size = 1},
										   .type   = editor_input_field_field_type_e::string,
									   },
								   .placeholder = "Packed_ORM",
							   });

		ui::layout_in_t& name_in = tree.in(_asset_name_input.get_root());
		name_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		name_in.pos_value.y		 = 0.5f;
		name_in.anchor_y		 = ui::anchor_e::center;
		name_in.size_mode_x		 = ui::axis_mode_e::fill;
		name_in.size_mode_y		 = ui::axis_mode_e::fixed;
		name_in.size_value		 = {1.0f, theme.item_height};

		const editor_property_row_t folder_row = editor_misc_widgets_t::make_property_row_with_label(ui, output_body, "Output Folder");
		u8*							folder_ptr = reinterpret_cast<u8*>(&_output_folder);

		_output_folder_input.init(ui,
								  folder_row.right,
								  {
									  .field =
										  {
											  .fields = {.data = &folder_ptr, .size = 1},
											  .type	  = editor_input_field_field_type_e::string,
										  },
									  .callbacks	 = {.edit_submitted = on_output_folder_submitted, .user_data = this},
									  .placeholder	 = "assets/",
									  .use_monospace = true,
								  });

		ui::layout_in_t& folder_in = tree.in(_output_folder_input.get_root());
		folder_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		folder_in.pos_value.y	   = 0.5f;
		folder_in.anchor_y		   = ui::anchor_e::center;
		folder_in.size_mode_x	   = ui::axis_mode_e::fill;
		folder_in.size_mode_y	   = ui::axis_mode_e::fixed;
		folder_in.size_value	   = {1.0f, theme.item_height};

		_output_browse_button = editor_icon_widgets_t::add_toolbar_icon_button(ui, folder_row.right, ICON_FOLDER, theme.item_height, theme.text_small_px_size);
		ui.get_input().set_listener(_output_browse_button, {.on_click = on_output_folder_browse_clicked, .user_data = this});
		editor_tooltip_controller_t::find(ui)->set_tooltip(_output_browse_button, {.text = "Browse Folder Inside assets/"});

		const editor_property_row_t res_row = editor_misc_widgets_t::make_property_row_with_label(ui, output_body, "Resolution");

		_resolution_dropdown.init(ui,
								  res_row.right,
								  {
									  .items	  = RESOLUTION_ITEMS,
									  .selected	  = get_resolution_mode,
									  .pressed	  = on_resolution_mode_selected,
									  .user_data  = this,
									  .item_count = static_cast<u16>(sizeof(RESOLUTION_ITEMS) / sizeof(RESOLUTION_ITEMS[0])),
									  .width	  = editor_dropdown_width_e::parent_relative,
									  .pos_y	  = editor_dropdown_pos_y_e::center,
								  });

		const editor_property_row_t out_ch_row = editor_misc_widgets_t::make_property_row_with_label(ui, output_body, "Output Channels");

		_channels_dropdown.init(ui,
								out_ch_row.right,
								{
									.items		= OUTPUT_CHANNEL_ITEMS,
									.selected	= get_output_channels,
									.pressed	= on_output_channels_selected,
									.user_data	= this,
									.item_count = static_cast<u16>(sizeof(OUTPUT_CHANNEL_ITEMS) / sizeof(OUTPUT_CHANNEL_ITEMS[0])),
									.width		= editor_dropdown_width_e::parent_relative,
									.pos_y		= editor_dropdown_pos_y_e::center,
								});

		const editor_property_row_t linear_row = editor_misc_widgets_t::make_property_row_with_label(ui, output_body, "Linear");
		u8*							linear_ptr = &_is_linear;

		_linear_checkbox.init(ui,
							  linear_row.right,
							  {
								  .field =
									  {
										  .fields	  = {.data = &linear_ptr, .size = 1},
										  .field_size = sizeof(u8),
									  },
							  });

		ui::layout_in_t& linear_in = tree.in(_linear_checkbox.get_root());
		linear_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		linear_in.pos_value.y	   = 0.5f;
		linear_in.anchor_y		   = ui::anchor_e::center;

		const editor_property_row_t mipmaps_row = editor_misc_widgets_t::make_property_row_with_label(ui, output_body, "Generate Mipmaps");
		u8*							mipmaps_ptr = &_generate_mipmaps;

		_mipmaps_checkbox.init(ui,
							   mipmaps_row.right,
							   {
								   .field =
									   {
										   .fields	   = {.data = &mipmaps_ptr, .size = 1},
										   .field_size = sizeof(u8),
									   },
							   });

		ui::layout_in_t& mipmaps_in = tree.in(_mipmaps_checkbox.get_root());
		mipmaps_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		mipmaps_in.pos_value.y		= 0.5f;
		mipmaps_in.anchor_y			= ui::anchor_e::center;

		const editor_property_row_t comp_row = editor_misc_widgets_t::make_property_row_with_label(ui, output_body, "Compression");

		_compression_dropdown.init(ui,
								   comp_row.right,
								   {
									   .items	   = COMPRESSION_ITEMS,
									   .selected   = get_compression,
									   .pressed	   = on_compression_selected,
									   .user_data  = this,
									   .item_count = static_cast<u16>(sizeof(COMPRESSION_ITEMS) / sizeof(COMPRESSION_ITEMS[0])),
									   .width	   = editor_dropdown_width_e::parent_relative,
									   .pos_y	   = editor_dropdown_pos_y_e::center,
								   });

		editor_misc_widgets_t::apply_alternating_row_backgrounds(ui, output_body);

		// bottom footer
		_footer = ui.allocate_widget();
		ui.set_widget_debug_name(_footer, "texture_packer_footer");
		tree.attach(_root, _footer);

		ui::layout_in_t& footer_in = tree.in(_footer);
		footer_in.size_mode_x	   = ui::axis_mode_e::parent_relative;
		footer_in.size_mode_y	   = ui::axis_mode_e::fixed;
		footer_in.size_value	   = {1.0f, TEXTURE_PACKER_FOOTER_HEIGHT};
		footer_in.flow			   = ui::flow_e::row;
		footer_in.child_spacing	   = theme.item_spacing;
		footer_in.child_margins	   = {0.0f, theme.margin_horizontal, 0.0f, theme.margin_horizontal};
		paint.set_custom(_footer, draw_footer_bar, &ui);

		const ui::widget_id_t footer_filler = ui.allocate_widget();
		tree.attach(_footer, footer_filler);
		tree.in(footer_filler).size_mode_x = ui::axis_mode_e::fill;
		tree.in(footer_filler).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(footer_filler).size_value  = {1.0f, 1.0f};

		_reset_button.init(ui, _footer, {.text = "Reset", .width = {.mode = editor_widget_width_e::fixed, .value = 88.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::normal, .elevate_draw_order = true});

		ui::layout_in_t& reset_in = tree.in(_reset_button.get_root());
		reset_in.pos_mode_y		  = ui::pos_mode_e::relative_in_parent;
		reset_in.pos_value.y	  = 0.5f;
		reset_in.anchor_y		  = ui::anchor_e::center;
		ui.get_input().set_listener(_reset_button.get_root(), {.on_click = on_reset_clicked, .user_data = this});

		_create_button.init(ui, _footer, {.text = "Create Texture", .width = {.mode = editor_widget_width_e::fixed, .value = 130.0f}, .height = theme.action_button_height, .style = editor_widget_button_style_e::accent_subtle, .elevate_draw_order = true});

		ui::layout_in_t& create_in = tree.in(_create_button.get_root());
		create_in.pos_mode_y	   = ui::pos_mode_e::relative_in_parent;
		create_in.pos_value.y	   = 0.5f;
		create_in.anchor_y		   = ui::anchor_e::center;
		ui.get_input().set_listener(_create_button.get_root(), {.on_click = on_create_clicked, .user_data = this});

		editor_payload_controller_t::get().register_listener(on_payload_drop, on_payload_tick, on_payload_end, this);
		refresh_size_warning();
	}

	void editor_panel_texture_packer_t::uninit()
	{
		editor_payload_controller_t::get().unregister_listener(this);

		editor_tooltip_controller_t* tooltips = editor_tooltip_controller_t::find(*_ui);
		ui::input_router_t&			 input	  = _ui->get_input();

		if (_output_browse_button != NULL_WIDGET)
		{
			tooltips->clear_tooltip(_output_browse_button);
			input.clear_listener(_output_browse_button);
		}

		input.clear_listener(_reset_button.get_root());
		input.clear_listener(_create_button.get_root());

		for (channel_slot_t& slot : _channels)
		{
			if (slot.browse_button != NULL_WIDGET)
			{
				tooltips->clear_tooltip(slot.browse_button);
				input.clear_listener(slot.browse_button);
			}

			if (slot.clear_button != NULL_WIDGET)
			{
				tooltips->clear_tooltip(slot.clear_button);
				input.clear_listener(slot.clear_button);
			}

			slot.fill_input.uninit();
			slot.invert_checkbox.uninit();
			slot.src_dropdown.uninit();
			slot.source_input.uninit();
			slot.panel		   = nullptr;
			slot.source_path   = {};
			slot.display_text  = {};
			slot.root		   = NULL_WIDGET;
			slot.res_label	   = NULL_WIDGET;
			slot.browse_button = NULL_WIDGET;
			slot.clear_button  = NULL_WIDGET;
			slot.src_controls  = NULL_WIDGET;
			slot.fill_controls = NULL_WIDGET;
			slot.source_size   = vec2u16_t::zero;
			slot.has_source	   = false;
		}

		_reset_button.uninit();
		_create_button.uninit();
		_compression_dropdown.uninit();
		_mipmaps_checkbox.uninit();
		_linear_checkbox.uninit();
		_channels_dropdown.uninit();
		_resolution_dropdown.uninit();
		_output_folder_input.uninit();
		_asset_name_input.uninit();
		_output_fold.uninit();
		_channels_fold.uninit();
		_scrollbar.uninit();

		_asset_name			  = {};
		_output_folder		  = {};
		_warning_notice		  = {};
		_scroll_area		  = NULL_WIDGET;
		_content			  = NULL_WIDGET;
		_output_browse_button = NULL_WIDGET;
		_footer				  = NULL_WIDGET;
		_hovered_drop_channel = -1;

		editor_panel_t::uninit();
	}

	void editor_panel_texture_packer_t::init_channel_slot(ui::ui_context& ui, ui::widget_id_t parent, u8 index)
	{
		ui::layout_tree_t&	  tree	= ui.get_tree();
		ui::paint_layer_t&	  paint = ui.get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		channel_slot_t& slot = _channels[index];
		slot.panel			 = this;
		slot.channel_index	 = index;
		slot.fill_value		 = DEFAULT_FILL_VALUES[index];
		slot.source_channel	 = source_channel_e::r;
		slot.invert			 = 0;
		slot.has_source		 = false;
		slot.source_size	 = vec2u16_t::zero;
		slot.source_path	 = {};
		slot.display_text	 = {};

		slot.root = ui.allocate_widget();
		ui.set_widget_debug_name(slot.root, "texture_packer_channel_row");
		tree.attach(parent, slot.root);

		ui::layout_in_t& row_in = tree.in(slot.root);
		row_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		row_in.size_mode_y		= ui::axis_mode_e::fixed;
		row_in.size_value		= {1.0f, TEXTURE_PACKER_CHANNEL_ROW_HEIGHT};
		row_in.flow				= ui::flow_e::column;
		row_in.child_spacing	= 4.0f;
		row_in.child_margins	= {4.0f, theme.margin_horizontal, 5.0f, theme.margin_horizontal + theme.tree_accent_width};
		paint.set_custom(slot.root, draw_channel_row, &slot);

		const u32 row_order = tree.draw_order_const(slot.root);

		// line 1: channel tag + name on left, plain resolution label on right
		const ui::widget_id_t top_line = ui.allocate_widget();
		tree.attach(slot.root, top_line);

		ui::layout_in_t& top_in = tree.in(top_line);
		top_in.size_mode_x		= ui::axis_mode_e::parent_relative;
		top_in.size_mode_y		= ui::axis_mode_e::fixed;
		top_in.size_value		= {1.0f, 18.0f};
		top_in.flow				= ui::flow_e::row;
		top_in.child_spacing	= 6.0f;

		const ui::widget_id_t tag_lbl = ui.allocate_widget();
		tree.attach(top_line, tag_lbl);
		tree.draw_order(tag_lbl) = row_order + 1;

		ui::layout_in_t& tag_in = tree.in(tag_lbl);
		tag_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		tag_in.pos_value.y		= 0.5f;
		tag_in.anchor_y			= ui::anchor_e::center;
		ui.set_widget_text(tag_lbl, CHANNEL_TAGS[index]);

		paint.set_text(tag_lbl,
					   ui.widget_text(tag_lbl),
					   ui.widget_text_len(tag_lbl),
					   {
						   .font		= theme.font_title_bold,
						   .color		= get_channel_accent_color(theme, index),
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		const ui::widget_id_t name_lbl = ui.allocate_widget();
		tree.attach(top_line, name_lbl);
		tree.draw_order(name_lbl) = row_order + 1;

		ui::layout_in_t& name_in = tree.in(name_lbl);
		name_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		name_in.pos_value.y		 = 0.5f;
		name_in.anchor_y		 = ui::anchor_e::center;
		ui.set_widget_text(name_lbl, CHANNEL_NAMES[index]);

		paint.set_text(name_lbl,
					   ui.widget_text(name_lbl),
					   ui.widget_text_len(name_lbl),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text_label,
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		const ui::widget_id_t top_filler = ui.allocate_widget();
		tree.attach(top_line, top_filler);
		tree.in(top_filler).size_mode_x = ui::axis_mode_e::fill;
		tree.in(top_filler).size_mode_y = ui::axis_mode_e::parent_relative;
		tree.in(top_filler).size_value	= {1.0f, 1.0f};

		slot.res_label = ui.allocate_widget();
		tree.attach(top_line, slot.res_label);
		tree.draw_order(slot.res_label) = row_order + 1;

		ui::layout_in_t& res_in = tree.in(slot.res_label);
		res_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		res_in.pos_value.y		= 0.5f;
		res_in.anchor_y			= ui::anchor_e::center;

		// line 2: source path input + browse + clear + source controls / constant fill
		const ui::widget_id_t ctrl_line = ui.allocate_widget();
		tree.attach(slot.root, ctrl_line);
		tree.draw_order(ctrl_line) = row_order + 1;

		ui::layout_in_t& ctrl_in = tree.in(ctrl_line);
		ctrl_in.size_mode_x		 = ui::axis_mode_e::parent_relative;
		ctrl_in.size_mode_y		 = ui::axis_mode_e::fixed;
		ctrl_in.size_value		 = {1.0f, theme.item_height};
		ctrl_in.flow			 = ui::flow_e::row;
		ctrl_in.child_spacing	 = 4.0f;

		u8* path_ptr = reinterpret_cast<u8*>(&slot.display_text);

		slot.source_input.init(ui,
							   ctrl_line,
							   {
								   .field =
									   {
										   .fields = {.data = &path_ptr, .size = 1},
										   .type   = editor_input_field_field_type_e::string,
									   },
								   .callbacks	  = {.edit_submitted = on_channel_path_submitted, .user_data = &slot},
								   .placeholder	  = "Drop texture asset or browse image...",
								   .use_monospace = true,
							   });

		ui::layout_in_t& src_in = tree.in(slot.source_input.get_root());
		src_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		src_in.pos_value.y		= 0.5f;
		src_in.anchor_y			= ui::anchor_e::center;
		src_in.size_mode_x		= ui::axis_mode_e::fill;
		src_in.size_mode_y		= ui::axis_mode_e::fixed;
		src_in.size_value		= {1.0f, theme.item_height};

		slot.browse_button = editor_icon_widgets_t::add_toolbar_icon_button(ui, ctrl_line, ICON_FOLDER, theme.item_height, theme.text_small_px_size);
		ui.get_input().set_listener(slot.browse_button, {.on_click = on_channel_browse_clicked, .user_data = &slot});
		editor_tooltip_controller_t::find(ui)->set_tooltip(slot.browse_button, {.text = "Browse Image File"});

		slot.clear_button = editor_icon_widgets_t::add_toolbar_icon_button(ui, ctrl_line, ICON_CROSS, theme.item_height, theme.text_small_px_size);
		ui.get_input().set_listener(slot.clear_button, {.on_click = on_channel_clear_clicked, .user_data = &slot});
		editor_tooltip_controller_t::find(ui)->set_tooltip(slot.clear_button, {.text = "Clear Channel"});

		// source controls (visible when has_source)
		slot.src_controls = ui.allocate_widget();
		tree.attach(ctrl_line, slot.src_controls);

		ui::layout_in_t& src_ctrls_in = tree.in(slot.src_controls);
		src_ctrls_in.size_mode_x	  = ui::axis_mode_e::sum_children;
		src_ctrls_in.size_mode_y	  = ui::axis_mode_e::parent_relative;
		src_ctrls_in.size_value		  = {0.0f, 1.0f};
		src_ctrls_in.flow			  = ui::flow_e::row;
		src_ctrls_in.child_spacing	  = 6.0f;
		src_ctrls_in.child_margins	  = {0.0f, 0.0f, 0.0f, 4.0f};

		const ui::widget_id_t src_lbl = ui.allocate_widget();
		tree.attach(slot.src_controls, src_lbl);

		ui::layout_in_t& src_lbl_in = tree.in(src_lbl);
		src_lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		src_lbl_in.pos_value.y		= 0.5f;
		src_lbl_in.anchor_y			= ui::anchor_e::center;
		ui.set_widget_text(src_lbl, "Src");

		paint.set_text(src_lbl,
					   ui.widget_text(src_lbl),
					   ui.widget_text_len(src_lbl),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text2,
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		slot.src_dropdown.init(ui,
							   slot.src_controls,
							   {
								   .items		= SOURCE_CHANNEL_ITEMS,
								   .selected	= get_channel_source,
								   .pressed		= on_channel_source_selected,
								   .user_data	= &slot,
								   .item_count	= static_cast<u16>(sizeof(SOURCE_CHANNEL_ITEMS) / sizeof(SOURCE_CHANNEL_ITEMS[0])),
								   .width		= editor_dropdown_width_e::fixed,
								   .pos_y		= editor_dropdown_pos_y_e::center,
								   .fixed_width = 58.0f,
							   });

		u8* invert_ptr = &slot.invert;

		slot.invert_checkbox.init(ui,
								  slot.src_controls,
								  {
									  .field =
										  {
											  .fields	  = {.data = &invert_ptr, .size = 1},
											  .field_size = sizeof(u8),
										  },
								  });

		ui::layout_in_t& inv_in = tree.in(slot.invert_checkbox.get_root());
		inv_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		inv_in.pos_value.y		= 0.5f;
		inv_in.anchor_y			= ui::anchor_e::center;

		const ui::widget_id_t inv_lbl = ui.allocate_widget();
		tree.attach(slot.src_controls, inv_lbl);

		ui::layout_in_t& inv_lbl_in = tree.in(inv_lbl);
		inv_lbl_in.pos_mode_y		= ui::pos_mode_e::relative_in_parent;
		inv_lbl_in.pos_value.y		= 0.5f;
		inv_lbl_in.anchor_y			= ui::anchor_e::center;
		ui.set_widget_text(inv_lbl, "Invert");

		paint.set_text(inv_lbl,
					   ui.widget_text(inv_lbl),
					   ui.widget_text_len(inv_lbl),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text1,
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		// constant fill controls (visible when !has_source)
		slot.fill_controls = ui.allocate_widget();
		tree.attach(ctrl_line, slot.fill_controls);

		ui::layout_in_t& fill_ctrls_in = tree.in(slot.fill_controls);
		fill_ctrls_in.size_mode_x	   = ui::axis_mode_e::sum_children;
		fill_ctrls_in.size_mode_y	   = ui::axis_mode_e::parent_relative;
		fill_ctrls_in.size_value	   = {0.0f, 1.0f};
		fill_ctrls_in.flow			   = ui::flow_e::row;
		fill_ctrls_in.child_spacing	   = 6.0f;
		fill_ctrls_in.child_margins	   = {0.0f, 0.0f, 0.0f, 4.0f};

		const ui::widget_id_t fill_lbl = ui.allocate_widget();
		tree.attach(slot.fill_controls, fill_lbl);

		ui::layout_in_t& fill_lbl_in = tree.in(fill_lbl);
		fill_lbl_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		fill_lbl_in.pos_value.y		 = 0.5f;
		fill_lbl_in.anchor_y		 = ui::anchor_e::center;
		ui.set_widget_text(fill_lbl, "Fill");

		paint.set_text(fill_lbl,
					   ui.widget_text(fill_lbl),
					   ui.widget_text_len(fill_lbl),
					   {
						   .font		= theme.font_default,
						   .color		= theme.color_text2,
						   .point_size	= theme.text_default_px_size,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		u8* fill_ptr = reinterpret_cast<u8*>(&slot.fill_value);

		slot.fill_input.init(ui,
							 slot.fill_controls,
							 {
								 .field =
									 {
										 .fields	 = {.data = &fill_ptr, .size = 1},
										 .field_size = sizeof(f32),
										 .type		 = editor_input_field_field_type_e::pod_number,
									 },
								 .increment		= 0.01f,
								 .min_value		= 0.0f,
								 .max_value		= 1.0f,
								 .use_monospace = true,
							 });

		ui::layout_in_t& fill_in = tree.in(slot.fill_input.get_root());
		fill_in.pos_mode_y		 = ui::pos_mode_e::relative_in_parent;
		fill_in.pos_value.y		 = 0.5f;
		fill_in.anchor_y		 = ui::anchor_e::center;
		fill_in.size_mode_x		 = ui::axis_mode_e::fixed;
		fill_in.size_mode_y		 = ui::axis_mode_e::fixed;
		fill_in.size_value		 = {104.0f, theme.item_height};

		refresh_channel_ui(index);
	}

	void editor_panel_texture_packer_t::refresh_channel_ui(u8 index)
	{
		channel_slot_t&		  slot	= _channels[index];
		ui::layout_tree_t&	  tree	= _ui->get_tree();
		ui::paint_layer_t&	  paint = _ui->get_paint();
		const editor_theme_t& theme = editor_theme_t::get();

		tree.set_visible(slot.src_controls, slot.has_source, false);
		tree.set_visible(slot.fill_controls, !slot.has_source, false);

		char res_buf[32] = {};

		if (slot.has_source)
			std::snprintf(res_buf, sizeof(res_buf), "%u x %u", static_cast<u32>(slot.source_size.x), static_cast<u32>(slot.source_size.y));
		else
			std::snprintf(res_buf, sizeof(res_buf), "Constant");

		_ui->set_widget_text(slot.res_label, res_buf);

		paint.set_text(slot.res_label,
					   _ui->widget_text(slot.res_label),
					   _ui->widget_text_len(slot.res_label),
					   {
						   .font		= theme.font_default_mono,
						   .color		= slot.has_source ? theme.color_text1 : theme.color_text2,
						   .point_size	= 11.0f,
						   .spacing		= 0,
						   .raster_mode = editor_text_rasterization_t::get_rasterization_type(),
					   });

		slot.source_input.refresh_field_data();
		slot.fill_input.refresh_field_data();
		slot.invert_checkbox.refresh_field_data();
		slot.src_dropdown.refresh_title();
	}

	void editor_panel_texture_packer_t::refresh_size_warning()
	{
		const vec2u16_t target		   = resolve_target_resolution();
		u32				mismatch_count = 0;
		const char*		single_name	   = nullptr;
		vec2u16_t		single_size	   = vec2u16_t::zero;

		if (target.x > 0 && target.y > 0)
		{
			for (const channel_slot_t& slot : _channels)
			{
				if (!slot.has_source)
					continue;

				if (slot.source_size.x != target.x || slot.source_size.y != target.y)
				{
					++mismatch_count;
					single_name = slot.display_text.c_str();
					single_size = slot.source_size;
				}
			}
		}

		if (mismatch_count == 0)
		{
			_ui->get_tree().set_visible(_warning_notice.root, false, false);
			return;
		}

		char msg[256] = {};

		if (mismatch_count == 1 && single_name != nullptr)
		{
			const string_t file_name = file_system_t::get_filename_and_extension_from_path(single_name);

			std::snprintf(
				msg, sizeof(msg), "%s (%u x %u) will be resized to %u x %u.", file_name.empty() ? single_name : file_name.c_str(), static_cast<u32>(single_size.x), static_cast<u32>(single_size.y), static_cast<u32>(target.x), static_cast<u32>(target.y));
		}
		else
		{
			std::snprintf(msg, sizeof(msg), "%u channel inputs will be resized to %u x %u.", mismatch_count, static_cast<u32>(target.x), static_cast<u32>(target.y));
		}

		editor_misc_widgets_t::set_notice_box_text(*_ui, _warning_notice, msg);
		_ui->get_tree().set_visible(_warning_notice.root, true, false);
	}

	void editor_panel_texture_packer_t::assign_channel_file(u8 index, const char* full_path, const char* display_override)
	{
		if (full_path == nullptr || full_path[0] == '\0')
		{
			clear_channel(index);
			return;
		}

		string_t normalized = full_path;
		file_system_t::fix_path(normalized);

		if (!is_supported_image_extension(normalized))
		{
			channel_slot_t& slot = _channels[index];
			slot.display_text	 = slot.has_source ? slot.source_path : string_t{};
			push_notification("Select a supported image file (PNG, JPG, TGA, BMP).", editor_notification_severity_e::warning);
			refresh_channel_ui(index);
			return;
		}

		vec2u16_t size = vec2u16_t::zero;

		if (!probe_image_dimensions(normalized.c_str(), size))
		{
			channel_slot_t& slot = _channels[index];
			slot.display_text	 = slot.has_source ? slot.source_path : string_t{};
			push_notification("Could not read image file.", editor_notification_severity_e::error);
			refresh_channel_ui(index);
			return;
		}

		channel_slot_t& slot = _channels[index];
		slot.source_path	 = normalized;
		slot.display_text	 = display_override != nullptr ? display_override : normalized;
		slot.source_size	 = size;
		slot.has_source		 = true;

		refresh_channel_ui(index);
		refresh_size_warning();
	}

	void editor_panel_texture_packer_t::clear_channel(u8 index)
	{
		channel_slot_t& slot = _channels[index];
		slot.source_path.resize(0);
		slot.display_text.resize(0);
		slot.source_size	= vec2u16_t::zero;
		slot.has_source		= false;
		slot.invert			= 0;
		slot.source_channel = source_channel_e::r;

		refresh_channel_ui(index);
		refresh_size_warning();
	}

	void editor_panel_texture_packer_t::reset_all()
	{
		for (u8 i = 0; i < CHANNEL_COUNT; ++i)
		{
			_channels[i].fill_value = DEFAULT_FILL_VALUES[i];
			clear_channel(i);
		}

		_asset_name.resize(0);
		_output_folder	  = "assets/";
		_resolution_mode  = resolution_mode_e::auto_max;
		_output_channels  = output_channels_e::rgb;
		_compression	  = texture_compression_e::block;
		_is_linear		  = 1;
		_generate_mipmaps = 1;

		_asset_name_input.refresh_field_data();
		_output_folder_input.refresh_field_data();
		_resolution_dropdown.refresh_title();
		_channels_dropdown.refresh_title();
		_linear_checkbox.refresh_field_data();
		_mipmaps_checkbox.refresh_field_data();
		_compression_dropdown.refresh_title();
		refresh_size_warning();
	}

	void editor_panel_texture_packer_t::push_notification(const char* message, editor_notification_severity_e severity) const
	{
		editor_notification_controller_t::get().push_log_notification({.message = message, .severity = severity});
	}

	bool editor_panel_texture_packer_t::resolve_output_folder(string_t& out_relative_to_assets, string_t& out_full_dir) const
	{
		out_relative_to_assets.resize(0);
		out_full_dir.resize(0);

		const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

		if (assets_path.empty())
			return false;

		string_t input = _output_folder;
		file_system_t::fix_path(input);

		while (!input.empty() && input.back() == '/')
			input.pop_back();

		string_t candidate_full = {};

		if (input.empty() || input == "assets")
			candidate_full = assets_path;
		else if (input.starts_with("assets/"))
			candidate_full = assets_path + input.substr(7);
		else if (file_system_t::is_absolute_path(input.c_str()))
			candidate_full = input;
		else
			candidate_full = assets_path + input;

		if (!try_make_relative_inside_assets(assets_path, candidate_full.c_str(), out_relative_to_assets))
			return false;

		out_full_dir = assets_path + out_relative_to_assets;
		file_system_t::fix_path(out_full_dir);
		file_system_t::fix_path_end_slash(out_full_dir);
		return true;
	}

	vec2u16_t editor_panel_texture_packer_t::resolve_target_resolution() const
	{
		switch (_resolution_mode)
		{
		case resolution_mode_e::res_256:
			return {256, 256};
		case resolution_mode_e::res_512:
			return {512, 512};
		case resolution_mode_e::res_1024:
			return {1024, 1024};
		case resolution_mode_e::res_2048:
			return {2048, 2048};
		case resolution_mode_e::res_4096:
			return {4096, 4096};
		default:
			break;
		}

		vec2u16_t max_size = vec2u16_t::zero;

		for (const channel_slot_t& slot : _channels)
		{
			if (!slot.has_source)
				continue;

			max_size.x = math::max(max_size.x, slot.source_size.x);
			max_size.y = math::max(max_size.y, slot.source_size.y);
		}

		return max_size;
	}

	void editor_panel_texture_packer_t::pack_and_create()
	{
		if (!editor_directories_t::is_valid_asset_name(_asset_name.c_str()))
		{
			push_notification("Enter a valid asset name.", editor_notification_severity_e::warning);
			return;
		}

		string_t folder_rel	 = {};
		string_t folder_full = {};

		if (!resolve_output_folder(folder_rel, folder_full))
		{
			push_notification("Output folder must be inside the project's assets directory.", editor_notification_severity_e::error);
			return;
		}

		const vec2u16_t target_size = resolve_target_resolution();

		if (target_size.x == 0 || target_size.y == 0)
		{
			push_notification("Assign at least one source image or choose a fixed resolution.", editor_notification_severity_e::warning);
			return;
		}

		const string_t png_full_path   = folder_full + _asset_name + ".png";
		const string_t asset_full_path = folder_full + _asset_name + ".sfg_asset";

		if (file_system_t::exists(png_full_path.c_str()) || file_system_t::exists(asset_full_path.c_str()))
		{
			push_notification("A texture or asset with that name already exists in the output folder.", editor_notification_severity_e::warning);
			return;
		}

		// decode each unique source image once and resize to target_size if needed
		vector_t<decoded_source_t> decoded_sources					 = {};
		i32						   channel_source_idx[CHANNEL_COUNT] = {-1, -1, -1, -1};
		decoded_sources.reserve(CHANNEL_COUNT);

		for (u8 i = 0; i < CHANNEL_COUNT; ++i)
		{
			const channel_slot_t& slot = _channels[i];

			if (!slot.has_source)
				continue;

			i32 existing = -1;

			for (size_t s = 0; s < decoded_sources.size(); ++s)
			{
				if (decoded_sources[s].path == slot.source_path)
				{
					existing = static_cast<i32>(s);
					break;
				}
			}

			if (existing >= 0)
			{
				channel_source_idx[i] = existing;
				continue;
			}

			vec2u16_t loaded_size = vec2u16_t::zero;
			void*	  raw_pixels  = image_util_t::load_from_file_ch(slot.source_path.c_str(), loaded_size, 4);

			if (raw_pixels == nullptr || loaded_size.x == 0 || loaded_size.y == 0)
			{
				if (raw_pixels != nullptr)
					image_util_t::free(raw_pixels);

				push_notification("Failed to load one of the source image files.", editor_notification_severity_e::error);
				return;
			}

			const size_t	 raw_byte_count	   = static_cast<size_t>(loaded_size.x) * static_cast<size_t>(loaded_size.y) * 4;
			const size_t	 target_byte_count = static_cast<size_t>(target_size.x) * static_cast<size_t>(target_size.y) * 4;
			decoded_source_t decoded		   = {};
			decoded.path					   = slot.source_path;
			decoded.size					   = target_size;
			decoded.pixels.resize(target_byte_count);

			if (loaded_size.x == target_size.x && loaded_size.y == target_size.y)
			{
				SFG_MEMCPY(decoded.pixels.data(), raw_pixels, target_byte_count);
			}
			else
			{
				const bool resized = image_util_t::resize_rgba8({static_cast<const u8*>(raw_pixels), raw_byte_count}, loaded_size, {decoded.pixels.data(), decoded.pixels.size()}, target_size);

				if (!resized)
				{
					image_util_t::free(raw_pixels);
					push_notification("Failed to resize source image to target resolution.", editor_notification_severity_e::error);
					return;
				}
			}

			image_util_t::free(raw_pixels);
			channel_source_idx[i] = static_cast<i32>(decoded_sources.size());
			decoded_sources.push_back(std::move(decoded));
		}

		const u8	 out_channels = _output_channels == output_channels_e::rgba ? 4 : 3;
		const size_t pixel_count  = static_cast<size_t>(target_size.x) * static_cast<size_t>(target_size.y);
		vector_t<u8> packed		  = {};
		packed.resize(pixel_count * out_channels);

		const u8 fill_bytes[CHANNEL_COUNT] = {
			static_cast<u8>(math::clamp(_channels[0].fill_value * 255.0f + 0.5f, 0.0f, 255.0f)),
			static_cast<u8>(math::clamp(_channels[1].fill_value * 255.0f + 0.5f, 0.0f, 255.0f)),
			static_cast<u8>(math::clamp(_channels[2].fill_value * 255.0f + 0.5f, 0.0f, 255.0f)),
			static_cast<u8>(math::clamp(_channels[3].fill_value * 255.0f + 0.5f, 0.0f, 255.0f)),
		};

		const u8 src_channels[CHANNEL_COUNT] = {
			static_cast<u8>(_channels[0].source_channel),
			static_cast<u8>(_channels[1].source_channel),
			static_cast<u8>(_channels[2].source_channel),
			static_cast<u8>(_channels[3].source_channel),
		};

		const bool invert_flags[CHANNEL_COUNT] = {
			_channels[0].invert != 0,
			_channels[1].invert != 0,
			_channels[2].invert != 0,
			_channels[3].invert != 0,
		};

		parallel_util::for_each_range(static_cast<u32>(pixel_count), TEXTURE_PACKER_PIXELS_PER_CHUNK, [&](u32 begin, u32 end) {
			for (u32 idx = begin; idx < end; ++idx)
			{
				const size_t src_off = static_cast<size_t>(idx) * 4;
				const size_t dst_off = static_cast<size_t>(idx) * out_channels;

				for (u8 c = 0; c < out_channels; ++c)
				{
					u8 value = fill_bytes[c];

					if (channel_source_idx[c] >= 0)
					{
						value = sample_source_channel(decoded_sources[channel_source_idx[c]].pixels.data() + src_off, src_channels[c]);

						if (invert_flags[c])
							value = static_cast<u8>(255u - value);
					}

					packed[dst_off + c] = value;
				}
			}
		});

		if (!file_system_t::ensure_directory(folder_full.c_str()))
		{
			push_notification("Could not create output folder inside assets.", editor_notification_severity_e::error);
			return;
		}

		const texture_buffer_t png_buffer{
			.pixels	   = packed.data(),
			.data_size = static_cast<u32>(packed.size()),
			.row_pitch = static_cast<u32>(target_size.x) * out_channels,
			.size	   = target_size,
			.bpp	   = out_channels,
		};

		ostream_t png_stream = {};

		if (!image_util_t::write_png(png_buffer, out_channels, png_stream))
		{
			push_notification("Failed to encode packed PNG image.", editor_notification_severity_e::error);
			return;
		}

		if (!serializer_t::write_to_file(string_view_t(reinterpret_cast<const char*>(png_stream.get_raw()), png_stream.get_size()), png_full_path.c_str()))
		{
			push_notification("Failed to write packed PNG file.", editor_notification_severity_e::error);
			return;
		}

		texture_cook_config_t cook_cfg = {};
		cook_cfg.size				   = target_size;
		cook_cfg.compression		   = _compression;
		cook_cfg.generate_mipmaps	   = _generate_mipmaps != 0;
		cook_cfg.is_linear			   = _is_linear != 0;
		cook_cfg.use_streaming		   = true;
		cook_cfg.force_4_channels	   = out_channels == 4;

		nlohmann::json cook_json = nlohmann::json::object();

		if (!reflection_registry_t::get().type_to_json(type_id_t<texture_cook_config_t>::value, &cook_cfg, nullptr, cook_json))
		{
			file_system_t::delete_file(png_full_path.c_str());
			push_notification("Failed to serialize texture cook options.", editor_notification_severity_e::error);
			return;
		}

		editor_asset_manager_t& manager = editor_asset_manager_t::get();
		manager.get_operations().rescan_folders();

		const sid_t	   parent_folder_guid = folder_rel.empty() ? NULL_SID : TO_SID(folder_rel);
		const string_t source_rel		  = folder_rel.empty() ? (_asset_name + ".png") : (folder_rel + "/" + _asset_name + ".png");
		const sid_t	   source_guid		  = TO_SID(source_rel);

		manager.upsert_source(source_guid, source_rel, parent_folder_guid, false);

		editor_asset_create_desc_t create_desc = {};
		create_desc.name					   = _asset_name.c_str();
		create_desc.cook_options			   = cook_json.dump();
		create_desc.parent_folder_guid		   = parent_folder_guid;
		create_desc.descriptor				   = "texture"_hs;
		create_desc.source_guid				   = source_guid;

		if (!manager.get_operations().create_asset(create_desc))
		{
			file_system_t::delete_file(png_full_path.c_str());
			push_notification("Failed to create packed texture asset.", editor_notification_severity_e::error);
			return;
		}

		char msg[192] = {};
		std::snprintf(msg, sizeof(msg), "Created packed texture '%s' (%u x %u).", _asset_name.c_str(), static_cast<u32>(target_size.x), static_cast<u32>(target_size.y));
		push_notification(msg, editor_notification_severity_e::success);
	}

	void editor_panel_texture_packer_t::on_channel_browse_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		channel_slot_t& slot	 = *static_cast<channel_slot_t*>(user_data);
		const string_t	selected = process::select_file("Select Texture Image", "png;jpg;jpeg;tga;bmp");

		if (!selected.empty())
			slot.panel->assign_channel_file(slot.channel_index, selected.c_str());
	}

	void editor_panel_texture_packer_t::on_channel_clear_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		channel_slot_t& slot = *static_cast<channel_slot_t*>(user_data);
		slot.panel->clear_channel(slot.channel_index);
	}

	void editor_panel_texture_packer_t::on_channel_path_submitted(void* user_data)
	{
		channel_slot_t& slot = *static_cast<channel_slot_t*>(user_data);

		if (slot.display_text.empty())
		{
			slot.panel->clear_channel(slot.channel_index);
			return;
		}

		string_t path = slot.display_text;
		file_system_t::fix_path(path);

		if (!file_system_t::is_absolute_path(path.c_str()))
		{
			const string_t& assets_path = editor_project_t::get()._runtime.assets_path;

			if (path.starts_with("assets/"))
				path = assets_path + path.substr(7);
			else
				path = assets_path + path;
		}

		slot.panel->assign_channel_file(slot.channel_index, path.c_str());
	}

	u16 editor_panel_texture_packer_t::get_channel_source(void* user_data)
	{
		const channel_slot_t& slot = *static_cast<const channel_slot_t*>(user_data);
		return static_cast<u16>(slot.source_channel);
	}

	void editor_panel_texture_packer_t::on_channel_source_selected(u16 value, void* user_data)
	{
		channel_slot_t& slot = *static_cast<channel_slot_t*>(user_data);
		slot.source_channel	 = static_cast<source_channel_e>(value);
	}

	void editor_panel_texture_packer_t::on_output_folder_browse_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		editor_panel_texture_packer_t& panel	= *static_cast<editor_panel_texture_packer_t*>(user_data);
		const string_t				   selected = process::select_folder("Select Output Folder Inside assets/");

		if (selected.empty())
			return;

		string_t rel = {};

		if (!try_make_relative_inside_assets(editor_project_t::get()._runtime.assets_path, selected.c_str(), rel))
		{
			panel.push_notification("Output folder must be inside the project's assets directory.", editor_notification_severity_e::warning);
			return;
		}

		panel._output_folder = format_assets_display_folder(rel);
		panel._output_folder_input.refresh_field_data();
	}

	void editor_panel_texture_packer_t::on_output_folder_submitted(void* user_data)
	{
		editor_panel_texture_packer_t& panel	   = *static_cast<editor_panel_texture_packer_t*>(user_data);
		string_t					   folder_rel  = {};
		string_t					   folder_full = {};

		if (!panel.resolve_output_folder(folder_rel, folder_full))
		{
			panel.push_notification("Output folder must be inside the project's assets directory.", editor_notification_severity_e::warning);
			panel._output_folder = "assets/";
			panel._output_folder_input.refresh_field_data();
			return;
		}

		panel._output_folder = format_assets_display_folder(folder_rel);
		panel._output_folder_input.refresh_field_data();
	}

	u16 editor_panel_texture_packer_t::get_resolution_mode(void* user_data)
	{
		return static_cast<u16>(static_cast<const editor_panel_texture_packer_t*>(user_data)->_resolution_mode);
	}

	void editor_panel_texture_packer_t::on_resolution_mode_selected(u16 value, void* user_data)
	{
		editor_panel_texture_packer_t& panel = *static_cast<editor_panel_texture_packer_t*>(user_data);
		panel._resolution_mode				 = static_cast<resolution_mode_e>(value);
		panel.refresh_size_warning();
	}

	u16 editor_panel_texture_packer_t::get_output_channels(void* user_data)
	{
		return static_cast<u16>(static_cast<const editor_panel_texture_packer_t*>(user_data)->_output_channels);
	}

	void editor_panel_texture_packer_t::on_output_channels_selected(u16 value, void* user_data)
	{
		static_cast<editor_panel_texture_packer_t*>(user_data)->_output_channels = static_cast<output_channels_e>(value);
	}

	u16 editor_panel_texture_packer_t::get_compression(void* user_data)
	{
		return static_cast<u16>(static_cast<const editor_panel_texture_packer_t*>(user_data)->_compression);
	}

	void editor_panel_texture_packer_t::on_compression_selected(u16 value, void* user_data)
	{
		static_cast<editor_panel_texture_packer_t*>(user_data)->_compression = static_cast<texture_compression_e>(value);
	}

	void editor_panel_texture_packer_t::on_reset_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_panel_texture_packer_t*>(user_data)->reset_all();
	}

	void editor_panel_texture_packer_t::on_create_clicked(ui::input_router_t& router, ui::widget_id_t id, const vec2f_t& pos, ui::mouse_button_e btn, void* user_data)
	{
		if (btn != ui::mouse_button_e::left)
			return;

		static_cast<editor_panel_texture_packer_t*>(user_data)->pack_and_create();
	}

	bool editor_panel_texture_packer_t::on_payload_drop(const editor_payload_t& payload, void* user_data)
	{
		editor_panel_texture_packer_t& panel = *static_cast<editor_panel_texture_packer_t*>(user_data);
		panel._hovered_drop_channel			 = -1;

		if (panel._ui == nullptr || panel._root == NULL_WIDGET)
			return false;

		const ui::layout_tree_t& tree	 = panel._ui->get_tree();
		const bool				 visible = (tree.in_const(panel._root).flags & ui::wf_visible) != 0;

		if (!visible || payload.type != editor_payload_type_e::asset || payload.user_ptr == nullptr)
			return false;

		const vec2f_t& mouse = panel._ui->get_input().get_mouse_position();

		for (u8 i = 0; i < CHANNEL_COUNT; ++i)
		{
			const ui::layout_out_t& out = tree.out(panel._channels[i].root);

			if (!rectf_t{out.pos.x, out.pos.y, out.size.x, out.size.y}.contains(mouse))
				continue;

			const sid_t			  asset_guid = *static_cast<const sid_t*>(payload.user_ptr);
			const editor_asset_t* asset		 = editor_asset_manager_t::get().find_asset(asset_guid);

			if (asset == nullptr || asset->descriptor != "texture"_hs)
			{
				panel.push_notification("Only texture assets can be dropped into a channel slot.", editor_notification_severity_e::warning);
				return true;
			}

			string_t source_full_path = {};

			if (!editor_asset_manager_t::get().resolve_source_full_path(asset->source_guid, source_full_path))
			{
				panel.push_notification("Could not resolve source image for the dropped texture asset.", editor_notification_severity_e::error);
				return true;
			}

			const string_t display_name = "assets/" + file_system_t::remove_extensions_from_path(asset->runtime.relative_path);
			panel.assign_channel_file(i, source_full_path.c_str(), display_name.c_str());
			return true;
		}

		return false;
	}

	void editor_panel_texture_packer_t::on_payload_tick(const editor_payload_t& payload, const vec2i16_t& abs_mouse_pos, void* user_data)
	{
		editor_panel_texture_packer_t& panel = *static_cast<editor_panel_texture_packer_t*>(user_data);
		panel._hovered_drop_channel			 = -1;

		if (panel._ui == nullptr || panel._root == NULL_WIDGET)
			return;

		const ui::layout_tree_t& tree	 = panel._ui->get_tree();
		const bool				 visible = (tree.in_const(panel._root).flags & ui::wf_visible) != 0;

		if (!visible || payload.type != editor_payload_type_e::asset || payload.user_ptr == nullptr)
			return;

		const vec2f_t& mouse = panel._ui->get_input().get_mouse_position();

		for (u8 i = 0; i < CHANNEL_COUNT; ++i)
		{
			const ui::layout_out_t& out = tree.out(panel._channels[i].root);

			if (rectf_t{out.pos.x, out.pos.y, out.size.x, out.size.y}.contains(mouse))
			{
				panel._hovered_drop_channel = static_cast<i8>(i);
				return;
			}
		}
	}

	void editor_panel_texture_packer_t::on_payload_end(const editor_payload_t& payload, void* user_data)
	{
		static_cast<editor_panel_texture_packer_t*>(user_data)->_hovered_drop_channel = -1;
	}

	void editor_panel_texture_packer_t::draw_channel_row(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const channel_slot_t&				 slot  = *static_cast<const channel_slot_t*>(user_data);
		const editor_panel_texture_packer_t& panel = *slot.panel;
		const ui::ui_context&				 ui	   = *panel._ui;
		const editor_theme_t&				 theme = editor_theme_t::get();
		const ui::layout_out_t&				 out   = ui.get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const f32					scale	   = ui::get_valid_scale(ui.get_ui_scale());
		const u32					draw_order = ui.get_tree().draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};
		const bool					drop_hover = panel._hovered_drop_channel == static_cast<i8>(slot.channel_index);

		if (drop_hover)
		{
			const ui::vg_rect_paint_t hover_rect{
				.fill_color_a	   = theme.color_accent1_subtle_bg,
				.fill_color_b	   = theme.color_accent1_subtle_bg,
				.outline_color	   = theme.color_accent1_subtle_border,
				.outline_thickness = theme.outline_thickness,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, hover_rect, state, draw_order);
		}
		else if ((slot.channel_index & 1u) != 0u)
		{
			const ui::vg_rect_paint_t alt_rect{
				.fill_color_a = theme.color_row_alt,
				.fill_color_b = theme.color_row_alt,
			};

			canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, alt_rect, state, draw_order);
		}

		const vec4f_t strip_col = get_channel_accent_color(theme, slot.channel_index);

		const ui::vg_rect_paint_t strip_rect{
			.fill_color_a = strip_col,
			.fill_color_b = strip_col,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + theme.tree_accent_width * scale, out.pos.y + out.size.y}, strip_rect, state, draw_order);

		const ui::vg_rect_paint_t border_rect{
			.fill_color_a = theme.color_row_border,
			.fill_color_b = theme.color_row_border,
		};

		canvas.add_rect({out.pos.x, out.pos.y + out.size.y - 1.0f}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, border_rect, state, draw_order);
	}

	void editor_panel_texture_packer_t::draw_footer_bar(ui::paint_layer_t& paint, ui::widget_id_t id, ui::vg_canvas_t& canvas, void* user_data)
	{
		const ui::ui_context&	ui	  = *static_cast<const ui::ui_context*>(user_data);
		const editor_theme_t&	theme = editor_theme_t::get();
		const ui::layout_out_t& out	  = ui.get_tree().out(id);

		if (out.size.x <= 0.0f || out.size.y <= 0.0f)
			return;

		const u32					draw_order = ui.get_tree().draw_order_const(id);
		const ui::ui_render_state_t state{.pipeline = paint.get_pipelines().default_pipeline};

		const ui::vg_rect_paint_t bg_rect{
			.fill_color_a = theme.color_frame_light,
			.fill_color_b = theme.color_frame_light,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + out.size.y}, bg_rect, state, draw_order);

		const ui::vg_rect_paint_t border_rect{
			.fill_color_a = theme.color_row_border,
			.fill_color_b = theme.color_row_border,
		};

		canvas.add_rect({out.pos.x, out.pos.y}, {out.pos.x + out.size.x, out.pos.y + 1.0f}, border_rect, state, draw_order);
	}
}
