#-------------------------------------------------------------------------------------------------------------------------------------------------------------------------
# This file is a part of: Stakeforge Engine
# https://github.com/inanevin/StakeforgeEngine
# 
# Author: Inan Evin
# http://www.inanevin.com
# 
# Copyright (c) [2025-] [Inan Evin]
# 
# Stakeforge is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, version 3 of the License.
#
# Stakeforge is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with Stakeforge. If not, see <https://www.gnu.org/licenses/>.
#
# As an additional permission under section 7 of GPLv3, the copyright
# holders grant the Stakeforge Game Linking Exception, version 1.0,
# in GAME-LINKING-EXCEPTION.md.
#-------------------------------------------------------------------------------------------------------------------------------------------------------------------------

set(SFG_MCP_TARGET stakeforge_mcp)
set(SFG_CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../stakeforge_core)

file(GLOB_RECURSE MCP_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)

file(GLOB_RECURSE MCP_HEADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp
)

add_executable(${SFG_MCP_TARGET}
    ${MCP_HEADERS}
    ${MCP_SOURCES}
)

target_compile_features(${SFG_MCP_TARGET} PRIVATE cxx_std_23)

target_include_directories(${SFG_MCP_TARGET} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SFG_CORE_DIR}/src/sfg/core/vendor/nhlohmann
)

if(MSVC)
    target_compile_options(${SFG_MCP_TARGET} PRIVATE /W3 /utf-8)
endif()

include(${SFG_CORE_DIR}/cmake/common_functions.cmake)
set_target_properties(${SFG_MCP_TARGET} PROPERTIES FOLDER "stakeforge")
sfg_group_sources(MCP_HEADERS MCP_SOURCES)
sfg_group_generated(${SFG_MCP_TARGET})
