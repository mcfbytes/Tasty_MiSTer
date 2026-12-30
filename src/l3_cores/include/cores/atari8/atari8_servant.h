// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

#include "cores/atari8/atari8_disks.h"
#include "cores/atari8/atari8_machine.h"
#include "cores/atari8/atari8_sequencer.h"
#include "cores/atari8/atari8_status.h"
#include "cores/atari8/cart_slot.h"
#include "cores/atari8/cart_write_back.h"
#include "cores/atari8/cas_feed.h"
#include "cores/load_choice.h"
#include "cores/mailbox_servant.h"
#include "infra/percent.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "proto/mailbox_act.h"
#include "proto/mailbox_result.h"
#include "proto/mailbox_select.h"
#include "proto/types.h"
#include "proto/user_io/poll_frame.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores::atari8 {

class Atari8Servant final : public IMailboxServant {
    TASTY_SEAT_RESIDENT(Pcm);

public:
    struct Wiring {
        Atari8Machine machine;
        const svc::Vfs& vfs;
        const os::IClock& clock;
    };

    explicit Atari8Servant(const Wiring& w) noexcept;

    [[nodiscard]] proto::MailboxAct serve(
        proto::MailboxSelectIndex select,
        const proto::user_io::PollFrame& frame,
        ActBytes bytes,
        BulkBytes bulk
    ) noexcept override;
    [[nodiscard]] proto::MailboxAct settle(
        const proto::MailboxResult& result,
        ActBytes bytes,
        BulkBytes bulk
    ) noexcept override;
    void begin_core() noexcept override;

    void rebind(std::string_view stem, bool present) noexcept override;

    void refill_one() noexcept override { TASTY_SEAT_BODY(Atari8Servant); }

    [[nodiscard]] bool rest() const noexcept override {
        TASTY_SEAT_BODY(Atari8Servant);
        return true;
    }

    void release() noexcept override;

    void opening(proto::WideIoIndex index) override;
    void withdrawn(proto::WideIoIndex index) override;
    void loaded(proto::WideIoIndex index, LoadChoice choice, std::string_view path) override;
    void unloaded(proto::WideIoIndex index) override;
    void mounted(proto::IoIndex index, std::string_view path) override;
    [[nodiscard]] bool settled_down() const noexcept override;
    [[nodiscard]] std::optional<infra::Percent> save_in_hand() const noexcept override;
    [[nodiscard]] ServantNotice take_notice() noexcept override;
    [[nodiscard]] infra::Tally saves_failed() const noexcept override;
    [[nodiscard]] std::optional<TapeProgress> tape_progress() const noexcept override;

    [[nodiscard]] const Atari8Sequencer& sequencer() const noexcept { return sequencer_; }

    [[nodiscard]] const CartWriteBack& carts() const noexcept { return carts_; }

    [[nodiscard]] const CasFeed& tape() const noexcept { return tape_; }

private:
    enum class Part : std::uint8_t { Sequencer, Disks, Carts, Tape };

    struct Note {
        enum class Kind : std::uint8_t { Opening, Loaded, Unloaded, Mounted };
        Kind kind;
        proto::WideIoIndex index;
        LoadChoice choice{};
        std::string path{};
    };

    [[nodiscard]] bool at_rest_() const noexcept;
    [[nodiscard]] bool may_carry_out_(const Note& note) const noexcept;
    void take_up_notes_();
    void carry_out_(const Note& note);
    void cart_opening_(CartSlot slot) noexcept;
    void cart_loaded_(CartSlot slot, const Note& note);
    void cart_unloaded_(CartSlot slot) noexcept;
    void image_mounted_(const Note& note);

    [[nodiscard]] std::optional<CartWriteBack::Held> held_of_(const Note& note) const;

    void deselect_carts_() noexcept;

    [[nodiscard]] proto::MailboxAct compose_(ActBytes bytes) noexcept;
    [[nodiscard]] proto::MailboxAct sent_(Part part, const proto::MailboxAct& act) noexcept;

    [[nodiscard]] proto::MailboxAct carts_or_tape_(
        ActBytes bytes,
        proto::MailboxAct::NotBefore now
    ) noexcept;

    Atari8Machine machine_;
    const svc::Vfs& vfs_;
    const os::IClock& clock_;
    Atari8Sequencer sequencer_;
    std::optional<Atari8Disks> disks_{};
    CartWriteBack carts_{};
    CasFeed tape_{};
    FixedStr<28, StrFit::Clip> tape_name_{};
    Atari8Status status_{};
    std::optional<Part> in_flight_{};
    bool carts_turn_ = false;
    std::deque<Note> notes_{};
};

}
