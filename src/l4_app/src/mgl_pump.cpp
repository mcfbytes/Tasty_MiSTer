// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mgl_pump.h"
#include "infra/span_cut.h"

#include "app/bitstream_resolve.h"

#include "app/mgl_slot_remember.h"

#include "app/identity_latch.h"
#include "app/mgl_item_dispatch.h"
#include "app/info_sink.h"
#include "app/rbf_resolve.h"
#include "app/session_identity.h"
#include "infra/ascii.h"
#include "infra/fixed_str.h"
#include "infra/byte_view.h"
#include "infra/message_sum.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "proto/conf_str.h"
#include "proto/mgl_option.h"
#include "svc/games_home.h"
#include "svc/xml_scan.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace mister::app {

namespace xml = svc::xml;

namespace {

using namespace std::chrono_literals;

struct RbfName {
    std::string_view dir;
    std::string_view stem;
};

[[nodiscard]] RbfName split_rbf(std::string_view want) {
    return RbfName{.dir = infra::dir_or_empty(want), .stem = infra::basename(want)};
}

[[nodiscard]] FixedStr<64, StrFit::Clip> record_safe(std::string_view label) {
    std::string safe{label};
    for (char& c : safe)
        if (c == '"' || c == '\\' || infra::ascii_control(c))
            c = '_';
    FixedStr<64, StrFit::Clip> out{};
    (void)out.assign(safe);
    return out;
}

struct IsFileItem {
    using Result = bool;

    [[nodiscard]] bool on(const MglItem::Load& load, const MglItem::Head&) noexcept {
        return load.slot == proto::FileRowKind::File;
    }

    [[nodiscard]] bool on(const MglItem::Reset&, const MglItem::Head&) noexcept { return false; }

    [[nodiscard]] bool misrouted(const MglItem&) noexcept { return false; }
};

}

MglPump::MglPump(const svc::Vfs& vfs, const os::IClock& clock, Wiring wiring) noexcept
    : vfs_(vfs),
      identity_(wiring.identity),
      conf_cell_(wiring.conf),
      manifest_(wiring.manifest),
      names_(wiring.names),
      clock_(clock),
      info_(wiring.info),
      asks_(wiring.asks),
      diag_(wiring.diag),
      player_(
          MglPlayer::Wiring{.link_tx = wiring.link_tx, .asks = wiring.asks, .names = wiring.names}
      ),
      cell_(wiring.stats) {}

void MglPump::bind_games_paths_() {
    for (MglItemNo i{}; i.below(player_.count()); i = i.next()) {
        const auto load = load_of(player_.item(i));
        if (!load || !load->from_games)
            continue;

        const std::string_view rel = infra::trim_start_matches(load->path.view(), "/");
        const std::size_t cut = std::min(rel.find('/'), rel.size());
        std::string home = svc::games_dir(rel.substr(0, cut), vfs_);
        if (!home.starts_with('/'))
            home = std::string{vfs_.root_path()} + "/" + home;
        home.append(rel.substr(cut));
        player_.set_games_path(i, home);
    }
}

void MglPump::bind_homes() {
    bind_games_paths_();
    const std::optional<SessionIdentity> id = identity_.copy();
    bool bound = id.has_value();
    if (id) {

        const std::string file_home = svc::games_dir(home_name(*id), vfs_);
        const std::string image_home = !id->policy().cue_browse_dir.empty()
            ? svc::games_dir(id->policy().cue_browse_dir, vfs_)
            : file_home;
        bound = player_.set_homes(file_home, image_home);
        player_.set_drives(id->policy().mgl_drives);
    }
    if (bound)
        return;

    stats_.homes_unbound.add();
    diag_.appendf(
        "{\"t\":\"ev\",\"k\":\"MglHomeUnbound\",\"n\":%s}",
        stats_.homes_unbound.text().c_str()
    );
}

CoreScope MglPump::sample_scope() {
    if (conf_cell_.sample_into(conf_scratch_) == 0)
        return {};
    return CoreScope{conf_scratch_.gen};
}

void MglPump::latch_remember_() {
    if (remember_ == MglRemember::Never)
        return;

    if (player_.scope().gen.is_unminted() || conf_scratch_.truncated)
        return;
    const auto table = proto::ItemTable::parse(conf_scratch_.view());
    if (!table)
        return;
    const std::optional<SessionIdentity> id = identity_.copy();
    const RememberedStem stem = id ? id->stem : RememberedStem::of(table->core_name(), {});
    const proto::FileSlots slots = proto::FileSlots::of(*table);
    SlotRemember remember{player_, slots, stem};
    for (MglItemNo i{}; i.below(player_.count()); i = i.next())
        infra::dispatch<MglItemRoutes>(player_.item(i), remember, i);
}

