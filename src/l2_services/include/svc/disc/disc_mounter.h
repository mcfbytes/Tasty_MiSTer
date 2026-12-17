// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"

namespace mister::svc::disc {

struct CuePolicy;
class IDiscRules;

enum class DiscOp : std::uint8_t { Mount, Unmount, Release };

enum class DiscMountState : std::uint8_t { Idle, Pending, Mounted, Failed };

enum class DiscArm : std::uint8_t { Pending, Mounted, Failed, Declined };

class DiscMountAnswer {
public:
    constexpr DiscMountAnswer() noexcept = default;

    [[nodiscard]] static constexpr DiscMountAnswer mounted() noexcept {
        return DiscMountAnswer{true, std::nullopt};
    }

    [[nodiscard]] static constexpr DiscMountAnswer refused(Error why) noexcept {
        return DiscMountAnswer{false, why};
    }

    [[nodiscard]] constexpr bool is_mounted() const noexcept { return mounted_; }

    [[nodiscard]] constexpr std::optional<Error> fault() const noexcept { return fault_; }

private:
    constexpr DiscMountAnswer(bool holds, std::optional<Error> why) noexcept
        : mounted_(holds),
          fault_(why) {}

    bool mounted_ = false;
    std::optional<Error> fault_{};
};

static_assert(std::is_trivially_copyable_v<DiscMountAnswer>);

class IDiscMounter {
public:
    virtual ~IDiscMounter() = default;
    IDiscMounter(const IDiscMounter&) = delete;
    IDiscMounter& operator=(const IDiscMounter&) = delete;
    IDiscMounter(IDiscMounter&&) = delete;
    IDiscMounter& operator=(IDiscMounter&&) = delete;

    [[nodiscard]] DiscMountAnswer apply(
        DiscOp op,
        infra::OptRef<const CuePolicy> policy,
        std::string_view path,
        infra::OptRef<const IDiscRules> rules = {}
    ) noexcept {
        switch (op) {
            case DiscOp::Mount:
                return do_mount(policy, path, rules);
            case DiscOp::Unmount:
                return do_unmount(policy);
            case DiscOp::Release:
                do_release();
                return DiscMountAnswer{};
        }
        return DiscMountAnswer{};
    }

protected:
    IDiscMounter() = default;

private:
    [[nodiscard]] virtual DiscMountAnswer do_mount(
        infra::OptRef<const CuePolicy> policy,
        std::string_view path,
        infra::OptRef<const IDiscRules> rules
    ) noexcept = 0;
    [[nodiscard]] virtual DiscMountAnswer do_unmount(
        infra::OptRef<const CuePolicy> policy
    ) noexcept = 0;

    virtual void do_release() noexcept = 0;
};

}
