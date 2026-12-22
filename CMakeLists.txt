cmake_minimum_required(VERSION 3.22)
project(MelodyDrumForge VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MDF_BUILD_PLUGIN "Build the VST3 plugin (downloads JUCE)" ON)
option(MDF_BUILD_TESTS  "Build the engine tests" ON)

# ---------------------------------------------------------------------------------------------
# Find the sources wherever they are. This works whether the files sit in Source/ and Tests/ or
# were uploaded flat into the repository root.
# ---------------------------------------------------------------------------------------------
file(GLOB_RECURSE MDF_CPP RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS "*.cpp")
file(GLOB_RECURSE MDF_HDR RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS "*.h")
list(FILTER MDF_CPP EXCLUDE REGEX "^(build|cmake-build[^/]*|_deps|\\.git|\\.github)/")
list(FILTER MDF_HDR EXCLUDE REGEX "^(build|cmake-build[^/]*|_deps|\\.git|\\.github)/")

set(MDF_ENGINE_REGEX "(^|/)(Theory|MelodyGenerator|DrumGenerator|PlaybackEngine|MidiExporter|ProjectState|Forge)\\.cpp$")
set(MDF_ENGINE_SRC ${MDF_CPP})
list(FILTER MDF_ENGINE_SRC INCLUDE REGEX "${MDF_ENGINE_REGEX}")
set(MDF_TEST_SRC ${MDF_CPP})
list(FILTER MDF_TEST_SRC INCLUDE REGEX "Tests\\.cpp$")
set(MDF_PLUGIN_SRC ${MDF_CPP})
list(FILTER MDF_PLUGIN_SRC EXCLUDE REGEX "${MDF_ENGINE_REGEX}")
list(FILTER MDF_PLUGIN_SRC EXCLUDE REGEX "Tests\\.cpp$")

set(MDF_INCLUDE_DIRS "")
foreach(h IN LISTS MDF_HDR)
  get_filename_component(d "${h}" DIRECTORY)
  list(APPEND MDF_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/${d}")
endforeach()
list(APPEND MDF_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}")
list(REMOVE_DUPLICATES MDF_INCLUDE_DIRS)

list(LENGTH MDF_ENGINE_SRC MDF_N_ENGINE)
if(NOT MDF_N_ENGINE EQUAL 7)
  message(FATAL_ERROR "Expected 7 engine source files (Theory, MelodyGenerator, DrumGenerator, PlaybackEngine, MidiExporter, ProjectState, Forge) but found ${MDF_N_ENGINE}: ${MDF_ENGINE_SRC}. Some .cpp files were not uploaded.")
endif()

# ---------------------------------------------------------------------------------------------
# Engine: plain C++, no JUCE. Shared by the plugin and the tests.
# ---------------------------------------------------------------------------------------------
add_library(mdf_engine STATIC ${MDF_ENGINE_SRC})
target_include_directories(mdf_engine PUBLIC ${MDF_INCLUDE_DIRS})
if(MSVC)
  target_compile_options(mdf_engine PRIVATE /W4 /permissive-)
else()
  target_compile_options(mdf_engine PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------------------------
# Tests (CTest)
# ---------------------------------------------------------------------------------------------
if(MDF_BUILD_TESTS)
  enable_testing()
  foreach(t IN LISTS MDF_TEST_SRC)
    get_filename_component(tname "${t}" NAME_WE)
    add_executable(${tname} "${t}")
    target_link_libraries(${tname} PRIVATE mdf_engine)
    add_test(NAME ${tname} COMMAND ${tname})
  endforeach()
endif()

# ---------------------------------------------------------------------------------------------
# Plugin
# ---------------------------------------------------------------------------------------------
if(MDF_BUILD_PLUGIN)
  include(FetchContent)
  FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)

  # A VST3 has no "MIDI effect" type, so this is built as an instrument that outputs MIDI.
  juce_add_plugin(MelodyDrumForge
    COMPANY_NAME "MelodyDrumForge"
    PLUGIN_MANUFACTURER_CODE Mdfg
    PLUGIN_CODE Mdfo
    FORMATS VST3
    PRODUCT_NAME "Melody and Drum Forge"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument)

  target_sources(MelodyDrumForge PRIVATE ${MDF_PLUGIN_SRC})
  target_include_directories(MelodyDrumForge PRIVATE ${MDF_INCLUDE_DIRS})
  target_compile_definitions(MelodyDrumForge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(MelodyDrumForge
    PRIVATE
      mdf_engine
      juce::juce_audio_utils
      juce::juce_gui_extra
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)
endif()
