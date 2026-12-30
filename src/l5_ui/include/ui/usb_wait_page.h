// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

#include "app/services_view.h"
#include "app/status_demand.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/deadline.h"
#include "ui/page.h"

namespace mister::ui {

class UsbWaitPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::chrono::seconds kCountFrom{30};

    static constexpr std::chrono::milliseconds kCanceledShows{500};
    static constexpr std::chrono::milliseconds kNotFoundShows{2000};

    static constexpr std::chrono::seconds kAskEvery{1};
    static constexpr std::chrono::seconds kAskFor{12};

    PageId id() const override;
    PageFacts facts() const override;
    MenuMask mask(const PageView& at) const override;
    void on_enter(PageCall& at) override;

    Transition on_tick(PageCall& at) override;

    Transition handle(const UiEvent& ev, PageCall& at) override;
    bool take_user_hold(UserHold hold, PageCall& at) override;
    bool walk(PageWalk&, const PageView& at) const override;
    void render(OsdRenderer& out, const PageView& at) const override;
    bool describe(app::hd::PageDescription& out, const PageView& at) const override;

    app::StatusDemand status_demand() const override;

    infra::Tally refusals() const noexcept override;

private:
    enum class Shows : std::uint8_t { Count, Canceled, NotFound };

    struct Ask {
        app::StorageDevice drive{};
        os::Deadline next = os::Deadline::immediate();
        os::Deadline gives_up = os::Deadline::immediate();
    };

    void say_(Shows what, std::chrono::milliseconds stands, const os::IClock& clock) noexcept;
    void owe_(app::StorageDevice drive, const os::IClock& clock) noexcept;
    [[nodiscard]] Transition press_ask_(Ask& ask, PageContext& ctx, const os::IClock& clock);

    Shows shows_ = Shows::Count;
    os::Deadline due_ = os::Deadline::immediate();
    std::chrono::seconds left_{kCountFrom};
    bool cancel_ = false;
    std::optional<Ask> ask_{};
    infra::Tally refusals_{};
};

[[nodiscard]] std::unique_ptr<Page> make_usb_wait_page();

}
