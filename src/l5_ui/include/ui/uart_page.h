// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "app/uart_modes.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/page.h"
#include "ui/serial_desk.h"
#include "ui/types.h"

namespace mister::app {
class Mt32UsbDesk;

namespace recents {
class UiWriteLane;
}
}

namespace mister::ui {

struct BrowserLaunch;

class UartPage final : public Page, public IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Item : std::uint8_t {
        Connection,
        Link,
        MidiLink,
        Synth,
        Soundfont,
        Baud,
        Reset,
        Save,
        Exit,
        kCount
    };

    UartPage() = default;
    UartPage(const UartPage&) = delete;
    UartPage& operator=(const UartPage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(UartPage);
        return PageId::Uart;
    }

    void on_enter(PageContext& ctx) override;
    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

    MenuMask mask() const override;
    void set_selection(RowIndex i) override;
    RowIndex selection() const override;

    void on_facts(const SystemFacts&, const SessionFacts&) override;

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;

    infra::Tally refusals() const noexcept override;

private:
    [[nodiscard]] bool shown_(Item item) const noexcept;
    [[nodiscard]] std::string text_(Item item) const;
    [[nodiscard]] Transition act_(Item item, CycleDir dir, bool select);
    [[nodiscard]] Transition open_soundfonts_();
    [[nodiscard]] Transition save_();
    void route_(app::MidiLinkMode to);

    SerialDesk desk_{};
    infra::OptRef<BrowserLaunch> browser_{};
    infra::OptRef<app::recents::UiWriteLane> writes_{};
    infra::OptRef<app::Mt32UsbDesk> mt32_{};
    Item sel_ = Item::Connection;
};

}
