cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "Oldest macOS supported")
project(Dronewall VERSION 0.3.3 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Libraries are downloaded once, at fixed versions, into the build folder.
include(FetchContent)
set(JUCE_DIR "" CACHE PATH "Local JUCE 7.0.12 checkout; downloaded when empty")
if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE GIT_TAG 7.0.12 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()
# SOURCE_SUBDIR points nowhere on purpose: only the sources are needed, not their own CMake projects.
FetchContent_Declare(namcore GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore
  GIT_TAG 98e6836298529c130241c3a54fc990a2c841f3ec GIT_SUBMODULES "" SOURCE_SUBDIR none)
FetchContent_Declare(audiodsptools GIT_REPOSITORY https://github.com/sdatkinson/AudioDSPTools
  GIT_TAG 95cd88d5fbb31e5470298659b10e6948c46ff001 GIT_SUBMODULES "" SOURCE_SUBDIR none)
FetchContent_Declare(eigen GIT_REPOSITORY https://github.com/eigen-mirror/eigen GIT_TAG 3.4.0 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_Declare(json GIT_REPOSITORY https://github.com/nlohmann/json GIT_TAG v3.12.0 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_MakeAvailable(namcore audiodsptools eigen json)

file(GLOB_RECURSE NAM_SOURCES ${namcore_SOURCE_DIR}/NAM/*.cpp)
file(GLOB T3K_SOURCES ThirdParty/T3K/*.cpp)
juce_add_binary_data(DWFonts SOURCES Fonts/FiraSansCondensed-Regular.ttf Fonts/FiraSansCondensed-SemiBold.ttf Fonts/FiraSansCondensed-Black.ttf
  Assets/t3k_logo.svg Assets/t3k_mark.svg)

set(DW_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND DW_FORMATS AU)
endif()
juce_add_plugin(Dronewall
  COMPANY_NAME "Homebrew" BUNDLE_ID "com.homebrew.dronewall"
  PLUGIN_MANUFACTURER_CODE Hmbr PLUGIN_CODE Drwl
  FORMATS ${DW_FORMATS} PRODUCT_NAME "Dronewall" AU_MAIN_TYPE kAudioUnitType_Effect
  MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "Dronewall needs your guitar signal"
  VST3_CATEGORIES Fx Distortion VST3_AUTO_MANIFEST FALSE)

set(DW_DEFS NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST NOMINMAX _USE_MATH_DEFINES
  JUCE_WEB_BROWSER=0 T3K_EMBEDDED_WEBVIEW=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
set(DW_INC ${namcore_SOURCE_DIR} ${namcore_SOURCE_DIR}/NAM ${json_SOURCE_DIR}/single_include/nlohmann
  ${json_SOURCE_DIR}/single_include ${eigen_SOURCE_DIR} ${audiodsptools_SOURCE_DIR} ThirdParty/T3K)

target_sources(Dronewall PRIVATE Source/Processor.cpp Source/Editor.cpp Source/Engine.cpp Source/Tones.cpp ${T3K_SOURCES} ${NAM_SOURCES})
target_compile_definitions(Dronewall PUBLIC ${DW_DEFS})
target_include_directories(Dronewall SYSTEM PRIVATE ${DW_INC})
target_link_libraries(Dronewall PRIVATE DWFonts juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography juce::juce_recommended_config_flags)

option(DW_TESTS "Build the offline test runner" OFF)
if(DW_TESTS)
  juce_add_console_app(dwtest)
  target_sources(dwtest PRIVATE Tests/Test.cpp Source/Processor.cpp Source/Editor.cpp Source/Engine.cpp Source/Tones.cpp ${T3K_SOURCES} ${NAM_SOURCES})
  target_compile_definitions(dwtest PRIVATE ${DW_DEFS} DW_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_include_directories(dwtest SYSTEM PRIVATE ${DW_INC})
  target_link_libraries(dwtest PRIVATE DWFonts juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography juce::juce_recommended_config_flags)

  # Loads the finished VST3 like a DAW does: dwhost Dronewall.vst3 [captures.nam ...]
  juce_add_console_app(dwhost)
  target_sources(dwhost PRIVATE Tests/Host.cpp)
  target_compile_definitions(dwhost PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(dwhost PRIVATE juce::juce_audio_utils)

  # Renders audio files through the finished VST3: dwrender Dronewall.vst3 jobs.json
  juce_add_console_app(dwrender)
  target_sources(dwrender PRIVATE Tools/Render.cpp)
  target_compile_definitions(dwrender PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(dwrender PRIVATE juce::juce_audio_utils)
endif()

if(APPLE)
  foreach(t Dronewall dwtest)
    if(TARGET ${t})
      target_link_libraries(${t} PRIVATE "-framework Security" "-framework CoreFoundation")
    endif()
  endforeach()
endif()
if(WIN32)
  foreach(t Dronewall dwtest)
    if(TARGET ${t})
      target_link_libraries(${t} PRIVATE crypt32)
    endif()
  endforeach()
endif()
