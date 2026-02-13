cmake_minimum_required(VERSION 3.25)
project(LEDWallProMixer VERSION 3.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

if(MSVC)
    add_compile_options(/permissive- /W4 /wd4127 /wd4244 /wd4267)
    # Prevent windows.h min/max macros from leaking into C++ — required for
    # unity builds where <windows.h> from one TU affects all others.
    add_compile_definitions(NOMINMAX)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Gui OpenGL OpenGLWidgets Network)
find_package(Qt6 COMPONENTS WebSockets QUIET)
find_package(Qt6 COMPONENTS LinguistTools QUIET)

# ─── FFmpeg (optional, enables video decode) ───────────────────────────────────
option(ENABLE_FFMPEG "Enable FFmpeg video decode support" ON)

if(ENABLE_FFMPEG)
    # Look for FFmpeg in third_party first, then system paths
    set(FFMPEG_SEARCH_PATHS
        "${CMAKE_SOURCE_DIR}/third_party/ffmpeg/ffmpeg-master-latest-win64-gpl-shared"
        "${CMAKE_SOURCE_DIR}/third_party/ffmpeg"
    )

    foreach(_path ${FFMPEG_SEARCH_PATHS})
        if(EXISTS "${_path}/include/libavcodec/avcodec.h")
            set(FFMPEG_ROOT "${_path}")
            break()
        endif()
    endforeach()

    if(FFMPEG_ROOT)
        message(STATUS "FFmpeg found at: ${FFMPEG_ROOT}")

        set(FFMPEG_INCLUDE_DIR "${FFMPEG_ROOT}/include")
        set(FFMPEG_LIB_DIR "${FFMPEG_ROOT}/lib")
        set(FFMPEG_BIN_DIR "${FFMPEG_ROOT}/bin")

        # Import FFmpeg libraries
        set(FFMPEG_LIBS avcodec avformat avutil swscale swresample avfilter avdevice)
        set(FFMPEG_IMPORTED_TARGETS "")

        foreach(_lib ${FFMPEG_LIBS})
            add_library(ffmpeg::${_lib} SHARED IMPORTED)
            set_target_properties(ffmpeg::${_lib} PROPERTIES
                IMPORTED_IMPLIB "${FFMPEG_LIB_DIR}/${_lib}.lib"
                INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
            )
            # Find the runtime DLL
            file(GLOB _dll "${FFMPEG_BIN_DIR}/${_lib}*.dll")
            if(_dll)
                list(GET _dll 0 _dll_path)
                set_target_properties(ffmpeg::${_lib} PROPERTIES
                    IMPORTED_LOCATION "${_dll_path}"
                )
            endif()
            list(APPEND FFMPEG_IMPORTED_TARGETS "ffmpeg::${_lib}")
        endforeach()

        set(HAVE_FFMPEG TRUE)
        add_compile_definitions(HAVE_FFMPEG=1)
    else()
        message(WARNING "FFmpeg not found. Video decode will be disabled.")
        set(HAVE_FFMPEG FALSE)
    endif()
else()
    set(HAVE_FFMPEG FALSE)
endif()

# ─── ONNX Runtime (optional, enables real AI inference) ────────────────────────
option(ENABLE_ONNX "Enable ONNX Runtime AI inference" OFF)

