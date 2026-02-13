/**
 * @file test_hdr_pipeline.cpp
 * @brief Unit tests for v3.0.0 HDR Pipeline (format selection, serialization, shader defines)
 */

#include <gtest/gtest.h>

#include "compositing/hdr_pipeline.h"

#include <QJsonObject>

using namespace compositing;

// GL constants for verification
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_UNSIGNED_BYTE
#define GL_UNSIGNED_BYTE 0x1401
#endif
#ifndef GL_HALF_FLOAT
#define GL_HALF_FLOAT 0x140B
#endif

// ═════════════════════════════════════════════════════════════════
//  Construction & Defaults
// ═════════════════════════════════════════════════════════════════

TEST(HDRPipelineTest, DefaultState) {
    HDRPipeline hdr;
    EXPECT_FALSE(hdr.isEnabled());
    EXPECT_EQ(hdr.bitDepth(), 8);
    EXPECT_EQ(hdr.transferFunction(), HDRPipeline::TransferFunction::SDR_sRGB);
    EXPECT_EQ(hdr.colorGamut(), HDRPipeline::ColorGamut::BT709);
    EXPECT_FLOAT_EQ(hdr.maxLuminance(), 1000.0f);
    EXPECT_FLOAT_EQ(hdr.paperWhite(), 203.0f);
}

// ═════════════════════════════════════════════════════════════════
//  FBO Format Selection
// ═════════════════════════════════════════════════════════════════

TEST(HDRPipelineTest, SDRFormat) {
    HDRPipeline hdr;
    // Disabled → always RGBA8
    EXPECT_EQ(hdr.fboInternalFormat(), GL_RGBA8);
    EXPECT_EQ(hdr.fboDataType(), GL_UNSIGNED_BYTE);
    EXPECT_EQ(hdr.bytesPerPixel(), 4);
}

TEST(HDRPipelineTest, HDR10Format) {
    HDRPipeline hdr;
    hdr.setEnabled(true);
    hdr.setBitDepth(10);
    EXPECT_EQ(hdr.fboInternalFormat(), GL_RGBA16F);
    EXPECT_EQ(hdr.fboDataType(), GL_HALF_FLOAT);
    EXPECT_EQ(hdr.bytesPerPixel(), 8);
}

TEST(HDRPipelineTest, HDR16Format) {
    HDRPipeline hdr;
    hdr.setEnabled(true);
    hdr.setBitDepth(16);
    EXPECT_EQ(hdr.fboInternalFormat(), GL_RGBA16F);
    EXPECT_EQ(hdr.fboDataType(), GL_HALF_FLOAT);
    EXPECT_EQ(hdr.bytesPerPixel(), 8);
}

TEST(HDRPipelineTest, Enabled8BitStillSDR) {
    HDRPipeline hdr;
    hdr.setEnabled(true);
    hdr.setBitDepth(8);
    // HDR enabled but 8-bit → still RGBA8
    EXPECT_EQ(hdr.fboInternalFormat(), GL_RGBA8);
    EXPECT_EQ(hdr.fboDataType(), GL_UNSIGNED_BYTE);
}

// ═════════════════════════════════════════════════════════════════
//  Configuration
// ═════════════════════════════════════════════════════════════════

TEST(HDRPipelineTest, BitDepthClamping) {
    HDRPipeline hdr;
    hdr.setBitDepth(12);  // → 10
    EXPECT_EQ(hdr.bitDepth(), 10);

    hdr.setBitDepth(32);  // → 16
    EXPECT_EQ(hdr.bitDepth(), 16);

    hdr.setBitDepth(5);   // → 8
    EXPECT_EQ(hdr.bitDepth(), 8);
}

TEST(HDRPipelineTest, LuminanceClamping) {
    HDRPipeline hdr;
    hdr.setMaxLuminance(50.0f);   // below min 100
    EXPECT_GE(hdr.maxLuminance(), 100.0f);

    hdr.setMaxLuminance(50000.0f); // above max 10000
    EXPECT_LE(hdr.maxLuminance(), 10000.0f);

    hdr.setMaxLuminance(4000.0f);  // valid
    EXPECT_FLOAT_EQ(hdr.maxLuminance(), 4000.0f);
}

TEST(HDRPipelineTest, PaperWhiteClamping) {
    HDRPipeline hdr;
    hdr.setPaperWhite(10.0f);   // below min 80
    EXPECT_GE(hdr.paperWhite(), 80.0f);

    hdr.setPaperWhite(1000.0f); // above max 500
    EXPECT_LE(hdr.paperWhite(), 500.0f);
}

