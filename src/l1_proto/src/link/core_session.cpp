// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/prelude.h"
#include "proto/link/core_session.h"
#include "proto/link/link_line.h"
#include "proto/link/spi_frame.h"
#include "proto/link/wire.h"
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

Ex<void> CoreSession::fail(Wire& wire, Error e) {
    abandon_configure(wire);
    (void)advance(SessionStep::Fatal);
    return std::unexpected(e);
}

void CoreSession::memsz_at_(Wire& wire, MemSizePost at) noexcept {
    memsz_post_ = at;
    if (at == MemSizePost::None) {
        wire.line().settled(LinkLine::Word::MemorySize);
    } else {
        wire.line().hold(LinkLine::Word::MemorySize);
    }
}

Ex<CoreType> CoreSession::accept_identity(Wire& wire, const Ex<hal::CoreTypeByte>& id) {

    if (const auto g = gate_(SessionStep::Identity); !g) {
        const Error e = g.error();
        (void)fail(wire, e);
        return std::unexpected(e);
    }

    if (!id) {
        (void)fail(wire, id.error());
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

Ex<void> CoreSession::set_memory_size(Wire& wire, MemSizeCookie cookie) {
    if (memsz_post_ != MemSizePost::None)
        return fail(wire, Error{Errc::would_block, ERR_SITE(), 0});
    if (const auto g = gate_(SessionStep::MemorySize); !g)
        return fail(wire, g.error());

    if (type_ != CoreType::EightBit) {
        return fail(wire, Error{Errc::negotiation, ERR_SITE(), 1});
    }

    wire.port().select(hal::ChipSelect::Io);
    auto op = wire.port().transfer_or_post(word(UioOp::SetMemSz));
    if (!op) {
        wire.port().deselect();
        return fail(wire, op.error());
    }
    if (!*op) {
        memsz_at_(wire, MemSizePost::Opcode);
        return {};
    }

    auto data = wire.port().transfer_or_post(cookie.word());
    if (!data) {
        wire.port().deselect();
        return fail(wire, data.error());
    }
    if (!*data) {
        memsz_at_(wire, MemSizePost::Cookie);
        return {};
    }
    wire.port().deselect();
    if (const auto a = advance(SessionStep::MemorySize); !a)
        return fail(wire, a.error());
    return {};
}

void CoreSession::abandon_configure(Wire& wire) noexcept {
    if (memsz_post_ == MemSizePost::None)
        return;
    memsz_at_(wire, MemSizePost::None);
    wire.port().abandon_post();
    wire.port().deselect();
}

Ex<bool> CoreSession::settle_configure(Wire& wire) {
    if (memsz_post_ == MemSizePost::None) {
        const Error e{Errc::negotiation, ERR_SITE(), 0};
        (void)fail(wire, e);
        return std::unexpected(e);
    }
    auto done = wire.port().posted_done();
    if (!done) {
        (void)fail(wire, done.error());
        return std::unexpected(done.error());
    }

    if (!*done)
        return false;

    if (memsz_post_ == MemSizePost::Opcode) {
        memsz_at_(wire, MemSizePost::None);
        auto data = wire.port().transfer_or_post(cookie_.word());
        if (!data) {
            wire.port().deselect();
            (void)fail(wire, data.error());
            return std::unexpected(data.error());
        }
        if (!*data) {
            memsz_at_(wire, MemSizePost::Cookie);
            return false;
        }
    }
    memsz_at_(wire, MemSizePost::None);
    wire.port().deselect();
    if (const auto a = advance(SessionStep::MemorySize); !a) {
        (void)fail(wire, a.error());
        return std::unexpected(a.error());
    }
    if (auto r = assert_reset(wire); !r)
        return std::unexpected(r.error());
    return true;
}

Ex<void> CoreSession::flush_status(Wire& wire) {
    if (suppress_status_wire_)
        return {};
    SpiFrame own{wire.port()};
    return status_.flush(wire, frames_ ? frames_->frame(own) : own);
}

void CoreSession::stage(const StatusEdit& edit) noexcept {
    status_.write(edit);
}

Ex<void> CoreSession::apply(Wire& wire, const StatusEdit& edit) {
    status_.write(edit);
    return flush_status(wire);
}

void CoreSession::post(Wire& wire, const StatusEdit& edit) noexcept {
    if (!apply(wire, edit))
        deferred_bursts_.add();
}

Ex<void> CoreSession::pulse(Wire& wire, StatusBit bit) {
    if (auto r = apply(wire, StatusEdit::bit(bit, true)); !r)
        return r;
    return apply(wire, StatusEdit::bit(bit, false));
}

Ex<void> CoreSession::adopt_from_core(Wire& wire, const StatusWord& core) {

    const StatusWord echo = StatusEdit::bit(kResetBit, false).over(core);
    status_.adopt(echo);
    return flush_status(wire);
}

Ex<void> CoreSession::flush_owed(Wire& wire) {
    if (!status_.dirty())
        return {};
    return flush_status(wire);
}

Ex<void> CoreSession::assert_reset(Wire& wire) {

    if (const auto g = gate_(SessionStep::ResetAssert); !g)
        return fail(wire, g.error());
    if (auto r = apply(wire, StatusEdit::bit(kResetBit, true)); !r)
        return fail(wire, r.error());
    if (const auto a = advance(SessionStep::ResetAssert); !a)
        return fail(wire, a.error());
    return {};
}

bool CoreSession::conf_str_window_open() const noexcept {
    if (conf_str_type_closed_())
        return false;
    return can_advance_(SessionStep::ConfStrWindow);
}

Ex<void> CoreSession::accept_conf_str(Wire& wire, const Ex<std::span<const std::uint8_t>>& body) {

    if (const auto g = gate_(SessionStep::ConfStr); !g)
        return fail(wire, g.error());
    if (!body)
        return fail(wire, body.error());
    if (const auto a = advance(SessionStep::ConfStr); !a)
        return fail(wire, a.error());
    return {};
}

Ex<void> CoreSession::load_saved_config(Wire& wire) {

    if (const auto g = gate_(SessionStep::SavedConfig); !g)
        return fail(wire, g.error());

    if (type_ != CoreType::EightBit) {
        return fail(wire, Error{Errc::negotiation, ERR_SITE(), 1});
    }

    if (auto r = apply(wire, StatusEdit::bit(kResetBit, true)); !r)
        return fail(wire, r.error());
    return {};
}

Ex<void> CoreSession::send_rtc_image(Wire& wire, const RtcImage& image) {

    if (const auto g = gate_(SessionStep::RtcImage); !g)
        return fail(wire, g.error());
    if (type_ != CoreType::EightBit) {
        return fail(wire, Error{Errc::negotiation, ERR_SITE(), 1});
    }

    SpiFrame own{wire.port()};
    return send_rtc_frames_(wire, frames_ ? frames_->frame(own) : own, image);
}

Ex<void> CoreSession::send_rtc_frames_(Wire& wire, ILinkFrame& frame, const RtcImage& image) {
    if (auto r = frame.begin(UioOp::Rtc); !r)
        return fail(wire, r.error());
    for (const hal::LinkWord w : image.rtc_words()) {
        if (auto r = frame.word(w); !r)
            return fail(wire, r.error());
    }
    if (auto r = frame.end(); !r)
        return fail(wire, r.error());

    if (auto r = frame.begin(UioOp::Timestamp); !r)
        return fail(wire, r.error());
    for (const hal::LinkWord w : image.stamp_words()) {
        if (auto r = frame.word(w); !r)
            return fail(wire, r.error());
    }
    if (auto r = frame.end(); !r)
        return fail(wire, r.error());
    return {};
}

Ex<void> CoreSession::release_reset(Wire& wire) {
    if (const auto g = gate_(SessionStep::ReleaseReset); !g)
        return fail(wire, g.error());

    if (type_ == CoreType::Unknown) {
        return fail(wire, Error{Errc::negotiation, ERR_SITE(), 1});
    }
    stage(StatusEdit::bit(kResetBit, false));

    if (type_ == CoreType::EightBit) {
        if (auto r = flush_status(wire); !r) {

            stage(StatusEdit::bit(kResetBit, true));
            return fail(wire, r.error());
        }
    }
    if (const auto a = advance(SessionStep::ReleaseReset); !a)
        return fail(wire, a.error());
    return {};
}

Ex<void> CoreSession::run_held(Wire& wire) {
    if (const auto g = gate_(SessionStep::ReleaseReset); !g)
        return fail(wire, g.error());

    if (type_ != CoreType::EightBit)
        return fail(wire, Error{Errc::negotiation, ERR_SITE(), 1});
    if (const auto a = advance(SessionStep::ReleaseReset); !a)
        return fail(wire, a.error());
    return {};
}

Ex<void> CoreSession::configure_after_identity(Wire& wire) {
    if (const auto g = gate_(SessionStep::MemorySize); !g)
        return fail(wire, g.error());

    if (type_ != CoreType::EightBit)
        return {};
    if (auto r = set_memory_size(wire, cookie_); !r)
        return r;

    if (memsz_post_ != MemSizePost::None)
        return {};
    return assert_reset(wire);
}

bool CoreSession::negotiating() const noexcept {
    return phase_ == SessionPhase::Identified
        || phase_ == SessionPhase::MemSized
        || phase_ == SessionPhase::HeldInReset
        || phase_ == SessionPhase::ConfStrRead;
}

}
