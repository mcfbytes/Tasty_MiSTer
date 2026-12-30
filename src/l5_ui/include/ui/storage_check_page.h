// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "app/card_check.h"
#include "app/script_output.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/inplace_vector.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "ui/ask_id.h"
#include "ui/page.h"

namespace mister::ui {

class StorageCheckPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Row : std::uint8_t { CheckNow, Stop, Repair, CancelRepair, Back, kCount };

    using Line = FixedStr<29, StrFit::Clip>;
    static constexpr std::size_t kMaxLines = 9;
    using Lines = infra::InplaceVector<Line, kMaxLines>;

    explicit StorageCheckPage(app::CardChecker checker) noexcept;

    PageId id() const override;
    PageFacts facts() const override;
    MenuMask mask(const PageView& at) const override;
    void on_enter(PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    std::optional<Transition> on_answer(const PopupAnswer& answer, PageCall& at) override;
    bool walk(PageWalk& out, const PageView& at) const override;
    void set_selection(RowIndex index, PageCall& at) override;
    RowIndex selection() const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] Lines lines() const noexcept;

private:
    enum class Result : std::uint8_t {
        None,
        Clean,
        Problems,
        Unfinished,
        Stopped,
        NotStarted,
        RepairNotSet,
    };

    static constexpr std::size_t kFoundLines = 3;

    [[nodiscard]] bool shown_(Row row) const noexcept;
    [[nodiscard]] bool greyed_(Row row) const noexcept;

    void keep_focus_() noexcept;
    void ask_(app::CardCheckStep step, PageCall& at);

    void follow_(PageCall& at);

    void finished_(const app::ScriptOutput& body, PageCall& at);
    void judge_(const app::ScriptOutput& body) noexcept;
    void read_status_(const app::ScriptOutput& body) noexcept;
    [[nodiscard]] Transition ask_repair_(PageCall& at);
    [[nodiscard]] Transition act_(PageCall& at);

    app::CardChecker checker_;
    Row focus_ = Row::CheckNow;
    Result result_ = Result::None;

    proto::CorrelationTag run_ = proto::kUncaused;
    std::optional<app::CardCheckStep> pending_{};
    bool other_ = false;

    std::optional<bool> scheduled_{};
    FixedStr<64, StrFit::Clip> last_repair_{};
    infra::InplaceVector<Line, kFoundLines> found_{};

    std::optional<os::RawMonotonicClock::time_point> started_{};
    std::chrono::seconds elapsed_{};
    AskId asked_{};
    app::ScriptOutput sample_{};
    app::ScriptOutputCell::Reader reader_{};
    infra::Tally refusals_{};
};

[[nodiscard]] std::unique_ptr<Page> make_storage_check_page(app::CardChecker checker);

}
