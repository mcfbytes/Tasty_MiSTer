// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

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
        DiskImage,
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
        if (holder_of_(window_) != holder_of_(w))
            return;
        window_ = Window::Shut;
        if (unended_ == Unended::WithHolder)
            unended_ = Unended::Left;
    }

    void hold(Word w) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (word_ != Word::None)
            return;
        word_ = w;
        unended_ = w == Word::Download && ends_on_link_(window_) ? Unended::WithHolder
                                                                 : Unended::No;
    }

    void settled(Word w) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (word_ != w)
            return;
        word_ = Word::None;
        unended_ = Unended::No;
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
        if (done && !*done)
            return done;
        word_ = Word::None;

        if (!done || unended_ == Unended::WithHolder)
            unended_ = Unended::No;
        return done;
    }

    [[nodiscard]] bool take_late_close() noexcept {
        TASTY_SEAT_BODY(LinkLine);
        if (core_holds())
            return false;
        return std::exchange(unended_, Unended::No) == Unended::Left && shut();
    }

    void drop(hal::ISpiTransport& link) noexcept {
        TASTY_SEAT_BODY(LinkLine);
        link.abandon_post();
        word_ = Word::None;
        unended_ = Unended::No;
    }

    [[nodiscard]] Window window() const noexcept { return window_; }

    [[nodiscard]] Word word() const noexcept { return word_; }

    [[nodiscard]] bool shut() const noexcept { return window_ == Window::Shut; }

    [[nodiscard]] bool taken() const noexcept { return !shut() && window_ != Window::Act; }

    [[nodiscard]] bool uploading() const noexcept { return window_ == Window::Upload; }

    [[nodiscard]] bool downloading() const noexcept {
        return taken() && !uploading() && window_ != Window::DiskImage;
    }

    [[nodiscard]] bool core_holds() const noexcept { return word_ != Word::None; }

    [[nodiscard]] bool busy() const noexcept {
        TASTY_SEAT_BODY(LinkLine);
        return core_holds()
            || window_ == Window::PlainDat
            || window_ == Window::OffLinkPlaying
            || window_ == Window::Copy
            || window_ == Window::Cheats
            || window_ == Window::DiskImage;
    }

    [[nodiscard]] bool off_link_alone() const noexcept {
        TASTY_SEAT_BODY(LinkLine);
        return window_ == Window::OffLinkPlaying && !core_holds();
    }

private:
    enum class Unended : std::uint8_t { No, WithHolder, Left };

    [[nodiscard]] static constexpr bool ends_on_link_(Window w) noexcept {
        switch (w) {
            case Window::Act:
            case Window::File:
            case Window::Plain:
            case Window::PlainDat:
            case Window::Copy:
            case Window::Cheats:
                return true;
            case Window::Shut:
            case Window::OffLink:
            case Window::OffLinkPlaying:
            case Window::Upload:
            case Window::DiskImage:
                return false;
        }
        return false;
    }

    [[nodiscard]] static constexpr Window holder_of_(Window w) noexcept {
        if (w == Window::PlainDat)
            return Window::Plain;
        if (w == Window::OffLinkPlaying)
            return Window::OffLink;
        return w;
    }

    Window window_ = Window::Shut;
    Word word_ = Word::None;
    Unended unended_ = Unended::No;
};

}