bool MglPump::take_playlist(std::string_view path) noexcept {
    TASTY_SEAT_BODY(MglPump);
    const PublishOnExit publish_on_exit{this};

    (void)latch_.assign(path);

    if (pending_)
        stats_.superseded.add();
    pending_ = true;
    latched_doc_.reset();
    outcomes_.take();
    stats_.routed.add();
    return true;
}

bool MglPump::take_parsed(const Mgl& doc) noexcept {
    TASTY_SEAT_BODY(MglPump);
    const PublishOnExit publish_on_exit{this};
    if (!doc.complete()) {
        stats_.read_failures.add();
        last_error_ = Errc::bad_format;
        return false;
    }
    latched_doc_ = doc;
    outcomes_.take();

    if (pending_)
        stats_.superseded.add();
    pending_ = true;
    stats_.routed.add();
    return true;
}

void MglPump::withdraw() noexcept {
    TASTY_SEAT_BODY(MglPump);
    const PublishOnExit publish_on_exit{this};
    if (pending_) {
        stats_.superseded.add();
        pending_ = false;
        latched_doc_.reset();
        outcomes_.withdraw();
    }
    if (state_ == State::PendingRead)
        abandon(InfoId::None, Errc::cancelled);
    overtaken_ = state_ == State::AwaitingCore;
}

void MglPump::on_core_loaded(CorrelationTag tag, bool mgl_capable) {
    const PublishOnExit publish_on_exit{this};
    check_invariant();

    if (state_ == State::Playing) {
        outcomes_.settle(Errc::cancelled);
        if (!playing_manifest_) {
            abandon(InfoId::CoreLoadFailed, Errc::negotiation);
            return;
        }
        abandon(InfoId::None, Errc::cancelled);
    }
    if (state_ == State::Idle)
        drop_answer_();

    if (!load_tag_ || tag != load_tag_) {
        mount_manifest_(mgl_capable);
        return;
    }
    load_tag_ = kUncaused;
    if (state_ != State::AwaitingCore)
        return;

    if (!mgl_capable) {
        outcomes_.settle(Errc::bad_format);
        abandon(InfoId::None, Errc::negotiation);
        return;
    }
    playing_manifest_ = false;

    if (!armed_doc_) {
        player_.parse(infra::as_text(doc_len_.first_in(std::span<const char>(doc_))), true);
    } else {

        const Mgl& mgl = *armed_doc_;
        player_.adopt(
            infra::make<MglItem>(
                MglItem::Load{.slot = mgl.slot, .index = mgl.index, .path = mgl.path},
                MglItem::Head{.delay_s = mgl.delay_s}
            ),
            MglPlayer::PathBase::Card,
            true
        );
    }
    armed_doc_.reset();
    bind_homes();
    player_.set_scope(sample_scope());
    latch_remember_();
    check_options_(player_.scope());
    if (player_.count() == 0) {

        enter(State::Idle);
        settle_if_played_();
        return;
    }

    IsFileItem is_file;
    for (MglItemNo i{}; i.below(player_.count()); i = i.next())
        if (infra::dispatch<MglItemRoutes>(player_.item(i), is_file))
            stats_.file_items.add();
    player_.arm(clock_);
    busy_since_.reset();
    last_answered_ = {};
    item_error_.reset();
    enter(State::Playing);
    stats_.armed.add();
}

void MglPump::check_options_(CoreScope scope) {
    if (options_.empty() && !options_dropped_)
        return;
    bool missed = options_dropped_;
    if (!scope.gen.is_unminted() && !conf_scratch_.truncated) {
        if (const auto table = proto::ItemTable::parse(conf_scratch_.view())) {
            options_.for_each([&](const proto::MglOptionText& option) {
                const auto edit = proto::place_mgl_option(*table, option);
                if (edit)
                    return;
                missed = true;
                const FixedStr<64, StrFit::Clip> name = record_safe(option.name);
                diag_.appendf(
                    "{\"t\":\"ev\",\"k\":\"MglOptionMissed\",\"name\":\"%s\","
                    "\"why\":%u}",
                    name.c_str(),
                    static_cast<unsigned>(edit.error())
                );
            });
        }
    }
    if (missed)
        option_notice_ = os::Deadline::in(clock_, kOptionNoticeMs);
}

