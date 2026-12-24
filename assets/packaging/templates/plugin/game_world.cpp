#include "game_world.hpp"

#include <sfg/core/input/input_common.hpp>
#include <sfg/core/input/input_mappings.hpp>
#include <sfg/core/runtime/world/world.hpp>
#include <sfg/core/runtime/world/world_config.hpp>

namespace game
{
	bool game_world_t::get_world_config(sfg::world_config_type_e type, sfg::vec2u16_t render_resolution, sfg::world_config_t& config)
	{
		return true;
	}

	void game_world_t::begin_play(sfg::world_t& world)
	{
	}

	void game_world_t::end_play(sfg::world_t& world)
	{
	}

	void game_world_t::tick_logic(sfg::world_t& world, f32 dt)
	{
	}

	void game_world_t::tick_post_physics(sfg::world_t& world, f32 dt)
	{
	}

	void game_world_t::tick_post_animation(sfg::world_t& world, f32 dt)
	{
	}

	void game_world_t::tick_post(sfg::world_t& world, f32 dt)
	{
	}

	void game_world_t::update(sfg::world_t& world)
	{
	}

	void game_world_t::key_event(sfg::world_t& world, sfg::input_code_e key, u16 scan_code, sfg::input_action_e action)
	{
	}

	void game_world_t::mouse_button_event(sfg::world_t& world, sfg::input_code_e button, sfg::input_action_e action, f32 position_x, f32 position_y)
	{
	}

	void game_world_t::mouse_move_event(sfg::world_t& world, f32 position_x, f32 position_y, f32 delta_x, f32 delta_y)
	{
	}

	void game_world_t::mouse_wheel_event(sfg::world_t& world, f32 position_x, f32 position_y, f32 delta)
	{
	}

	void game_world_t::focus_event(sfg::world_t& world, bool focused)
	{
	}

	void game_world_t::physics_contact(sfg::world_t& world, const sfg::physics_contact_event_t& contact)
	{
	}

	void game_world_t::animation_event(sfg::world_t& world, sfg::entity_id_t entity, sfg::sid_t event)
	{
	}

	void game_world_t::sequence_started(sfg::world_t& world, sfg::entity_id_t entity)
	{
	}

	void game_world_t::sequence_finished(sfg::world_t& world, sfg::entity_id_t entity)
	{
	}

	void game_world_t::sequence_event(sfg::world_t& world, sfg::entity_id_t entity, const sfg::sequence_event_t& event)
	{
	}

	void game_world_t::canvas_event(sfg::world_t& world, const sfg::canvas_event_t& event)
	{
	}
}
