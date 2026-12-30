// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "hal/block_view.h"
#include "hal/fabric_reachable.h"
#include "hal/proven_lw.h"
#include "hal/reg_access.h"
#include "hal/reg_word.h"
#include "hal/scanout_mode.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/delay.h"
#include "os/framebuffer.h"
#include "os/screen_types.h"
#include "os/types.h"

namespace mister::hal {
struct BoardProfile;
}

namespace mister::boards::agilex5 {

struct Layout {
    enum class Reg : std::uint32_t {
        Magic = 0x00,
        Version = 0x04,
        Ctrl = 0x08,
        BaseLo = 0x0C,
        BaseHi = 0x10,
        Width = 0x14,
        Height = 0x18,
        Stride = 0x1C,
        Status = 0x24,
    };
    static constexpr std::size_t kSize = 0x40;
    static constexpr hal::RegAccess kAccess = hal::RegAccess::ReadWrite;

    static constexpr hal::RegWord kMagic{0xDE25'FB5Au};
    static constexpr hal::RegWord kCtrlOff{0u};
    static constexpr hal::RegWord kCtrlEnable{1u << 0};
    static constexpr hal::RegWord kStatusIdle{1u << 2};
    static constexpr hal::RegWord kStatusAccepted{1u << 3};

    class ScanFrames {
    public:
        [[nodiscard]] static constexpr ScanFrames of(hal::RegWord status) noexcept {
            return ScanFrames{status.halves().high};
        }

        friend constexpr bool operator==(ScanFrames, ScanFrames) = default;

    private:
        constexpr explicit ScanFrames(hal::LinkWord w) noexcept : count_(w) {}

        hal::LinkWord count_;
    };

    static constexpr std::chrono::milliseconds kIdleBound{34};
    static constexpr std::chrono::milliseconds kIdlePoll{1};

    static constexpr hal::RegWord kNoWidth{0u};

    static constexpr std::chrono::milliseconds kBlankBound{34};

    [[nodiscard]] static constexpr bool version_supported(hal::RegWord version) noexcept {
        constexpr std::uint32_t kMinVersion = 3u;
        return version.decoded([](std::uint32_t bits) { return bits >= kMinVersion; });
    }

    class Width {
    public:
        static constexpr os::ScreenColumns kMax{1920};

        [[nodiscard]] static constexpr std::optional<Width> of(os::ScreenColumns c) noexcept {
            if (c == os::ScreenColumns{} || c > kMax)
                return std::nullopt;
            return Width{c};
        }

        [[nodiscard]] constexpr os::LineBytes min_line() const noexcept {
            return columns_.packed_xrgb_line();
        }

        [[nodiscard]] constexpr hal::RegWord word() const noexcept {
            return hal::RegWord::of(columns_);
        }

        friend constexpr bool operator==(Width, Width) = default;

    private:
        constexpr explicit Width(os::ScreenColumns c) noexcept : columns_(c) {}

        os::ScreenColumns columns_;
    };

    class Height {
    public:
        static constexpr os::ScreenLines kMax{1080};

        [[nodiscard]] static constexpr std::optional<Height> of(os::ScreenLines l) noexcept {
            if (l == os::ScreenLines{} || l > kMax)
                return std::nullopt;
            return Height{l};
        }

        [[nodiscard]] constexpr hal::RegWord word() const noexcept {
            return hal::RegWord::of(lines_);
        }

        friend constexpr bool operator==(Height, Height) = default;

    private:
        constexpr explicit Height(os::ScreenLines l) noexcept : lines_(l) {}

        os::ScreenLines lines_;
    };

    class Stride {
    public:
        static constexpr os::LineBytes kGrid{256};

        [[nodiscard]] static constexpr std::optional<Stride> of(
            os::LineBytes line,
            Width w
        ) noexcept {
            if (!line.on_grid(kGrid) || line < w.min_line())
                return std::nullopt;
            return Stride{line};
        }

        [[nodiscard]] constexpr hal::RegWord word() const noexcept {
            return hal::RegWord::of(line_);
        }

        friend constexpr bool operator==(Stride, Stride) = default;

    private:
        constexpr explicit Stride(os::LineBytes l) noexcept : line_(l) {}

        os::LineBytes line_;
    };

    class Base {
    public:
        static constexpr os::PhysAddr kLimit{std::uint64_t{1} << 40};
        static constexpr infra::ByteCount kGrid{256};

        [[nodiscard]] static constexpr std::optional<Base> of(os::PhysAddr at) noexcept {
            if (at.misaligned_to(kGrid) || at >= kLimit)
                return std::nullopt;
            return Base{at};
        }

        [[nodiscard]] constexpr hal::RegWord lo() const noexcept {
            return hal::RegWord{os::low32(at_)};
        }

        [[nodiscard]] constexpr hal::RegWord hi() const noexcept {
            constexpr unsigned kHiShift = 32;
            return hal::RegWord{
                static_cast<std::uint32_t>(at_.offset_from(os::PhysAddr{}) >> kHiShift)
            };
        }

    private:
        constexpr explicit Base(os::PhysAddr at) noexcept : at_(at) {}

        os::PhysAddr at_;
    };
};

enum class ShowTaken : std::uint8_t { Accepted, AtNextFrame };

enum class Settled : std::uint8_t { Waiting, Accepted };

enum class ShowStep : std::uint8_t { CtrlOff, BaseLo, BaseHi, Width, Height, Stride, CtrlOn };
inline constexpr std::array<ShowStep, 7> kShowOrder{
    ShowStep::CtrlOff,
    ShowStep::BaseLo,
    ShowStep::BaseHi,
    ShowStep::Width,
    ShowStep::Height,
    ShowStep::Stride,
    ShowStep::CtrlOn,
};

class FbScanout {
    TASTY_SEAT_RESIDENT(Main);

public:
    class Settings {
    public:
        [[nodiscard]] static std::optional<Settings> of(const hal::ScanoutMode& m) noexcept;

