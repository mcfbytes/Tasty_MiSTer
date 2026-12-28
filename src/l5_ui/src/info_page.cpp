// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/info_page.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include "app/hd/page_description.h"
#include "infra/ascii.h"
#include "ui/osd_renderer.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

struct InfoFact {
    app::InfoId id;
    std::string_view text;
    std::chrono::milliseconds timeout;
};

inline constexpr std::chrono::milliseconds kSavingTimeout{500};
inline constexpr std::chrono::milliseconds kDefaultTimeout{2000};
inline constexpr std::chrono::milliseconds kCdSavedTimeout{1500};
inline constexpr std::chrono::milliseconds kCdSaveProblemTimeout{5000};

inline constexpr std::size_t kInfoCount = static_cast<std::size_t>(app::InfoId::CdSaveFailed) + 1;

inline constexpr std::array<InfoFact, kInfoCount> kInfoFacts{{
    {app::InfoId::None, "", kDefaultTimeout},
    {app::InfoId::CoreNotFound, "     Core Not Found", kDefaultTimeout},
    {app::InfoId::CoreLoadFailed, "    Core Load Failed", kDefaultTimeout},
    {app::InfoId::ImageMountFailed, "   Image Mount Failed", kDefaultTimeout},
    {app::InfoId::ImageUnmounted, "    Image Unmounted", kDefaultTimeout},
    {app::InfoId::OptionCleared, "     Option Cleared", kDefaultTimeout},
    {app::InfoId::SaveWritten, "      Save Written", kDefaultTimeout},
    {app::InfoId::SaveFailed, "      Save Failed", kDefaultTimeout},
    {app::InfoId::ScreenshotWritten, "  Screenshot Written", kDefaultTimeout},
    {app::InfoId::ScreenshotFailed, "   Screenshot Failed", kDefaultTimeout},
    {app::InfoId::BluetoothUnavailable, " Bluetooth Unavailable", kDefaultTimeout},
    {app::InfoId::FbTerminalRequired, " FB Terminal Required", kDefaultTimeout},
    {app::InfoId::CdBiosMissing, "   CD BIOS not found!", kDefaultTimeout},
    {app::InfoId::RomLoadFailed, "    ROM Load Failed", kDefaultTimeout},
    {app::InfoId::SavingState, "    Saving the state", kSavingTimeout},
    {app::InfoId::UnsupportedCartridge, "Unsupported cartridge type!", kDefaultTimeout},
    {app::InfoId::SettingsUnsent, "  Settings saving: retry", kDefaultTimeout},
    {app::InfoId::MglOptionRefused, " MGL option not applied", kDefaultTimeout},
    {app::InfoId::CdSaveWritten, "NVRAM saved", kCdSavedTimeout},
    {app::InfoId::CdSaveLoadFailed, "NVRAM load failed\nSaving is disabled", kCdSaveProblemTimeout},
    {app::InfoId::CdSaveBlocked,
     "NVRAM not saved\nLoading the save file failed",
     kCdSaveProblemTimeout},
    {app::InfoId::CdSaveEraseRefused,
     "NVRAM not saved\nIt would erase the saved game",
     kCdSaveProblemTimeout},
    {app::InfoId::CdSaveFailed, "NVRAM save failed\nCheck the SD card", kCdSaveProblemTimeout},
}};

consteval bool info_facts_ascend() {
    for (std::size_t i = 1; i < kInfoFacts.size(); ++i) {
        if (!(kInfoFacts[i - 1].id < kInfoFacts[i].id))
            return false;
    }
    return true;
}

static_assert(info_facts_ascend(), "kInfoFacts is ordered by InfoId");
static_assert(kInfoFacts.front().id == app::InfoId::None, "kInfoFacts starts at InfoId::None");
static_assert(
    kInfoFacts.back().id == app::InfoId::CdSaveFailed,
    "kInfoFacts ends at InfoId's last kind"
);

[[nodiscard]] const InfoFact& facts_of(app::InfoId id) noexcept {
    const auto row = std::ranges::find(kInfoFacts, id, &InfoFact::id);
    return *row;
}

class InfoOverlay : public Page {
public:
    explicit InfoOverlay(std::chrono::milliseconds timeout) noexcept : timeout_(timeout) {}

    PageId id() const override { return PageId::Info; }

    PageFacts facts() const override {
        PageFacts f{};
        f.auto_pop = timeout_;
        f.has_title_strip = false;
        f.keys = PageKeys::Below;
        f.overlay_slot = true;
        return f;
    }

    MenuMask mask() const override { return MenuMask{}; }

    bool walk(PageWalk&) const override { return false; }

    std::optional<proto::InfoWindow> info_window() const override { return window(); }

    void render(OsdRenderer& out) const override {
        const proto::InfoWindow w = window();
        std::string_view rest = message();
        for (OsdRow row{}; w.height.covers(row); row += proto::kOneOsdRow) {
            out.text(row, row == OsdRow{} ? std::string_view{} : infra::next_line(rest));
        }
    }

    [[nodiscard]] proto::InfoWindow window() const noexcept {
        return proto::info_window_for(message());
    }

    bool describe(app::hd::PageDescription& out) const override {
        out = {};
        std::string_view rest = message();
        std::size_t lines = 0;
        do {
            app::hd::PageDescription::Row& row = out.rows[lines];
            row.kind = app::hd::PageDescription::RowKind::Text;
            (void)row.label.assign(infra::next_line(rest));
            ++lines;
        } while (!rest.empty() && lines < out.rows.size());
        out.row_count = RowCount::truncating(lines);
        out.total = RowCount::truncating(lines);
        return true;
    }

    Transition handle(const UiEvent& ev) override {

        if (ev.buttons.without({UiEvent::Find}) != UiButtonMask{}) {
            return Transition::pop();
        }
        return Transition{};
    }

protected:
    [[nodiscard]] virtual std::string_view message() const noexcept = 0;

private:
    std::chrono::milliseconds timeout_;
};

class InfoPage final : public InfoOverlay {
public:
    InfoPage(app::InfoId id, InfoTimeout deadline) noexcept : InfoPage(facts_of(id), deadline) {}

private:
    InfoPage(const InfoFact& facts, InfoTimeout deadline) noexcept
        : InfoOverlay(deadline.value_or(facts.timeout)),
          text_(facts.text) {}

    [[nodiscard]] std::string_view message() const noexcept override { return text_; }

    std::string_view text_;
};

class TextInfoPage final : public InfoOverlay {
public:
    TextInfoPage(std::string text, std::chrono::milliseconds timeout) noexcept
        : InfoOverlay(timeout),
          text_(std::move(text)) {}

private:
    [[nodiscard]] std::string_view message() const noexcept override { return text_; }

    std::string text_;
};

}

std::unique_ptr<Page> make_info_page(app::InfoId id, InfoTimeout timeout) {
    return std::unique_ptr<Page>(new InfoPage(id, timeout));
}

std::unique_ptr<Page> make_text_info_page(std::string text, std::chrono::milliseconds timeout) {
    if (text.empty() || timeout <= std::chrono::milliseconds::zero())
        return nullptr;
    return std::unique_ptr<Page>(new TextInfoPage(std::move(text), timeout));
}

}
