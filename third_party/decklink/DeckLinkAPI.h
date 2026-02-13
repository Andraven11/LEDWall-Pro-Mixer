// ═══════════════════════════════════════════════════════════════════════════════
//  Blackmagic DeckLink API — Minimal COM interface definitions
//
//  These are the minimum COM interfaces required for DeckLink capture + output.
//  In production, replace this file with the full DeckLink SDK headers from:
//  https://www.blackmagicdesign.com/developer/product/capture-and-playback
//
//  The DeckLink SDK is freely redistributable (no license restriction on headers).
//  Full SDK provides: DeckLinkAPI_i.c, DeckLinkAPI_h.h (IDL-generated)
// ═══════════════════════════════════════════════════════════════════════════════
#pragma once

#ifdef _WIN32
#include <combaseapi.h>
#include <Unknwn.h>
#else
// Non-Windows stub — DeckLink is Windows/Mac only (no Linux COM)
#include <cstdint>
typedef uint32_t ULONG;
typedef int32_t HRESULT;
typedef void* REFIID;
#define S_OK 0
#define E_FAIL ((HRESULT)0x80004005L)
#define STDMETHODCALLTYPE
class IUnknown {
public:
    virtual HRESULT QueryInterface(REFIID, void**) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
};
#endif

// ── DeckLink enumerations ────────────────────────────────────────────────────

typedef uint32_t BMDDisplayMode;
typedef uint32_t BMDPixelFormat;
typedef uint32_t BMDVideoInputFlags;
typedef uint32_t BMDVideoOutputFlags;
typedef uint32_t BMDFrameFlags;
typedef uint32_t BMDAudioSampleType;

// Common display modes
constexpr BMDDisplayMode bmdModeHD1080p2398  = 0x32337073; // "23ps"
constexpr BMDDisplayMode bmdModeHD1080p24    = 0x32347073; // "24ps"
constexpr BMDDisplayMode bmdModeHD1080p25    = 0x48703235; // "Hp25"
constexpr BMDDisplayMode bmdModeHD1080p2997  = 0x48703239; // "Hp29"
constexpr BMDDisplayMode bmdModeHD1080p30    = 0x48703330; // "Hp30"
constexpr BMDDisplayMode bmdModeHD1080p50    = 0x48703530; // "Hp50"
constexpr BMDDisplayMode bmdModeHD1080p5994  = 0x48703539; // "Hp59"
constexpr BMDDisplayMode bmdModeHD1080p60    = 0x48703630; // "Hp60"
constexpr BMDDisplayMode bmdModeHD1080i50    = 0x48693530; // "Hi50"
constexpr BMDDisplayMode bmdModeHD1080i5994  = 0x48693539; // "Hi59"
constexpr BMDDisplayMode bmdModeHD1080i60    = 0x48693630; // "Hi60"
constexpr BMDDisplayMode bmdModeHD720p50     = 0x68703530; // "hp50"
constexpr BMDDisplayMode bmdModeHD720p5994   = 0x68703539; // "hp59"
constexpr BMDDisplayMode bmdModeHD720p60     = 0x68703630; // "hp60"
constexpr BMDDisplayMode bmdMode4K2160p2398  = 0x346B3233; // "4k23"
constexpr BMDDisplayMode bmdMode4K2160p24    = 0x346B3234; // "4k24"
constexpr BMDDisplayMode bmdMode4K2160p25    = 0x346B3235; // "4k25"
constexpr BMDDisplayMode bmdMode4K2160p2997  = 0x346B3239; // "4k29"
constexpr BMDDisplayMode bmdMode4K2160p30    = 0x346B3330; // "4k30"
constexpr BMDDisplayMode bmdMode4K2160p50    = 0x346B3530; // "4k50"
constexpr BMDDisplayMode bmdMode4K2160p5994  = 0x346B3539; // "4k59"
constexpr BMDDisplayMode bmdMode4K2160p60    = 0x346B3630; // "4k60"

