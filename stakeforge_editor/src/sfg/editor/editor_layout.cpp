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
#include "editor/editor_layout.hpp"
#include "editor/editor_surface.hpp"
#include "editor/ui/panels/editor_panel_types.hpp"
#include "editor/ui/panels/editor_primary_base.hpp"
#include <sfg/core/vendor/nhlohmann/json.hpp>

namespace sfg
{
	void editor_layout_t::load_surface_default_layout(editor_surface_t& surface)
	{
		nlohmann::json layout = {
			{"version", 1},
			{"root",
			 nlohmann::json{
				 {"type", "split"},
				 {"direction", "horizontal"},
				 {"split_value", 0.22f},
				 {"negative", nlohmann::json{{"type", "leaf"}, {"panels", nlohmann::json::array({nlohmann::json{{"type", EDITOR_PANEL_TYPE_ENTITIES}, {"data", nlohmann::json::object()}}})}}},
				 {"positive",
				  nlohmann::json{
					  {"type", "split"},
					  {"direction", "horizontal"},
					  {"split_value", 0.72f},
					  {"negative",
					   nlohmann::json{
						   {"type", "split"},
						   {"direction", "vertical"},
						   {"split_value", 0.68f},
						   {"negative", nlohmann::json{{"type", "leaf"}, {"panels", nlohmann::json::array({nlohmann::json{{"type", EDITOR_PANEL_TYPE_WORLD}, {"data", nlohmann::json::object()}}})}}},
						   {"positive",
							nlohmann::json{{"type", "leaf"},
										   {"panels",
											nlohmann::json::array({nlohmann::json{{"type", EDITOR_PANEL_TYPE_ASSETS}, {"data", nlohmann::json::object()}},
																   nlohmann::json{{"type", EDITOR_PANEL_TYPE_LOG}, {"data", nlohmann::json::object()}},
																   nlohmann::json{{"type", EDITOR_PANEL_TYPE_RESOURCES}, {"data", nlohmann::json::object()}}})}}},
					   }},
					  {"positive", nlohmann::json{{"type", "leaf"}, {"panels", nlohmann::json::array({nlohmann::json{{"type", EDITOR_PANEL_TYPE_INSPECTOR}, {"data", nlohmann::json::object()}}})}}},
				  }},
			 }},
		};

		if (surface.type == editor_surface_type_e::primary)
			surface.primary->get_dock_widget().from_json(layout);
	}

	void to_json(nlohmann::json& j, const editor_layout_window_t& window)
	{
		j["pos"]		  = nlohmann::json::array_t({window.pos.x, window.pos.y});
		j["size"]		  = nlohmann::json::array_t({window.size.x, window.size.y});
		j["is_primary"]	  = window.is_primary;
		j["maximized"]	  = window.maximized;
		j["dock_layout"]  = window.dock_layout;
		j["main_toolbar"] = window.main_toolbar;
	}

	void to_json(nlohmann::json& j, const editor_layout_t& layout)
	{
		j["windows"] = layout.windows;
	}

	void from_json(const nlohmann::json& j, editor_layout_window_t& window)
	{
		window.pos	= {64, 64};
		window.size = {1920, 1080};

		if (j.contains("pos"))
		{
			const auto& pos = j.at("pos");
			window.pos		= {pos.at(0).get<i16>(), pos.at(1).get<i16>()};
		}

		if (j.contains("size"))
		{
			const auto& size = j.at("size");
			window.size		 = {size.at(0).get<u16>(), size.at(1).get<u16>()};
		}

		window.is_primary	= j.value("is_primary", false);
		window.maximized	= j.value("maximized", false);
		window.dock_layout	= j.value("dock_layout", nlohmann::json::object_t{});
		window.main_toolbar = j.value("main_toolbar", nlohmann::json::object_t{});
	}

	void from_json(const nlohmann::json& j, editor_layout_t& layout)
	{
		layout.windows = j.value("windows", vector_t<editor_layout_window_t>{});
	}
}
