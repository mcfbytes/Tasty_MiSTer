// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <type_traits>

#include "infra/fixed_str.h"
#include "svc/resolution.h"

namespace mister::svc {

inline constexpr std::size_t kIniCoreNameMax = 64;
using IniCoreName = infra::FixedStr<kIniCoreNameMax, infra::StrFit::Clip>;

class IniScope {
public:
    enum class Kind : std::uint8_t { Global, Core, VideoMode, kCount };

    struct RefreshTenths {
        static constexpr std::uint16_t kPerHertz = 10;
        std::uint16_t v = 0;

        [[nodiscard]] constexpr std::uint16_t whole_hertz() const noexcept {
            return static_cast<std::uint16_t>(v / kPerHertz);
        }

        [[nodiscard]] constexpr std::uint16_t tenth() const noexcept {
            return static_cast<std::uint16_t>(v % kPerHertz);
        }

        friend constexpr bool operator==(RefreshTenths, RefreshTenths) = default;
    };

    class VideoMode {
    public:
        constexpr VideoMode() noexcept = default;

        [[nodiscard]] static constexpr VideoMode any_refresh(Resolution r) noexcept {
            VideoMode m;
            m.resolution_ = r;
            return m;
        }

        [[nodiscard]] static constexpr VideoMode at(Resolution r, RefreshTenths refresh) noexcept {
            VideoMode m;
            m.resolution_ = r;
            m.refresh_ = refresh;
            m.named_ = true;
            return m;
        }

        [[nodiscard]] constexpr Resolution resolution() const noexcept { return resolution_; }

        [[nodiscard]] constexpr std::optional<RefreshTenths> refresh() const noexcept {
            if (!named_)
                return std::nullopt;
            return refresh_;
        }

        friend constexpr bool operator==(const VideoMode&, const VideoMode&) = default;

    private:
        Resolution resolution_{};
        RefreshTenths refresh_{};
        bool named_ = false;
        std::uint8_t pad_ = 0;
    };

    constexpr IniScope() noexcept = default;

    [[nodiscard]] static constexpr IniScope global() noexcept { return IniScope{}; }

    [[nodiscard]] static constexpr IniScope core(const IniCoreName& name) noexcept {
        IniScope s;
        s.kind_ = Kind::Core;
        s.core_ = name;
        return s;
    }

    [[nodiscard]] static constexpr IniScope video_mode(const VideoMode& mode) noexcept {
        IniScope s;
        s.kind_ = Kind::VideoMode;
        s.video_ = mode;
        return s;
    }

    [[nodiscard]] constexpr Kind kind() const noexcept { return kind_; }

    [[nodiscard]] constexpr bool is_global() const noexcept { return kind_ == Kind::Global; }

    [[nodiscard]] constexpr std::optional<IniCoreName> core_name() const noexcept {
        if (kind_ != Kind::Core)
            return std::nullopt;
        return core_;
    }

    [[nodiscard]] constexpr std::optional<VideoMode> video_mode() const noexcept {
        if (kind_ != Kind::VideoMode)
            return std::nullopt;
        return video_;
    }

    friend constexpr bool operator==(const IniScope&, const IniScope&) = default;

private:
    [[nodiscard]] static constexpr IniScope of_kind_(Kind k) noexcept {
        IniScope s;
        s.kind_ = k;
        return s;
    }

    Kind kind_ = Kind::Global;
    std::uint8_t pad_ = 0;
    IniCoreName core_{};
    std::uint8_t pad_video_[2]{};
    VideoMode video_{};
};

static_assert(std::is_trivially_copyable_v<IniScope>);
static_assert(std::has_unique_object_representations_v<IniScope>);
static_assert(sizeof(IniScope) == 84 && alignof(IniScope) == 4);

}