void MglPump::mount_manifest_(bool mgl_capable) {

    if (!mgl_capable || state_ != State::Idle || pending_)
        return;
    const ManifestCell::Sample manifest = manifest_.sample();
    const CoreScope scope = sample_scope();
    if (!manifest || scope.gen.is_unminted() || manifest.value.gen != scope.gen)
        return;
    if (!infra::iends_with(manifest.value.rel.view(), ".mra"))
        return;
    const auto doc = manifest_doc_at(vfs_, manifest.value.rel.view());
    if (!doc)
        return;
    player_.parse_mounts(*doc);
    if (player_.count() == 0)
        return;
    bind_homes();
    player_.set_scope(scope);
    latch_remember_();
    player_.arm(clock_);
    busy_since_.reset();
    last_answered_ = {};
    item_error_.reset();
    playing_manifest_ = true;
    enter(State::Playing);
}

void MglPump::on_session_over(CorrelationTag tag) {
    const PublishOnExit publish_on_exit{this};
    check_invariant();
    if (state_ == State::Playing) {
        outcomes_.settle(Errc::cancelled);
        abandon(playing_manifest_ ? InfoId::None : InfoId::CoreLoadFailed, Errc::core_load);
        return;
    }
    if (state_ == State::Idle)
        drop_answer_();
    if (!load_tag_ || tag != load_tag_)
        return;
    load_tag_ = kUncaused;
    if (state_ == State::AwaitingCore) {
        abandon(InfoId::CoreLoadFailed, Errc::core_load);
    }
}

void MglPump::on_load_waits() noexcept {
    if (state_ == State::AwaitingCore)
        arm_deadline_ = os::Deadline::in(clock_, kArmTimeoutMs);
}

void MglPump::on_request_refused(CorrelationTag tag, Errc why) {
    const PublishOnExit publish_on_exit{this};
    check_invariant();

    if (why == Errc::would_block && (state_ == State::Playing || state_ == State::Idle)) {
        replay_busy_(tag);
        return;
    }
    if (state_ == State::Playing || state_ == State::Idle) {
        on_item_failed(tag, why);
        return;
    }

    if (state_ != State::AwaitingCore)
        return;
    if (!load_tag_ || tag != load_tag_)
        return;
    load_tag_ = kUncaused;

    if (why == Errc::cancelled || overtaken_) {
        abandon(InfoId::None, Errc::cancelled);
        return;
    }

    if (why != Errc::negotiation && why != Errc::would_block) {
        abandon(InfoId::None, why);
        return;
    }
    stats_.load_retries.add();
    if (retries_used_ >= kMaxLoadRetries || retry_deadline_.expired(clock_)) {
        outcomes_.settle(why);
        abandon(InfoId::CoreLoadFailed, Errc::negotiation);
        return;
    }
    ++retries_used_;
    enter(State::PendingRead);
}

void MglPump::on_request_done(CorrelationTag tag) noexcept {
    if (!player_.owns(tag))
        return;
    last_answered_ = tag;
    settle_if_played_();
}

void MglPump::on_item_failed(CorrelationTag tag, Errc why) noexcept {
    if (!player_.owns(tag))
        return;
    if (!item_error_)
        item_error_ = why;
    last_answered_ = tag;
    settle_if_played_();
}

void MglPump::drop_answer_() noexcept {
    outcomes_.settle(Errc::cancelled);
    answer_due_ = os::Deadline::immediate();
}

bool MglPump::unfinished() const noexcept {
    if (pending_ || state_ != State::Idle)
        return true;
    return !answer_due_.expired(clock_);
}

void MglPump::settle_if_played_() noexcept {
    if (state_ != State::Idle)
        return;
    const CorrelationTag last = player_.last_tag();
    if (last && last_answered_ != last)
        return;

    const bool owed = outcomes_.unsettled();

    if (owed || !answer_due_.expired(clock_))
        answer_due_ = last ? os::Deadline::in(clock_, kAnswerTailMs) : os::Deadline::immediate();
    if (!owed)
        return;
    if (!item_error_ && player_.drops() != infra::Tally{})
        item_error_ = Errc::would_block;
    outcomes_.settle(item_error_);
}

void MglPump::replay_busy_(CorrelationTag tag) {
    const bool first = !busy_since_;
    if (first)
        busy_since_ = os::Deadline::in(clock_, kBusyBoundMs);
    if (!first && busy_since_->expired(clock_)) {
        if (!player_.owns(tag))
            return;
        if (state_ == State::Idle)
            stats_.abandoned.add();
        abandon(InfoId::CoreLoadFailed, Errc::timeout);
        return;
    }
    if (!player_.replay_refused(tag, clock_))
        return;
    stats_.busy_replays.add();
    state_ = State::Playing;
    check_invariant();
}

