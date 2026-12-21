#pragma once

namespace sfg
{
	class plugin_type_schema_t;
}

namespace game
{
	/// <summary>
	/// Registers all game-defined enums, structs, and ECS components into the engine's reflection and ECS registries.
	/// </summary>
	class game_plugin_type_registry_t final
	{
	public:
		game_plugin_type_registry_t() = delete;

		/// <summary>Populates <paramref name="schema"/> with all plugin reflected types and ECS components during plugin staging.</summary>
		static void register_types(sfg::plugin_type_schema_t& schema);
	};
}