// DCI 4K modes
constexpr BMDDisplayMode bmdMode4kDCI2398    = 0x34643233; // "4d23"
constexpr BMDDisplayMode bmdMode4kDCI24      = 0x34643234; // "4d24"
constexpr BMDDisplayMode bmdMode4kDCI25      = 0x34643235; // "4d25"
constexpr BMDDisplayMode bmdMode4kDCI2997    = 0x34643239; // "4d29"
constexpr BMDDisplayMode bmdMode4kDCI30      = 0x34643330; // "4d30"
constexpr BMDDisplayMode bmdMode4kDCI50      = 0x34643530; // "4d50"
constexpr BMDDisplayMode bmdMode4kDCI5994    = 0x34643539; // "4d59"
constexpr BMDDisplayMode bmdMode4kDCI60      = 0x34643630; // "4d60"

// 8K UHD modes (DeckLink 8K Pro, 8K Pro G2)
constexpr BMDDisplayMode bmdMode8K4320p2398  = 0x386B3233; // "8k23"
constexpr BMDDisplayMode bmdMode8K4320p24    = 0x386B3234; // "8k24"
constexpr BMDDisplayMode bmdMode8K4320p25    = 0x386B3235; // "8k25"
constexpr BMDDisplayMode bmdMode8K4320p2997  = 0x386B3239; // "8k29"
constexpr BMDDisplayMode bmdMode8K4320p30    = 0x386B3330; // "8k30"
constexpr BMDDisplayMode bmdMode8K4320p50    = 0x386B3530; // "8k50"
constexpr BMDDisplayMode bmdMode8K4320p5994  = 0x386B3539; // "8k59"
constexpr BMDDisplayMode bmdMode8K4320p60    = 0x386B3630; // "8k60"

// DCI 8K modes
constexpr BMDDisplayMode bmdMode8kDCI2398    = 0x38643233; // "8d23"
constexpr BMDDisplayMode bmdMode8kDCI24      = 0x38643234; // "8d24"
constexpr BMDDisplayMode bmdMode8kDCI25      = 0x38643235; // "8d25"

// Pixel formats
constexpr BMDPixelFormat bmdFormat8BitYUV    = 0x32767579; // "2vuy" (UYVY)
constexpr BMDPixelFormat bmdFormat10BitYUV   = 0x76323130; // "v210"
constexpr BMDPixelFormat bmdFormat8BitARGB   = 32;
constexpr BMDPixelFormat bmdFormat8BitBGRA   = 0x42475241; // "BGRA"
constexpr BMDPixelFormat bmdFormat10BitRGB   = 0x72323130; // "r210"

// Video input flags
constexpr BMDVideoInputFlags bmdVideoInputFlagDefault        = 0;
constexpr BMDVideoInputFlags bmdVideoInputEnableFormatDetection = (1 << 0);

// Video output flags
constexpr BMDVideoOutputFlags bmdVideoOutputFlagDefault  = 0;

// Frame flags
constexpr BMDFrameFlags bmdFrameFlagDefault = 0;

// Audio
constexpr BMDAudioSampleType bmdAudioSampleInt16 = 16;
constexpr BMDAudioSampleType bmdAudioSampleInt32 = 32;

// ── Forward interface declarations ───────────────────────────────────────────

class IDeckLink;
class IDeckLinkInput;
class IDeckLinkOutput;
class IDeckLinkVideoFrame;
class IDeckLinkVideoInputFrame;
class IDeckLinkAudioInputPacket;
class IDeckLinkDisplayMode;
class IDeckLinkDisplayModeIterator;
class IDeckLinkIterator;
class IDeckLinkInputCallback;
class IDeckLinkProfileAttributes;

// ── GUIDs (Windows COM) ─────────────────────────────────────────────────────

#ifdef _WIN32
// {C418FBDD-0587-48ED-8FE5-640F0A14AF91} — IDeckLinkIterator CLSID
inline const CLSID CLSID_CDeckLinkIterator = {
    0xC418FBDD, 0x0587, 0x48ED,
    { 0x8F, 0xE5, 0x64, 0x0F, 0x0A, 0x14, 0xAF, 0x91 }
};

