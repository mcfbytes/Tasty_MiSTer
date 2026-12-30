// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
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

    void on_enter(PageCall& at) override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    std::optional<Transition> on_answer(const PopupAnswer& answer, PageCall& at) override;

    MenuMask mask(const PageView& at) const override;
    void set_selection(RowIndex i, PageCall& at) override;
    RowIndex selection() const override;

    void on_facts(PageCall& at) override;

    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;

    infra::Tally refusals() const noexcept override;

private:
    [[nodiscard]] bool shown_(Item item, const PageView& at) const noexcept;
    [[nodiscard]] std::string text_(Item item, const PageView& at) const;
    [[nodiscard]] Transition act_(Item item, CycleDir dir, bool select, PageCall& at);
    [[nodiscard]] Transition open_soundfonts_(PageCall& at);
    [[nodiscard]] Transition save_(PageCall& at);
    void route_(app::MidiLinkMode to, PageCall& at);

    SerialDesk desk_{};
    Item sel_ = Item::Connection;
    AskId browsing_{};
};

}
