// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/bit_field.h"
#include "ui/options_view.h"
#include "ui/osd_renderer.h"

namespace mister::ui {

class IOptionsSurface;
class OptionItem;
class OptionsModel;
struct PageCall;
struct PageView;

class ClassicOptionsView final : public IOptionsView {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr RowCount kOsdRows = kFullOsdRows;

    ClassicOptionsView() = default;

    PageId id() const override;
    BuildEnv walk_env(const BuildEnv& env) const override;
    void on_model_rebuilt(IOptionsSurface& desk, PageCall& at) override;

    bool walk(PageWalk& out, const IOptionsSurface& desk, const PageView& at) const override;
    Transition handle(const UiEvent& ev, IOptionsSurface& desk, PageCall& at) override;
    MenuMask mask(const IOptionsSurface& desk, const PageView& at) const override;
    void set_selection(RowIndex i, IOptionsSurface& desk, PageCall& at) override;
    RowIndex selection() const override;
    bool empty(const IOptionsSurface& desk, const PageView& at) const override;

private:
    friend struct ClassicOptionsViewTestAccess;

    [[nodiscard]] static proto::FieldValue status_field(
        proto::BitField b,
        const IOptionsSurface& desk,
        const PageView& at
    );
    [[nodiscard]] static std::string compose(
        const OptionItem& it,
        const IOptionsSurface& desk,
        const PageView& at
    );

    [[nodiscard]] RowCount osd_height() const noexcept { return kOsdRows; }

    [[nodiscard]] std::optional<Glyph> leftchar_of(proto::OsdRow row, bool has_ring) const noexcept;

    struct Drawn {
        app::hd::PageDescription::Row hd;
        infra::OptRef<const OptionItem> item;
    };

    struct DrawnList {
        std::vector<Drawn> rows;
        RowIndex selected{};
    };

    struct Line {
        std::string text;
        bool emitted = false;
    };

    [[nodiscard]] DrawnList compose_drawn(const IOptionsSurface& desk, const PageView& at) const;

    void compose_lines(RowSpan<Line> lines, const IOptionsSurface& desk, const PageView& at) const;

    infra::OptRef<const OptionItem> row_at(const OptionsModel& model, RowCount row) const;

    template <class Visit>
    static void for_each_drawn(const OptionsModel& model, Visit&& visit);

    void track_viewport(const OptionsModel& model) noexcept;

    RowIndex sel_{};

    RowIndex first_row_{};
};

}
