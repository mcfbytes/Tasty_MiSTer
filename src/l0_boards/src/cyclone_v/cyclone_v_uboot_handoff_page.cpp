// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/cyclone_v/cyclone_v_uboot_handoff_page.h"

#include "hal/types.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"

namespace mister::boards::cyclone_v {
namespace {

constexpr hal::WordOffset kRebootWord{kHandoffRebootOffset / hal::WordOffset::kWordBytes};
static_assert(kHandoffRebootOffset % hal::WordOffset::kWordBytes == 0u);

}

Ex<UbootHandoffPage> UbootHandoffPage::open() {
    auto page = hal::FpgaMemory::map(kHandoffPage);
    if (!page)
        return std::unexpected(page.error());
    return UbootHandoffPage{std::move(*page)};
}

Ex<UbootHandoffPage::CellBytes> UbootHandoffPage::read_cell_(const HandoffCell& cell) const {
    CellBytes raw{};
    if (const auto r = page_.read_at(cell.at, std::as_writable_bytes(std::span(raw))); !r)
        return std::unexpected(r.error());
    return raw;
}

Ex<void> UbootHandoffPage::write_cell_(const HandoffCell& cell, std::span<const std::byte> value) {
    if (const auto r = page_.write_at(cell.at, cell.cookie_bytes()); !r)
        return std::unexpected(r.error());
    if (const auto r = page_.write_at(cell.at + cell.cookie.size(), value); !r)
        return std::unexpected(r.error());
    return {};
}

Ex<hal::HandoffPage> UbootHandoffPage::handoff() {
    TASTY_SEAT_BODY(UbootHandoffPage);
    const auto env = read_cell_(kEnvCell);
    if (!env)
        return std::unexpected(env.error());
    const auto sdram = read_cell_(kSdramCell);
    if (!sdram)
        return std::unexpected(sdram.error());
    const auto altcfg = read_cell_(kAltCfgCell);
    if (!altcfg)
        return std::unexpected(altcfg.error());

    hal::HandoffPage out{};
    out.env = kEnvCell.present(*env);
    if (kSdramCell.present(*sdram)) {
        out.sdram = hal::SdramCfg{infra::load_be<std::uint16_t>(
            kSdramCell.value_of(*sdram).first<sizeof(std::uint16_t)>()
        )};
    }
    if (kAltCfgCell.present(*altcfg))
        out.altcfg = kAltCfgCell.value_of(*altcfg)[0];
    out.reboot = hal::RebootFlag{page_.load_acquire(kRebootWord)};
    return out;
}

Ex<void> UbootHandoffPage::write_env(std::string_view core_name, std::span<const std::byte> cfg) {
    TASTY_SEAT_BODY(UbootHandoffPage);

    static constexpr char kCoreEq[] = {'c', 'o', 'r', 'e', '=', '"'};
    const std::size_t header = kEnvCell.cookie.size()
        + sizeof kCoreEq
        + core_name.size()
        + kEnvTrailer.size();

    if (header > kHandoffEnvLimit || cfg.size() > kHandoffEnvLimit - header) {
        const std::size_t needed = header + cfg.size();
        return std::unexpected(
            Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(needed)}
        );
    }

    page_.fill(
        infra::ByteOffset{kHandoffEnvOffset},
        infra::ByteCount{kHandoffEnvLimit},
        std::byte{0}
    );

    const std::array<std::span<const std::byte>, 5> pieces{
        kEnvCell.cookie_bytes(),
        std::as_bytes(std::span(kCoreEq)),
        infra::text_bytes(core_name),
        std::as_bytes(std::span(kEnvTrailer)),
        cfg
    };
    std::size_t at = kEnvCell.at;
    for (const std::span<const std::byte> piece : pieces) {
        const auto wrote = page_.write_at(at, piece);
        if (!wrote)
            return std::unexpected(wrote.error());
        at += *wrote;
    }
    return {};
}

Ex<void> UbootHandoffPage::write_sdram_cfg(hal::SdramCfg cfg) {
    TASTY_SEAT_BODY(UbootHandoffPage);
    return write_cell_(kSdramCell, cfg.be_bytes());
}

Ex<void> UbootHandoffPage::write_altcfg(std::uint8_t alt) {
    TASTY_SEAT_BODY(UbootHandoffPage);
    return write_cell_(kAltCfgCell, std::as_bytes(std::span(&alt, 1)));
}

Ex<void> UbootHandoffPage::write_reboot_flag(bool warm) {
    TASTY_SEAT_BODY(UbootHandoffPage);
    page_.store_release(kRebootWord, warm ? kHandoffRebootWarm : 0u);
    return {};
}

}
