// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/connect/bt_addr.h"

#include "infra/hex_text.h"
#include "infra/prelude.h"
#include "os/connect/hex_digit.h"

#include <optional>
#include <string_view>

namespace mister::os::connect {

Ex<BtAddr> BtAddr::parse(std::string_view text) noexcept {
    return parse(text, kSep);
}

Ex<BtAddr> BtAddr::parse(std::string_view text, char separator) noexcept {
    const std::optional<SixOctets> octets = parse_six_octets(text, separator);
    if (!octets)
        return std::unexpected(infra::refused(Errc::bad_format));
    BtAddr out;
    out.octets_ = *octets;
    return out;
}

BtAddr::Text BtAddr::format(char separator) const noexcept {
    Text out;
    format_six_octets(octets_, separator, infra::HexCase::Upper, out.text_);
    out.length_ = kTextChars;
    return out;
}

}
