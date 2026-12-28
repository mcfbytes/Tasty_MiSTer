// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "app/cheat_catalog_cell.h"
#include "app/cheat_store.h"
#include "app/conf_str_cell.h"
#include "app/config_slot_cell.h"
#include "app/dip_cell.h"
#include "app/game_id.h"
#include "app/option_cell.h"
#include "app/tx_digest_cell.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/item_table.h"
#include "proto/status_cell.h"
#include "svc/types.h"
#include "ui/status_view.h"
#include "infra/tally.h"

namespace mister::app {
class IdentityLatch;
}

namespace mister::ui {

class CoreCellMirror final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        const app::ConfStrCell& conf_str;
        const proto::StatusCell& status;
        const app::DipLabelsCell& dip_labels;
        const app::DipChoicesCell& dip_choices;
        const app::OptionCell& option;
        const app::ConfigSlotCell& config_slot;
        const app::TxDigestCell& tx_digest;
        const app::CheatCatalogCell& cheat_catalog;
        app::CheatStore& cheats;
        const app::IdentityLatch& identity;
        const app::GameIdCell& game_id;
    };

    explicit CoreCellMirror(const Wiring& w) noexcept
        : conf_cell_(w.conf_str),
          status_cell_(w.status),
          dip_labels_cell_(w.dip_labels),
          dip_choices_cell_(w.dip_choices),
          option_cell_(w.option),
          config_slot_cell_(w.config_slot),
          tx_digest_cell_(w.tx_digest),
          cheat_catalog_cell_(w.cheat_catalog),
          cheats_(w.cheats),
          identity_(w.identity),
          game_id_cell_(w.game_id) {}

    struct Changed {
        std::optional<proto::ItemTable> table{};
        bool repaint = false;
    };

    [[nodiscard]] Changed sync();

    [[nodiscard]] bool pending() const noexcept;

    void forget() noexcept;

    class Interleave {
    public:
        virtual ~Interleave() = default;
        Interleave(const Interleave&) = delete;
        Interleave& operator=(const Interleave&) = delete;
        virtual void before_digest_read() = 0;

    protected:
        Interleave() = default;
    };

    void pin_interleave(infra::OptRef<Interleave> seam) noexcept { interleave_ = seam; }

    [[nodiscard]] bool set_status_words(StatusView s) noexcept;

    const StatusView& status_words() const noexcept { return status_words_; }

    const app::DipTable& dip_table() const noexcept { return dip_table_; }

    const app::OptionTable& option_table() const noexcept { return option_scratch_; }

    const app::ConfigSlotTable& config_slot_table() const noexcept { return config_slot_scratch_; }

    proto::BindGeneration conf_gen() const noexcept { return conf_gen_; }

    [[nodiscard]] std::string disc_serial(std::string_view path) const;

    [[nodiscard]] svc::Crc32 content_crc(std::string_view path) const noexcept;

    bool savestate_declared() const noexcept { return savestate_declared_; }

    std::uint32_t cell_refusals() const noexcept {
        return conf_cell_.refusals() + status_cell_.refusals();
    }

    infra::Tally conf_reparses() const noexcept { return conf_reparses_; }

    infra::Tally conf_failures() const noexcept { return conf_failures_; }

    infra::Tally conf_truncations() const noexcept { return conf_truncations_; }

    infra::Tally status_reads() const noexcept { return status_reads_; }

    infra::Tally cheat_opens() const noexcept { return cheat_opens_; }

    infra::Tally cheat_open_failures() const noexcept { return cheat_open_failures_; }

private:
    [[nodiscard]] bool read_conf_(Changed& out);

    [[nodiscard]] bool sync_cheats_(Changed& out);

    [[nodiscard]] bool sync_dips_();

    const app::ConfStrCell& conf_cell_;
    const proto::StatusCell& status_cell_;
    const app::DipLabelsCell& dip_labels_cell_;
    const app::DipChoicesCell& dip_choices_cell_;
    const app::OptionCell& option_cell_;
    const app::ConfigSlotCell& config_slot_cell_;
    const app::TxDigestCell& tx_digest_cell_;
    const app::CheatCatalogCell& cheat_catalog_cell_;
    app::CheatStore& cheats_;
    const app::IdentityLatch& identity_;
    const app::GameIdCell& game_id_cell_;
    StatusView status_words_{};
    bool savestate_declared_ = false;
    app::ConfStrCell::Reader conf_reader_{};
    proto::StatusCell::Reader status_reader_{};
    app::DipLabelsCell::Reader dip_labels_reader_{};
    app::DipChoicesCell::Reader dip_choices_reader_{};
    app::DipTable dip_table_{};

    app::DipChoices dip_choices_scratch_{};
    bool dip_choices_pending_ = false;
    app::OptionCell::Reader option_reader_{};
    app::OptionTable option_scratch_{};
    app::ConfigSlotCell::Reader config_slot_reader_{};
    app::ConfigSlotTable config_slot_scratch_{};
    app::TxDigestCell::Reader tx_digest_reader_{};
    app::CheatCatalogCell::Reader cheat_catalog_reader_{};
    app::TxDigest tx_digest_scratch_{};
    app::CheatCatalog cheat_catalog_scratch_{};
    app::ConfStrText conf_scratch_{};
    proto::BindGeneration conf_gen_{};

    infra::OptRef<Interleave> interleave_{};
    proto::StatusWord status_scratch_{};
    infra::Tally cheat_opens_{};
    infra::Tally cheat_open_failures_{};
    infra::Tally conf_reparses_{};
    infra::Tally conf_failures_{};
    infra::Tally conf_truncations_{};
    infra::Tally status_reads_{};
};

}