TEST(HDRPipelineTest, TransferFunctionSetting) {
    HDRPipeline hdr;
    hdr.setTransferFunction(HDRPipeline::TransferFunction::PQ);
    EXPECT_EQ(hdr.transferFunction(), HDRPipeline::TransferFunction::PQ);

    hdr.setTransferFunction(HDRPipeline::TransferFunction::HLG);
    EXPECT_EQ(hdr.transferFunction(), HDRPipeline::TransferFunction::HLG);
}

TEST(HDRPipelineTest, ColorGamutSetting) {
    HDRPipeline hdr;
    hdr.setColorGamut(HDRPipeline::ColorGamut::BT2020);
    EXPECT_EQ(hdr.colorGamut(), HDRPipeline::ColorGamut::BT2020);

    hdr.setColorGamut(HDRPipeline::ColorGamut::DCI_P3);
    EXPECT_EQ(hdr.colorGamut(), HDRPipeline::ColorGamut::DCI_P3);
}

// ═════════════════════════════════════════════════════════════════
//  Shader Defines
// ═════════════════════════════════════════════════════════════════

TEST(HDRPipelineTest, ShaderDefinesDisabled) {
    HDRPipeline hdr;
    QString defines = hdr.shaderDefines();
    EXPECT_TRUE(defines.isEmpty());
}

TEST(HDRPipelineTest, ShaderDefinesPQ) {
    HDRPipeline hdr;
    hdr.setEnabled(true);
    hdr.setTransferFunction(HDRPipeline::TransferFunction::PQ);
    hdr.setColorGamut(HDRPipeline::ColorGamut::BT2020);

    QString defines = hdr.shaderDefines();
    EXPECT_TRUE(defines.contains("HDR_ENABLED"));
    EXPECT_TRUE(defines.contains("HDR_TRANSFER_PQ"));
    EXPECT_TRUE(defines.contains("HDR_GAMUT_BT2020"));
    EXPECT_TRUE(defines.contains("HDR_MAX_LUMINANCE"));
    EXPECT_TRUE(defines.contains("HDR_PAPER_WHITE"));
}

TEST(HDRPipelineTest, ShaderDefinesHLG) {
    HDRPipeline hdr;
    hdr.setEnabled(true);
    hdr.setTransferFunction(HDRPipeline::TransferFunction::HLG);

    QString defines = hdr.shaderDefines();
    EXPECT_TRUE(defines.contains("HDR_TRANSFER_HLG"));
}

TEST(HDRPipelineTest, ShaderDefinesP3) {
    HDRPipeline hdr;
    hdr.setEnabled(true);
    hdr.setColorGamut(HDRPipeline::ColorGamut::DCI_P3);

    QString defines = hdr.shaderDefines();
    EXPECT_TRUE(defines.contains("HDR_GAMUT_P3"));
}

// ═════════════════════════════════════════════════════════════════
//  Serialization
// ═════════════════════════════════════════════════════════════════

TEST(HDRPipelineTest, ToJsonFromJson) {
    HDRPipeline hdr;
    hdr.setEnabled(true);
    hdr.setBitDepth(10);
    hdr.setTransferFunction(HDRPipeline::TransferFunction::PQ);
    hdr.setColorGamut(HDRPipeline::ColorGamut::BT2020);
    hdr.setMaxLuminance(4000.0f);
    hdr.setPaperWhite(200.0f);

    QJsonObject json = hdr.toJson();
    EXPECT_TRUE(json["enabled"].toBool());
    EXPECT_EQ(json["bitDepth"].toInt(), 10);

    HDRPipeline hdr2;
    hdr2.fromJson(json);
    EXPECT_TRUE(hdr2.isEnabled());
    EXPECT_EQ(hdr2.bitDepth(), 10);
    EXPECT_EQ(hdr2.transferFunction(), HDRPipeline::TransferFunction::PQ);
    EXPECT_EQ(hdr2.colorGamut(), HDRPipeline::ColorGamut::BT2020);
    EXPECT_FLOAT_EQ(hdr2.maxLuminance(), 4000.0f);
    EXPECT_FLOAT_EQ(hdr2.paperWhite(), 200.0f);
}

TEST(HDRPipelineTest, DefaultFromJson) {
    HDRPipeline hdr;
    hdr.fromJson(QJsonObject{}); // empty object → defaults
    EXPECT_FALSE(hdr.isEnabled());
    EXPECT_EQ(hdr.bitDepth(), 8);
    EXPECT_FLOAT_EQ(hdr.maxLuminance(), 1000.0f);
}
