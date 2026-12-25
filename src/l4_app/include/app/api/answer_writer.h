// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>
#include <utility>

#include "app/api/api_answer.h"
#include "app/api/api_reason.h"
#include "app/path_text.h"
#include "infra/error.h"
#include "infra/json_integer.h"
#include "infra/json_line_out.h"
#include "infra/seat.h"

namespace mister::app::api {

enum class RpcCode : std::int32_t {
    Parse = -32700,
    Request = -32600,
    Method = -32601,
    Params = -32602,
    Server = -32000,
};

[[nodiscard]] constexpr infra::JsonInteger number_of(RpcCode code) noexcept {
    return infra::JsonInteger{std::to_underlying(code)};
}

inline void open_error(infra::JsonLineOut& out, RpcCode code, std::string_view message) noexcept {
    out.begin_object("error");
    out.integer("code", number_of(code));
    out.str("message", message);
}

inline void close_answer(infra::JsonLineOut& out) noexcept {
    out.end_object();
    out.end_object();
}

class AnswerWriter {
    TASTY_SEAT_EXEMPT(component);

public:
    explicit AnswerWriter(infra::JsonLineOut& out) noexcept : out_(out) {}

    void on(const ApiAnswer::Done&) noexcept {
        out_.begin_object("result");
        close_answer(out_);
    }

    void on(const ApiAnswer::Accepted&) noexcept {
        out_.begin_object("result");
        out_.boolean("accepted", true);
        close_answer(out_);
    }

    void on(const ApiAnswer::Loaded& a) noexcept {
        out_.begin_object("result");
        out_.digits("gen", a.gen.text());
        close_answer(out_);
    }

    void on(const ApiAnswer::Menu& a) noexcept {
        out_.begin_object("result");
        out_.digits("depth", a.depth.text());
        close_answer(out_);
    }

    void on(const ApiAnswer::Volume& a) noexcept {
        out_.begin_object("result");
        out_.digits("level", a.attenuation.level_text());
        out_.boolean("muted", a.muted);
        close_answer(out_);
    }

    void on(const ApiAnswer::Shot& a) noexcept {
        constexpr std::string_view kDir = "screenshots/";
        infra::PathText path{};
        (void)path.assign(kDir);
        (void)path.append(a.name.view());
        out_.begin_object("result");
        out_.str("path", path.view());
        close_answer(out_);
    }

    void on(const ApiAnswer::Refused& a) noexcept {
        open_error(out_, RpcCode::Server, message(a.reason));
        out_.begin_object("data");
        out_.str("reason", name(a.reason));
        if (a.reason == ApiReason::Internal)
            out_.str("code", infra::errc_name(a.code).value_or("unknown"));
        out_.end_object();
        close_answer(out_);
    }

    void misrouted(const ApiAnswer&) noexcept { on(ApiAnswer::Refused{}); }

private:
    infra::JsonLineOut& out_;
};

}
