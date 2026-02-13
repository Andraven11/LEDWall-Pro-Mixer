// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — MediaPool
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "core/media_pool.h"

#include <QCoreApplication>
#include <QJsonDocument>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class MediaPoolTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

// ─── MediaItem serialization ─────────────────────────────────────────────────

TEST_F(MediaPoolTest, MediaItemJsonRoundTrip) {
    core::MediaItem item;
    item.id       = QStringLiteral("uuid-1234");
    item.filePath = QStringLiteral("C:/videos/test.mp4");
    item.name     = QStringLiteral("test.mp4");
    item.type     = core::MediaItem::Type::Video;
    item.width    = 1920;
    item.height   = 1080;
    item.fps      = 29.97;
    item.codec    = QStringLiteral("h264");

    auto json = item.toJson();
    auto restored = core::MediaItem::fromJson(json);

    EXPECT_EQ(restored.id,       QStringLiteral("uuid-1234"));
    EXPECT_EQ(restored.filePath, QStringLiteral("C:/videos/test.mp4"));
    EXPECT_EQ(restored.name,     QStringLiteral("test.mp4"));
    EXPECT_EQ(restored.type,     core::MediaItem::Type::Video);
    EXPECT_EQ(restored.width,    1920);
    EXPECT_EQ(restored.height,   1080);
    EXPECT_NEAR(restored.fps,    29.97, 0.01);
}

TEST_F(MediaPoolTest, TypeNameCoversAllTypes) {
    EXPECT_STREQ(core::MediaItem::typeName(core::MediaItem::Type::Video),   "Video");
    EXPECT_STREQ(core::MediaItem::typeName(core::MediaItem::Type::Image),   "Image");
    EXPECT_STREQ(core::MediaItem::typeName(core::MediaItem::Type::Audio),   "Audio");
    EXPECT_STREQ(core::MediaItem::typeName(core::MediaItem::Type::Unknown), "Unknown");
}

// ─── Pool operations ─────────────────────────────────────────────────────────

TEST_F(MediaPoolTest, ClearRemovesAll) {
    core::MediaPool pool;
    // We can't easily test addMedia (needs FFmpeg probe), but we can test
    // loadFromJson → clear round-trip

    // Build a pool via JSON
    QJsonObject json;
    QJsonArray items;

    QJsonObject item;
    item["id"]       = "test-id";
    item["filePath"] = "C:/test.mp4";
    item["name"]     = "test.mp4";
    item["type"]     = 0;  // Video
    item["width"]    = 1920;
    item["height"]   = 1080;
    items.append(item);

    json["items"] = items;
    pool.loadFromJson(json);

    EXPECT_EQ(pool.count(), 1);
    pool.clear();
    EXPECT_EQ(pool.count(), 0);
}

TEST_F(MediaPoolTest, SearchByName) {
    core::MediaPool pool;

    QJsonObject json;
    QJsonArray items;

    auto makeItem = [](const QString& id, const QString& name) -> QJsonObject {
        QJsonObject obj;
        obj["id"]       = id;
        obj["filePath"] = "C:/" + name;
        obj["name"]     = name;
        obj["type"]     = 0;
        return obj;
    };

    items.append(makeItem("1", "intro_video.mp4"));
    items.append(makeItem("2", "background.png"));
    items.append(makeItem("3", "outro_video.mp4"));
    json["items"] = items;
    pool.loadFromJson(json);

    auto results = pool.search("video");
    EXPECT_EQ(results.size(), 2);
}

TEST_F(MediaPoolTest, ContainsPath) {
    core::MediaPool pool;

    QJsonObject json;
    QJsonArray items;
    QJsonObject item;
    item["id"]       = "abc";
    item["filePath"] = "C:/media/clip.mp4";
    item["name"]     = "clip.mp4";
    item["type"]     = 0;
    items.append(item);
    json["items"] = items;
    pool.loadFromJson(json);

    EXPECT_TRUE(pool.containsPath("C:/media/clip.mp4"));
    EXPECT_FALSE(pool.containsPath("C:/media/other.mp4"));
}

TEST_F(MediaPoolTest, RemoveMedia) {
    core::MediaPool pool;

    QJsonObject json;
    QJsonArray items;
    QJsonObject item;
    item["id"]       = "rm-id";
    item["filePath"] = "C:/x.mp4";
    item["name"]     = "x.mp4";
    item["type"]     = 0;
    items.append(item);
    json["items"] = items;
    pool.loadFromJson(json);

    EXPECT_EQ(pool.count(), 1);
    EXPECT_TRUE(pool.removeMedia("rm-id"));
    EXPECT_EQ(pool.count(), 0);
    EXPECT_FALSE(pool.removeMedia("rm-id"));  // already gone
}

TEST_F(MediaPoolTest, JsonRoundTrip) {
    core::MediaPool pool;

    QJsonObject json;
    QJsonArray items;
    QJsonObject item;
    item["id"]       = "rt-id";
    item["filePath"] = "C:/round.mp4";
    item["name"]     = "round.mp4";
    item["type"]     = 0;
    item["width"]    = 3840;
    item["height"]   = 2160;
    items.append(item);
    json["items"] = items;
    pool.loadFromJson(json);

    auto exported = pool.toJson();
    core::MediaPool pool2;
    pool2.loadFromJson(exported);

    EXPECT_EQ(pool2.count(), 1);
    auto* restored = pool2.item("rt-id");
    ASSERT_NE(restored, nullptr);
    EXPECT_EQ(restored->width, 3840);
}