void MglPump::enter(State s) noexcept {

    if (s != State::Playing)
        player_.reset();
    state_ = s;
    check_invariant();
}

void MglPump::check_invariant() const noexcept {
#ifndef NDEBUG
    if ((state_ == State::Playing) != !player_.done()) {
        fatal(
            Error{Errc::negotiation, ERR_SITE(), static_cast<std::uint32_t>(state_)},
            "MglPump: player_ non-Done and state_ == Playing must agree"
        );
    }
#endif
}

void MglPump::serve() noexcept {
    TASTY_SEAT_BODY(MglPump);
    const PublishOnExit publish_on_exit{this};
    check_invariant();

    if (option_notice_ && option_notice_->expired(clock_)) {
        option_notice_.reset();
        last_info_ = InfoId::MglOptionRefused;
        if (info_)
            info_->info(InfoId::MglOptionRefused);
    }

    if (pending_) {
        begin_read();
        return;
    }

    switch (state_) {
        case State::PendingRead:

            if (retry_deadline_.expired(clock_)) {
                abandon(InfoId::CoreLoadFailed, Errc::negotiation);
                return;
            }
            (void)publish_load();
            return;

        case State::AwaitingCore:

            if (arm_deadline_.expired(clock_)) {
                stats_.arm_timeouts.add();
                abandon(InfoId::CoreLoadFailed, Errc::timeout);
            }
            return;

        case State::Playing:
            pump_advance();
            return;

        case State::Idle:
            return;
    }
}

void MglPump::begin_read() {
    pending_ = false;
    const std::string_view path = latch_.view();

    if (state_ != State::Idle)
        stats_.superseded.add();
    outcomes_.begin();
    answer_due_ = os::Deadline::immediate();
    item_error_.reset();
    enter(State::Idle);
    playing_manifest_ = false;

    load_tag_ = kUncaused;
    retries_used_ = 0;
    overtaken_ = false;
    doc_len_ = infra::ByteCount{};
    rbf_.clear();
    want_.clear();
    mgl_facts_.reset();
    options_ = {};
    folder_ = {};
    options_id_ = {};
    options_dropped_ = false;
    option_notice_.reset();

    armed_doc_ = std::move(latched_doc_);
    latched_doc_.reset();
    if (armed_doc_) {
        if (!resolve_and_load(armed_doc_->rbf.view()))
            armed_doc_.reset();
        return;
    }

    if (path.empty()) {
        fail_read_(Errc::bad_format);
        return;
    }

    auto f = vfs_.open(path, svc::OpenMode::ReadWhole);
    if (!f) {
        fail_read_(f.error().code);
        return;
    }
    auto sz = (*f)->size();
    if (!sz || sz->empty() || *sz > proto::FileSize{kMglDocMax}) {

        fail_read_(sz ? Errc::bad_format : sz.error().code);
        return;
    }
    auto got = (*f)->read_at(
        proto::kFileStart,
        infra::affine::first(std::span<std::byte>(std::as_writable_bytes(std::span(doc_))), *sz)
    );
    if (!got || got->empty()) {
        fail_read_(got ? Errc::io : got.error().code);
        return;
    }
    doc_len_ = *got;

    const std::string_view doc = infra::as_text(doc_len_.first_in(std::span<const char>(doc_)));
    mgl_facts_ = mgl_facts_of(doc);
    options_dropped_ = !MglPlayer::parse_options(doc, options_);

    const std::string_view beside = infra::dir_prefix(svc::from_root(path, vfs_));
    if (!beside.starts_with('/'))
        (void)folder_.assign(beside);
    if (!options_.empty() || !folder_.empty())
        options_id_ = last_options_id_ = last_options_id_.next();
    (void)resolve_and_load(xml::rbf_text(doc));
}

bool MglPump::resolve_and_load(std::string_view want) {
    if (want.empty()) {

        stats_.no_rbf.add();
        last_error_ = Errc::not_found;
        outcomes_.settle(Errc::not_found);
        if (info_)
            info_->info(InfoId::CoreNotFound);
        last_info_ = InfoId::CoreNotFound;
        doc_len_ = infra::ByteCount{};
        return false;
    }
    (void)want_.assign(want);

    if (auto r = resolve_rbf(want_.view()); !r) {
        stats_.no_rbf.add();
        last_error_ = r.error().code;
        outcomes_.settle(r.error().code);
        if (info_)
            info_->info(InfoId::CoreNotFound);
        last_info_ = InfoId::CoreNotFound;
        doc_len_ = infra::ByteCount{};
        return false;
    }

    enter(State::PendingRead);
    retry_deadline_ = os::Deadline::in(clock_, kLoadRetryMs);
    (void)publish_load();
    return true;
}

