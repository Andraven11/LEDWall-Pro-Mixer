# ═══════════════════════════════════════════════════════════════════════════════
#  LEDWall Pro Mixer — Unit Tests
#
#  Uses GoogleTest (fetched automatically via FetchContent).
#  Run with:  ctest --test-dir build --output-on-failure
# ═══════════════════════════════════════════════════════════════════════════════

cmake_minimum_required(VERSION 3.25)

include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.14.0
    GIT_SHALLOW    TRUE
)

# Prevent GoogleTest from overriding our compiler/linker settings on Windows
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

# ─── Helper: define a test executable linked to a given library ───────────────

function(ledwall_add_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBS" ${ARGN})
    add_executable(${name} ${ARG_SOURCES})
    target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/src")
    target_link_libraries(${name} PRIVATE
        ${ARG_LIBS}
        GTest::gtest_main
    )
    # Use PRE_TEST so test discovery happens at ctest time (not build time).
    # This avoids DLL-not-found errors on Windows during build.
    gtest_discover_tests(${name} DISCOVERY_MODE PRE_TEST)
endfunction()

# Core has hidden link-time deps on gpu, video, compositing, audio, recording,
# display (via ErrorRecoveryManager, ProjectManager, MacroEngine, UndoCommands).
# Collect them once so every core-linked test resolves correctly.
set(ALL_APP_LIBS
    core gpu video display audio effects compositing animation recording ai
)
if(Qt6WebSockets_FOUND)
    list(APPEND ALL_APP_LIBS remote)
endif()

# ═══════════════════════════════════════════════════════════════════════════════
#  Test targets
# ═══════════════════════════════════════════════════════════════════════════════

# ─── Core tests ───────────────────────────────────────────────────────────────
ledwall_add_test(test_config_manager
    SOURCES core/test_config_manager.cpp
    LIBS    ${ALL_APP_LIBS}
)

ledwall_add_test(test_logger
    SOURCES core/test_logger.cpp
    LIBS    ${ALL_APP_LIBS}
)

ledwall_add_test(test_translation_manager
    SOURCES core/test_translation_manager.cpp
    LIBS    ${ALL_APP_LIBS}
)

ledwall_add_test(test_macro_engine
    SOURCES core/test_macro_engine.cpp
    LIBS    ${ALL_APP_LIBS}
)

ledwall_add_test(test_media_pool
    SOURCES core/test_media_pool.cpp
    LIBS    ${ALL_APP_LIBS}
)

ledwall_add_test(test_adaptive_quality
    SOURCES core/test_adaptive_quality.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── Animation tests ─────────────────────────────────────────────────────────
ledwall_add_test(test_keyframe_track
    SOURCES animation/test_keyframe_track.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── Audio tests ──────────────────────────────────────────────────────────────
ledwall_add_test(test_audio_types
    SOURCES audio/test_audio_types.cpp
    LIBS    ${ALL_APP_LIBS}
)

ledwall_add_test(test_audio_channel
    SOURCES audio/test_audio_channel.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── Effects tests ────────────────────────────────────────────────────────────
ledwall_add_test(test_effect_chain
    SOURCES effects/test_effect_chain.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── Recording config tests ──────────────────────────────────────────────────
ledwall_add_test(test_stream_config
    SOURCES recording/test_stream_config.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── Display tests ────────────────────────────────────────────────────────────
ledwall_add_test(test_virtual_output
    SOURCES display/test_virtual_output.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── Audio Effects tests (v3.0.0) ────────────────────────────────────────────
ledwall_add_test(test_audio_effects
    SOURCES audio/test_audio_effects.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── HDR Pipeline tests (v3.0.0) ─────────────────────────────────────────────
ledwall_add_test(test_hdr_pipeline
    SOURCES compositing/test_hdr_pipeline.cpp
    LIBS    ${ALL_APP_LIBS}
)

# ─── Remote Control tests (v3.0.0) ───────────────────────────────────────────
if(Qt6WebSockets_FOUND)
    ledwall_add_test(test_remote_control
        SOURCES remote/test_remote_control.cpp
        LIBS    ${ALL_APP_LIBS}
    )
endif()
