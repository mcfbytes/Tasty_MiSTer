// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/evdev.h"

#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>

#include "infra/prelude.h"

namespace mister::os {
namespace {

template <std::size_t N>
using CodeBytes = std::array<std::uint8_t, (N + CHAR_BIT - 1) / CHAR_BIT>;

template <std::size_t N, auto Request>
std::bitset<N> code_bits(const UniqueFd& fd) noexcept {
    CodeBytes<N> bytes{};
    std::bitset<N> out{};
    if (::ioctl(fd.get(), Request, bytes.data()) < 0)
        return out;
    for (std::size_t code = 0; code < N; ++code)
        if ((bytes[code / CHAR_BIT] & (1u << (code % CHAR_BIT))) != 0u)
            out.set(code);
    return out;
}

template <unsigned EvType, std::size_t N>
std::bitset<N> advertised(const UniqueFd& fd) noexcept {
    return code_bits<N, EVIOCGBIT(EvType, sizeof(CodeBytes<N>))>(fd);
}

}

int FfEffectId::erase_on(int fd) const noexcept {
    return ::ioctl(fd, EVIOCRMFF, v);
}

namespace {

template <class Call>
[[nodiscard]] Ex<infra::ByteCount> moved(infra::ErrorSite at, Call call) noexcept {
    const ssize_t n = call();
    if (n < 0)
        return std::unexpected(infra::errno_error(Errc::os, at, errno));
    return infra::ByteCount{static_cast<std::size_t>(n)};
}

}

Ex<infra::ByteCount> Evdev::read(std::span<input_event> out) const noexcept {
    return moved(ERR_SITE(), [&] { return ::read(fd_.get(), out.data(), out.size_bytes()); });
}

Ex<infra::ByteCount> Evdev::write_bytes(std::span<const std::byte> in) const noexcept {
    return moved(ERR_SITE(), [&] { return ::write(fd_.get(), in.data(), in.size_bytes()); });
}

Ex<infra::ByteCount> Evdev::read_bytes(std::span<std::byte> out) const noexcept {
    return moved(ERR_SITE(), [&] { return ::read(fd_.get(), out.data(), out.size_bytes()); });
}

std::optional<input_absinfo> Evdev::abs_info(unsigned code) const noexcept {
    input_absinfo info{};
    if (::ioctl(fd_.get(), EVIOCGABS(code), &info) < 0)
        return std::nullopt;
    return info;
}

std::optional<input_id> Evdev::id() const noexcept {
    input_id info{};
    if (::ioctl(fd_.get(), EVIOCGID, &info) < 0)
        return std::nullopt;
    return info;
}

std::optional<std::string_view> Evdev::name(std::span<char> out) const noexcept {
    const int n = ::ioctl(fd_.get(), EVIOCGNAME(out.size()), out.data());
    if (n < 0)
        return std::nullopt;
    const std::size_t len = std::min<std::size_t>(
        static_cast<std::size_t>(n),
        out.empty() ? 0 : out.size() - 1
    );
    return infra::text_until_nul(out.first(len));
}

std::optional<std::string_view> Evdev::uniq(std::span<char> out) const noexcept {
    const int n = ::ioctl(fd_.get(), EVIOCGUNIQ(out.size()), out.data());
    if (n < 0)
        return std::nullopt;
    const std::size_t len = std::min<std::size_t>(
        static_cast<std::size_t>(n),
        out.empty() ? 0 : out.size() - 1
    );
    return infra::text_until_nul(out.first(len));
}

std::optional<int> Evdev::effect_count() const noexcept {
    int effects = 0;
    if (::ioctl(fd_.get(), EVIOCGEFFECTS, &effects) < 0)
        return std::nullopt;
    return effects;
}

bool Evdev::has_ff(unsigned code) const noexcept {
    unsigned char ff[(FF_MAX + 7) / 8] = {};
    if (::ioctl(fd_.get(), EVIOCGBIT(EV_FF, sizeof ff), ff) < 0)
        return false;
    return (ff[code / 8u] & (1u << (code % 8u))) != 0u;
}

bool Evdev::has_led(unsigned code) const noexcept {
    return code < LED_CNT && advertised<EV_LED, LED_CNT>(fd_).test(code);
}

bool Evdev::has_prop(unsigned prop) const noexcept {
    constexpr auto kRequest = EVIOCGPROP(sizeof(CodeBytes<INPUT_PROP_CNT>));
    return prop < INPUT_PROP_CNT && code_bits<INPUT_PROP_CNT, kRequest>(fd_).test(prop);
}

std::bitset<KEY_CNT> Evdev::key_codes() const noexcept {
    return advertised<EV_KEY, KEY_CNT>(fd_);
}

std::bitset<ABS_CNT> Evdev::abs_codes() const noexcept {
    return advertised<EV_ABS, ABS_CNT>(fd_);
}

std::bitset<KEY_CNT> Evdev::held_codes() const noexcept {
    return code_bits<KEY_CNT, EVIOCGKEY(sizeof(CodeBytes<KEY_CNT>))>(fd_);
}

Ex<void> Evdev::grab(bool on) const noexcept {
    if (::ioctl(fd_.get(), EVIOCGRAB, on ? 1 : 0) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

Ex<void> Evdev::erase_effect(FfEffectId id) const noexcept {
    if (id.erase_on(fd_.get()) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

Ex<FfEffectId> Evdev::upload_effect(const ff_effect& e) const noexcept {
    ff_effect uploaded = e;
    if (::ioctl(fd_.get(), EVIOCSFF, &uploaded) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return FfEffectId::from_kernel(uploaded.id);
}

Ex<void> Evdev::play(FfEffectId id) const noexcept {
    const input_event play = id.play_event();
    if (::write(fd_.get(), &play, sizeof play) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

Ex<void> Evdev::stop(FfEffectId id) const noexcept {
    const input_event halt = id.stop_event();
    if (::write(fd_.get(), &halt, sizeof halt) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

Ex<void> Evdev::set_autocentre(FfLevel level) const noexcept {
    const input_event centre = level.autocentre_event();
    if (::write(fd_.get(), &centre, sizeof centre) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

Ex<void> Evdev::set_led(unsigned code, bool on) const noexcept {
    input_event led{};
    led.type = EV_LED;
    led.code = static_cast<std::uint16_t>(code);
    led.value = on ? 1 : 0;
    if (::write(fd_.get(), &led, sizeof led) < 0) {
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    }
    return {};
}

}
