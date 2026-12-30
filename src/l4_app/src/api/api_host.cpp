// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/api/api_host.h"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <utility>

#include "app/api/answer_writer.h"
#include "app/api/path_admission.h"
#include "infra/json_in.h"
#include "infra/message_sum.h"
#include "infra/wired_end.h"

namespace mister::app::api {
namespace {

using infra::JsonLineOut;

void open_topic(JsonLineOut& out, ApiTopic topic) noexcept {
    switch (topic) {
        case ApiTopic::Core:
            return out.begin_object("core");
        case ApiTopic::Media:
            return out.begin_object("media");
        case ApiTopic::Menu:
            return out.begin_object("menu");
        case ApiTopic::Timing:
            return out.begin_object("timing");
        case ApiTopic::Notice:
        case ApiTopic::kCount:
            return out.begin_object("notice");
    }
}

}

ApiHost::ApiHost(
    os::EpollSet epoll,
    os::connect::UnixStreamListener listener,
    const Wiring& w
) noexcept
    : epoll_(std::move(epoll)),
      listener_(std::move(listener)),
      acts_(infra::wired_end(w.channel.owner(), "ApiChannel owner minted twice")),
      topics_(w.topics),
      gate_(w.vfs),
      clock_(w.clock),
      boot_id_(w.boot_id) {}

void ApiHost::serve() noexcept {
    TASTY_SEAT_BODY(ApiHost);
    if (!listener_)
        return;
    const Instant now = clock_.now();
    if (accept_rest_ && accept_rest_->expired_at(now)) {
        accept_rest_.reset();
        (void)epoll_.set_interest(listener_->fd().get(), os::EpollSet::Interest::Read);
    }
    take_ready_(now);
    reap_acts_();
    const ApiTopicSet changed = topics_.refresh();
    for (std::unique_ptr<ApiClient>& slot : clients_) {
        if (!slot)
            continue;
        std::unique_ptr<ApiClient> held = std::move(slot);
        ApiClient& client = *held;

        client.dirty = client.dirty.united(changed.intersection(client.topics));
        run_lines_(client, now);
        if (client.greeting_overdue(now))
            client.hang_up();
        tell_topics_(client);
        client.flush(now);
        if (client.finished()) {
            epoll_.remove(client.fd().get());
            continue;
        }
        if (const auto want = client.new_interest()) {
            if (!epoll_.set_interest(client.fd().get(), *want))
                client.hang_up();
        }
        slot = std::move(held);
    }
}

void ApiHost::stop() noexcept {
    TASTY_SEAT_BODY(ApiHost);
    for (std::unique_ptr<ApiClient>& slot : clients_) {
        if (slot)
            epoll_.remove(slot->fd().get());
        slot.reset();
    }
    if (listener_)
        epoll_.remove(listener_->fd().get());
    listener_.reset();
}

infra::ParkTimeout ApiHost::park_ms() const noexcept {
    const bool ticks = std::ranges::any_of(clients_, [](const auto& c) {
        return c && c->wants_tick();
    });
    return ticks || accept_rest_ ? kTick : infra::kForever;
}

infra::OptRef<ApiHost::Place> ApiHost::place_of_(ClientKey key) noexcept {
    for (Place& place : clients_)
        if (place && place->key() == key)
            return infra::OptRef<Place>{place};
    return {};
}

infra::OptRef<ApiHost::Place> ApiHost::place_of_(const os::EpollSet::Event& ready) noexcept {
    for (Place& place : clients_)
        if (place && place->fd().get() == ready.fd())
            return infra::OptRef<Place>{place};
    return {};
}

void ApiHost::take_ready_(Instant now) noexcept {
    const Ex<os::EpollSet::Ready> ready = epoll_.wait(infra::kNoWait);
    if (!ready)
        return;
    for (const os::EpollSet::Event& ev : ready->events()) {
        if (ev.fd() == listener_->fd().get()) {
            accept_(now);
            continue;
        }
        const infra::OptRef<Place> place = place_of_(ev);
        if (!place)
            continue;
        std::unique_ptr<ApiClient> client = std::move(*place);

        if (ev.readable() && client->reading())
            client->read();
        if (ev.failed()) {
            run_lines_(*client, now);
            client->hang_up();
        }
        *place = std::move(client);
    }
}

void ApiHost::accept_(Instant now) noexcept {
    for (std::size_t n = 0; n < kMaxClients; ++n) {
        auto got = listener_->accept();
        if (!got) {

            accept_rest_ = os::Deadline::at_point(now + kAcceptRest);
            (void)epoll_.set_interest(listener_->fd().get(), os::EpollSet::Interest::None);
            return;
        }
        if (!*got)
            return;
        last_key_ = last_key_.next();
        auto client = std::make_unique<ApiClient>(
            std::move((*got)->socket),
            last_key_,
            tier_of((*got)->user),
            now
        );
        const auto free = std::ranges::find_if(clients_, [](const auto& c) { return !c; });
        if (free == clients_.end()) {
            turned_away_.add();
            begin_(std::nullopt);
            AnswerWriter{out_}.on(ApiAnswer::Refused{.reason = ApiReason::Busy});
            send_(*client);
            client->flush(now);
            continue;
        }
        if (!epoll_.add(client->fd().get()))
            continue;
        *free = std::move(client);
    }
}

void ApiHost::reap_acts_() noexcept {
    while (ApiChannel::Loan act = acts_.reap()) {
        const infra::OptRef<Place> place = place_of_(act->client);
        if (!place)
            continue;
        std::unique_ptr<ApiClient> client = std::move(*place);
        client->act_ended();
        answer_(
            *client,
            act->id,
            act.completed() ? act->answer : ApiAnswer::refused(Errc::seat_absent)
        );
        *place = std::move(client);
    }
}

void ApiHost::run_lines_(ApiClient& client, Instant now) noexcept {
    while (client.reading() && client.has_room() && client.has_credit(now)) {
        const std::optional<std::string_view> line = client.line();
        if (!line) {
            if (client.line_too_long())
                refuse_framing_(client);
            return;
        }
        if (!handle_(client, *line))
            return;
        client.take_credit();
        client.drop_line();
        served_.add();
    }
}

bool ApiHost::handle_(ApiClient& client, std::string_view line) noexcept {
    const auto value = infra::read_json(line);
    if (!value) {
        refuse_framing_(client);
        return true;
    }
    std::expected<ApiRequest, RequestRefusal> request = read_request(*value, client.greeting);
    if (!request) {
        refuse_(client, request.error());
        return true;
    }
    const ApiMethod method = request->method;
    if (method == ApiMethod::Hello) {
        greet_(client, *request);
        return true;
    }
    if (method == ApiMethod::StateSubscribe) {
        client.topics = request->topics;
        client.dirty = {};
        client.told = topics_.notices().newest();
    }
    if (method == ApiMethod::StateGet || method == ApiMethod::StateSubscribe) {
        tell_state_(client, *request);
        return true;
    }
    if (!client.may_act() || !acts_.has_free())
        return false;
    act_(client, *request);
    return true;
}

void ApiHost::greet_(ApiClient& client, const ApiRequest& request) noexcept {
    client.greeting = Greeting::Done;
    begin_(request.id);
    out_.begin_object("result");
    out_.integer("protocol", kApiProtocol);
    out_.integer("revision", kApiRevision);
    out_.str("boot_id", boot_id_.view());
    out_.str("server", "mister");
    out_.str("tier", name(client.tier()));
    out_.begin_array("methods");
    for (const ApiMethodRow& row : kApiMethods)
        out_.elem_str(row.name);
    out_.end_array();
    out_.begin_array("topics");
    for (const ApiTopicRow& row : kApiTopics)
        out_.elem_str(row.name);
    out_.end_array();
    out_.end_object();
    out_.end_object();
    send_(client);
}

void ApiHost::tell_state_(ApiClient& client, const ApiRequest& request) noexcept {
    begin_(request.id);
    out_.begin_object("result");
    for (const ApiTopicRow& row : kApiTopics) {
        if (!request.topics.contains(row.topic))
            continue;
        open_topic(out_, row.topic);
        topics_.write(out_, row.topic);
        out_.end_object();
    }
    out_.end_object();
    out_.end_object();
    if (out_.overflowed())
        return refuse_(client, request.id, ApiReason::Internal, Errc::contract);
    send_(client);
}

void ApiHost::act_(ApiClient& client, ApiRequest& request) noexcept {
    PathAdmission admission{gate_};
    const PathAdmission::Result ask = infra::dispatch<infra::AllRouted>(request.ask, admission);
    if (!ask)
        return refuse_(client, request.id, ask.error());
    ApiChannel::Loan slot = acts_.acquire();
    if (!slot)
        return refuse_(client, request.id, ApiReason::Internal, Errc::busy);
    slot->client = client.key();
    slot->id = request.id;
    slot->ask = *ask;
    slot->answer = {};
    acts_.send(std::move(slot));
    client.act_sent();
}

void ApiHost::tell_topics_(ApiClient& client) noexcept {
    const auto open = [this](std::string_view topic) {
        out_.clear();
        out_.begin_object();
        out_.str("jsonrpc", "2.0");
        out_.str("method", "topic");
        out_.begin_object("params");
        out_.str("name", topic);
    };
    const auto close = [this, &client] {
        out_.end_object();
        out_.end_object();
        send_(client);
    };
    if (!client.reading())
        return;
    for (const ApiTopicRow& row : kApiTopics) {

        if (!client.dirty.contains(row.topic) || !client.has_room())
            continue;
        open(row.name);
        topics_.write(out_, row.topic);
        close();
        client.dirty.remove(row.topic);
    }
    if (!client.topics.contains(ApiTopic::Notice))
        return;
    while (client.has_room()) {
        const std::optional<NoticeLog::Next> next = topics_.notices().after(client.told);
        if (!next)
            return;
        open(name(ApiTopic::Notice));
        topics_.write_notice(out_, *next);
        close();
        client.told = next->entry.seq;
    }
}

void ApiHost::begin_(const std::optional<RequestId>& id) noexcept {
    out_.clear();
    out_.begin_object();
    out_.str("jsonrpc", "2.0");
    if (id) {
        id->write(out_);
    } else {
        out_.null("id");
    }
}

void ApiHost::send_(ApiClient& client) noexcept {
    client.send(out_.take_line());
}

void ApiHost::answer_(ApiClient& client, const RequestId& id, const ApiAnswer& answer) noexcept {
    begin_(id);
    AnswerWriter writer{out_};
    infra::dispatch<infra::AllRouted>(answer, writer);
    send_(client);
}

void ApiHost::refuse_(
    ApiClient& client,
    const RequestId& id,
    ApiReason reason,
    std::optional<Errc> code
) noexcept {
    answer_(
        client,
        id,
        infra::make<ApiAnswer>(
            ApiAnswer::Refused{.reason = reason, .code = code.value_or(Errc::contract)}
        )
    );
}

void ApiHost::refuse_framing_(ApiClient& client) noexcept {
    begin_(std::nullopt);
    open_error(out_, RpcCode::Parse, "parse error");
    close_answer(out_);
    send_(client);
    client.close_after_flush();
}

void ApiHost::refuse_(ApiClient& client, const RequestRefusal& why) noexcept {
    using Kind = RequestRefusal::Kind;
    begin_(why.id);
    switch (why.kind) {
        case Kind::NotARequest:
            open_error(out_, RpcCode::Request, "invalid request");
            break;
        case Kind::UnknownMethod:
            open_error(out_, RpcCode::Method, "unknown method");
            break;
        case Kind::BadParams:
            open_error(out_, RpcCode::Params, "invalid params");
            out_.begin_object("data");
            out_.str("member", why.member.empty() ? std::string_view{"params"} : why.member.view());
            out_.end_object();
            break;
        case Kind::HelloRequired:
            open_error(out_, RpcCode::Server, message(ApiReason::HelloRequired));
            out_.begin_object("data");
            out_.str("reason", name(ApiReason::HelloRequired));
            out_.end_object();
            client.close_after_flush();
            break;
        case Kind::UnsupportedProtocol:
            open_error(out_, RpcCode::Server, message(ApiReason::UnsupportedProtocol));
            out_.begin_object("data");
            out_.str("reason", name(ApiReason::UnsupportedProtocol));
            out_.begin_array("supported");
            out_.elem_integer(kApiProtocol);
            out_.end_array();
            out_.end_object();
            client.close_after_flush();
            break;
    }
    close_answer(out_);
    send_(client);
}

}
