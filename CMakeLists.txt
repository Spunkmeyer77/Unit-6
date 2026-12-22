cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS that can load the plugin")
project(UNIT6 VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Use a local JUCE with -DUNIT6_JUCE_DIR=/path/to/JUCE, otherwise it is downloaded.
set(UNIT6_JUCE_DIR "" CACHE PATH "Local JUCE folder")
if(UNIT6_JUCE_DIR)
  add_subdirectory(${UNIT6_JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(UNIT6_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND UNIT6_FORMATS AU)
endif()

juce_add_plugin(UNIT6
  PRODUCT_NAME "UNIT 6"
  COMPANY_NAME "Transistor Labs"
  COMPANY_WEBSITE "https://ticcoross.gumroad.com/"
  COMPANY_EMAIL "ticcoross@gmail.com"
  BUNDLE_ID com.transistorlabs.unit6
  PLUGIN_MANUFACTURER_CODE TrLb
  PLUGIN_CODE Unt6
  FORMATS ${UNIT6_FORMATS}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  VST3_CATEGORIES Instrument Synth
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD FALSE)

file(GLOB UNIT6_RES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/Resources/*.png ${CMAKE_SOURCE_DIR}/Resources/*.ttf ${CMAKE_SOURCE_DIR}/Resources/FactorySounds.txt)
juce_add_binary_data(UNIT6Data SOURCES ${UNIT6_RES})

target_sources(UNIT6 PRIVATE Source/Processor.cpp Source/Presets.cpp Source/Editor.cpp Source/Lcd.cpp)
target_compile_definitions(UNIT6 PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(MSVC)
  target_compile_options(UNIT6 PRIVATE /fp:fast)
else()
  target_compile_options(UNIT6 PRIVATE -fno-math-errno -fno-trapping-math -fassociative-math -freciprocal-math -fno-signed-zeros $<$<CONFIG:Release>:-O3>)
endif()
target_link_libraries(UNIT6
  PRIVATE UNIT6Data juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

option(UNIT6_TESTS "Build the test program" OFF)
if(UNIT6_TESTS)
  juce_add_console_app(UNIT6Tests PRODUCT_NAME "UNIT6Tests")
  target_sources(UNIT6Tests PRIVATE Tests/Tests.cpp Source/Processor.cpp Source/Presets.cpp Source/Editor.cpp Source/Lcd.cpp)
  target_compile_definitions(UNIT6Tests PRIVATE UNIT6_TESTING=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JucePlugin_Name="UNIT 6" JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0)
  target_compile_options(UNIT6Tests PRIVATE "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-O3;-fno-math-errno;-fno-trapping-math;-fassociative-math;-freciprocal-math;-fno-signed-zeros>")
  target_link_libraries(UNIT6Tests PRIVATE UNIT6Data juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags)
endif()
