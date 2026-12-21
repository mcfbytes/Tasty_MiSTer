// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/play_refusal.h"

#include <array>
#include <cstddef>

#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"

namespace mister::app {
namespace {

using Why = PlayRefusal::Why;

struct WhyName {
    Why why;
    const char* name;
};

constexpr std::array<WhyName, infra::ordinal(Why::kCount)> kNames{{
    {Why::None, "none"},        {Why::Busy, "busy"},         {Why::NotWired, "not_wired"},
    {Why::NoCodec, "no_codec"}, {Why::MovieIo, "movie_io"},  {Why::Movie, "movie"},
    {Why::RomIo, "rom_io"},     {Why::RomSize, "rom_size"},  {Why::Checksum, "checksum"},
    {Why::Setting, "setting"},  {Why::Phase, "phase"},       {Why::Lead, "lead"},
    {Why::Command, "command"},  {Why::TooLong, "too_long"},  {Why::Slot, "slot"},
    {Why::PowerOn, "power_on"}, {Why::Firmware, "firmware"}, {Why::RomKind, "rom_kind"},
    {Why::RomChd, "rom_chd"},
}};
static_assert(
    infra::rows_are_ordinal(kNames, &WhyName::why),
    "kNames: one row per Refusal, each naming its own"
);

}

const char* PlayRefusal::name(Why r) noexcept {
    const std::size_t i = infra::ordinal(r);
    return i < kNames.size() ? kNames[i].name : "?";
}

}
