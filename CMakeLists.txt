cmake_minimum_required(VERSION 3.22)

# The oldest macOS it runs on: whisper.cpp's own minimum. Windows ignores this.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Oldest macOS supported")

project(LyricScribe VERSION 0.8.0 LANGUAGES C CXX)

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
#    -DLS_BACKEND=cuda  (default) GPU build. ~49x realtime, but needs the CUDA
#                       Toolkit installed on the USER's machine (cuBLAS is a
#                       dynamic dependency) and an NVIDIA card.
#    -DLS_BACKEND=cpu   Portable build. ~2.3x realtime, zero external
#                       dependencies, runs anywhere. This is the one to hand out.
#    -DLS_BACKEND=metal The only choice on a Mac, and the default there. Runs on
#                       the GPU of Apple silicon and on the CPU of Intel Macs.
# ---------------------------------------------------------------------------
if (APPLE)
    set(LS_BACKEND "metal" CACHE STRING "Compute backend: metal")
    set(LS_BACKENDS metal)
else()
    set(LS_BACKEND "cuda" CACHE STRING "Compute backend: cuda or cpu")
    set(LS_BACKENDS cuda cpu)
endif()
set_property(CACHE LS_BACKEND PROPERTY STRINGS ${LS_BACKENDS})

if (NOT LS_BACKEND IN_LIST LS_BACKENDS)
    message(FATAL_ERROR "LS_BACKEND must be one of '${LS_BACKENDS}', got '${LS_BACKEND}'")
endif()

# Turing, Ampere, Ada, Blackwell. CUDA 13 dropped Maxwell/Pascal/Volta, so this
# is everything the toolkit still supports - narrowing it to one architecture
# makes the plugin silently refuse to load on every other card.
set(LS_CUDA_ARCH "75-real;80-real;86-real;89-real;120" CACHE STRING
    "CMAKE_CUDA_ARCHITECTURES for the ggml CUDA backend")

# ggml otherwise compiles for the highest instruction set the COMPILER accepts,
# not the one the user's CPU has. On this Zen 4 machine that means AVX-512, which
# hard-crashes on most Intel consumer chips. Applies to both backends: the CUDA
# build still contains and uses a ggml CPU backend.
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

if (LS_BACKEND STREQUAL "cuda")
    # A freshly installed toolkit is not on PATH until the shell is restarted,
    # so find it ourselves rather than making the build depend on that.
    if (WIN32 AND NOT DEFINED CUDAToolkit_ROOT)
        file(GLOB LS_CUDA_CANDIDATES
             "C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v*")
        list(SORT LS_CUDA_CANDIDATES)
        list(REVERSE LS_CUDA_CANDIDATES)

        foreach (candidate IN LISTS LS_CUDA_CANDIDATES)
            if (EXISTS "${candidate}/bin/nvcc.exe")
                set(CUDAToolkit_ROOT "${candidate}" CACHE PATH "" FORCE)
                set(CMAKE_CUDA_COMPILER "${candidate}/bin/nvcc.exe" CACHE FILEPATH "" FORCE)
                message(STATUS "LyricScribe: using CUDA Toolkit at ${candidate}")
                break()
            endif()
        endforeach()
    endif()

    if (NOT CMAKE_CUDA_COMPILER AND NOT DEFINED ENV{CUDA_PATH})
        message(FATAL_ERROR
            "LS_BACKEND=cuda but no CUDA Toolkit was found.\n"
            "Install it with:  winget install --id Nvidia.CUDA --exact\n"
            "then open a NEW shell so CUDA_PATH is set, and configure again.\n"
            "Or build the portable version with -DLS_BACKEND=cpu.")
    endif()

    set(GGML_CUDA ON CACHE BOOL "" FORCE)
    set(CMAKE_CUDA_ARCHITECTURES ${LS_CUDA_ARCH} CACHE STRING "" FORCE)
    message(STATUS "LyricScribe: CUDA backend, architectures ${LS_CUDA_ARCH}")

    # cuBLAS is a DYNAMIC dependency. As a normal import the Windows loader
    # resolves it before any of our code runs, so a missing DLL means the plugin
    # never loads and cannot report why. Delay-loading it moves resolution to
    # first use, which lets the plugin start, detect the problem, and either
    # recover (load it by full path) or say something useful.
    find_package(CUDAToolkit QUIET)

    if (CUDAToolkit_VERSION_MAJOR)
        set(LS_CUBLAS_DLL "cublas64_${CUDAToolkit_VERSION_MAJOR}.dll")
    else()
        set(LS_CUBLAS_DLL "cublas64_13.dll")
    endif()

    message(STATUS "LyricScribe: delay-loading ${LS_CUBLAS_DLL}")

    add_library(ls_cuda_delayload INTERFACE)

    if (MSVC)
        target_link_options(ls_cuda_delayload INTERFACE
            "/DELAYLOAD:${LS_CUBLAS_DLL}")
        target_link_libraries(ls_cuda_delayload INTERFACE delayimp)
    endif()

    target_compile_definitions(ls_cuda_delayload INTERFACE
        LS_CUBLAS_DLL="${LS_CUBLAS_DLL}")
else()
    set(GGML_CUDA OFF CACHE BOOL "" FORCE)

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

    # Nothing to delay-load on the CPU build, but the targets still link this
    # so the two backends share one target list.
    add_library(ls_cuda_delayload INTERFACE)
endif()

include(FetchContent)
FetchContent_Declare(whisper_cpp
    GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
    GIT_TAG        b4938
    GIT_SHALLOW    TRUE)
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

if (LS_BACKEND STREQUAL "cuda")
    set(LS_REQUIRE_CUDA_VALUE 1)
else()
    set(LS_REQUIRE_CUDA_VALUE 0)
endif()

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
    LS_REQUIRE_CUDA=${LS_REQUIRE_CUDA_VALUE}
    LS_VERSION_STRING="${PROJECT_VERSION}")

# Each backend updates itself with its own kind of download.
set(LS_KEY lyricscribe-${LS_BACKEND}-win64)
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
        ls_cuda_delayload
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
        JUCE_STANDALONE_APPLICATION=1
        LS_REQUIRE_CUDA=${LS_REQUIRE_CUDA_VALUE})

    target_link_libraries(TranscribeFile
        PRIVATE
            juce::juce_audio_formats
            whisper
        PUBLIC
            ls_cuda_delayload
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
        JucePlugin_WantsMidiInput=0
        LS_REQUIRE_CUDA=${LS_REQUIRE_CUDA_VALUE})

    target_link_libraries(LoadFileTest
        PRIVATE
            juce::juce_audio_utils
            whisper
        PUBLIC
            ls_cuda_delayload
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
        JucePlugin_WantsMidiInput=0
        LS_REQUIRE_CUDA=${LS_REQUIRE_CUDA_VALUE})

    target_link_libraries(StressTest
        PRIVATE
            juce::juce_audio_utils
            whisper
        PUBLIC
            ls_cuda_delayload
            juce::juce_recommended_config_flags)
endif()
