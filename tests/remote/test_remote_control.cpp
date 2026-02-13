/**
 * @file test_remote_control.cpp
 * @brief Unit tests for v3.0.0 Remote Control API (server construction, serialization)
 *
 * Note: These tests verify the RemoteControlServer class construction,
 * configuration, and serialization. Full WebSocket integration tests
 * require an event loop and are better suited for integration tests.
 */

#include <gtest/gtest.h>

#ifdef HAVE_WEBSOCKETS

#include "remote/remote_control_server.h"
#include <QJsonObject>

using namespace remote;

// ═════════════════════════════════════════════════════════════════
//  Construction & Configuration
// ═════════════════════════════════════════════════════════════════

TEST(RemoteControlTest, Construction) {
    RemoteControlServer server;
    EXPECT_FALSE(server.isRunning());
}

TEST(RemoteControlTest, DefaultPorts) {
    RemoteControlServer server;
    // Default ports are set in initialize(), verify they can be read from JSON
    QJsonObject json = server.toJson();
    // Before init, port values are defaults from constructor
    EXPECT_TRUE(json.contains("wsPort") || json.contains("httpPort"));
}

TEST(RemoteControlTest, Serialization) {
    RemoteControlServer server;

    QJsonObject json = server.toJson();
    EXPECT_FALSE(json.isEmpty());

    RemoteControlServer server2;
    server2.fromJson(json);
    // After deserialization, state should match
    QJsonObject json2 = server2.toJson();
    EXPECT_EQ(json["wsPort"].toInt(), json2["wsPort"].toInt());
    EXPECT_EQ(json["httpPort"].toInt(), json2["httpPort"].toInt());
}

TEST(RemoteControlTest, NullSubsystemsSafe) {
    // Setting null pointers should not crash
    RemoteControlServer server;
    server.setMixBus(nullptr);
    server.setAudioMixer(nullptr);
    server.setRecordingEngine(nullptr);
    server.setStreamOutput(nullptr);
    server.setInputManager(nullptr);
    // No crash = pass
}

#else

// Stub test when WebSockets not available
TEST(RemoteControlTest, Disabled) {
    GTEST_SKIP() << "Qt6::WebSockets not available — Remote Control tests skipped";
}

#endif // HAVE_WEBSOCKETS
