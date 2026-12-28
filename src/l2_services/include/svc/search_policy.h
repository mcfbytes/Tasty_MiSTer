// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

namespace mister::svc {

enum class SearchDir : std::uint8_t {
    CurrentRoot,
    SdRoot,
    Usb0,
    Usb1,
    Usb2,
    Usb3,
    Usb4,
    Usb5,
    Network,
    Cifs,
    ConfigDir,
};

struct SearchPolicy {
    std::span<const SearchDir> order;
    bool case_insensitive = true;
};

namespace search {

inline constexpr SearchDir kPrefixed[] = {
    SearchDir::Usb0,
    SearchDir::Usb1,
    SearchDir::Usb2,
    SearchDir::Usb3,
    SearchDir::Usb4,
    SearchDir::Usb5,
    SearchDir::Network,
    SearchDir::Cifs,
    SearchDir::CurrentRoot,
};
inline constexpr SearchDir kRootOnly[] = {SearchDir::CurrentRoot};
inline constexpr SearchDir kSdRootOnly[] = {SearchDir::SdRoot};
}

}
