#pragma once

#include <sfg/core/runtime/world/ecs_defs.hpp>

namespace sfg
{
	class world_t;
	enum class input_code_e : u16;
	enum class input_action_e : u8;
	struct physics_contact_event_t;
	struct canvas_event_t;
	struct sequence_event_t;
	struct vec2u16_t;
	struct world_config_t;
	enum class world_config_type_e : u8;
}

namespace game
{
	/// <summary>
	/// Gameplay lifecycle, simulation ticks, input handlers, and world event callbacks bound to <see cref="sfg::game_plugin_callbacks_t"/>.
	/// Fixed-step simulation order per tick is: <see cref="tick_logic"/> -> physics -> <see cref="tick_post_physics"/> ->
	/// skeletal animation -> <see cref="tick_post_animation"/> -> events -> <see cref="tick_post"/>;
	/// <see cref="update"/> runs once per rendered frame at variable frame rate.
	/// </summary>
	class game_world_t final
	{
	public:
		game_world_t() = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>
		/// Optional hook invoked before creating a world (<paramref name="type"/> = main or preview) at <paramref name="render_resolution"/>.
		/// <paramref name="config"/> is pre-populated with engine defaults; return <c>true</c> to apply edits (keeping
		/// <c>config.world.render_resolution == config.render_context.size</c>) or <c>false</c> to use defaults unchanged.
		/// </summary>
		static bool get_world_config(sfg::world_config_type_e type, sfg::vec2u16_t render_resolution, sfg::world_config_t& config);

		/// <summary>Invoked once when a play session begins for <paramref name="world"/>.</summary>
		static void begin_play(sfg::world_t& world);

		/// <summary>Invoked once when a play session ends for <paramref name="world"/>.</summary>
		static void end_play(sfg::world_t& world);

		// -----------------------------------------------------------------------------
		// simulation
		// -----------------------------------------------------------------------------

		/// <summary>Fixed-step gameplay logic tick executed before physics simulation; <paramref name="dt"/> is in seconds.</summary>
		static void tick_logic(sfg::world_t& world, f32 dt);

		/// <summary>Fixed-step gameplay tick executed immediately after physics simulation; <paramref name="dt"/> is in seconds.</summary>
		static void tick_post_physics(sfg::world_t& world, f32 dt);

		/// <summary>Fixed-step gameplay tick executed immediately after skeletal animation evaluation; <paramref name="dt"/> is in seconds.</summary>
		static void tick_post_animation(sfg::world_t& world, f32 dt);

		/// <summary>Late fixed-step gameplay tick executed after animation and queued world events; <paramref name="dt"/> is in seconds.</summary>
		static void tick_post(sfg::world_t& world, f32 dt);

		/// <summary>Variable-rate per-frame update invoked once per rendered frame (useful for camera smoothing, HUD, or non-fixed-step updates).</summary>
		static void update(sfg::world_t& world);

		// -----------------------------------------------------------------------------
		// input
		// -----------------------------------------------------------------------------

		/// <summary>Handles a keyboard key press, repeat, or release event delivered to <paramref name="world"/>.</summary>
		static void key_event(sfg::world_t& world, sfg::input_code_e key, u16 scan_code, sfg::input_action_e action);

		/// <summary>Handles a mouse button event at viewport coordinates (<paramref name="position_x"/>, <paramref name="position_y"/>).</summary>
		static void mouse_button_event(sfg::world_t& world, sfg::input_code_e button, sfg::input_action_e action, f32 position_x, f32 position_y);

		/// <summary>Handles cursor movement at (<paramref name="position_x"/>, <paramref name="position_y"/>) with per-event delta (<paramref name="delta_x"/>, <paramref name="delta_y"/>).</summary>
		static void mouse_move_event(sfg::world_t& world, f32 position_x, f32 position_y, f32 delta_x, f32 delta_y);

		/// <summary>Handles mouse wheel scrolling with scroll amount <paramref name="delta"/> at (<paramref name="position_x"/>, <paramref name="position_y"/>).</summary>
		static void mouse_wheel_event(sfg::world_t& world, f32 position_x, f32 position_y, f32 delta);

		/// <summary>Handles world input focus changes (<paramref name="focused"/> is <c>true</c> when the viewport gains focus).</summary>
		static void focus_event(sfg::world_t& world, bool focused);

		// -----------------------------------------------------------------------------
		// events
		// -----------------------------------------------------------------------------

		/// <summary>Handles a physics collision or sensor trigger event (<see cref="sfg::physics_contact_event_t"/>) generated during the physics step.</summary>
		static void physics_contact(sfg::world_t& world, const sfg::physics_contact_event_t& contact);

		/// <summary>Handles a named animation event (<paramref name="event"/> string hash) fired by <paramref name="entity"/>.</summary>
		static void animation_event(sfg::world_t& world, sfg::entity_id_t entity, sfg::sid_t event);

		/// <summary>Handles a sequence-started lifecycle notification when <paramref name="entity"/> begins playing a sequence.</summary>
		static void sequence_started(sfg::world_t& world, sfg::entity_id_t entity);

		/// <summary>Handles a sequence-finished lifecycle notification when <paramref name="entity"/> reaches the end of a non-looping sequence or skips to the end.</summary>
		static void sequence_finished(sfg::world_t& world, sfg::entity_id_t entity);

		/// <summary>Handles a custom timeline sequence event (<see cref="sfg::sequence_event_t"/>) fired by <paramref name="entity"/>.</summary>
		static void sequence_event(sfg::world_t& world, sfg::entity_id_t entity, const sfg::sequence_event_t& event);

		/// <summary>Handles an interactive UI widget event raised by an in-world canvas (<see cref="sfg::canvas_event_t"/>).</summary>
		static void canvas_event(sfg::world_t& world, const sfg::canvas_event_t& event);
	};
}
