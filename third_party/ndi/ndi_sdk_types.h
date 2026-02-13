#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  NDI SDK — Minimal type definitions for dynamic loading
//
//  These types mirror the essential NDI 6.x SDK structures so we can
//  load Processing.NDI.Lib.x64.dll at runtime via LoadLibrary / GetProcAddress.
//  If the DLL is absent the feature is simply disabled — no link-time dependency.
//
//  Reference: NDI SDK 6.x headers (Vizrt, free redistribution license)
// ═══════════════════════════════════════════════════════════════════════════════

#include <cstdint>

#ifdef _WIN32
#define NDI_CALLCONV __cdecl
#else
#define NDI_CALLCONV
#endif

// ── Opaque handles ──────────────────────────────────────────────────────────

typedef struct NDIlib_find_instance_type*  NDIlib_find_instance_t;
typedef struct NDIlib_recv_instance_type*  NDIlib_recv_instance_t;
typedef struct NDIlib_send_instance_type*  NDIlib_send_instance_t;

// ── NDI Source descriptor ───────────────────────────────────────────────────

struct NDIlib_source_t {
    const char* p_ndi_name = nullptr;   ///< "MACHINE-NAME (Source Name)"
    const char* p_url_address = nullptr; ///< "ndi://..."  (IP-based)
};

// ── Find create structure ───────────────────────────────────────────────────

struct NDIlib_find_create_t {
    bool show_local_sources  = true;
    const char* p_groups     = nullptr;  ///< comma-separated group filter (nullptr = all)
    const char* p_extra_ips  = nullptr;  ///< extra IPs to look for
};

// ── Receiver create structure ───────────────────────────────────────────────

enum NDIlib_recv_bandwidth_e : int32_t {
    NDIlib_recv_bandwidth_metadata_only = -10,
    NDIlib_recv_bandwidth_audio_only    = 10,
    NDIlib_recv_bandwidth_lowest        = 0,
    NDIlib_recv_bandwidth_highest       = 100
};

enum NDIlib_recv_color_format_e : int32_t {
    NDIlib_recv_color_format_BGRX_BGRA = 0,
    NDIlib_recv_color_format_UYVY_BGRA = 1,
    NDIlib_recv_color_format_RGBX_RGBA = 2,
    NDIlib_recv_color_format_UYVY_RGBA = 3,
    NDIlib_recv_color_format_fastest   = 100,
    NDIlib_recv_color_format_best      = 101
};

struct NDIlib_recv_create_v3_t {
    NDIlib_source_t              source_to_connect_to;
    NDIlib_recv_color_format_e   color_format    = NDIlib_recv_color_format_UYVY_BGRA;
    NDIlib_recv_bandwidth_e      bandwidth       = NDIlib_recv_bandwidth_highest;
    bool                         allow_video_fields = true;
    const char*                  p_ndi_recv_name = nullptr;
};

// ── Video frame ─────────────────────────────────────────────────────────────

enum NDIlib_FourCC_video_type_e : uint32_t {
    NDIlib_FourCC_video_type_UYVY   = 0x59565955,   // 'UYVY'
    NDIlib_FourCC_video_type_BGRA   = 0x41524742,   // 'BGRA'
    NDIlib_FourCC_video_type_BGRX   = 0x58524742,   // 'BGRX'
    NDIlib_FourCC_video_type_RGBA   = 0x41424752,   // 'RGBA'
    NDIlib_FourCC_video_type_RGBX   = 0x58424752,   // 'RGBX'
    NDIlib_FourCC_video_type_NV12   = 0x3231564E,   // 'NV12'
    NDIlib_FourCC_video_type_I420   = 0x30323449,   // 'I420'
    NDIlib_FourCC_video_type_P216   = 0x36313250,   // 'P216'
    NDIlib_FourCC_video_type_PA16   = 0x36314150,   // 'PA16'
};

enum NDIlib_frame_format_type_e : int32_t {
    NDIlib_frame_format_type_progressive  = 1,
    NDIlib_frame_format_type_interleaved  = 0,
    NDIlib_frame_format_type_field_0      = 2,
    NDIlib_frame_format_type_field_1      = 3,
};

struct NDIlib_video_frame_v2_t {
    int                             xres             = 0;
    int                             yres             = 0;
    NDIlib_FourCC_video_type_e      FourCC           = NDIlib_FourCC_video_type_UYVY;
    int                             frame_rate_N     = 30000;
    int                             frame_rate_D     = 1001;
    float                           picture_aspect_ratio = 0.0f;
    NDIlib_frame_format_type_e      frame_format_type = NDIlib_frame_format_type_progressive;
    int64_t                         timecode         = 0;     // 100ns intervals
    uint8_t*                        p_data           = nullptr;
    int                             line_stride_in_bytes = 0;
    const char*                     p_metadata       = nullptr;
    int64_t                         timestamp        = 0;     // 100ns intervals
};

