// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/missing_tool.h"

#include <array>
#include <cstddef>

#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/page_context.h"
#include "ui/page_id.h"

namespace mister::ui {
namespace {

using Body = std::array<std::string_view, 4>;

struct Words {
    app::ImageTool tool;
    std::string_view help;
    Body body;
};

constexpr std::string_view kNoCheckHelp = "This Linux has no card check tool";
constexpr Body kNoCheckBody{"", "    This Linux has no", "    card check tool.", ""};

constexpr auto kWords = std::to_array<Words>({
    {app::ImageTool::CardCheckHelper, kNoCheckHelp, kNoCheckBody},
    {app::ImageTool::ExfatFsck, kNoCheckHelp, kNoCheckBody},
    {app::ImageTool::Uartmode,
     "This Linux has no uartmode tool",
     {"", "    This Linux has no", "    uartmode tool.", ""}},
    {app::ImageTool::MlinkUtil,
     "This Linux has no mlinkutil tool",
     {"", "    This Linux has no", "    mlinkutil tool.", ""}},
    {app::ImageTool::Agetty,
     "This Linux has no console program",
     {"", "    This Linux has no", "    console program.", ""}},
});
static_assert(kWords.size() == infra::ordinal(app::ImageTool::kCount), "every tool has its words");
static_assert(infra::rows_are_ordinal(kWords, &Words::tool));

constexpr std::string_view kTitle = "Not available";
constexpr std::array<std::string_view, 1> kExit{"            exit"};

[[nodiscard]] const Words* words_of(app::ImageTool tool) noexcept {
    const std::size_t i = infra::ordinal(tool);
    return i < kWords.size() ? &kWords[i] : nullptr;
}

}

std::string_view missing_tool_help(app::ImageTool tool) noexcept {
    const Words* const words = words_of(tool);
    return words != nullptr ? words->help : std::string_view{};
}

std::optional<Transition> open_missing_tool_notice(PageCall& at, app::ImageTool tool) {
    const Words* const words = words_of(tool);
    if (words == nullptr || !at.ctx.launches.confirm)
        return std::nullopt;
    ConfirmPage::Spec spec{};
    spec.title = kTitle;
    spec.body = words->body;
    spec.choices = kExit;
    return at.ctx.launches.confirm->open(PageId::Confirm, spec);
}

}
