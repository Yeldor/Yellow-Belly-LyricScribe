cmake_minimum_required(VERSION 3.22)

# The oldest macOS it runs on: whisper.cpp's own minimum. Windows ignores this.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Oldest macOS supported")

project(LyricScribe VERSION 0.9.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static MSVC runtime, so the download needs no VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ---------------------------------------------------------------------------
#  JUCE - use a local copy, the one next door in MathParameter, or fetch it.
# ---------------------------------------------------------------------------
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
elseif (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../MathParameter/JUCE/CMakeLists.txt")
    message(STATUS "LyricScribe: reusing JUCE from ../MathParameter")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../MathParameter/JUCE" JUCE-build)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.14
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
#  whisper.cpp - static, no examples, no OpenMP (a DAW is a bad place for it).
# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
#  Backend selection.
#
#    -DLS_BACKEND=vulkan (default) The Windows download. Runs on any NVIDIA, AMD or
#                       Intel graphics card through the driver that is already
#                       there, and on the CPU if there is none. Building it needs
#                       the Vulkan SDK; using it needs nothing.
#    -DLS_BACKEND=cpu   The same without the graphics code, for building without
#                       the Vulkan SDK.
#    -DLS_BACKEND=metal The only choice on a Mac, and the default there. Runs on
#                       the GPU of Apple silicon and on the CPU of Intel Macs.
# ---------------------------------------------------------------------------
if (APPLE)
    set(LS_BACKEND "metal" CACHE STRING "Compute backend: metal")
    set(LS_BACKENDS metal)
else()
    set(LS_BACKEND "vulkan" CACHE STRING "Compute backend: vulkan or cpu")
    set(LS_BACKENDS vulkan cpu)
endif()
set_property(CACHE LS_BACKEND PROPERTY STRINGS ${LS_BACKENDS})

if (NOT LS_BACKEND IN_LIST LS_BACKENDS)
    message(FATAL_ERROR "LS_BACKEND must be one of '${LS_BACKENDS}', got '${LS_BACKEND}'")
endif()

# ggml otherwise compiles for the highest instruction set the COMPILER accepts,
# not the one the user's CPU has. On this Zen 4 machine that means AVX-512, which
# hard-crashes on most Intel consumer chips. Applies to every backend: the ones that
# use the graphics card still contain and use ggml's CPU code.
option(LS_PORTABLE_BUILD "Cap ggml at an AVX2 baseline so the binary runs anywhere" ON)

# The free JUCE licence requires the splash screen. Only turn this off if you
# hold a paid JUCE licence - it affects anything you distribute.
option(LS_JUCE_SPLASH "Show the JUCE splash screen (required by the free JUCE licence)" ON)

set(BUILD_SHARED_LIBS      OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER   OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP            OFF CACHE BOOL "" FORCE)

if (LS_PORTABLE_BUILD)
    set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
    set(GGML_AVX    ON  CACHE BOOL "" FORCE)
    set(GGML_AVX2   ON  CACHE BOOL "" FORCE)
    set(GGML_FMA    ON  CACHE BOOL "" FORCE)
    set(GGML_AVX512 OFF CACHE BOOL "" FORCE)
endif()

# Filled in below for Vulkan. Every target links it, so the backends share one target list.
add_library(ls_graphics INTERFACE)

if (LS_BACKEND STREQUAL "vulkan")
    # The SDK's installer sets VULKAN_SDK, but an unpacked copy or an older shell has none.
    if (WIN32 AND NOT DEFINED ENV{VULKAN_SDK})
        file(GLOB LS_VULKAN_SDKS "C:/VulkanSDK/*/Bin/glslc.exe")
        if (LS_VULKAN_SDKS)
            list(SORT LS_VULKAN_SDKS COMPARE NATURAL ORDER DESCENDING)
            list(GET LS_VULKAN_SDKS 0 LS_GLSLC)
            cmake_path(GET LS_GLSLC PARENT_PATH LS_VULKAN_BIN)
            cmake_path(GET LS_VULKAN_BIN PARENT_PATH LS_VULKAN_ROOT)
            set(ENV{VULKAN_SDK} "${LS_VULKAN_ROOT}")
        endif()
    endif()

    if (NOT DEFINED ENV{VULKAN_SDK})
        message(FATAL_ERROR
            "LS_BACKEND=vulkan needs the Vulkan SDK.\n"
            "Install it with:  winget install --id KhronosGroup.VulkanSDK --exact\n"
            "then configure again from a new shell, or build with -DLS_BACKEND=cpu.")
    endif()

    message(STATUS "LyricScribe: Vulkan backend, SDK at $ENV{VULKAN_SDK}")
    set(GGML_VULKAN ON CACHE BOOL "" FORCE)

    # vulkan-1.dll belongs to the graphics driver. As a normal import, a computer without
    # one couldn't load the plugin at all. Delay-loading it lets the plugin start and use
    # the CPU there (see prepareGraphics in TranscriptionEngine.cpp).
    if (MSVC)
        target_link_options(ls_graphics INTERFACE "/DELAYLOAD:vulkan-1.dll")
        target_link_libraries(ls_graphics INTERFACE delayimp)

        # whisper's C functions pass on the C++ exceptions Vulkan throws when a card fails.
        # With the default /EHsc the compiler assumes they can't, and may drop our catch.
        set_source_files_properties(Source/TranscriptionEngine.cpp PROPERTIES COMPILE_OPTIONS "/EHs;/EHc-")
    endif()

    target_compile_definitions(ls_graphics INTERFACE LS_VULKAN=1)
else()
    set(GGML_VULKAN OFF CACHE BOOL "" FORCE)

    if (APPLE)
        # ggml picks its CPU code for one processor at configure time, so a build
        # for both would silently use the slow generic path on each of them.
        list(LENGTH CMAKE_OSX_ARCHITECTURES LS_ARCH_COUNT)
        if (LS_ARCH_COUNT GREATER 1)
            message(FATAL_ERROR "Build LyricScribe for one processor at a time. brandkit/mac-build.sh does that and joins the results.")
        endif()

        # ggml's Metal code is written for Apple silicon; Intel Macs use the CPU.
        set(LS_MAC_ARCH "${CMAKE_OSX_ARCHITECTURES}")
        if (NOT LS_MAC_ARCH)
            set(LS_MAC_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
        endif()
        if (LS_MAC_ARCH STREQUAL "arm64")
            set(GGML_METAL ON CACHE BOOL "" FORCE)
            set(GGML_METAL_EMBED_LIBRARY ON CACHE BOOL "" FORCE)
        else()
            set(GGML_METAL OFF CACHE BOOL "" FORCE)
        endif()
        message(STATUS "LyricScribe: macOS ${LS_MAC_ARCH}, Metal ${GGML_METAL}")
    else()
        message(STATUS "LyricScribe: portable CPU backend")
    endif()
endif()

include(FetchContent)
FetchContent_Declare(whisper_cpp
    GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
    GIT_TAG        b4938
    GIT_SHALLOW    TRUE
    PATCH_COMMAND  ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch-whisper.cmake)
FetchContent_MakeAvailable(whisper_cpp)

# ---------------------------------------------------------------------------
#  The plugin
# ---------------------------------------------------------------------------
# NOTE: the Win32 version resource can go stale on an INCREMENTAL build after a
# version bump - the resource lib does not always relink. LS_VERSION_STRING below
# is a compile definition, so changing it always recompiles PluginEditor.cpp and
# the title bar is therefore the trustworthy answer to "which build is loaded?".
include(brandkit/brandkit.cmake)

# The manufacturer and plugin codes never change: DAWs find the plugin in saved
# projects by them, whatever it is called.
juce_add_plugin(LyricScribe
    VERSION                  ${PROJECT_VERSION}
    COMPANY_NAME             "${BRAND}"
    BUNDLE_ID                "com.yeldor.lyricscribe"
    PLUGIN_MANUFACTURER_CODE Ycmp
    PLUGIN_CODE              Lscr
    FORMATS                  VST3 AU Standalone
    PRODUCT_NAME             "${BRAND} LyricScribe"
    ICON_BIG                 "${CMAKE_CURRENT_SOURCE_DIR}/brandkit/farmer-icon.png"
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         FALSE
    NEEDS_MIDI_OUTPUT        FALSE
    COPY_PLUGIN_AFTER_BUILD  FALSE)

target_sources(LyricScribe PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/TranscriptionEngine.cpp)

if (LS_JUCE_SPLASH)
    set(LS_SPLASH_VALUE 1)
else()
    set(LS_SPLASH_VALUE 0)
endif()

target_compile_definitions(LyricScribe PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=${LS_SPLASH_VALUE}
    LS_VERSION_STRING="${PROJECT_VERSION}")

set(LS_KEY lyricscribe-win64)
if (APPLE)
    set(LS_KEY lyricscribe-mac)
endif()
set(LS_BRAND PRODUCT "${BRAND} LyricScribe" REPO ${BRAND_SLUG}-LyricScribe KEY ${LS_KEY})
brandkit_add(LyricScribe ${LS_BRAND})

target_link_libraries(LyricScribe
    PRIVATE
        juce::juce_audio_utils
        whisper
    PUBLIC
        ls_graphics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
#  Offline harness - runs the resample + whisper path on a WAV, no DAW needed.
#  cmake -B build -DLS_BUILD_TOOLS=ON
# ---------------------------------------------------------------------------
option(LS_BUILD_TOOLS "Build the offline TranscribeFile harness" OFF)

if (LS_BUILD_TOOLS)
    juce_add_console_app(TranscribeFile PRODUCT_NAME "TranscribeFile")

    target_sources(TranscribeFile PRIVATE
        Tools/TranscribeFile.cpp
        Source/TranscriptionEngine.cpp)

    target_include_directories(TranscribeFile PRIVATE Source)

    target_compile_definitions(TranscribeFile PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1)

    target_link_libraries(TranscribeFile
        PRIVATE
            juce::juce_audio_formats
            whisper
        PUBLIC
            ls_graphics
            juce::juce_recommended_config_flags)

    # Drives the real processor through the drop-a-file path.
    juce_add_console_app(LoadFileTest PRODUCT_NAME "LoadFileTest")

    target_sources(LoadFileTest PRIVATE
        Tools/LoadFileTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/TranscriptionEngine.cpp)

    target_include_directories(LoadFileTest PRIVATE Source)
    brandkit_add(LoadFileTest ${LS_BRAND})

    target_compile_definitions(LoadFileTest PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Name="LyricScribe"
        JucePlugin_IsSynth=0
        JucePlugin_IsMidiEffect=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_WantsMidiInput=0)

    target_link_libraries(LoadFileTest
        PRIVATE
            juce::juce_audio_utils
            whisper
        PUBLIC
            ls_graphics
            juce::juce_recommended_config_flags)

    # Concurrency regression test: repeated file drops against a live audio thread.
    juce_add_console_app(StressTest PRODUCT_NAME "StressTest")

    target_sources(StressTest PRIVATE
        Tools/StressTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/TranscriptionEngine.cpp)

    target_include_directories(StressTest PRIVATE Source)
    brandkit_add(StressTest ${LS_BRAND})

    target_compile_definitions(StressTest PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Name="LyricScribe"
        JucePlugin_IsSynth=0
        JucePlugin_IsMidiEffect=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_WantsMidiInput=0)

    target_link_libraries(StressTest
        PRIVATE
            juce::juce_audio_utils
            whisper
        PUBLIC
            ls_graphics
            juce::juce_recommended_config_flags)

    # Several copies in one song: they load, and later transcribe, at the same moment.
    juce_add_console_app(TwoCopiesTest PRODUCT_NAME "TwoCopiesTest")

    target_sources(TwoCopiesTest PRIVATE
        Tools/TwoCopiesTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/TranscriptionEngine.cpp)

    target_include_directories(TwoCopiesTest PRIVATE Source)
    brandkit_add(TwoCopiesTest ${LS_BRAND})

    target_compile_definitions(TwoCopiesTest PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Name="LyricScribe"
        JucePlugin_IsSynth=0
        JucePlugin_IsMidiEffect=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_WantsMidiInput=0)

    target_link_libraries(TwoCopiesTest
        PRIVATE
            juce::juce_audio_utils
            whisper
        PUBLIC
            ls_graphics
            juce::juce_recommended_config_flags)

    # Fails the graphics card on purpose and checks that the processor takes over.
    if (LS_BACKEND STREQUAL "vulkan")
        find_package(Vulkan REQUIRED)
        juce_add_console_app(GpuFailTest PRODUCT_NAME "GpuFailTest")

        target_sources(GpuFailTest PRIVATE
            Tools/GpuFailTest.cpp
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp
            Source/TranscriptionEngine.cpp)

        target_include_directories(GpuFailTest PRIVATE Source)
        brandkit_add(GpuFailTest ${LS_BRAND})

        target_compile_definitions(GpuFailTest PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_STANDALONE_APPLICATION=1
            JucePlugin_Name="LyricScribe"
            JucePlugin_IsSynth=0
            JucePlugin_IsMidiEffect=0
            JucePlugin_ProducesMidiOutput=0
            JucePlugin_WantsMidiInput=0)

        target_link_libraries(GpuFailTest
            PRIVATE
                juce::juce_audio_utils
                whisper
                Vulkan::Vulkan
            PUBLIC
                ls_graphics
                juce::juce_recommended_config_flags)
    endif()
endif()
