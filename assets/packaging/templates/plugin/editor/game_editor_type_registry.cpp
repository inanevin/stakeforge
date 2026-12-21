#include "game_editor_type_registry.hpp"

#include "../game_components.hpp"

#include <sfg/core/reflection/plugin_type_schema.hpp>

namespace game
{
	void game_editor_type_registry_t::register_types(sfg::plugin_type_schema_t& schema)
	{
		// Register editor-only helper structs or tooling components into schema here.
	}
}
