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

#include "stock_world_renderer_core_context.hpp"
#include "stock_world_renderer_smaa_context.hpp"
#include "stock_world_renderer_ssao_context.hpp"
#include "stock_world_renderer_bloom_context.hpp"
#include "stock_world_renderer_gi_context.hpp"
#include "stock_world_renderer_exposure_context.hpp"
#include "stock_world_renderer_tonemap_context.hpp"

namespace sfg
{
	struct stock_world_renderer_snapshot_t;

	class SFG_API stock_world_renderer_context_t final
	{
	public:
		stock_world_renderer_context_t()													   = default;
		~stock_world_renderer_context_t()													   = default;
		stock_world_renderer_context_t(const stock_world_renderer_context_t& other)			   = delete;
		stock_world_renderer_context_t& operator=(const stock_world_renderer_context_t& other) = delete;

		// -----------------------------------------------------------------------------
		// lifetime
		// -----------------------------------------------------------------------------
		void init(const world_render_context_config_t& config, const world_debug_draw_config_t& debug_draw_config);
		void uninit();
		void resize(vec2u16_t size);

		// -----------------------------------------------------------------------------
		// impl
		// -----------------------------------------------------------------------------
		void tick(const stock_world_renderer_snapshot_t& snapshot);

		// -----------------------------------------------------------------------------
		// accessors
		// -----------------------------------------------------------------------------

		stock_world_renderer_core_context_t& get_core_context()
		{
			return _core;
		}

		const stock_world_renderer_core_context_t& get_core_context() const
		{
			return _core;
		}

		stock_world_renderer_smaa_context_t& get_smaa_context()
		{
			return _smaa;
		}

		const stock_world_renderer_smaa_context_t& get_smaa_context() const
		{
			return _smaa;
		}

		stock_world_renderer_ssao_context_t& get_ssao_context()
		{
			return _ssao;
		}

		const stock_world_renderer_ssao_context_t& get_ssao_context() const
		{
			return _ssao;
		}

		stock_world_renderer_bloom_context_t& get_bloom_context()
		{
			return _bloom;
		}

		const stock_world_renderer_bloom_context_t& get_bloom_context() const
		{
			return _bloom;
		}

		stock_world_renderer_gi_context_t& get_gi_context()
		{
			return _gi;
		}

		const stock_world_renderer_gi_context_t& get_gi_context() const
		{
			return _gi;
		}

		stock_world_renderer_exposure_context_t& get_exposure_context()
		{
			return _exposure;
		}
		stock_world_renderer_tonemap_context_t& get_tonemap_context()
		{
			return _tonemap;
		}

	private:
		stock_world_renderer_exposure_context_t _exposure		  = {};
		stock_world_renderer_tonemap_context_t	_tonemap		  = {};
		stock_world_renderer_core_context_t		_core			  = {};
		stock_world_renderer_smaa_context_t		_smaa			  = {};
		stock_world_renderer_ssao_context_t		_ssao			  = {};
		stock_world_renderer_bloom_context_t	_bloom			  = {};
		stock_world_renderer_gi_context_t		_gi				  = {};
		u64										_retire_values[5] = {};
		u64										_retire_value	  = 0;
		gfx_handle_t							_retire_semaphore = {};
	};
}
