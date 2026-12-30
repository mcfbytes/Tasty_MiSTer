// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "cores/core_window.h"
#include "cores/game_mark.h"
#include "cores/load_ask.h"
#include "cores/load_choice.h"
#include "cores/load_notice.h"
#include "cores/load_plan.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "proto/status_word.h"
#include "svc/file.h"
#include "svc/types.h"

namespace mister::cores {

enum class PlanRefusal : std::uint8_t { Plain, UnsupportedCartridge };

class ILoader {
public:
    virtual ~ILoader() = default;

    [[nodiscard]] virtual Ex<LoadPlan> plan(
        const LoadAsk& ask,
        const proto::StatusWord& status
    ) = 0;

    virtual void shape(const TransferRow& row, std::span<std::uint8_t> piece, proto::FileOffset at);

    [[nodiscard]] virtual Ex<std::unique_ptr<svc::IFile>> source(
        const LoadAsk& ask,
        std::unique_ptr<svc::IFile> raw
    );

    [[nodiscard]] virtual Ex<void> place(
        const TransferRow& row,
        std::span<const std::uint8_t> piece,
        proto::FileOffset at,
        ICoreWindow& window
    );

    [[nodiscard]] virtual Ex<bool> conclude(const TransferRow& row, ICoreWindow& window);

    [[nodiscard]] virtual Ex<void> finish(infra::OptRef<ICoreWindow> window) = 0;

    virtual void landed() noexcept {}

    [[nodiscard]] virtual std::span<const std::uint8_t> facts() const noexcept = 0;

    [[nodiscard]] virtual std::string_view facts_save() const noexcept { return {}; }

    [[nodiscard]] virtual LoadChoiceList choices() const noexcept { return {}; }

    [[nodiscard]] virtual PlanRefusal refusal() const noexcept { return PlanRefusal::Plain; }

    [[nodiscard]] virtual LoadNotice notice() const noexcept { return {}; }

    [[nodiscard]] virtual std::optional<svc::Crc32> content_key() const noexcept { return {}; }

    [[nodiscard]] virtual GameMark game_mark() const noexcept { return {}; }

protected:
    ILoader() = default;
    ILoader(const ILoader&) = default;
    ILoader& operator=(const ILoader&) = default;
};

inline void ILoader::shape(const TransferRow&, std::span<std::uint8_t>, proto::FileOffset) {}

[[nodiscard]] inline Ex<std::unique_ptr<svc::IFile>> ILoader::source(
    const LoadAsk&,
    std::unique_ptr<svc::IFile>
) {
    return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
}

[[nodiscard]] inline Ex<void> ILoader::place(
    const TransferRow&,
    std::span<const std::uint8_t>,
    proto::FileOffset,
    ICoreWindow&
) {
    return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
}

[[nodiscard]] inline Ex<bool> ILoader::conclude(const TransferRow&, ICoreWindow&) {
    return false;
}

}
