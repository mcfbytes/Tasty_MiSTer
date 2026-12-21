// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/prelude.h"
#include "proto/link/core_session.h"
#include "proto/link/spi_frame.h"
#include "proto/uio_opcodes.h"

#include <array>
#include <optional>
#include <span>

namespace mister::proto::link {

std::optional<SessionPhase> CoreSession::next_phase_(
    SessionPhase from,
    CoreSession::SessionStep step
) noexcept {
    static constexpr auto kTable = [] {
        std::array<
            std::array<std::optional<SessionPhase>, static_cast<std::size_t>(SessionStep::kCount)>,
            static_cast<std::size_t>(SessionPhase::Failed) + 1>
            t{};
        const auto put = [&t](SessionPhase p, SessionStep s, SessionPhase next) {
            t[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)] = next;
        };
        put(SessionPhase::Start, SessionStep::Identity, SessionPhase::Identified);
        put(SessionPhase::Identified, SessionStep::MemorySize, SessionPhase::MemSized);
        put(SessionPhase::MemSized, SessionStep::ResetAssert, SessionPhase::HeldInReset);
        put(SessionPhase::HeldInReset, SessionStep::ConfStrWindow, SessionPhase::ConfStrRead);
        put(SessionPhase::Identified, SessionStep::ConfStrWindow, SessionPhase::ConfStrRead);
        put(SessionPhase::HeldInReset, SessionStep::ConfStr, SessionPhase::ConfStrRead);
        put(SessionPhase::Identified, SessionStep::ConfStr, SessionPhase::ConfStrRead);
        put(SessionPhase::ConfStrRead, SessionStep::ConfStr, SessionPhase::ConfStrRead);
        put(SessionPhase::Running, SessionStep::ConfStr, SessionPhase::Running);
        put(SessionPhase::ConfStrRead, SessionStep::SavedConfig, SessionPhase::ConfStrRead);
        put(SessionPhase::ConfStrRead, SessionStep::RtcImage, SessionPhase::ConfStrRead);
        put(SessionPhase::Running, SessionStep::RtcImage, SessionPhase::Running);
        put(SessionPhase::ConfStrRead, SessionStep::ReleaseReset, SessionPhase::Running);

        for (const SessionPhase p :
             {SessionPhase::Detached,
              SessionPhase::Start,
              SessionPhase::Identified,
              SessionPhase::MemSized,
              SessionPhase::HeldInReset,
              SessionPhase::ConfStrRead,
              SessionPhase::Running,
              SessionPhase::Failed}) {
            put(p, SessionStep::Fatal, SessionPhase::Failed);
        }
        return t;
    }();
    return kTable[static_cast<std::size_t>(from)][static_cast<std::size_t>(step)];
}

bool CoreSession::can_advance_(CoreSession::SessionStep step) const noexcept {
    return next_phase_(phase_, step).has_value();
}

Ex<void> CoreSession::refused_() {
    refused_steps_.add();
    return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
}

Ex<void> CoreSession::advance(CoreSession::SessionStep step) {
    const auto next = next_phase_(phase_, step);
    if (!next)
        return refused_();
    phase_ = *next;
    return {};
}

Ex<void> CoreSession::gate_(CoreSession::SessionStep step) {
    if (step == SessionStep::ConfStr && conf_str_type_closed_())
        return refused_();
    if (can_advance_(step))
        return {};
    return refused_();
}

Ex<void> CoreSession::fail(Error e) {
    abandon_configure();
    (void)advance(SessionStep::Fatal);
    return std::unexpected(e);
}

