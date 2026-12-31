// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/bootcore_offer.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/bootcore_match.h"
#include "svc/card_writer.h"

namespace mister::svc {
class Vfs;
class ConfigSnapshot;
}

namespace mister::app {

class BootcoreOwner {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Wiring {
        const svc::Vfs& vfs;
        infra::OptRef<BootcoreCell> offer{};
    };

    explicit BootcoreOwner(Wiring w) noexcept : card_(w.vfs), w_(std::move(w)) {}

    void on_front_end_loaded(const svc::ConfigSnapshot& in_force, std::string_view path);

    void on_hosted_front_end_loaded(const svc::ConfigSnapshot& in_force, std::string_view path);

    void keep_loaded_core(std::string_view path);

    void on_core_loaded(const svc::ConfigSnapshot& in_force, std::string_view path);

    void decline_offer() noexcept {
        TASTY_SEAT_BODY(BootcoreOwner);
        started_ = true;
    }

    [[nodiscard]] bool started() const noexcept { return started_; }

private:
    struct Found {
        svc::BootcoreCandidate match{};
        std::string path{};
    };

    [[nodiscard]] std::optional<Found> find_core_(
        const svc::BootcoreTarget& sought,
        std::string_view dir
    ) const;

    [[nodiscard]] std::optional<std::string> read_lastcore_() const;

    void offer_(const svc::BootcoreTarget& target, svc::BootcoreDelay delay);

    svc::CardWriter card_;
    Wiring w_;
    bool started_ = false;
};

}