if(ENABLE_ONNX)
    # Search for ONNX Runtime in third_party first, then system, then env var
    set(ONNX_SEARCH_PATHS
        "${CMAKE_SOURCE_DIR}/third_party/onnxruntime"
        "$ENV{ONNXRUNTIME_ROOT}"
    )

    foreach(_path ${ONNX_SEARCH_PATHS})
        if(EXISTS "${_path}/include/onnxruntime_cxx_api.h")
            set(ONNXRUNTIME_ROOT "${_path}")
            break()
        endif()
    endforeach()

    if(ONNXRUNTIME_ROOT)
        message(STATUS "ONNX Runtime found at: ${ONNXRUNTIME_ROOT}")

        add_library(onnxruntime SHARED IMPORTED)
        set_target_properties(onnxruntime PROPERTIES
            IMPORTED_IMPLIB "${ONNXRUNTIME_ROOT}/lib/onnxruntime.lib"
            IMPORTED_LOCATION "${ONNXRUNTIME_ROOT}/lib/onnxruntime.dll"
            INTERFACE_INCLUDE_DIRECTORIES "${ONNXRUNTIME_ROOT}/include"
        )
        set(HAVE_ONNX TRUE)
        add_compile_definitions(HAVE_ONNX=1)
    else()
        message(WARNING "ONNX Runtime not found. AI inference will use CPU fallback. "
                "Set ONNXRUNTIME_ROOT or place it in third_party/onnxruntime/")
        set(HAVE_ONNX FALSE)
    endif()
else()
    set(HAVE_ONNX FALSE)
endif()

# ─── Blackmagic DeckLink (optional, professional SDI/HDMI I/O) ─────────────────
option(ENABLE_DECKLINK "Enable Blackmagic DeckLink capture/output support" OFF)

