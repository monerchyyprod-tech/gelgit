cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(Gelgit VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
if(MSVC)
  add_compile_options(/utf-8)
endif()

if(DEFINED JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} juce)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                       GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Gelgit
  PRODUCT_NAME "Gelgit"
  BUNDLE_ID com.gelgitaudio.gelgit
  COMPANY_NAME "Gelgit Audio"
  PLUGIN_MANUFACTURER_CODE Glgt
  PLUGIN_CODE Gg01
  FORMATS VST3
  VST3_CATEGORIES Fx Reverb
  NEEDS_WEB_BROWSER FALSE
  NEEDS_CURL FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Gelgit PRIVATE Plugin.cpp Editor.cpp)
target_compile_definitions(Gelgit PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Gelgit PRIVATE juce::juce_audio_processors juce::juce_audio_formats
  PUBLIC juce::juce_recommended_config_flags)
