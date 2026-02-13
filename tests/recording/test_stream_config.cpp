// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — StreamConfig & RecordingConfig serialization
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "recording/stream_output.h"
#include "recording/recording_engine.h"

#include <QJsonObject>
#include <QJsonDocument>
#include <QString>

using namespace recording;

// ═══════════════════════════════════════════════════════════════════════════════
//  StreamConfig
// ═══════════════════════════════════════════════════════════════════════════════

TEST(StreamConfigTest, DefaultValues) {
    StreamConfig cfg;
    EXPECT_TRUE(cfg.url.isEmpty());
    EXPECT_EQ(cfg.platform, StreamPlatform::Custom);
    EXPECT_EQ(cfg.videoCodec, VideoCodec::H264_Software);
    EXPECT_EQ(cfg.width, 1920);
    EXPECT_EQ(cfg.height, 1080);
    EXPECT_EQ(cfg.fps, 30);
    EXPECT_TRUE(cfg.autoReconnect);
}

TEST(StreamConfigTest, JsonRoundTrip) {
    StreamConfig cfg;
    cfg.url        = "rtmp://live.example.com/app";
    cfg.streamKey  = "mykey123";
    cfg.platform   = StreamPlatform::YouTube;
    cfg.videoCodec = VideoCodec::H264_NVENC;
    cfg.width      = 1280;
    cfg.height     = 720;
    cfg.fps        = 60;
    cfg.videoBitrate = 4500;
    cfg.audioCodec   = AudioCodec::AAC;
    cfg.audioBitrate = 192;

    auto json = cfg.toJson();
    auto restored = StreamConfig::fromJson(json);

    EXPECT_EQ(restored.url, cfg.url);
    EXPECT_EQ(restored.streamKey, cfg.streamKey);
    EXPECT_EQ(restored.platform, cfg.platform);
    EXPECT_EQ(restored.videoCodec, cfg.videoCodec);
    EXPECT_EQ(restored.width, cfg.width);
    EXPECT_EQ(restored.height, cfg.height);
    EXPECT_EQ(restored.fps, cfg.fps);
    EXPECT_EQ(restored.videoBitrate, cfg.videoBitrate);
    EXPECT_EQ(restored.audioBitrate, cfg.audioBitrate);
}

TEST(StreamConfigTest, FullUrlAppendsStreamKey) {
    StreamConfig cfg;
    cfg.url       = "rtmp://live.twitch.tv/app";
    cfg.streamKey = "live_key";

    QString full = cfg.fullUrl();
    EXPECT_TRUE(full.contains(cfg.streamKey));
}

TEST(StreamConfigTest, FullUrlWithoutKey) {
    StreamConfig cfg;
    cfg.url       = "srt://192.168.1.1:9000";
    cfg.streamKey.clear();

    QString full = cfg.fullUrl();
    EXPECT_EQ(full, cfg.url);
}

TEST(StreamConfigTest, ContainerFormatRTMP) {
    StreamConfig cfg;
    cfg.url = "rtmp://live.twitch.tv/app";
    EXPECT_EQ(cfg.containerFormat(), ContainerFormat::FLV);
}

TEST(StreamConfigTest, ContainerFormatSRT) {
    StreamConfig cfg;
    cfg.url = "srt://192.168.1.1:9000";
    EXPECT_EQ(cfg.containerFormat(), ContainerFormat::TS);
}

TEST(StreamConfigTest, SRTOptions) {
    StreamConfig cfg;
    cfg.url           = "srt://0.0.0.0:5000";
    cfg.platform      = StreamPlatform::SRT;
    cfg.srtMode       = StreamConfig::SRTMode::Listener;
    cfg.srtLatencyMs  = 200;
    cfg.srtPassphrase = "secret123";
    cfg.srtStreamId   = "myStream";

    auto json = cfg.toJson();
    auto restored = StreamConfig::fromJson(json);

    EXPECT_EQ(restored.srtMode, StreamConfig::SRTMode::Listener);
    EXPECT_EQ(restored.srtLatencyMs, 200);
    EXPECT_EQ(restored.srtPassphrase, "secret123");
    EXPECT_EQ(restored.srtStreamId, "myStream");
}

// ─── Platform presets ────────────────────────────────────────────────────────

TEST(StreamConfigTest, YouTubePreset) {
    auto cfg = StreamConfig::platformPreset(StreamPlatform::YouTube);
    EXPECT_EQ(cfg.platform, StreamPlatform::YouTube);
    EXPECT_GT(cfg.videoBitrate, 0);
    EXPECT_GT(cfg.audioBitrate, 0);
}

TEST(StreamConfigTest, TwitchPreset) {
    auto cfg = StreamConfig::platformPreset(StreamPlatform::Twitch);
    EXPECT_EQ(cfg.platform, StreamPlatform::Twitch);
    EXPECT_GT(cfg.videoBitrate, 0);
}

TEST(StreamConfigTest, FacebookPreset) {
    auto cfg = StreamConfig::platformPreset(StreamPlatform::Facebook);
    EXPECT_EQ(cfg.platform, StreamPlatform::Facebook);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  RecordingConfig
// ═══════════════════════════════════════════════════════════════════════════════

TEST(RecordingConfigTest, DefaultValues) {
    RecordingConfig cfg;
    EXPECT_EQ(cfg.container, ContainerFormat::MP4);
    EXPECT_EQ(cfg.quality, RecordingQuality::High);
    EXPECT_EQ(cfg.fps, 30);
    EXPECT_FALSE(cfg.enableSplit);
}

TEST(RecordingConfigTest, JsonRoundTrip) {
    RecordingConfig cfg;
    cfg.outputDir   = "C:/Recordings";
    cfg.filePrefix  = "show";
    cfg.container   = ContainerFormat::MKV;
    cfg.quality     = RecordingQuality::VeryHigh;
    cfg.videoCodec  = VideoCodec::H265_NVENC;
    cfg.audioCodec  = AudioCodec::FLAC;
    cfg.fps         = 60;
    cfg.width       = 3840;
    cfg.height      = 2160;
    cfg.enableSplit = true;
    cfg.splitDurationMin = 30;
    cfg.splitSizeMB      = 4096;
    cfg.crf              = 16;

    auto json = cfg.toJson();
    auto restored = RecordingConfig::fromJson(json);

    EXPECT_EQ(restored.outputDir, cfg.outputDir);
    EXPECT_EQ(restored.filePrefix, cfg.filePrefix);
    EXPECT_EQ(restored.container, cfg.container);
    EXPECT_EQ(restored.quality, cfg.quality);
    EXPECT_EQ(restored.videoCodec, cfg.videoCodec);
    EXPECT_EQ(restored.audioCodec, cfg.audioCodec);
    EXPECT_EQ(restored.fps, cfg.fps);
    EXPECT_EQ(restored.width, cfg.width);
    EXPECT_EQ(restored.height, cfg.height);
    EXPECT_EQ(restored.enableSplit, cfg.enableSplit);
    EXPECT_EQ(restored.splitDurationMin, cfg.splitDurationMin);
    EXPECT_EQ(restored.splitSizeMB, cfg.splitSizeMB);
    EXPECT_EQ(restored.crf, cfg.crf);
}

TEST(RecordingConfigTest, QualityPresetsAreDistinct) {
    EXPECT_NE(static_cast<int>(RecordingQuality::Low),
              static_cast<int>(RecordingQuality::High));
    EXPECT_NE(static_cast<int>(RecordingQuality::High),
              static_cast<int>(RecordingQuality::Lossless));
}