Ex<CoreType> CoreSession::accept_identity(const Ex<hal::CoreTypeByte>& id) {

    if (const auto g = gate_(SessionStep::Identity); !g) {
        const Error e = g.error();
        (void)fail(e);
        return std::unexpected(e);
    }

    if (!id) {
        (void)fail(id.error());
        return std::unexpected(id.error());
    }

    dual_sdram_ = id->dual_sdram();
    type_ = fold_core_type(*id);
    terms_ = SessionTerms::of(type_);

    caps_ = signals_->latch_capabilities();
    if (type_ == CoreType::Unknown) {
        caps_.width = hal::Width::Byte;
        caps_.io_version = hal::IoVersion{0};
    }

    if (const auto a = advance(SessionStep::Identity); !a)
        return std::unexpected(a.error());
    return type_;
}

Ex<void> CoreSession::set_memory_size(MemSizeCookie cookie) {
    if (memsz_post_ != MemSizePost::None)
        return fail(Error{Errc::would_block, ERR_SITE(), 0});
    if (const auto g = gate_(SessionStep::MemorySize); !g)
        return fail(g.error());

    if (type_ != CoreType::EightBit) {
        return fail(Error{Errc::negotiation, ERR_SITE(), 1});
    }

    link_->select(hal::ChipSelect::Io);
    auto op = link_->transfer_or_post(word(UioOp::SetMemSz));
    if (!op) {
        link_->deselect();
        return fail(op.error());
    }
    if (!*op) {
        memsz_post_ = MemSizePost::Opcode;
        return {};
    }

    auto data = link_->transfer_or_post(cookie.word());
    if (!data) {
        link_->deselect();
        return fail(data.error());
    }
    if (!*data) {
        memsz_post_ = MemSizePost::Cookie;
        return {};
    }
    link_->deselect();
    if (const auto a = advance(SessionStep::MemorySize); !a)
        return fail(a.error());
    return {};
}

void CoreSession::abandon_configure() noexcept {
    if (memsz_post_ == MemSizePost::None)
        return;
    memsz_post_ = MemSizePost::None;
    link_->abandon_post();
    link_->deselect();
}

Ex<bool> CoreSession::settle_configure() {
    if (memsz_post_ == MemSizePost::None) {
        const Error e{Errc::negotiation, ERR_SITE(), 0};
        (void)fail(e);
        return std::unexpected(e);
    }
    auto done = link_->posted_done();
    if (!done) {
        (void)fail(done.error());
        return std::unexpected(done.error());
    }

    if (!*done)
        return false;

    if (memsz_post_ == MemSizePost::Opcode) {
        memsz_post_ = MemSizePost::None;
        auto data = link_->transfer_or_post(cookie_.word());
        if (!data) {
            link_->deselect();
            (void)fail(data.error());
            return std::unexpected(data.error());
        }
        if (!*data) {
            memsz_post_ = MemSizePost::Cookie;
            return false;
        }
    }
    memsz_post_ = MemSizePost::None;
    link_->deselect();
    if (const auto a = advance(SessionStep::MemorySize); !a) {
        (void)fail(a.error());
        return std::unexpected(a.error());
    }
    if (auto r = assert_reset(); !r)
        return std::unexpected(r.error());
    return true;
}

Ex<void> CoreSession::flush_status() {
    if (suppress_status_wire_)
        return {};
    if (frames_ && frames_->off_link())
        return status_.flush(frames_->frame());
    SpiFrame frame{*link_};
    return status_.flush(frame);
}

void CoreSession::stage(const StatusEdit& edit) noexcept {
    status_.write(edit);
}

Ex<void> CoreSession::apply(const StatusEdit& edit) {
    status_.write(edit);
    return flush_status();
}

void CoreSession::post(const StatusEdit& edit) noexcept {
    if (!apply(edit))
        deferred_bursts_.add();
}

Ex<void> CoreSession::pulse(StatusBit bit) {
    if (auto r = apply(StatusEdit::bit(bit, true)); !r)
        return r;
    return apply(StatusEdit::bit(bit, false));
}

Ex<void> CoreSession::adopt_from_core(const StatusWord& core) {

    const StatusWord echo = StatusEdit::bit(kResetBit, false).over(core);
    status_.adopt(echo);
    return flush_status();
}

