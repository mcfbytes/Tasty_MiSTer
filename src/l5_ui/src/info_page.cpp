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
    bool holds_core_notice = false;
    bool outranks_load = false;
};

inline constexpr std::chrono::milliseconds kSavingTimeout{500};
inline constexpr std::chrono::milliseconds kDefaultTimeout{2000};
inline constexpr std::chrono::milliseconds kCdSavedTimeout{1500};
inline constexpr std::chrono::milliseconds kProblemTimeout{5000};
inline constexpr std::chrono::milliseconds kCheatTimeout{1500};
inline constexpr std::chrono::milliseconds kCardTimeout{3000};

inline constexpr std::size_t kInfoCount = static_cast<std::size_t>(app::InfoId::NicChanged) + 1;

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
    {app::InfoId::DiscNoRestart,
     "Disc changed, no restart\nReset in the menu starts it",
     kProblemTimeout,
     true},
    {app::InfoId::DiscNoRestartReload,
     "Disc changed, no restart\nReset, then load it again",
     kProblemTimeout,
     true},
    {app::InfoId::CdSaveWritten, "NVRAM saved", kCdSavedTimeout},
    {app::InfoId::CdSaveLoadFailed, "NVRAM load failed\nSaving is disabled", kProblemTimeout},
    {app::InfoId::CdSaveBlocked, "NVRAM not saved\nLoading the save file failed", kProblemTimeout},
    {app::InfoId::CdSaveEraseRefused,
     "NVRAM not saved\nIt would erase the saved game",
     kProblemTimeout},
    {app::InfoId::CdSaveFailed, "NVRAM save failed\nCheck the SD card", kProblemTimeout},
    {app::InfoId::CardCreated, "New card mounted", kCardTimeout},
    {app::InfoId::CardCreateFailed, "Card not created", kCardTimeout},
    {app::InfoId::CartSaveFailed, "Cartridge not saved\nSave again in the game", kProblemTimeout},
    {.id = app::InfoId::SavingCartridge,
     .text = "Saving the cartridge first\nPlease wait",
     .timeout = kProblemTimeout,
     .outranks_load = true},
    {.id = app::InfoId::CartSaveStalled,
     .text = "Cartridge not saved\nThe core does not answer",
     .timeout = kProblemTimeout,
     .outranks_load = true},
    {.id = app::InfoId::CartSaveUnwritten,
     .text = "Cartridge not saved\nCheck the SD card",
     .timeout = kProblemTimeout,
     .outranks_load = true},
    {app::InfoId::SaveNotRead,
     "Your save did not load\nAuto-save is off: load again",
     kProblemTimeout},
    {app::InfoId::CheatCodeInvalid, "Invalid cheat code!\nDisabling cheats.", kCheatTimeout},
    {app::InfoId::CheatEngineFailed, "Failed to initialize\ncheat engine!", kDefaultTimeout},
    {app::InfoId::NicUnproven,
     "Network card not started\nNot tested on this board yet",
     kProblemTimeout},
    {app::InfoId::NicLinkRefused,
     "Network card not started\nThis link is not available",
     kProblemTimeout},
    {app::InfoId::NicStartFailed,
     "Network card not started\nThe card could not be opened",
     kProblemTimeout},
    {app::InfoId::NicRomMissing,
     "Network card not started\nAdd ethernet.rom to the\ncore's games folder",
     kProblemTimeout},
    {app::InfoId::NicRomBad,
     "Network card not started\nethernet.rom is not valid",
     kProblemTimeout},
    {app::InfoId::NicChanged,
     "Network setting changed\nReset the computer to apply",
     kProblemTimeout},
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
    kInfoFacts.back().id == app::InfoId::NicChanged,
    "kInfoFacts ends at InfoId's last kind"
);

[[nodiscard]] const InfoFact& facts_of(app::InfoId id) noexcept {
    const auto row = std::ranges::find(kInfoFacts, id, &InfoFact::id);
    return *row;
}

class InfoOverlay : public Page {
public:
    struct Traits {
        std::chrono::milliseconds timeout;
        bool holds_core_notice = false;
        bool outranks_load = false;
    };

    explicit InfoOverlay(const Traits& traits) noexcept : traits_(traits) {}

    PageId id() const override { return PageId::Info; }

    PageFacts facts() const override {
        PageFacts f{};
        f.auto_pop = traits_.timeout;
        f.has_title_strip = false;
        f.keys = PageKeys::Below;
        f.overlay_slot = true;
        f.holds_core_notice = traits_.holds_core_notice;
        f.outranks_load = traits_.outranks_load;
        return f;
    }

    MenuMask mask(const PageView&) const override { return MenuMask{}; }

    bool walk(PageWalk&, const PageView&) const override { return false; }

    std::optional<proto::InfoWindow> info_window(const PageView&) const override {
        return window();
    }

    void render(OsdRenderer& out, const PageView&) const override {
        const proto::InfoWindow w = window();
        std::string_view rest = message();
        for (OsdRow row{}; w.height.covers(row); row += proto::kOneOsdRow) {
            out.text(row, row == OsdRow{} ? std::string_view{} : infra::next_line(rest));
        }
    }

    [[nodiscard]] proto::InfoWindow window() const noexcept {
        return proto::info_window_for(message());
    }

    bool describe(app::hd::PageDescription& out, const PageView&) const override {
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

    Transition handle(const UiEvent& ev, PageCall&) override {

        if (ev.buttons.without({UiEvent::Find}) != UiButtonMask{}) {
            return Transition::pop();
        }
        return Transition{};
    }

protected:
    [[nodiscard]] virtual std::string_view message() const noexcept = 0;

private:
    Traits traits_;
};

class InfoPage final : public InfoOverlay {
public:
    InfoPage(app::InfoId id, InfoTimeout deadline) noexcept : InfoPage(facts_of(id), deadline) {}

private:
    InfoPage(const InfoFact& facts, InfoTimeout deadline) noexcept
        : InfoOverlay(
              Traits{
                  .timeout = deadline.value_or(facts.timeout),
                  .holds_core_notice = facts.holds_core_notice,
                  .outranks_load = facts.outranks_load
              }
          ),
          text_(facts.text) {}

    [[nodiscard]] std::string_view message() const noexcept override { return text_; }

    std::string_view text_;
};

class TextInfoPage final : public InfoOverlay {
public:
    TextInfoPage(std::string text, std::chrono::milliseconds timeout) noexcept
        : InfoOverlay(Traits{.timeout = timeout}),
          text_(std::move(text)) {}

private:
    [[nodiscard]] std::string_view message() const noexcept override { return text_; }

    std::string text_;
};

}

std::unique_ptr<Page> make_info_page(app::InfoId id, InfoTimeout timeout) {
    return std::unique_ptr<Page>(new InfoPage(id, timeout));
}

bool info_holds_core_notice(app::InfoId id) noexcept {
    return facts_of(id).holds_core_notice;
}

std::unique_ptr<Page> make_text_info_page(std::string text, std::chrono::milliseconds timeout) {
    if (text.empty() || timeout <= std::chrono::milliseconds::zero())
        return nullptr;
    return std::unique_ptr<Page>(new TextInfoPage(std::move(text), timeout));
}

}
