cmake_minimum_required(VERSION 3.22)
project(BloodedVRPlugin CXX)

set(PLUGIN_FILE my-first-plugin CACHE STRING "Name of the .so file")
option(EXAMPLES "Also build the examples" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

function(bloodedvr_plugin file)
    add_library(${file} SHARED ${ARGN})
    set_target_properties(${file} PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/out)
    target_include_directories(${file} PRIVATE include)
    target_compile_options(${file} PRIVATE -Wall -Wextra)
    target_link_options(${file} PRIVATE -s -Wl,--no-undefined -Wl,--gc-sections -Wl,-z,max-page-size=16384)
endfunction()

file(GLOB SOURCES CONFIGURE_DEPENDS src/*.cpp)
bloodedvr_plugin(${PLUGIN_FILE} ${SOURCES})

if(EXAMPLES)
    bloodedvr_plugin(hand-lasers examples/hand_lasers.cpp)
    bloodedvr_plugin(item-fountain examples/item_fountain.cpp)
    bloodedvr_plugin(friend-finder examples/friend_finder.cpp)
endif()
