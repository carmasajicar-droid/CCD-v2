#include "Library.h"
#include <gtest/gtest.h>
#include <limits>
#include <stdexcept>

namespace {
using namespace juce;

// Hand-written RIFF chunks keep the fixture independent of the decoder.
MemoryBlock stereoWave(bool corrupt = false)
{
    constexpr int frames = 24000;
    const int width = corrupt ? 8 : 4;
    MemoryOutputStream out;
    out.write("RIFF", 4);
    out.writeInt(0);
    out.write("WAVEfmt ", 8);
    out.writeInt(16);
    out.writeShort(corrupt ? 3 : 1);
    out.writeShort(2);
    out.writeInt(48000);
    out.writeInt(48000 * width);
    out.writeShort(static_cast<short>(width));
    out.writeShort(corrupt ? 32 : 16);
    out.write("LIST", 4);
    out.writeInt(20);
    out.write("INFOINAM", 8);
    out.writeInt(8);
    out.write("FR6 Rim", 8);
    out.write("smpl", 4);
    out.writeInt(60);
    for (int field : {0, 0, 20833, 47, 0, 0, 0, 1, 0,
                      0, 1, 512, 4095, 0, 0})
        out.writeInt(field);
    out.write("data", 4);
    out.writeInt(frames * width);
    for (int i = 0; i < frames; ++i)
    {
        if (corrupt)
        {
            out.writeFloat(0.0f);
            out.writeFloat(i == frames - 1 ? std::numeric_limits<float>::quiet_NaN() : 0.0f);
        }
        else
        {
            out.writeShort(i < 2400 ? 8192 : 0);
            out.writeShort(i < 4800 ? -16384 : (i == 4800 ? -32768 : 0));
        }
    }
    const auto riffBytes = static_cast<int>(out.getDataSize()) - 8;
    out.setPosition(4);
    out.writeInt(riffBytes);
    return out.getMemoryBlock();
}

std::unique_ptr<AudioFormatReader> openWave(const MemoryBlock& bytes)
{
    WavAudioFormat format;
    return std::unique_ptr<AudioFormatReader>(
        format.createReaderFor(new MemoryInputStream(bytes, true), true));
}

TEST(WaveMetadata, InfoNameAndSamplerLoop)
{
    auto reader = openWave(stereoWave());
    ASSERT_NE(reader, nullptr);
    auto result = ccd::analyse(*reader);
    EXPECT_EQ(result["info"].toString(), "FR6 Rim");
    EXPECT_EQ((int)result["root"], 47);
    EXPECT_EQ((int)result["Loop0Start"], 512);
    EXPECT_EQ((int)result["Loop0End"], 4095);
    EXPECT_EQ((int)result["Loop0Type"], 1);
}

TEST(WaveMetadata, RightChannelClipOffsetAndSilentTail)
{
    auto reader = openWave(stereoWave());
    ASSERT_NE(reader, nullptr);
    auto result = ccd::analyse(*reader);
    EXPECT_EQ((int)result["channels"], 2);
    EXPECT_EQ((int)result["frames"], 24000);
    EXPECT_DOUBLE_EQ((double)result["seconds"], 0.5);
    EXPECT_TRUE((bool)result["clipped"]);
    EXPECT_DOUBLE_EQ((double)result["peakDb"], 0.0);
    EXPECT_NEAR((double)result["dc"], -2401.0 / 24000.0, 1e-8);
    EXPECT_NEAR((double)result["rmsDb"], 10.0 * std::log10(1351.0 / 48000.0), 1e-6);
    EXPECT_TRUE((bool)result["longTail"]);
    EXPECT_EQ((int)result["endFrame"], 4801 + 240);
}

TEST(WaveMetadata, RejectsNonFiniteLastFrame)
{
    auto reader = openWave(stereoWave(true));
    ASSERT_NE(reader, nullptr);
    EXPECT_THROW(ccd::analyse(*reader), std::runtime_error);
}

TEST(WaveMetadata, RejectsTruncatedHeader)
{
    auto bytes = stereoWave();
    bytes.setSize(14);
    EXPECT_EQ(openWave(bytes), nullptr);
}
}
