#include "editor/game_editor_example_panel.hpp"

#include <sfg/core/io/log.hpp>
#include <sfg/core/runtime/ui/ui_context.hpp>
#include <sfg/editor/ui/editor_text_rasterization.hpp>
#include <sfg/editor/ui/panels/editor_theme.hpp>
#include <cstdio>

namespace game
{
	void game_editor_example_panel_t::init(sfg::ui::ui_context_t& ui, sfg::ui::widget_id_t parent)
	{
		sfg::editor_panel_t::init(ui, parent);

		sfg::ui::layout_tree_t&	   tree	 = ui.get_tree();
		const sfg::editor_theme_t& theme = sfg::editor_theme_t::get();

		sfg::ui::layout_in_t& root_in = tree.in(_root);
		root_in.flow				  = sfg::ui::flow_e::column;
		root_in.child_spacing		  = theme.margin_vertical;
		root_in.child_margins		  = {theme.margin_vertical, theme.margin_horizontal, theme.margin_vertical, theme.margin_horizontal};

		_label = ui.allocate_widget();
		ui.set_widget_debug_name(_label, "game_example_panel_label");
		tree.attach(_root, _label);

		_button.init(ui, _root, {.text = "Click Me", .width = {.mode = sfg::editor_widget_width_e::fixed, .value = 120.0f}, .style = sfg::editor_widget_button_style_e::accent_subtle});
		ui.get_input().set_listener(_button.get_root(), {.on_click = on_button_clicked, .user_data = this});

		update_label();
	}

	void game_editor_example_panel_t::uninit()
	{
		if (is_inited())
			_button.uninit();

		_label = NULL_WIDGET;
		sfg::editor_panel_t::uninit();
	}

	void game_editor_example_panel_t::on_button_clicked(sfg::ui::input_router_t& router, sfg::ui::widget_id_t id, const sfg::vec2f_t& pos, sfg::ui::mouse_button_e btn, void* user_data)
	{
		if (btn != sfg::ui::mouse_button_e::left || user_data == nullptr)
			return;

		auto* self = static_cast<game_editor_example_panel_t*>(user_data);
		++self->_click_count;
		self->update_label();
		SFG_GAME_INFO("example panel button clicked ({0})", self->_click_count);
	}

	void game_editor_example_panel_t::update_label()
	{
		if (!is_inited() || _label == NULL_WIDGET)
			return;

		char text[96] = {};
		std::snprintf(text, sizeof(text), "Example Game Panel - Clicks: %u", _click_count);

		const sfg::editor_theme_t& theme = sfg::editor_theme_t::get();
		_ui->set_widget_text(_label, text);
		_ui->get_paint().set_text(_label,
								  _ui->widget_text(_label),
								  _ui->widget_text_len(_label),
								  {
									  .font		   = theme.font_default,
									  .color	   = theme.color_text0,
									  .point_size  = theme.text_default_px_size,
									  .spacing	   = 0,
									  .raster_mode = sfg::editor_text_rasterization_t::get_rasterization_type(),
								  });
	}
}
