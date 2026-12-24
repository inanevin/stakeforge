#include "game_plugin_type_registry.hpp"
#include "game_world.hpp"

#ifdef SFG_EDITOR
#include "editor/game_editor.hpp"
#endif

#include <sfg/core/runtime/plugin/game_plugin_api.hpp>
#include <sfg/core/runtime/resources/shader_cook_variants.hpp>

namespace game
{
	// Optional custom shader cooking hook called by the asset cooker for shaders whose cook config
	// uses shader_type_e::custom_shader. Return true if handled (result.is_valid() must be true);
	// return false to fall back to the engine's custom fallback shader.
	bool cook_custom_shader(const sfg::shader_custom_cook_request_t& request, sfg::shader_custom_cook_result_t& result)
	{
		/*
		// Example 1: Reuse a built-in engine recipe for a custom shader type name
		// (set Type = Custom Shader and Custom Type Name = "my_object_shader" in the shader asset's cook options).
		if (request.type_name == "my_object_shader")
			return sfg::shader_cook_variants_t::cook_object_shader(request.source, request.include_paths, result.compiles, result.psos);

		// Example 2: Compile a custom VS/PS permutation and PSO manually via sfg::gfx_backend_t
		// (requires <sfg/core/gfx/backend/backend.hpp>, <sfg/core/gfx/common/blend_attachments.hpp>, <sfg/core/gfx/common/format.hpp>).
		if (request.type_name == "my_custom_pass")
		{
			sfg::gfx_backend_t& backend = sfg::gfx_backend_t::get();

			sfg::span_t<u8> vs_blob = {};
			sfg::span_t<u8> ps_blob = {};
			sfg::span_t<u8> dummy	= {};

			if (!backend.compile_shader_vertex_pixel(static_cast<u8>(sfg::shader_stage_e::vertex), request.source, {}, request.include_paths, "VSMain", vs_blob, false, dummy))
				return false;

			if (!backend.compile_shader_vertex_pixel(static_cast<u8>(sfg::shader_stage_e::fragment), request.source, {}, request.include_paths, "PSMain", ps_blob, false, dummy))
			{
				delete[] vs_blob.data;
				return false;
			}

			sfg::cook_compile_variant_t& compile = result.compiles.emplace_back();

			sfg::cook_stage_blob_t& vs_stage = compile.stages.emplace_back();
			vs_stage.stage					 = static_cast<u8>(sfg::shader_stage_e::vertex);
			vs_stage.bytes.assign(vs_blob.data, vs_blob.data + vs_blob.size);
			delete[] vs_blob.data;

			sfg::cook_stage_blob_t& ps_stage = compile.stages.emplace_back();
			ps_stage.stage					 = static_cast<u8>(sfg::shader_stage_e::fragment);
			ps_stage.bytes.assign(ps_blob.data, ps_blob.data + ps_blob.size);
			delete[] ps_blob.data;

			sfg::shader_desc_t desc = {};
			desc.topo				= sfg::topology_e::triangle_list;
			desc.cull				= sfg::cull_mode_e::back;
			desc.front				= sfg::front_face_e::cw;
			desc.fill				= sfg::fill_mode_e::solid;
			desc.poly_mode			= sfg::polygon_mode_e::fill;
			desc.samples			= 1;
			desc.add_attachment({.format = sfg::format_e::r16g16b16a16_sfloat, .blend_attachment = sfg::blend_attachments_t::get_none()});

			result.psos.push_back({.desc = desc, .variant_flags = 0, .compile_variant_index = 0});
			return result.is_valid();
		}
		*/

		return false;
	}

	// Called once after the plugin DLL is loaded and its reflected types have been registered
	// (including after an editor hot-reload). Initialize plugin-wide state here.
	void load()
	{
#ifdef SFG_EDITOR
		game_editor_t::init();
#endif
	}

	// Called right before the plugin DLL is unloaded or hot-reloaded.
	// Release any plugin-wide resources, panels, or callbacks acquired in load().
	void unload()
	{
#ifdef SFG_EDITOR
		game_editor_t::uninit();
#endif
	}

	// Called on the main thread each editor tick while editing (not playing) a world.
	// Guarded by SFG_EDITOR so editor-only code is stripped out of Packaged builds.
	void editor_tick(sfg::world_t& world, f32 dt)
	{
#ifdef SFG_EDITOR
		game_editor_t::tick(world, dt);
#endif
	}
}

// Required DLL entry point queried by Stakeforge to bind the plugin's callbacks.
// Must reject mismatched API versions by returning false.
SFG_GAME_PLUGIN_ENTRY bool sfg_get_game_plugin_callbacks(u32 api_version, sfg::game_plugin_callbacks_t& callbacks)
{
	if (api_version != sfg::GAME_PLUGIN_API_VERSION)
		return false;

	callbacks = {
		.cook_custom_shader	 = game::cook_custom_shader,
		.get_world_config	 = game::game_world_t::get_world_config,
		.register_types		 = game::game_plugin_type_registry_t::register_types,
		.load				 = game::load,
		.unload				 = game::unload,
		.editor_tick		 = game::editor_tick,
		.begin_play			 = game::game_world_t::begin_play,
		.end_play			 = game::game_world_t::end_play,
		.tick_logic			 = game::game_world_t::tick_logic,
		.tick_post_physics	 = game::game_world_t::tick_post_physics,
		.tick_post_animation = game::game_world_t::tick_post_animation,
		.key_event			 = game::game_world_t::key_event,
		.mouse_button_event	 = game::game_world_t::mouse_button_event,
		.mouse_move_event	 = game::game_world_t::mouse_move_event,
		.mouse_wheel_event	 = game::game_world_t::mouse_wheel_event,
		.focus_event		 = game::game_world_t::focus_event,
		.physics_contact	 = game::game_world_t::physics_contact,
		.animation_event	 = game::game_world_t::animation_event,
		.sequence_started	 = game::game_world_t::sequence_started,
		.sequence_finished	 = game::game_world_t::sequence_finished,
		.sequence_event		 = game::game_world_t::sequence_event,
		.canvas_event		 = game::game_world_t::canvas_event,
		.tick_post			 = game::game_world_t::tick_post,
		.update				 = game::game_world_t::update,
	};

	return true;
}
