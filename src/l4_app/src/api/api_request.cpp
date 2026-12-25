// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/api/api_request.h"

#include <initializer_list>
#include <string_view>

#include "app/shot_name.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/types.h"

namespace mister::app::api {
namespace {

using infra::JsonInteger;
using infra::JsonMember;
using infra::JsonMembers;
using infra::JsonText;
using infra::JsonValue;

constexpr std::string_view kParams = "params";

class Params {
public:
    explicit Params(const std::optional<JsonMembers>& members) noexcept : members_(members) {}

    void only(std::initializer_list<std::string_view> names) noexcept {
        if (!members_)
            return;
        for (const JsonMember& m : *members_) {
            bool known = false;
            for (const std::string_view name : names)
                known = known || m.key.equals(name);
            if (known)
                continue;
            if (!fault_ && !(m.key.decode(member_) && !member_.empty()))
                blame(kParams);
            fault_ = true;
            return;
        }
    }

    [[nodiscard]] std::optional<JsonValue> find(std::string_view name) const noexcept {
        return members_ ? members_->find(name) : std::nullopt;
    }

    void blame(std::string_view name) noexcept {
        if (fault_)
            return;
        fault_ = true;
        if (!member_.assign(name))
            member_.clear();
    }

    [[nodiscard]] bool ok() const noexcept { return !fault_; }

    [[nodiscard]] const auto& member() const noexcept { return member_; }

    template <std::size_t N>
    void text(std::string_view name, infra::FixedStr<N, infra::StrFit::Reject>& out) noexcept {
        const std::optional<JsonValue> value = find(name);
        const std::optional<JsonText> read = value ? value->text() : std::nullopt;
        if (!read || !read->decode(out) || out.empty())
            blame(name);
    }

    [[nodiscard]] bool flag(std::string_view name) noexcept {
        const std::optional<JsonValue> value = find(name);
        const std::optional<bool> read = value ? value->boolean() : std::nullopt;
        if (!read)
            blame(name);
        return read.value_or(false);
    }

    template <std::unsigned_integral T>
    [[nodiscard]] T number(std::string_view name, JsonInteger low) noexcept {
        const std::optional<JsonValue> value = find(name);
        const std::optional<JsonInteger> read = value ? value->integer() : std::nullopt;
        const std::optional<T> fits = read && *read >= low ? read->to<T>() : std::nullopt;
        if (!fits)
            blame(name);
        return fits.value_or(T{});
    }

private:
    std::optional<JsonMembers> members_;
    bool fault_ = false;
    infra::FixedStr<62, infra::StrFit::Reject> member_{};
};

constexpr JsonInteger kFromZero{0};
constexpr JsonInteger kFromOne{1};

[[nodiscard]] proto::BindGeneration gen_of(Params& p) noexcept {
    return proto::BindGeneration{p.number<std::uint16_t>("gen", kFromOne)};
}

[[nodiscard]] proto::FileSlotDigit digit_of(Params& p) noexcept {
    const auto digit = proto::FileSlotDigit::from(p.number<std::uint8_t>("index", kFromZero));
    if (!digit)
        p.blame("index");
    return proto::FileSlotDigit::or_zero(digit);
}

[[nodiscard]] proto::IoIndex slot_of(Params& p) noexcept {
    return proto::IoIndex{p.number<std::uint8_t>("index", kFromZero)};
}

[[nodiscard]] ApiTopicSet topics_of(Params& p) noexcept {
    constexpr std::string_view kTopics = "topics";
    p.only({kTopics});
    ApiTopicSet out{};
    const std::optional<JsonValue> value = p.find(kTopics);
    const std::optional<infra::JsonElements> names = value ? value->elements() : std::nullopt;
    if (!names) {
        p.blame(kTopics);
        return out;
    }
    for (const JsonValue& element : *names) {
        const std::optional<JsonText> text = element.text();
        const std::optional<ApiTopic> topic = text ? topic_named(*text) : std::nullopt;
        if (topic) {
            out.insert(*topic);
        } else {
            p.blame(kTopics);
        }
    }
    return out;
}

[[nodiscard]] ApiAsk load_core(Params& p) noexcept {
    p.only({"path"});
    ApiAsk::LoadCore ask{};
    p.text("path", ask.path);
    return infra::make<ApiAsk>(ask);
}

[[nodiscard]] ApiAsk launch(Params& p) noexcept {
    p.only({"core", "path", "slot", "index", "delay_s"});
    ApiAsk::Launch ask{};
    p.text("core", ask.core);
    p.text("path", ask.path);
    const std::optional<JsonValue> slot = p.find("slot");
    const std::optional<JsonText> kind = slot ? slot->text() : std::nullopt;
    if (kind && kind->equals("image")) {
        ask.slot = proto::FileRowKind::Mount;
    } else if (!kind || !kind->equals("file")) {
        p.blame("slot");
    }
    ask.index = digit_of(p);
    ask.delay_s = DelaySeconds{p.number<std::uint16_t>("delay_s", kFromZero)};
    return infra::make<ApiAsk>(ask);
}

[[nodiscard]] ApiAsk load_file(Params& p) noexcept {
    p.only({"gen", "index", "path"});
    ApiAsk::LoadFile ask{.gen = gen_of(p), .index = digit_of(p)};
    p.text("path", ask.path);
    return infra::make<ApiAsk>(ask);
}

[[nodiscard]] ApiAsk mount(Params& p) noexcept {
    p.only({"gen", "index", "path"});
    ApiAsk::Mount ask{.gen = gen_of(p), .index = slot_of(p)};
    p.text("path", ask.path);
    return infra::make<ApiAsk>(ask);
}

[[nodiscard]] ApiAsk screenshot(Params& p) noexcept {
    p.only({"name", "scaled"});
    ApiAsk::Screenshot ask{};
    if (p.find("name")) {
        p.text("name", ask.name);
        if (!is_bare_file_name(ask.name.view()))
            p.blame("name");
    }
    ask.scaled = p.flag("scaled");
    return infra::make<ApiAsk>(ask);
}

[[nodiscard]] ApiAsk volume(Params& p) noexcept {
    p.only({"level", "muted"});
    const bool level = p.find("level").has_value();
    if (level == p.find("muted").has_value()) {
        p.blame("level");
        return {};
    }
    if (!level)
        return infra::make<ApiAsk>(ApiAsk::MuteAudio{.on = p.flag("muted")});
    const std::optional<proto::Attenuation> at = proto::Attenuation::of_level(
        p.number<std::uint8_t>("level", kFromZero)
    );
    if (!at)
        p.blame("level");
    return infra::make<ApiAsk>(
        ApiAsk::SetVolume{.attenuation = at.value_or(proto::Attenuation::quietest())}
    );
}

void read_params(Params& p, ApiRequest& out) noexcept {
    switch (out.method) {
        case ApiMethod::Hello:
        case ApiMethod::kCount:
            return;
        case ApiMethod::StateGet:
        case ApiMethod::StateSubscribe:
            out.topics = topics_of(p);
            return;
        case ApiMethod::CoreLoad:
            out.ask = load_core(p);
            return;
        case ApiMethod::CoreLaunch:
            out.ask = launch(p);
            return;
        case ApiMethod::CoreReset:
            p.only({"gen"});
            out.ask = infra::make<ApiAsk>(ApiAsk::Reset{.gen = gen_of(p)});
            return;
        case ApiMethod::MediaLoad:
            out.ask = load_file(p);
            return;
        case ApiMethod::MediaMount:
            out.ask = mount(p);
            return;
        case ApiMethod::MediaUnmount:
            p.only({"gen", "index"});
            out.ask = infra::make<ApiAsk>(ApiAsk::Unmount{.gen = gen_of(p), .index = slot_of(p)});
            return;
        case ApiMethod::MenuOpen:
            p.only({});
            out.ask = infra::make<ApiAsk>(ApiAsk::OpenMenu{});
            return;
        case ApiMethod::MenuClose:
            p.only({});
            out.ask = infra::make<ApiAsk>(ApiAsk::CloseMenu{});
            return;
        case ApiMethod::ScreenshotTake:
            out.ask = screenshot(p);
            return;
        case ApiMethod::AudioVolume:
            out.ask = volume(p);
            return;
    }
}

struct Envelope {
    std::optional<JsonValue> jsonrpc{};
    std::optional<JsonValue> id{};
    std::optional<JsonValue> method{};
    std::optional<JsonValue> params{};
    bool unknown = false;