// {DDB01E51-460F-4B4E-89CF-AE18268A0CA8} — IDeckLink
inline const IID IID_IDeckLink = {
    0xDDB01E51, 0x460F, 0x4B4E,
    { 0x89, 0xCF, 0xAE, 0x18, 0x26, 0x8A, 0x0C, 0xA8 }
};

// {AF22762B-DFAC-4B0E-8FD0-38F1D3C1D5CA} — IDeckLinkInput
inline const IID IID_IDeckLinkInput = {
    0xAF22762B, 0xDFAC, 0x4B0E,
    { 0x8F, 0xD0, 0x38, 0xF1, 0xD3, 0xC1, 0xD5, 0xCA }
};

// {CC5C8A6E-3F2F-4B3A-87EA-FD78AF300AF6} — IDeckLinkOutput
inline const IID IID_IDeckLinkOutput = {
    0xCC5C8A6E, 0x3F2F, 0x4B3A,
    { 0x87, 0xEA, 0xFD, 0x78, 0xAF, 0x30, 0x0A, 0xF6 }
};

// {9C88499F-F601-4021-B805-F74D3DCF21A5} — IDeckLinkDisplayModeIterator
inline const IID IID_IDeckLinkDisplayModeIterator = {
    0x9C88499F, 0xF601, 0x4021,
    { 0xB8, 0x05, 0xF7, 0x4D, 0x3D, 0xCF, 0x21, 0xA5 }
};

// {BF16B5A1-3261-4B14-AC2D-3E6A19547D60} — IDeckLinkIterator IID
inline const IID IID_IDeckLinkIterator = {
    0xBF16B5A1, 0x3261, 0x4B14,
    { 0xAC, 0x2D, 0x3E, 0x6A, 0x19, 0x54, 0x7D, 0x60 }
};

// {BF5C2E12-C105-4D45-9260-1F7E8F48C7E0} — IDeckLinkProfileAttributes
inline const IID IID_IDeckLinkProfileAttributes = {
    0xBF5C2E12, 0xC105, 0x4D45,
    { 0x92, 0x60, 0x1F, 0x7E, 0x8F, 0x48, 0xC7, 0xE0 }
};
#endif

// ── Minimal COM interfaces ──────────────────────────────────────────────────

/// IDeckLinkVideoFrame — a single video frame
class IDeckLinkVideoFrame : public IUnknown {
public:
    virtual long GetWidth() = 0;
    virtual long GetHeight() = 0;
    virtual long GetRowBytes() = 0;
    virtual BMDPixelFormat GetPixelFormat() = 0;
    virtual BMDFrameFlags GetFlags() = 0;
    virtual HRESULT GetBytes(void** buffer) = 0;
};

/// IDeckLinkVideoInputFrame — extends video frame with timestamps
class IDeckLinkVideoInputFrame : public IDeckLinkVideoFrame {
public:
    virtual HRESULT GetStreamTime(int64_t* frameTime, int64_t* frameDuration, int64_t timeScale) = 0;
    virtual HRESULT GetHardwareReferenceTimestamp(int64_t timeScale, int64_t* frameTime, int64_t* frameDuration) = 0;
};

/// IDeckLinkAudioInputPacket — audio data from capture
class IDeckLinkAudioInputPacket : public IUnknown {
public:
    virtual long GetSampleFrameCount() = 0;
    virtual HRESULT GetBytes(void** buffer) = 0;
    virtual HRESULT GetPacketTime(int64_t* packetTime, int64_t timeScale) = 0;
};

/// IDeckLinkDisplayMode — describes a video mode
class IDeckLinkDisplayMode : public IUnknown {
public:
    virtual HRESULT GetName(const wchar_t** name) = 0;
    virtual BMDDisplayMode GetDisplayMode() = 0;
    virtual long GetWidth() = 0;
    virtual long GetHeight() = 0;
    virtual HRESULT GetFrameRate(int64_t* frameDuration, int64_t* timeScale) = 0;
};

