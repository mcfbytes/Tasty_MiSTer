// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/video_filter_desk.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/browser_session.h"
#include "ui/osd_tree.h"
#include "ui/types.h"

namespace mister::ui {

class FilterRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Desk = app::VideoFilterDesk;
    using RowKind = app::hd::PageDescription::RowKind;

    enum class Id : std::uint8_t {
        Preset,
        HorzMode,
        HorzFile,
        VertMode,
        VertFile,
        ScanMode,
        ScanFile,
        IntlMode,
        IntlFile,
        Gamma,
        GammaFile,
        Mask,
        MaskFile,
        Reset,
    };

    FilterRow(const FilterRow&) = delete;
    FilterRow& operator=(const FilterRow&) = delete;

    [[nodiscard]] static const FilterRow& of(Id id) noexcept;

    [[nodiscard]] constexpr Id id() const noexcept { return id_; }

    [[nodiscard]] constexpr std::string_view label() const noexcept { return label_; }

    [[nodiscard]] static constexpr infra::OptRef<const Desk> reading(
        infra::OptRef<Desk> live
    ) noexcept {
        return live ? infra::OptRef<const Desk>{*live} : infra::OptRef<const Desk>{};
    }

    [[nodiscard]] bool greyed(infra::OptRef<const Desk> desk) const;
    [[nodiscard]] std::string_view value(infra::OptRef<const Desk> desk) const;
    [[nodiscard]] std::optional<std::string_view> file(infra::OptRef<const Desk> desk) const;
    [[nodiscard]] app::hd::PageDescription::Row describe(infra::OptRef<const Desk> desk) const;

    [[nodiscard]] bool stock_select(const Desk& desk) const;
    [[nodiscard]] bool stock_step(const Desk& desk, OsdTree tree) const;

    [[nodiscard]] std::optional<BrowserSession::Request> select(Desk& desk) const;
    void step(Desk& desk, CycleDir dir) const;
    [[nodiscard]] bool store(Desk& desk, std::string_view path) const;

protected:
    constexpr FilterRow(Id id, std::string_view label, RowKind kind) noexcept
        : id_(id),
          label_(label),
          kind_(kind) {}

    ~FilterRow() = default;

private:
    virtual bool on_greyed(const Desk& desk) const = 0;
    virtual std::string_view on_value(infra::OptRef<const Desk> desk) const;
    virtual std::optional<std::string_view> on_file(infra::OptRef<const Desk> desk) const;
    virtual bool on_stock_select(const Desk& desk) const = 0;
    virtual bool on_stock_step(const Desk& desk, OsdTree tree) const = 0;
    virtual std::optional<BrowserSession::Request> on_select(Desk& desk) const = 0;
    virtual void on_step(Desk& desk, Desk::FileStep to) const = 0;
    virtual bool on_store(Desk& desk, std::string_view path) const;

    Id id_;
    std::string_view label_;
    RowKind kind_;
};

}