    [[nodiscard]] static Envelope of(const JsonMembers& members) noexcept {
        Envelope e;
        for (const JsonMember& m : members) {
            if (m.key.equals("jsonrpc")) {
                e.jsonrpc = m.value;
            } else if (m.key.equals("id")) {
                e.id = m.value;
            } else if (m.key.equals("method")) {
                e.method = m.value;
            } else if (m.key.equals(kParams)) {
                e.params = m.value;
            } else {
                e.unknown = true;
            }
        }
        return e;
    }
};

}

std::expected<ApiRequest, RequestRefusal> read_request(
    const JsonValue& line,
    Greeting greeting
) noexcept {
    using Kind = RequestRefusal::Kind;
    const std::optional<JsonMembers> members = line.members();
    if (!members)
        return std::unexpected(RequestRefusal{});
    const Envelope e = Envelope::of(*members);
    const std::optional<RequestId> id = e.id ? RequestId::of(*e.id) : std::nullopt;
    const auto refuse = [&id](Kind kind) {
        return std::unexpected(RequestRefusal{.kind = kind, .id = id});
    };

    const std::optional<JsonText> version = e.jsonrpc ? e.jsonrpc->text() : std::nullopt;
    const std::optional<JsonText> name = e.method ? e.method->text() : std::nullopt;
    if (e.unknown || !id || !name || !version || !version->equals("2.0"))
        return refuse(Kind::NotARequest);

    const std::optional<ApiMethod> method = method_named(*name);
    const bool hello = method == ApiMethod::Hello;
    if (greeting == Greeting::Awaited && !hello)
        return refuse(Kind::HelloRequired);
    if (greeting == Greeting::Done && hello)
        return refuse(Kind::NotARequest);
    if (!method)
        return refuse(Kind::UnknownMethod);

    ApiRequest out{.id = *id, .method = *method};
    Params p{e.params ? e.params->members() : std::nullopt};
    if (e.params && !e.params->members())
        p.blame(kParams);
    if (hello) {

        const std::optional<JsonValue> asked = p.find("protocol");
        const std::optional<JsonInteger> protocol = asked ? asked->integer() : std::nullopt;
        if (!protocol)
            p.blame("protocol");
        if (p.ok() && *protocol != kApiProtocol)
            return refuse(Kind::UnsupportedProtocol);
        p.only({"protocol", "client"});
        const std::optional<JsonValue> client = p.find("client");
        if (!client || !client->text())
            p.blame("client");
    } else {
        read_params(p, out);
    }
    if (!p.ok())
        return std::unexpected(
            RequestRefusal{.kind = Kind::BadParams, .id = id, .member = p.member()}
        );
    return out;
}

}
