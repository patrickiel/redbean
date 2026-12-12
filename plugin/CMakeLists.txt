cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS the binaries run on")
project(RedbeanPlugin VERSION 0.1.0 LANGUAGES C CXX)

# Redbean: runs the firmware of a Line 6 PODxt (proof of concept). The face (ui/index.html in a WebView) and the unit's firmware, run by the emulation in sim/
# (8051 host + SHARC DSP; the SHARC core is MAME's, BSD-3-Clause). JUCE 8 with the Linux WebView patch in plugin/patches/.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE 8.0.15 with plugin/patches/juce8-linux-webview.patch: third_party/JUCE8 (see README.md), else box4's checkout
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/JUCE8/CMakeLists.txt)
	set(JUCE_DEFAULT ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/JUCE8)
else()
	set(JUCE_DEFAULT ${CMAKE_CURRENT_SOURCE_DIR}/../../box4/third_party/JUCE8)
endif()
set(JUCE_DIR ${JUCE_DEFAULT} CACHE PATH "JUCE 8.0.15 checkout, with plugin/patches/juce8-linux-webview.patch applied")
add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)

juce_add_plugin(Redbean
	COMPANY_NAME "patrickiel"
	PLUGIN_MANUFACTURER_CODE Fw4x
	PLUGIN_CODE Rdbn
	PRODUCT_NAME "Redbean"
	BUNDLE_ID io.github.patrickiel.redbean
	ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png    # from resources/icon.svg, by tools/build_icon.sh
	FORMATS VST3 AU Standalone
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT TRUE
	NEEDS_MIDI_OUTPUT FALSE
	EDITOR_WANTS_KEYBOARD_FOCUS FALSE
	COPY_PLUGIN_AFTER_BUILD FALSE
	NEEDS_WEB_BROWSER TRUE
	NEEDS_WEBVIEW2 TRUE
	NEEDS_CURL TRUE    # the update check on Linux; loaded only when used, see below
	VST3_CATEGORIES Fx Distortion)

set(SIM ${CMAKE_CURRENT_SOURCE_DIR}/../sim)
set(SIM_SOURCES ${SIM}/podmachine.cpp ${SIM}/poddsp.cpp ${SIM}/mcs51.cpp
	${SIM}/sharc/sharc_core.cpp ${SIM}/sharc/sharcops_table.cpp ${SIM}/sharc/sharc_dasm.cpp)
# the emulators are the hot path: optimise them even in Debug, and keep MAME's warnings out of the build log
set_source_files_properties(${SIM_SOURCES} PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/O2;/w>$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-O3;-w>")
target_sources(Redbean PRIVATE Source/Plugin.cpp ${SIM_SOURCES})
target_include_directories(Redbean PRIVATE ${SIM} ${SIM}/sharc)
juce_add_binary_data(RedbeanUi SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../ui/index.html)

target_compile_definitions(Redbean PUBLIC
	JUCE_WEB_BROWSER=1
	JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
	JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
	JUCE_ASIO=1    # ASIO drivers in the standalone app on Windows, with the ASIO header JUCE bundles (GPLv3 option)
	JUCE_VST3_CAN_REPLACE_VST2=0
	JUCE_DISPLAY_SPLASH_SCREEN=0)

# libcurl is opened when the update check runs: with --as-needed the binaries don't need it to load, and a system
# without it only has no update check (build.yml checks this)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	target_link_options(Redbean PUBLIC LINKER:--as-needed)
	# JACK in the standalone app, for low latency (PipeWire provides it too). JUCE opens libjack.so.0 when the app
	# lists its devices: the build needs only the headers, and a system without JACK only has no JACK devices
	target_compile_definitions(Redbean PUBLIC JUCE_JACK=1)
endif()

target_link_libraries(Redbean PRIVATE RedbeanUi juce::juce_gui_extra juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
	PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# loads the built VST3 like a JUCE host does (not part of the plugin)
juce_add_console_app(redbeanhost PRODUCT_NAME "redbeanhost")
set_target_properties(redbeanhost PROPERTIES EXCLUDE_FROM_ALL TRUE)
target_sources(redbeanhost PRIVATE test/host.cpp)
target_compile_definitions(redbeanhost PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(redbeanhost PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_basics juce::juce_recommended_config_flags)