/// IDeckLinkInputCallback — callback for incoming video/audio
class IDeckLinkInputCallback : public IUnknown {
public:
    virtual HRESULT VideoInputFormatChanged(uint32_t notificationEvents,
        IDeckLinkDisplayMode* newDisplayMode, uint32_t detectedSignalFlags) = 0;
    virtual HRESULT VideoInputFrameArrived(IDeckLinkVideoInputFrame* videoFrame,
        IDeckLinkAudioInputPacket* audioPacket) = 0;
};

/// IDeckLinkInput — capture interface
class IDeckLinkInput : public IUnknown {
public:
    virtual HRESULT EnableVideoInput(BMDDisplayMode displayMode, BMDPixelFormat pixelFormat,
        BMDVideoInputFlags flags) = 0;
    virtual HRESULT DisableVideoInput() = 0;
    virtual HRESULT EnableAudioInput(BMDAudioSampleType sampleType, uint32_t channelCount,
        uint32_t sampleRate) = 0;
    virtual HRESULT DisableAudioInput() = 0;
    virtual HRESULT StartStreams() = 0;
    virtual HRESULT StopStreams() = 0;
    virtual HRESULT SetCallback(IDeckLinkInputCallback* callback) = 0;
    virtual HRESULT FlushStreams() = 0;
};

/// IDeckLinkOutput — output/playout interface
class IDeckLinkOutput : public IUnknown {
public:
    virtual HRESULT EnableVideoOutput(BMDDisplayMode displayMode, BMDVideoOutputFlags flags) = 0;
    virtual HRESULT DisableVideoOutput() = 0;
    virtual HRESULT EnableAudioOutput(BMDAudioSampleType sampleType, uint32_t channelCount,
        uint32_t sampleRate, uint32_t maxSampleFrameCount) = 0;
    virtual HRESULT DisableAudioOutput() = 0;
    virtual HRESULT CreateVideoFrame(int32_t width, int32_t height, int32_t rowBytes,
        BMDPixelFormat pixelFormat, BMDFrameFlags flags, IDeckLinkVideoFrame** outFrame) = 0;
    virtual HRESULT DisplayVideoFrameSync(IDeckLinkVideoFrame* frame) = 0;
    virtual HRESULT StartScheduledPlayback(int64_t playbackStartTime, int64_t timeScale,
        double playbackSpeed) = 0;
    virtual HRESULT StopScheduledPlayback(int64_t stopPlaybackAtTime, int64_t* actualStopTime,
        int64_t timeScale) = 0;
    virtual HRESULT ScheduleVideoFrame(IDeckLinkVideoFrame* frame, int64_t displayTime,
        int64_t displayDuration, int64_t timeScale) = 0;
};

/// IDeckLinkDisplayModeIterator — iterates supported display modes
class IDeckLinkDisplayModeIterator : public IUnknown {
public:
    virtual HRESULT Next(IDeckLinkDisplayMode** deckLinkDisplayMode) = 0;
};

/// IDeckLinkProfileAttributes — query device attributes (max width, max height, etc.)
class IDeckLinkProfileAttributes : public IUnknown {
public:
    virtual HRESULT GetFlag(uint32_t cfgID, bool* value) = 0;
    virtual HRESULT GetInt(uint32_t cfgID, int64_t* value) = 0;
    virtual HRESULT GetFloat(uint32_t cfgID, double* value) = 0;
    virtual HRESULT GetString(uint32_t cfgID, const wchar_t** value) = 0;
};

/// IDeckLink — base device interface
class IDeckLink : public IUnknown {
public:
    virtual HRESULT GetModelName(const wchar_t** modelName) = 0;
    virtual HRESULT GetDisplayName(const wchar_t** displayName) = 0;
};

/// IDeckLinkIterator — enumerates DeckLink devices
class IDeckLinkIterator : public IUnknown {
public:
    virtual HRESULT Next(IDeckLink** deckLinkInstance) = 0;
};
