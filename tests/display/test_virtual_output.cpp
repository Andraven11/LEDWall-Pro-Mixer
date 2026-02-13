// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — VirtualOutput (display)
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "display/virtual_output.h"

#include <QCoreApplication>
#include <QJsonObject>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class VirtualOutputTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

// ═══════════════════════════════════════════════════════════════════════════════
//  SpoutOutput
// ═══════════════════════════════════════════════════════════════════════════════

TEST_F(VirtualOutputTest, SpoutDefaultType) {
    display::SpoutOutput out;
    EXPECT_EQ(out.type(), display::VirtualOutputType::Spout);
}

TEST_F(VirtualOutputTest, SpoutDefaultName) {
    display::SpoutOutput out;
    EXPECT_FALSE(out.name().isEmpty());
}

TEST_F(VirtualOutputTest, SpoutSetName) {
    display::SpoutOutput out;
    out.setName("MySpout");
    EXPECT_EQ(out.name(), "MySpout");
}

TEST_F(VirtualOutputTest, SpoutDefaultResolution) {
    display::SpoutOutput out;
    EXPECT_EQ(out.width(), 1920);
    EXPECT_EQ(out.height(), 1080);
    EXPECT_EQ(out.resolution(), QSize(1920, 1080));
}

TEST_F(VirtualOutputTest, SpoutSetResolution) {
    display::SpoutOutput out;
    out.setResolution(1280, 720);
    EXPECT_EQ(out.width(), 1280);
    EXPECT_EQ(out.height(), 720);
}

TEST_F(VirtualOutputTest, SpoutNotActiveByDefault) {
    display::SpoutOutput out;
    EXPECT_FALSE(out.isActive());
    EXPECT_EQ(out.framesSent(), 0u);
}

TEST_F(VirtualOutputTest, SpoutToJson) {
    display::SpoutOutput out("TestSpout");
    out.setResolution(3840, 2160);
    auto json = out.toJson();

    EXPECT_EQ(json["name"].toString(), "TestSpout");
    EXPECT_EQ(json["width"].toInt(), 3840);
    EXPECT_EQ(json["height"].toInt(), 2160);
    EXPECT_EQ(json["type"].toInt(), static_cast<int>(display::VirtualOutputType::Spout));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  NDIOutput
// ═══════════════════════════════════════════════════════════════════════════════

TEST_F(VirtualOutputTest, NDIType) {
    display::NDIOutput out;
    EXPECT_EQ(out.type(), display::VirtualOutputType::NDI);
}

TEST_F(VirtualOutputTest, NDIDefaultName) {
    display::NDIOutput out;
    EXPECT_FALSE(out.name().isEmpty());
}

TEST_F(VirtualOutputTest, NDIToJson) {
    display::NDIOutput out("TestNDI");
    auto json = out.toJson();
    EXPECT_EQ(json["name"].toString(), "TestNDI");
    EXPECT_EQ(json["type"].toInt(), static_cast<int>(display::VirtualOutputType::NDI));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  VirtualWebcamOutput
// ═══════════════════════════════════════════════════════════════════════════════

TEST_F(VirtualOutputTest, WebcamType) {
    display::VirtualWebcamOutput out;
    EXPECT_EQ(out.type(), display::VirtualOutputType::VirtualWebcam);
}

TEST_F(VirtualOutputTest, WebcamDefaultName) {
    display::VirtualWebcamOutput out;
    EXPECT_FALSE(out.name().isEmpty());
}

TEST_F(VirtualOutputTest, WebcamSharedMemoryNotActiveByDefault) {
    display::VirtualWebcamOutput out;
    EXPECT_FALSE(out.isSharedMemoryActive());
    EXPECT_FALSE(out.isActive());
}

TEST_F(VirtualOutputTest, WebcamSetResolution) {
    display::VirtualWebcamOutput out;
    out.setResolution(1280, 720);
    EXPECT_EQ(out.width(), 1280);
    EXPECT_EQ(out.height(), 720);
}

TEST_F(VirtualOutputTest, WebcamToJson) {
    display::VirtualWebcamOutput out("TestCam");
    out.setResolution(1920, 1080);
    auto json = out.toJson();

    EXPECT_EQ(json["name"].toString(), "TestCam");
    EXPECT_EQ(json["type"].toInt(),
              static_cast<int>(display::VirtualOutputType::VirtualWebcam));
    EXPECT_EQ(json["width"].toInt(), 1920);
    EXPECT_EQ(json["height"].toInt(), 1080);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  General
// ═══════════════════════════════════════════════════════════════════════════════

TEST_F(VirtualOutputTest, OutputTypeEnumValues) {
    // Ensure enum values are distinct
    EXPECT_NE(static_cast<int>(display::VirtualOutputType::Spout),
              static_cast<int>(display::VirtualOutputType::NDI));
    EXPECT_NE(static_cast<int>(display::VirtualOutputType::NDI),
              static_cast<int>(display::VirtualOutputType::VirtualWebcam));
}