if(ENABLE_DECKLINK)
    set(DECKLINK_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/decklink")
    if(EXISTS "${DECKLINK_INCLUDE_DIR}/DeckLinkAPI.h")
        message(STATUS "DeckLink SDK headers found at: ${DECKLINK_INCLUDE_DIR}")
        set(HAVE_DECKLINK TRUE)
        add_compile_definitions(HAVE_DECKLINK=1)
    else()
        message(WARNING "DeckLink SDK headers not found in third_party/decklink/ — DeckLink support disabled")
        set(HAVE_DECKLINK FALSE)
    endif()
else()
    set(HAVE_DECKLINK FALSE)
endif()

# ─── AJA NTV2 (optional, professional SDI/HDMI I/O) ───────────────────────────
option(ENABLE_AJA "Enable AJA NTV2 capture/output support" OFF)

if(ENABLE_AJA)
    set(AJA_SEARCH_PATHS
        "${CMAKE_SOURCE_DIR}/third_party/ajantv2"
        "$ENV{AJA_NTV2_SDK}"
    )

    foreach(_path ${AJA_SEARCH_PATHS})
        if(EXISTS "${_path}/ajantv2/includes/ntv2card.h")
            set(AJA_NTV2_ROOT "${_path}")
            break()
        endif()
    endforeach()

    if(AJA_NTV2_ROOT)
        message(STATUS "AJA NTV2 SDK found at: ${AJA_NTV2_ROOT}")
        add_library(ajantv2 STATIC IMPORTED)
        set_target_properties(ajantv2 PROPERTIES
            IMPORTED_LOCATION "${AJA_NTV2_ROOT}/lib/ajantv2.lib"
            INTERFACE_INCLUDE_DIRECTORIES "${AJA_NTV2_ROOT}"
        )
        set(HAVE_AJA TRUE)
        add_compile_definitions(HAVE_AJA=1)
    else()
        message(WARNING "AJA NTV2 SDK not found — AJA support disabled. "
                "Set AJA_NTV2_SDK or place it in third_party/ajantv2/")
        set(HAVE_AJA FALSE)
    endif()
else()
    set(HAVE_AJA FALSE)
endif()

# ─── NDI (optional, network video I/O — dynamic loading, no link-time dep) ─────
option(ENABLE_NDI "Enable NDI network video I/O support (runtime-loaded DLL)" ON)

if(ENABLE_NDI)
    set(HAVE_NDI TRUE)
    add_compile_definitions(HAVE_NDI=1)
    message(STATUS "NDI support enabled (runtime DLL loading — no SDK required at build time)")
else()
    set(HAVE_NDI FALSE)
endif()

set(SRC_DIR ${CMAKE_SOURCE_DIR}/src)

# ─── Core library ──────────────────────────────────────────────────────────────
add_library(core STATIC
    ${SRC_DIR}/core/config_manager.cpp
    ${SRC_DIR}/core/logger.cpp
    ${SRC_DIR}/core/system_info.cpp
    ${SRC_DIR}/core/performance_monitor.cpp
    ${SRC_DIR}/core/error_recovery_manager.cpp
    ${SRC_DIR}/core/project_manager.cpp
    ${SRC_DIR}/core/windows_system_guard.cpp
    ${SRC_DIR}/core/undo_manager.cpp
    ${SRC_DIR}/core/media_pool.cpp
    ${SRC_DIR}/core/dependency_manager.cpp
    ${SRC_DIR}/core/midi_manager.cpp
    ${SRC_DIR}/core/midi_mapping.cpp
    ${SRC_DIR}/core/midi_led_feedback.cpp
    ${SRC_DIR}/core/hid_controller_manager.cpp
    ${SRC_DIR}/core/stream_deck_provider.cpp
    ${SRC_DIR}/core/xkeys_provider.cpp
    ${SRC_DIR}/core/shuttle_provider.cpp
    ${SRC_DIR}/core/macro_engine.cpp
    ${SRC_DIR}/core/adaptive_quality_controller.cpp
    ${SRC_DIR}/core/thermal_monitor.cpp
    ${SRC_DIR}/core/application_watchdog.cpp
    ${SRC_DIR}/core/memory_budget_manager.cpp
    ${SRC_DIR}/core/cpu_optimizer.cpp
    ${SRC_DIR}/core/gpu_optimizer.cpp
    ${SRC_DIR}/core/hardware_config_manager.cpp
    ${SRC_DIR}/core/translation_manager.cpp
)
target_include_directories(core PUBLIC ${SRC_DIR})
target_link_libraries(core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::OpenGLWidgets)

# Link FFmpeg for MediaPool metadata probing
if(HAVE_FFMPEG)
    target_link_libraries(core PUBLIC ${FFMPEG_IMPORTED_TARGETS})
endif()

# Link Windows perf APIs for PerformanceMonitor (psapi, dxgi)
# + advapi32 for WindowsSystemGuard (SCManager, Registry)
if(WIN32)
    target_link_libraries(core PRIVATE psapi dxgi advapi32 winmm hid setupapi)
endif()

# ─── GPU library ───────────────────────────────────────────────────────────────
add_library(gpu STATIC
    ${SRC_DIR}/gpu/gpu_manager.cpp
    ${SRC_DIR}/gpu/shader_manager.cpp
)
target_include_directories(gpu PUBLIC ${SRC_DIR})
target_link_libraries(gpu PUBLIC core Qt6::Gui Qt6::OpenGL Qt6::OpenGLWidgets)

# Link DXGI for real GPU enumeration on Windows
if(WIN32)
    target_link_libraries(gpu PRIVATE dxgi)
endif()

# ─── Video library ─────────────────────────────────────────────────────────────
add_library(video STATIC
    ${SRC_DIR}/video/video_engine.cpp
    ${SRC_DIR}/video/video_decoder.cpp
    ${SRC_DIR}/video/hw_accel_manager.cpp
    ${SRC_DIR}/video/device_profiles.cpp
    ${SRC_DIR}/video/input_source.cpp
    ${SRC_DIR}/video/file_input_source.cpp
    ${SRC_DIR}/video/capture_device_source.cpp
    ${SRC_DIR}/video/codec_manager.cpp
    ${SRC_DIR}/video/capture_device_manager.cpp
    ${SRC_DIR}/video/input_manager.cpp
    ${SRC_DIR}/video/image_input_source.cpp
    ${SRC_DIR}/video/audio_input_source.cpp
    ${SRC_DIR}/video/color_input_source.cpp
    ${SRC_DIR}/video/test_pattern_source.cpp
    ${SRC_DIR}/video/pro_video_io_manager.cpp
    ${SRC_DIR}/video/decklink_input_source.cpp
    ${SRC_DIR}/video/decklink_output.cpp
    ${SRC_DIR}/video/aja_input_source.cpp
    ${SRC_DIR}/video/ndi_manager.cpp
    ${SRC_DIR}/video/ndi_input_source.cpp
    ${SRC_DIR}/video/ndi_output.cpp
    ${SRC_DIR}/video/panasonic_ptz_controller.cpp
)
target_include_directories(video PUBLIC ${SRC_DIR})
target_link_libraries(video PUBLIC core gpu Qt6::Gui Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Network)

if(HAVE_FFMPEG)
    target_link_libraries(video PUBLIC ${FFMPEG_IMPORTED_TARGETS})
endif()

# DeckLink SDK headers (COM-based, no .lib needed — runtime CoCreateInstance)
if(HAVE_DECKLINK)
    target_include_directories(video PRIVATE "${CMAKE_SOURCE_DIR}/third_party/decklink")
endif()

# AJA NTV2 SDK
if(HAVE_AJA)
    target_link_libraries(video PRIVATE ajantv2)
endif()

# NDI SDK types header (dynamic loading — no library to link)
if(HAVE_NDI)
    target_include_directories(video PRIVATE "${CMAKE_SOURCE_DIR}/third_party/ndi")
endif()

# DirectShow + COM for capture device enumeration on Windows
if(WIN32)
    target_link_libraries(video PRIVATE strmiids ole32 oleaut32)
endif()

# ─── Display library ──────────────────────────────────────────────────────────
add_library(display STATIC
    ${SRC_DIR}/display/display_manager.cpp
    ${SRC_DIR}/display/fullscreen_output_window.cpp
    ${SRC_DIR}/display/output_window_manager.cpp
    ${SRC_DIR}/display/output_target.cpp
    ${SRC_DIR}/display/led_wall_mapper.cpp
    ${SRC_DIR}/display/led_controller_profiles.cpp
    ${SRC_DIR}/display/novastar_api_controller.cpp
    ${SRC_DIR}/display/lightware_matrix_controller.cpp
    ${SRC_DIR}/display/virtual_output.cpp
    ${SRC_DIR}/display/output_router.cpp
    ${SRC_DIR}/display/multi_view_renderer.cpp
)
target_include_directories(display PUBLIC ${SRC_DIR})
target_link_libraries(display PUBLIC core gpu video Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Network)
# ─── Audio library ─────────────────────────────────────────────────────────────
add_library(audio STATIC
    ${SRC_DIR}/audio/audio_buffer.cpp
    ${SRC_DIR}/audio/audio_backend.cpp
    ${SRC_DIR}/audio/asio_backend.cpp
    ${SRC_DIR}/audio/audio_channel.cpp
    ${SRC_DIR}/audio/audio_mixer.cpp
    ${SRC_DIR}/audio/audio_sync.cpp
    ${SRC_DIR}/audio/audio_effect_chain.cpp
    ${SRC_DIR}/audio/eq_effect.cpp
    ${SRC_DIR}/audio/compressor_effect.cpp
    ${SRC_DIR}/audio/limiter_effect.cpp
    ${SRC_DIR}/audio/delay_effect.cpp
)
target_include_directories(audio PUBLIC ${SRC_DIR})
target_link_libraries(audio PUBLIC core Qt6::Core)

# Link WASAPI / Windows audio APIs
if(WIN32)
    target_link_libraries(audio PRIVATE ole32 uuid)
endif()

# ─── Effects library ───────────────────────────────────────────────────────────
add_library(effects STATIC
    ${SRC_DIR}/effects/effect.cpp
    ${SRC_DIR}/effects/effect_factory.cpp
    ${SRC_DIR}/effects/color_grading.cpp
    ${SRC_DIR}/effects/keying.cpp
    ${SRC_DIR}/effects/blur_sharpen.cpp
    ${SRC_DIR}/effects/lut_effect.cpp
    ${SRC_DIR}/effects/utility_effects.cpp
    ${SRC_DIR}/ai/ai_effect.cpp
)
target_include_directories(effects PUBLIC ${SRC_DIR})
target_link_libraries(effects PUBLIC core Qt6::Core Qt6::Gui Qt6::OpenGL)

# ─── Compositing library ──────────────────────────────────────────────────────────
add_library(compositing STATIC
    ${SRC_DIR}/compositing/layer.cpp
    ${SRC_DIR}/compositing/scene.cpp
    ${SRC_DIR}/compositing/compositor.cpp
    ${SRC_DIR}/compositing/transition.cpp
    ${SRC_DIR}/compositing/mix_bus.cpp
    ${SRC_DIR}/compositing/transform_gizmo.cpp
    ${SRC_DIR}/compositing/pip_presets.cpp
    ${SRC_DIR}/compositing/stinger_player.cpp
    ${SRC_DIR}/compositing/hdr_pipeline.cpp
)
target_include_directories(compositing PUBLIC ${SRC_DIR})
target_link_libraries(compositing PUBLIC core video display effects Qt6::Core Qt6::Gui Qt6::OpenGL Qt6::OpenGLWidgets)

# ─── Animation library ─────────────────────────────────────────────────────────
add_library(animation STATIC
    ${SRC_DIR}/animation/keyframe_animation.cpp
)
target_include_directories(animation PUBLIC ${SRC_DIR})
target_link_libraries(animation PUBLIC core compositing Qt6::Core Qt6::Gui)

# ─── Recording library ─────────────────────────────────────────────────────────
add_library(recording STATIC
    ${SRC_DIR}/recording/encoder.cpp
    ${SRC_DIR}/recording/recording_engine.cpp
    ${SRC_DIR}/recording/stream_output.cpp
)
target_include_directories(recording PUBLIC ${SRC_DIR})
target_link_libraries(recording PUBLIC core Qt6::Core)

if(HAVE_FFMPEG)
    target_link_libraries(recording PUBLIC ${FFMPEG_IMPORTED_TARGETS})
endif()

# ─── AI library ───────────────────────────────────────────────────────────────
add_library(ai STATIC
    ${SRC_DIR}/ai/ai_processor.cpp
)
target_include_directories(ai PUBLIC ${SRC_DIR})
target_link_libraries(ai PUBLIC core gpu Qt6::Core Qt6::Gui)

if(HAVE_ONNX)
    target_link_libraries(ai PUBLIC onnxruntime)
endif()

# ─── Remote Control library ────────────────────────────────────────────────────
if(Qt6WebSockets_FOUND)
    add_library(remote STATIC
        ${SRC_DIR}/remote/remote_control_server.cpp
    )
    target_include_directories(remote PUBLIC ${SRC_DIR})
    target_link_libraries(remote PUBLIC core Qt6::Core Qt6::Network Qt6::WebSockets)
    target_compile_definitions(remote PUBLIC HAVE_WEBSOCKETS)
    message(STATUS "Remote Control API enabled (Qt6::WebSockets found)")
else()
    message(STATUS "Qt6::WebSockets not found — Remote Control API disabled")
endif()

# ─── UI library ───────────────────────────────────────────────────────────────
add_library(ui STATIC
    ${SRC_DIR}/ui/main_window.cpp
    ${SRC_DIR}/ui/output_config_dialog.cpp
    ${SRC_DIR}/ui/video_viewport.cpp
    ${SRC_DIR}/ui/theme.cpp
    ${SRC_DIR}/ui/preview_program_widget.cpp
    ${SRC_DIR}/ui/input_strip_widget.cpp
    ${SRC_DIR}/ui/audio_mixer_widget.cpp
    ${SRC_DIR}/ui/sidebar_widget.cpp
    ${SRC_DIR}/ui/performance_bar_widget.cpp
    ${SRC_DIR}/ui/scene_manager_widget.cpp
    ${SRC_DIR}/ui/tbar_widget.cpp
    ${SRC_DIR}/ui/gizmo_overlay_widget.cpp
    ${SRC_DIR}/ui/keyframe_timeline_widget.cpp
    ${SRC_DIR}/ui/pages/input_manager_page.cpp
    ${SRC_DIR}/ui/pages/output_manager_page.cpp
    ${SRC_DIR}/ui/pages/preset_page.cpp
    ${SRC_DIR}/ui/pages/audio_manager_page.cpp
    ${SRC_DIR}/ui/pages/virtual_console_page.cpp
    ${SRC_DIR}/ui/pages/led_wall_page.cpp
    ${SRC_DIR}/ui/pages/recording_page.cpp
    ${SRC_DIR}/ui/pages/effects_page.cpp
    ${SRC_DIR}/ui/pages/ai_page.cpp
    ${SRC_DIR}/ui/pages/gpu_monitor_page.cpp
    ${SRC_DIR}/ui/pages/dependency_page.cpp
    ${SRC_DIR}/ui/pages/ndi_settings_widget.cpp
    ${SRC_DIR}/ui/pages/midi_settings_widget.cpp
    ${SRC_DIR}/ui/pages/controller_settings_widget.cpp
    ${SRC_DIR}/ui/pages/multi_view_page.cpp
    ${SRC_DIR}/ui/pages/macro_page.cpp
    ${SRC_DIR}/ui/media_pool_widget.cpp
    ${SRC_DIR}/ui/preferences_dialog.cpp
)
target_include_directories(ui PUBLIC ${SRC_DIR})
if(HAVE_NDI)
    target_include_directories(ui PRIVATE "${CMAKE_SOURCE_DIR}/third_party/ndi")
endif()
target_link_libraries(ui PUBLIC Qt6::Widgets Qt6::Gui Qt6::OpenGL Qt6::OpenGLWidgets video display compositing animation audio recording effects core gpu ai)
if(WIN32)
    target_link_libraries(ui PRIVATE dxgi)
endif()

# ─── Unity build (parallel header scanning) ────────────────────────────────────
# Merges translation units per library → dramatically fewer compiler invocations.
# Enabled only for libraries with 5+ source files; tiny libs barely benefit.
# led_controller_profiles.cpp uses file-local static helpers that are safe in
# unity builds because they live in an anonymous namespace.
set_target_properties(
    core video ui compositing display effects audio
    PROPERTIES UNITY_BUILD ON
)

# ─── Main executable ───────────────────────────────────────────────────────────
set(APP_SOURCES
    ${SRC_DIR}/main.cpp
    ${SRC_DIR}/application.cpp
    ${SRC_DIR}/application.h
)

# Embed application icon and version info on Windows
if(WIN32)
    list(APPEND APP_SOURCES "${CMAKE_SOURCE_DIR}/resources/app.rc")
endif()

add_executable(LEDWallProMixer ${APP_SOURCES})

target_link_libraries(LEDWallProMixer PRIVATE
    ui
    compositing
    animation
    effects
    audio
    recording
    video
    display
    ai
    gpu
    core
    Qt6::Core
    Qt6::Widgets
    Qt6::Gui
    Qt6::OpenGL
    Qt6::OpenGLWidgets
)

if(Qt6WebSockets_FOUND)
    target_link_libraries(LEDWallProMixer PRIVATE remote)
endif()

target_include_directories(LEDWallProMixer PRIVATE ${SRC_DIR})
if(HAVE_NDI)
    target_include_directories(LEDWallProMixer PRIVATE "${CMAKE_SOURCE_DIR}/third_party/ndi")
endif()

# ─── Translations (i18n) ──────────────────────────────────────────────────────
if(Qt6LinguistTools_FOUND)
    set(TS_FILES
        "${CMAKE_SOURCE_DIR}/translations/LEDWallProMixer_it.ts"
    )
    qt_add_translations(LEDWallProMixer
        TS_FILES ${TS_FILES}
        QM_FILES_OUTPUT_VARIABLE QM_FILES
    )
    # Copy compiled .qm files next to the executable
    foreach(_qm ${QM_FILES})
        add_custom_command(TARGET LEDWallProMixer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:LEDWallProMixer>/translations"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_qm}"
                "$<TARGET_FILE_DIR:LEDWallProMixer>/translations/"
            COMMENT "Deploying translation: ${_qm}"
        )
    endforeach()
else()
    message(STATUS "Qt6 LinguistTools not found — translations will not be compiled")
endif()

# ─── Copy FFmpeg DLLs to build directory ───────────────────────────────────────
if(HAVE_FFMPEG AND WIN32)
    file(GLOB FFMPEG_DLLS "${FFMPEG_BIN_DIR}/*.dll")
    foreach(_dll ${FFMPEG_DLLS})
        add_custom_command(TARGET LEDWallProMixer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_dll}"
                "$<TARGET_FILE_DIR:LEDWallProMixer>"
        )
    endforeach()
