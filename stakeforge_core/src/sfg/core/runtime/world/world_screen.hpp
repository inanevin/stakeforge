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

#pragma once

#include "core/common/sfg_exports.hpp"

#include "core/math/mat4x4.hpp"
#include "core/math/vec2f.hpp"
#include "core/math/vec2i16.hpp"
#include "core/math/vec2u16.hpp"
#include "core/math/vec4f.hpp"

namespace sfg
{
	struct window_runtime_t;
	struct world_renderer_view_t;
	enum class window_cursor_confinement_e : u8;

	/// <summary>
	/// World-space ray defined by an origin point and a unit direction vector.
	/// </summary>
	struct world_ray_t
	{
		vec3f_t origin	  = vec3f_t::zero;
		vec3f_t direction = vec3f_t::forward;
	};

	/// <summary>
	/// Tracks the active viewport geometry, camera projection matrices, screen/world coordinate conversions, and cursor confinement state for a <see cref="world_t"/>.
	/// </summary>
	class SFG_API world_screen_t final
	{
	public:
		world_screen_t()								 = default;
		~world_screen_t()								 = default;
		world_screen_t(const world_screen_t&)			 = delete;
		world_screen_t& operator=(const world_screen_t&) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Initializes viewport and render dimensions to <paramref name="render_size"/>.</summary>
		void init(vec2u16_t render_size);

		/// <summary>[Engine Internal] Resets viewport, camera, and cursor state.</summary>
		void uninit();

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------

		/// <summary>[Engine Internal] Updates the input viewport rectangle (<c>x, y, width, height</c>), render resolution, and DPI scale.</summary>
		void set_viewport(const vec4f_t& input_rect, vec2u16_t render_size, f32 dpi_scale);

		/// <summary>[Engine Internal] Updates the target render resolution in pixels.</summary>
		void set_render_size(vec2u16_t render_size);

		/// <summary>[Engine Internal] Caches the active camera's view-projection and inverse view-projection matrices from <paramref name="view"/>.</summary>
		void update_camera(const world_renderer_view_t& view);

		/// <summary>[Engine Internal] Marks the cached camera matrices as invalid.</summary>
		void clear_camera();

		/// <summary>Projects a world-space point into window/input screen coordinates (pixels, top-left origin).</summary>
		/// <returns><c>true</c> if the camera is valid and the point lies in front of the camera.</returns>
		bool world_to_screen(const vec3f_t& world_position, vec2f_t& out_screen_position) const;

		/// <summary>Unprojects a screen-space point at reverse-Z NDC depth <paramref name="ndc_depth"/> (<c>1.0</c> = near plane, <c>0.0</c> = far plane) into world space.</summary>
		/// <returns><c>true</c> if the camera and viewport are valid and unprojection succeeded.</returns>
		bool screen_to_world(const vec2f_t& screen_position, f32 ndc_depth, vec3f_t& out_world_position) const;

		/// <summary>Converts a window/input screen position into render-target pixel coordinates.</summary>
		vec2f_t screen_to_render_position(const vec2f_t& screen_position) const;

		/// <summary>Requests a cursor confinement mode to be applied to the host window.</summary>
		void set_cursor_confinement(window_cursor_confinement_e confinement);

		/// <summary>Requests a cursor anchor position (viewport pixels) used when confinement mode is <see cref="window_cursor_confinement_e::position"/>.</summary>
		void set_cursor_confinement_position(const vec2i16_t& position);

		/// <summary>Requests showing or hiding the OS cursor for this world viewport.</summary>
		void set_cursor_visible(bool visible);

		/// <summary>Resets requested cursor confinement to unconstrained and restores cursor visibility.</summary>
		void reset_cursor();

		/// <summary>[Engine Internal] Applies the requested cursor visibility and confinement state to <paramref name="runtime"/>.</summary>
		/// <param name="enabled">If <c>false</c>, forces the OS cursor visible and unconstrained (e.g. while an editor viewport is inactive).</param>
		void apply_cursor(window_runtime_t& runtime, bool enabled = true);

		/// <summary>Projects <paramref name="world_position"/> using <paramref name="view_proj"/> into normalized viewport coordinates in <c>[0, 1]</c> (top-left origin, Y downward).</summary>
		/// <returns><c>true</c> if the point has positive clip <c>w</c> (in front of the camera).</returns>
		static bool world_position_to_relative_position(const mat4x4_t& view_proj, const vec3f_t& world_position, vec2f_t& out_relative_position);

		/// <summary>Unprojects a normalized top-left viewport coordinate in <c>[0, 1]</c> at reverse-Z NDC depth <paramref name="ndc_depth"/> (<c>1.0</c> = near, <c>0.0</c> = far) into world space.</summary>
		static bool relative_position_to_world_position(const mat4x4_t& inv_view_proj, const vec2f_t& relative_position, f32 ndc_depth, vec3f_t& out_world_position);

		/// <summary>Constructs a world-space picking ray through a normalized top-left viewport coordinate in <c>[0, 1]</c>.</summary>
		static bool relative_position_to_world_ray(const mat4x4_t& inv_view_proj, const vec2f_t& relative_position, world_ray_t& out_ray);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		/// <summary>Returns the active input viewport rectangle as <c>(x, y, width, height)</c> in window coordinates.</summary>
		inline const vec4f_t& get_input_rect() const
		{
			return _viewport_rect;
		}

		/// <summary>Returns the current render target dimensions in pixels.</summary>
		inline vec2u16_t get_render_size() const
		{
			return _render_size;
		}

		/// <summary>Returns the current display DPI scale factor.</summary>
		inline f32 get_dpi_scale() const
		{
			return _dpi_scale;
		}

		/// <summary>Returns <c>true</c> if valid camera matrices have been uploaded for the current frame.</summary>
		inline bool is_camera_valid() const
		{
			return _has_camera;
		}

		/// <summary>Returns the requested cursor confinement mode.</summary>
		inline window_cursor_confinement_e get_cursor_confinement() const
		{
			return _cursor_confinement;
		}

		/// <summary>Returns the requested cursor confinement anchor position in viewport coordinates.</summary>
		inline const vec2i16_t& get_cursor_confinement_position() const
		{
			return _cursor_confinement_position;
		}

		/// <summary>Returns <c>true</c> if the OS cursor is requested to be visible.</summary>
		inline bool is_cursor_visible() const
		{
			return _cursor_visible;
		}

	private:
		mat4x4_t					_view_proj					 = mat4x4_t::identity;
		mat4x4_t					_inv_view_proj				 = mat4x4_t::identity;
		vec4f_t						_viewport_rect				 = vec4f_t::zero;
		vec2i16_t					_cursor_confinement_position = vec2i16_t::zero;
		vec2u16_t					_render_size				 = vec2u16_t::zero;
		f32							_dpi_scale					 = 1.0f;
		bool						_has_camera					 = false;
		window_cursor_confinement_e _cursor_confinement			 = {};
		bool						_cursor_visible				 = true;
		bool						_cursor_position_pending	 = false;
	};
}
