// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "proto/reset_edge.h"
#include "proto/status_bit.h"
#include "proto/types.h"

namespace mister::cores {

struct ResetRow {
    bool toggle_reacts = false;
    bool button_reacts = false;
    bool toggle_ejects = false;
    bool action_reacts = false;

    bool ladders = false;

    bool reinits = false;
    bool restore_boots = false;

    bool reapplies_live_config = false;

    bool toggle_restarts_serial = false;

    bool combo_spares_button = false;

    std::optional<proto::StatusBit> remapped{};

    std::chrono::milliseconds reload_hold{};

    [[nodiscard]] constexpr bool reacts(const proto::ResetEdge& e) const noexcept {
        switch (e.source) {
            case proto::ResetSource::OsdToggle:
                return (toggle_reacts && e.toggles_reset_bit()) || remapped == e.bit;
            case proto::ResetSource::UserButton:
                return button_reacts;
            case proto::ResetSource::KbdCombo:
                return button_reacts && !e.cold;
            case proto::ResetSource::OptionAction:
            case proto::ResetSource::OptionSettle:
                return action_reacts;
        }
        return false;
    }

    [[nodiscard]] constexpr bool restarts_serial(const proto::ResetEdge& e) const noexcept {
        switch (e.source) {
            case proto::ResetSource::OsdToggle:
                return toggle_restarts_serial && e.toggles_reset_bit();
            case proto::ResetSource::UserButton:
                return true;
            case proto::ResetSource::KbdCombo:
                return !e.cold && !combo_spares_button;
            case proto::ResetSource::OptionAction:
            case proto::ResetSource::OptionSettle:
                return false;
        }
        return false;
    }

    [[nodiscard]] constexpr std::optional<proto::StatusBit> pulse(
        const proto::ResetEdge& e
    ) const noexcept {
        if (e.source != proto::ResetSource::OsdToggle)
            return std::nullopt;
        return remapped == e.bit ? proto::StatusBit{0} : e.bit;
    }

    [[nodiscard]] constexpr bool ejects(const proto::ResetEdge& e) const noexcept {
        return toggle_ejects && e.toggles_reset_bit();
    }
};

}