endif()

# ─── Copy ONNX Runtime DLL to build directory ─────────────────────────────────
if(HAVE_ONNX AND WIN32)
    file(GLOB ONNX_DLLS "${ONNXRUNTIME_ROOT}/lib/*.dll")
    foreach(_dll ${ONNX_DLLS})
        add_custom_command(TARGET LEDWallProMixer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_dll}"
                "$<TARGET_FILE_DIR:LEDWallProMixer>"
        )
    endforeach()
endif()

# ─── Copy config files to build directory ──────────────────────────────────────
add_custom_command(TARGET LEDWallProMixer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:LEDWallProMixer>/config"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/config/default.json"
        "$<TARGET_FILE_DIR:LEDWallProMixer>/config/default.json"
    COMMENT "Copying config files..."
)
if(EXISTS "${CMAKE_SOURCE_DIR}/config/debug.json")
    add_custom_command(TARGET LEDWallProMixer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/config/debug.json"
            "$<TARGET_FILE_DIR:LEDWallProMixer>/config/debug.json"
    )
endif()

# ─── Deploy Qt DLLs (Windows only) ────────────────────────────────────────────
if(WIN32)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${Qt6_DIR}/../../../bin")
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET LEDWallProMixer POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                "$<TARGET_FILE:LEDWallProMixer>"
            COMMENT "Running windeployqt..."
        )
    endif()
