// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "hal/spi_transport.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::proto::link {

class LinkLine {
    TASTY_SEAT_RESIDENT(RT);

public:
    enum class Window : std::uint8_t {
        Shut,
        Act,
        File,
        Plain,
        PlainDat,
        OffLink,
        OffLinkPlaying,
        Copy,
        Cheats,
        Upload,
    };

    enum class Word : std::uint8_t { None, MemorySize, Download };

    LinkLine() noexcept = default;
    LinkLine(const LinkLine&) = delete;
    LinkLine& operator=(const LinkLine&) = delete;

    [[nodiscard]] bool claim(Window w) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (window_ != Window::Shut)
            return false;
        window_ = w;
        return true;
    }

    void grip() noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (window_ == Window::Plain) {
            window_ = Window::PlainDat;
        } else if (window_ == Window::OffLink) {
            window_ = Window::OffLinkPlaying;
        }
    }

    void loosen() noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (window_ == Window::PlainDat)
            window_ = Window::Plain;
    }

    void release(Window w) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (holder_of_(window_) == holder_of_(w))
            window_ = Window::Shut;
    }

    void hold(Word w) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (word_ == Word::None)
            word_ = w;
    }

    void settled(Word w) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (word_ == w)
            word_ = Word::None;
    }

    void note(const hal::ISpiTransport& link, Word w) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (link.posted()) {
            hold(w);
        } else {
            settled(w);
        }
    }

    [[nodiscard]] Ex<bool> look(hal::ISpiTransport& link) {
        TASTY_SEAT_BODY(LinkLine);
        Ex<bool> done = link.posted_done();
        if (!done || *done)
            word_ = Word::None;
        return done;
    }

    void drop(hal::ISpiTransport& link) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        link.abandon_post();
        word_ = Word::None;
    }

    [[nodiscard]] Window window() const noexcept { return window_; }

    [[nodiscard]] Word word() const noexcept { return word_; }

    [[nodiscard]] bool shut() const noexcept { return window_ == Window::Shut; }

    [[nodiscard]] bool taken() const noexcept { return !shut() && window_ != Window::Act; }

    [[nodiscard]] bool uploading() const noexcept { return window_ == Window::Upload; }

    [[nodiscard]] bool downloading() const noexcept { return taken() && !uploading(); }

    [[nodiscard]] bool core_holds() const noexcept { return word_ != Word::None; }

    [[nodiscard]] bool busy() const noexcept {
        TASTY_SEAT_BODY(LinkLine);
        return core_holds()
            || window_ == Window::PlainDat
            || window_ == Window::OffLinkPlaying
            || window_ == Window::Copy
            || window_ == Window::Cheats;
    }

    [[nodiscard]] bool off_link_alone() const noexcept {
        TASTY_SEAT_BODY(LinkLine);
        return window_ == Window::OffLinkPlaying && !core_holds();
    }

private:
    [[nodiscard]] static constexpr Window holder_of_(Window w) noexcept {
        if (w == Window::PlainDat)
            return Window::Plain;
        if (w == Window::OffLinkPlaying)
            return Window::OffLink;
        return w;
    }

    Window window_ = Window::Shut;
    Word word_ = Word::None;
};

}
