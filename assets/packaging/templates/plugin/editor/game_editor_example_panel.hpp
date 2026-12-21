#pragma once

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/runtime/ui/input/input_router.hpp>
#include <sfg/editor/ui/panels/editor_panel.hpp>
#include <sfg/editor/ui/widgets/editor_widget_button.hpp>

namespace game
{
	/// <summary>
	/// Example custom dockable editor panel registered under <c>View -&gt; Panels -&gt; Game -&gt; Example Panel</c>.
	/// Demonstrates subclassing <see cref="sfg::editor_panel_t"/>, styling with <see cref="sfg::editor_theme_t"/>,
	/// and handling widget click events. Automatically preserved across plugin hot-reloads when registered in
	/// <see cref="game_editor_t::init"/> and unregistered in <see cref="game_editor_t::uninit"/>.
	/// </summary>
	class game_editor_example_panel_t final : public sfg::editor_panel_t
	{
	public:
		static inline constexpr sfg::sid_t PANEL_TYPE_ID = sfg::hashing_t::to_sid("game::example_panel");

		game_editor_example_panel_t()  = default;
		~game_editor_example_panel_t() = default;

		/// <summary>Builds the panel's widget hierarchy under <paramref name="parent"/>.</summary>
		void init(sfg::ui::ui_context_t& ui, sfg::ui::widget_id_t parent) override;

		/// <summary>Releases child widgets owned by this panel before tearing down the base panel root.</summary>
		void uninit() override;

	private:
		static void on_button_clicked(sfg::ui::input_router_t& router, sfg::ui::widget_id_t id, const sfg::vec2f_t& pos, sfg::ui::mouse_button_e btn, void* user_data);

		void update_label();

		sfg::editor_widget_button_t _button		 = {};
		sfg::ui::widget_id_t		_label		 = NULL_WIDGET;
		u32							_click_count = 0;
	};
}