endif()

# ═════════════════════════════════════════════════════════════════════════════════
#  Install rules (for cmake --install or CPack)
# ═════════════════════════════════════════════════════════════════════════════════

# Executable
install(TARGETS LEDWallProMixer
    RUNTIME DESTINATION .
)

# Config files
install(DIRECTORY "${CMAKE_SOURCE_DIR}/config/"
    DESTINATION config
    FILES_MATCHING PATTERN "*.json"
)

# Resources (icon)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/resources/icons/"
    DESTINATION resources/icons
    FILES_MATCHING PATTERN "*.ico" PATTERN "*.png"
)

# FFmpeg DLLs
if(HAVE_FFMPEG AND WIN32)
    install(FILES ${FFMPEG_DLLS} DESTINATION .)
endif()

# Qt DLLs — windeployqt output (run during install via script)
# Note: Qt DLLs are already in the build dir from the post-build step.
# The packaging script handles copying the complete build dir.

# ═════════════════════════════════════════════════════════════════════════════════
#  CPack configuration (optional — InnoSetup script is preferred)
# ═════════════════════════════════════════════════════════════════════════════════
set(CPACK_PACKAGE_NAME "LEDWallProMixer")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "LEDWall Pro")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Professional LED Wall Video Mixing Software")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "LEDWall Pro Mixer")
if(WIN32)
    set(CPACK_GENERATOR "ZIP")
    set(CPACK_PACKAGE_ICON "${CMAKE_SOURCE_DIR}/resources/icons/Logo r piuma.ico")
endif()
include(CPack)

# ═════════════════════════════════════════════════════════════════════════════════
#  Unit Tests (GoogleTest)
# ═════════════════════════════════════════════════════════════════════════════════
option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()