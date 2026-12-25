// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>
#include <string_view>

#include "app/api/api_ask.h"
#include "app/api/api_reason.h"
#include "app/api/path_gate.h"
#include "app/xml_kind.h"
#include "infra/ascii.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/seat.h"

namespace mister::app::api {

class PathAdmission {
    TASTY_SEAT_RESIDENT(Api);

public:
    using Result = std::expected<ApiAsk, ApiReason>;
    using Under = PathGate::Under;

    explicit PathAdmission(const PathGate& gate) noexcept : gate_(gate) {}

    [[nodiscard]] Result on(ApiAsk::LoadCore ask) const {
        const std::string_view path = ask.path.view();
        const bool loads = infra::iends_with(path, ".rbf") || xml_kind_of(path) != XmlKind::Rbf;
        if (!loads)
            return std::unexpected(ApiReason::BadFormat);
        return admitted_(ask, Under::Root);
    }

    [[nodiscard]] Result on(ApiAsk::Launch ask) const {
        if (!PathGate::names_a_core(ask.core.view()))
            return std::unexpected(ApiReason::NotFound);
        return admitted_(ask, Under::GamesFolder);
    }

    [[nodiscard]] Result on(ApiAsk::LoadFile ask) const {
        return admitted_(ask, Under::GamesFolder);
    }

    [[nodiscard]] Result on(ApiAsk::Mount ask) const { return admitted_(ask, Under::GamesFolder); }

    template <class Ask>
        requires(!requires(const Ask& a) { a.path; })
    [[nodiscard]] Result on(const Ask& ask) const {
        return infra::make<ApiAsk>(ask);
    }

    [[nodiscard]] Result misrouted(const ApiAsk&) const {
        TASTY_SEAT_BODY(PathAdmission);
        return std::unexpected(ApiReason::Internal);
    }

private:
    template <class Ask>
    [[nodiscard]] Result admitted_(Ask& ask, Under under) const {
        const Ex<infra::PathText> path = gate_.admit(ask.path.view(), under);
        if (!path)
            return std::unexpected(reason_of(path.error().code));
        ask.path = *path;
        return infra::make<ApiAsk>(ask);
    }

    const PathGate& gate_;
};

}
