#pragma once

#include <sfg/core/common/size_definitions.hpp>

namespace sfg
{
	class world_t;
}

namespace game
{
	/// <summary>
	/// Editor-only lifecycle and tick hooks for custom panels, debug visualization, viewport helpers, and edit-time tools.
	/// Sources under <c>editor/</c> are excluded from <c>Packaged</c> builds automatically by <c>CMakeLists.txt</c>.
	/// </summary>
	class game_editor_t final
	{
	public:
		game_editor_t() = delete;

		/// <summary>Called from <c>game::load()</c> in editor builds to register custom editor panels and editor-only tools.</summary>
		static void init();

		/// <summary>Called from <c>game::unload()</c> in editor builds to unregister custom editor panels before unload or hot-reload.</summary>
		static void uninit();

		/// <summary>Invoked on the main thread each editor tick while editing (not playing) <paramref name="world"/>; <paramref name="dt"/> is in seconds.</summary>
		static void tick(sfg::world_t& world, f32 dt);
	};
}