        [[nodiscard]] const Layout::Base& base() const noexcept { return base_; }

        [[nodiscard]] const Layout::Width& width() const noexcept { return width_; }

        [[nodiscard]] const Layout::Height& height() const noexcept { return height_; }

        [[nodiscard]] const Layout::Stride& stride() const noexcept { return stride_; }

        [[nodiscard]] bool same_geometry(const Settings& o) const noexcept {
            return width_ == o.width_ && height_ == o.height_ && stride_ == o.stride_;
        }

        [[nodiscard]] Settings at(Layout::Base b) const noexcept {
            return Settings{b, width_, height_, stride_};
        }

    private:
        Settings(Layout::Base b, Layout::Width w, Layout::Height h, Layout::Stride s) noexcept
            : base_(b),
              width_(w),
              height_(h),
              stride_(s) {}

        Layout::Base base_;
        Layout::Width width_;
        Layout::Height height_;
        Layout::Stride stride_;
    };

    explicit FbScanout(os::IDelay& delay) noexcept : delay_(delay) {}

    FbScanout(FbScanout&&) noexcept = default;
    FbScanout& operator=(FbScanout&&) = delete;
    FbScanout(const FbScanout&) = delete;
    FbScanout& operator=(const FbScanout&) = delete;
    ~FbScanout() = default;

    [[nodiscard]] Ex<void> enter(const hal::BoardProfile& row, const hal::FabricReachable& proof);

    [[nodiscard]] Ex<ShowTaken> show(const hal::ScanoutMode& m);

    [[nodiscard]] bool flips_to(const hal::ScanoutMode& m) const noexcept;

    [[nodiscard]] Ex<void> flip(os::PhysAddr base);

    [[nodiscard]] Ex<Settled> settle();

    [[nodiscard]] bool pending() const noexcept { return pending_.has_value(); }

    [[nodiscard]] Ex<void> idle();

    [[nodiscard]] Ex<void> blank();

    [[nodiscard]] Ex<void> wait_idle();

    void leave() noexcept;

    [[nodiscard]] bool entered() const noexcept { return view_.bound(); }

    [[nodiscard]] bool mapped() const noexcept { return lw_.has_value(); }

private:
    friend struct FbScanoutTestAccess;

    [[nodiscard]] Ex<void> check_identity_() noexcept;

    os::IDelay& delay_;

    std::optional<hal::BlockView<Layout>> attached_;
    std::optional<hal::ProvenLw> lw_;
    hal::BlockView<Layout> view_{};
    std::optional<Settings> shown_{};

    struct Pending {
        Settings settings;
        Layout::ScanFrames stored_at;
    };

    std::optional<Pending> pending_{};
};

}