Ex<void> CoreSession::flush_owed() {
    if (!status_.dirty())
        return {};
    return flush_status();
}

Ex<void> CoreSession::assert_reset() {

    if (const auto g = gate_(SessionStep::ResetAssert); !g)
        return fail(g.error());
    if (auto r = apply(StatusEdit::bit(kResetBit, true)); !r)
        return fail(r.error());
    if (const auto a = advance(SessionStep::ResetAssert); !a)
        return fail(a.error());
    return {};
}

bool CoreSession::conf_str_window_open() const noexcept {
    if (conf_str_type_closed_())
        return false;
    return can_advance_(SessionStep::ConfStrWindow);
}

Ex<void> CoreSession::accept_conf_str(const Ex<std::span<const std::uint8_t>>& body) {

    if (const auto g = gate_(SessionStep::ConfStr); !g)
        return fail(g.error());
    if (!body)
        return fail(body.error());
    if (const auto a = advance(SessionStep::ConfStr); !a)
        return fail(a.error());
    return {};
}

Ex<void> CoreSession::load_saved_config() {

    if (const auto g = gate_(SessionStep::SavedConfig); !g)
        return fail(g.error());

    if (type_ != CoreType::EightBit) {
        return fail(Error{Errc::negotiation, ERR_SITE(), 1});
    }

    if (auto r = apply(StatusEdit::bit(kResetBit, true)); !r)
        return fail(r.error());
    return {};
}

Ex<void> CoreSession::send_rtc_image(const RtcImage& image) {

    if (const auto g = gate_(SessionStep::RtcImage); !g)
        return fail(g.error());
    if (type_ != CoreType::EightBit) {
        return fail(Error{Errc::negotiation, ERR_SITE(), 1});
    }

    if (frames_ && frames_->off_link())
        return send_rtc_frames_(frames_->frame(), image);
    SpiFrame frame{*link_};
    return send_rtc_frames_(frame, image);
}

Ex<void> CoreSession::send_rtc_frames_(ILinkFrame& frame, const RtcImage& image) {
    if (auto r = frame.begin(UioOp::Rtc); !r)
        return fail(r.error());
    for (const hal::LinkWord w : image.rtc_words()) {
        if (auto r = frame.word(w); !r)
            return fail(r.error());
    }
    if (auto r = frame.end(); !r)
        return fail(r.error());

    if (auto r = frame.begin(UioOp::Timestamp); !r)
        return fail(r.error());
    for (const hal::LinkWord w : image.stamp_words()) {
        if (auto r = frame.word(w); !r)
            return fail(r.error());
    }
    if (auto r = frame.end(); !r)
        return fail(r.error());
    return {};
}

Ex<void> CoreSession::release_reset() {
    if (const auto g = gate_(SessionStep::ReleaseReset); !g)
        return fail(g.error());

    if (type_ == CoreType::Unknown) {
        return fail(Error{Errc::negotiation, ERR_SITE(), 1});
    }
    stage(StatusEdit::bit(kResetBit, false));

    if (type_ == CoreType::EightBit) {
        if (auto r = flush_status(); !r) {

            stage(StatusEdit::bit(kResetBit, true));
            return fail(r.error());
        }
    }
    if (const auto a = advance(SessionStep::ReleaseReset); !a)
        return fail(a.error());
    return {};
}

Ex<void> CoreSession::configure_after_identity() {
    if (const auto g = gate_(SessionStep::MemorySize); !g)
        return fail(g.error());

    if (type_ != CoreType::EightBit)
        return {};
    if (auto r = set_memory_size(cookie_); !r)
        return r;

    if (memsz_post_ != MemSizePost::None)
        return {};
    return assert_reset();
}

bool CoreSession::negotiating() const noexcept {
    return phase_ == SessionPhase::Identified
        || phase_ == SessionPhase::MemSized
        || phase_ == SessionPhase::HeldInReset
        || phase_ == SessionPhase::ConfStrRead;
}

}
