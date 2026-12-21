#pragma once

namespace sfg
{
	class plugin_type_schema_t;
}

namespace game
{
	/// <summary>
	/// Registers editor-only reflected types and components that should not ship in <c>Packaged</c> builds.
	/// Sources under <c>editor/</c> are excluded from <c>Packaged</c> builds automatically by <c>CMakeLists.txt</c>.
	/// </summary>
	class game_editor_type_registry_t final
	{
	public:
		game_editor_type_registry_t() = delete;

		/// <summary>Populates <paramref name="schema"/> with editor-only reflected types during plugin staging.</summary>
		static void register_types(sfg::plugin_type_schema_t& schema);
	};
}
