// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"

namespace mister::svc::disc {

struct CuePolicy {
    TASTY_SEAT_EXEMPT(const_shared);

    enum class Program : std::uint8_t {

        SentinelExclusive,

        SentinelPregapRelative,

        IndexTriple,

        IndexPair,

        FileChain,
    };
    enum class TypeDetect : std::uint8_t {
        Track0Only,
        PerTrack,

        PerTrackRunningSize,
    };
    enum class OffsetOp : std::uint8_t {
        Accumulate,

        Assign,
    };
    enum class SubNaming : std::uint8_t {
        LastTrackFilename,
        ImageFilename,
        None,

        ImageSubOrCdg,

        ImageOrFirstFile,
    };

    enum class IsoSizing : std::uint8_t {

        ProbeVolumeDescriptor,

        Declared2048,

        BySize,
    };

    enum class FrameShaping : std::uint8_t { None, DescrambleByHeader, SealDataSector };

    enum class SubcodeShaping : std::uint8_t {
        None,
        Interleave,
        Symbols,
    };

    TypeDetect type_detect = TypeDetect::Track0Only;
    OffsetOp offset_op = OffsetOp::Accumulate;
    SubNaming sub_naming = SubNaming::LastTrackFilename;
    bool wav_header_skip = false;

    bool sniff_sega_disc_system = false;

    Program program = Program::SentinelExclusive;

    IsoSizing iso_sizing = IsoSizing::ProbeVolumeDescriptor;

    FrameShaping frame_shaping = FrameShaping::None;

    SubcodeShaping subcode_shaping = SubcodeShaping::None;

    bool wave_data_chunk = false;

    bool chain_audio_files = false;
};

}
