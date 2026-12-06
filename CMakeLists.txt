cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

project(MicroKorgXLPlus VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(XL_INSTALL_PLUGIN "Copy the built VST3 into ~/Library/Audio/Plug-Ins/VST3" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.17-security
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

add_library(xl_core STATIC
    src/model/Factory.cpp
    src/model/FxTable.cpp
    src/model/Menu.cpp
    src/model/Panel.cpp
    src/engine/Effects.cpp
    src/engine/Synth.cpp
    src/engine/Wavetables.cpp)
target_include_directories(xl_core PUBLIC src)
target_compile_options(xl_core PRIVATE -Wall -Wextra -Wno-deprecated-anon-enum-enum-conversion -Wno-format-security)
set_target_properties(xl_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(xl_render tools/render/Main.cpp)
target_link_libraries(xl_render PRIVATE xl_core)

file(GLOB XL_SPRITES CONFIGURE_DEPENDS assets/generated/*.png)
juce_add_binary_data(xl_assets
    NAMESPACE XlAssets
    SOURCES assets/layout.json assets/generated/lcd_colours.json ${XL_SPRITES})
set_target_properties(xl_assets PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(XL_APP_SOURCES
    src/plugin/Processor.cpp
    src/plugin/Editor.cpp
    src/ui/Layout.cpp
    src/ui/Lcd.cpp)

juce_add_plugin(MicroKorgXLPlus
    PRODUCT_NAME "microKORG XL+"
    COMPANY_NAME "Personal"
    BUNDLE_ID "local.personal.microkorgxlplus"
    PLUGIN_MANUFACTURER_CODE Prsn
    PLUGIN_CODE Mkxl
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${XL_INSTALL_PLUGIN})

juce_add_console_app(xl_snapshot PRODUCT_NAME "xl_snapshot")
target_sources(xl_snapshot PRIVATE tools/snapshot/Main.cpp)

foreach(target MicroKorgXLPlus xl_snapshot)
    target_sources(${target} PRIVATE ${XL_APP_SOURCES})
    target_compile_definitions(${target} PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(${target} PRIVATE
        xl_core
        xl_assets
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endforeach()