// ── Audio frame ─────────────────────────────────────────────────────────────

enum NDIlib_FourCC_audio_type_e : uint32_t {
    NDIlib_FourCC_audio_type_FLTP = 0x50544C46,   // 'FLTP' float planar (default)
    NDIlib_FourCC_audio_type_FLTI = 0x49544C46,   // 'FLTI' float interleaved
};

struct NDIlib_audio_frame_v3_t {
    int       sample_rate     = 48000;
    int       no_channels     = 2;
    int       no_samples      = 0;
    int64_t   timecode        = 0;
    NDIlib_FourCC_audio_type_e FourCC = NDIlib_FourCC_audio_type_FLTP;
    float*    p_data          = nullptr;
    int       channel_stride_in_bytes = 0;
    const char* p_metadata    = nullptr;
    int64_t   timestamp       = 0;
};

// ── Tally ───────────────────────────────────────────────────────────────────

struct NDIlib_tally_t {
    bool on_program = false;
    bool on_preview = false;
};

// ── Send create structure ───────────────────────────────────────────────────

struct NDIlib_send_create_t {
    const char* p_ndi_name  = nullptr;   ///< name visible on the network
    const char* p_groups    = nullptr;
    bool        clock_video = true;
    bool        clock_audio = true;
};

// ── Capture result enum ─────────────────────────────────────────────────────

enum NDIlib_frame_type_e : int32_t {
    NDIlib_frame_type_none        = 0,
    NDIlib_frame_type_video       = 1,
    NDIlib_frame_type_audio       = 2,
    NDIlib_frame_type_metadata    = 3,
    NDIlib_frame_type_error       = 4,
    NDIlib_frame_type_status_change = 100,
};

// ── Function pointer typedefs (loaded via GetProcAddress) ───────────────────

using NDIlib_initialize_t           = bool        (NDI_CALLCONV*)();
using NDIlib_destroy_t              = void        (NDI_CALLCONV*)();
using NDIlib_version_t              = const char* (NDI_CALLCONV*)();

using NDIlib_find_create_v2_t_fn    = NDIlib_find_instance_t  (NDI_CALLCONV*)(const NDIlib_find_create_t*);
using NDIlib_find_destroy_t         = void        (NDI_CALLCONV*)(NDIlib_find_instance_t);
using NDIlib_find_wait_for_sources_t = bool       (NDI_CALLCONV*)(NDIlib_find_instance_t, uint32_t timeout_ms);
using NDIlib_find_get_current_sources_t = const NDIlib_source_t* (NDI_CALLCONV*)(NDIlib_find_instance_t, uint32_t* p_no_sources);

using NDIlib_recv_create_v3_t_fn    = NDIlib_recv_instance_t  (NDI_CALLCONV*)(const NDIlib_recv_create_v3_t*);
using NDIlib_recv_destroy_t         = void        (NDI_CALLCONV*)(NDIlib_recv_instance_t);
using NDIlib_recv_capture_v2_t      = NDIlib_frame_type_e (NDI_CALLCONV*)(NDIlib_recv_instance_t, NDIlib_video_frame_v2_t*, NDIlib_audio_frame_v3_t*, void*, uint32_t timeout_ms);
using NDIlib_recv_free_video_v2_t   = void        (NDI_CALLCONV*)(NDIlib_recv_instance_t, const NDIlib_video_frame_v2_t*);
using NDIlib_recv_free_audio_v3_t   = void        (NDI_CALLCONV*)(NDIlib_recv_instance_t, const NDIlib_audio_frame_v3_t*);
using NDIlib_recv_set_tally_t       = bool        (NDI_CALLCONV*)(NDIlib_recv_instance_t, const NDIlib_tally_t*);

using NDIlib_send_create_t_fn       = NDIlib_send_instance_t  (NDI_CALLCONV*)(const NDIlib_send_create_t*);
using NDIlib_send_destroy_t         = void        (NDI_CALLCONV*)(NDIlib_send_instance_t);
using NDIlib_send_send_video_v2_t   = void        (NDI_CALLCONV*)(NDIlib_send_instance_t, const NDIlib_video_frame_v2_t*);
using NDIlib_send_send_audio_v3_t   = void        (NDI_CALLCONV*)(NDIlib_send_instance_t, const NDIlib_audio_frame_v3_t*);

#undef NDI_CALLCONV