bool MglPump::publish_load() {
    UiRequest::LoadCore req{};

    req.xml = XmlKind::Rbf;
    if (mgl_facts_) {
        req.named_by = XmlKind::Mgl;
        req.setname = mgl_facts_->setname;
        req.setname_same_dir = mgl_facts_->setname_same_dir;
    }
    if (!req.path.assign(rbf_.view())) {
        abandon(InfoId::CoreLoadFailed, Errc::bad_format);
        return false;
    }

    if (!options_id_.none()) {
        if (!asks_.push(
                UiRequest::MglOptions{.id = options_id_, .list = options_, .folder = folder_}
            )) {
            stats_.load_retries.add();
            return false;
        }
        req.options = options_id_;
    }

    const CorrelationTag tag = asks_.push(req);
    if (!tag) {
        stats_.load_retries.add();
        return false;
    }
    if (!armed_doc_)
        asks_.core_named_by(latch_.view());
    stats_.loads.add();
    load_tag_ = tag;
    enter(State::AwaitingCore);
    arm_deadline_ = os::Deadline::in(clock_, kArmTimeoutMs);
    return true;
}

bool MglPump::reset_waits_() noexcept {
    const CorrelationTag last = player_.last_tag();
    if (!last
        || last_answered_ == last
        || player_.state() != MglState::Dispatching
        || !reset_of(player_.item(player_.current()))) {
        reset_bound_.reset();
        return false;
    }
    if (!reset_bound_)
        reset_bound_ = os::Deadline::in(clock_, kAnswerBoundMs);
    return !reset_bound_->expired(clock_);
}

void MglPump::pump_advance() {

    for (unsigned i = 0; i < kAdvanceCap; ++i) {
        if (reset_waits_())
            return;
        const MglState before = player_.state();
        const MglItemNo before_item = player_.current();
        const infra::Tally before_pub = player_.publishes();
        const infra::Tally before_drop = player_.drops();
        const infra::Tally before_saved = player_.remembered();
        const infra::Tally before_unsaved = player_.remember_failures();
        auto r = player_.advance(clock_);
        stats_.publishes.add(player_.publishes().since(before_pub));
        stats_.item_drops.add(player_.drops().since(before_drop));
        stats_.paths_remembered.add(player_.remembered().since(before_saved));
        stats_.remember_failures.add(player_.remember_failures().since(before_unsaved));
        if (!r) {

            abandon(InfoId::CoreLoadFailed, r.error().code);
            return;
        }
        if (player_.done()) {
            state_ = State::Idle;
            answer_due_ = os::Deadline::in(clock_, kAnswerBoundMs);
            check_invariant();
            settle_if_played_();
            return;
        }
        if (player_.publishes() != before_pub || player_.drops() != before_drop) {
            return;
        }
        if (player_.state() == before && player_.current() == before_item) {
            return;
        }
    }
}

void MglPump::abandon(InfoId id, Errc code) {
    if (state_ == State::Playing || state_ == State::AwaitingCore) {
        stats_.abandoned.add();
    }
    enter(State::Idle);
    outcomes_.settle(code);
    answer_due_ = os::Deadline::immediate();

    load_tag_ = kUncaused;
    doc_len_ = infra::ByteCount{};
    armed_doc_.reset();
    option_notice_.reset();
    last_error_ = code;
    if (id != InfoId::None) {
        last_info_ = id;
        if (info_)
            info_->info(id);
    }

    diag_.appendf(
        "{\"t\":\"ev\",\"k\":\"MglAbandoned\","
        "\"err\":%u,\"info\":%u,\"ab\":%s,\"fi\":%s}",
        static_cast<unsigned>(code),
        static_cast<unsigned>(id),
        stats_.abandoned.text().c_str(),
        stats_.file_items.text().c_str()
    );
}

void MglPump::fail_read_(Errc code) noexcept {
    stats_.read_failures.add();
    outcomes_.settle(code);
    last_error_ = code;
    if (info_)
        info_->info(InfoId::CoreLoadFailed);
    last_info_ = InfoId::CoreLoadFailed;
}

Ex<void> MglPump::resolve_rbf(std::string_view want) {
    const auto [dir, stem] = split_rbf(want);

    auto found = resolve_rbf_name(vfs_, dir, stem, false);
    if (!found)
        return std::unexpected(found.error());
    const std::string_view best = *found;

    rbf_.clear();
    if (!dir.empty()) {
        (void)rbf_.assign(dir);
        (void)rbf_.append("/");
    }
    (void)rbf_.append(best);
    return {};
}

}
