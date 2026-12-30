// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/cheat_catalog_cell.h"
#include "app/conf_str_cell.h"
#include "app/core_name.h"
#include "app/core_scope.h"
#include "app/intern_exact.h"
#include "app/link_rx_channel.h"
#include "app/link_tx_channel.h"
#include "app/mgl_options.h"
#include "app/mra_facts.h"
#include "app/path_text.h"
#include "app/bitstream_resolve.h"
#include "app/remembered_path.h"
#include "app/ui_request.h"
#include "app/xml_kind.h"
#include "cores/tas/ram_image_recipe.h"
#include "cores/cart_save.h"
#include "cores/core_folders.h"
#include "cores/save_probe_rows.h"
#include "hal/lw_presence.h"
#include "hal/ocram_presence.h"
#include "hal/fpga_aperture.h"
#include "infra/byte_view.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/conf_str.h"
#include "proto/link_event.h"
#include "proto/save_trigger.h"
#include "proto/session_terms.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "svc/vfs.h"

namespace mister::cores {
struct CoreFactory;
struct CoreProfile;
}

namespace mister::app {

inline constexpr proto::FileSize kManifestDocMax{16u << 20};

class NegotiatedCore final {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Tally {
        infra::Tally conf_str_parse_refusals{};
    };

    struct SaveProbe {
        proto::SaveTrigger trigger;
        cores::SaveProbeRow row;
    };

    NegotiatedCore(
        const LinkRxChannel<SeatTag::Main>& rx,
        ConfStrCell& conf_str_cell,
        const svc::Vfs& vfs
    ) noexcept
        : rx_(rx),
          conf_str_cell_(conf_str_cell),
          vfs_(vfs) {}

    NegotiatedCore(const NegotiatedCore&) = delete;
    NegotiatedCore& operator=(const NegotiatedCore&) = delete;

    [[nodiscard]] Ex<std::reference_wrapper<const proto::ConfStr>> accept(
        const proto::LinkEvent::ConfStr& c,
        const hal::FpgaAperture& aperture
    ) {
        TASTY_SEAT_BODY(NegotiatedCore);

        std::string raw;
        if (c.chunk0 != proto::RxSlabId::kNone) {
            const auto bytes = rx_.bytes(c.chunk0);
            raw.append(infra::as_text(bytes));
        }
        if (c.chunks == 2) {
            const auto bytes = rx_.bytes(c.chunk1);
            raw.append(infra::as_text(bytes));
        }

        ConfStrText body{};
        body.truncated = c.read == proto::LinkEvent::ConfStrRead::Truncated;
        body.gen = c.bind_gen;
        (void)body.text.assign(raw);
        conf_str_cell_.publish(body);

        conf_str_.reset();
        save_probe_.reset();
        cart_save_ = cores::CartSave::Unsaid;
        pending_ram_image_ = {};
        auto conf = proto::ConfStr::parse(raw, aperture.fabric_span());
        if (!conf) {
            tally_.conf_str_parse_refusals.add();
            return std::unexpected(conf.error());
        }
        conf_str_gen_ = c.bind_gen;
        const proto::ConfStr& cs = conf_str_.emplace(std::move(*conf));

        (void)core_name_.assign(cs.name());
        name_folders_({.own = cs.name()});

        const std::optional<proto::SaveTrigger> trigger = cs.save_trigger();
        const std::optional<cores::SaveProbeRow> census = cores::find_save_probe(core_name_.view());
        if (trigger && census && census->matches(*trigger)) {
            save_probe_ = SaveProbe{*trigger, *census};
        }
        return std::cref(cs);
    }

    [[nodiscard]] proto::TxSlabId key_names(
        const proto::ConfStr& cs,
        const UiRequest::LoadCore& pending,
        LinkTxChannel<SeatTag::Main>& inbox
    );

    void latch_mra_facts(const UiRequest::LoadCore& pending);

    void forget() noexcept;

    void hold_ram_image(const cores::tas::RamImageRecipe& recipe) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        pending_ram_image_ = recipe;
    }

    [[nodiscard]] cores::tas::RamImageRecipe take_ram_image() noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return std::exchange(pending_ram_image_, {});
    }

    struct LiveOptionLists {
        MglOptionsId standing{};
        MglOptionsId held{};
    };

    void hold_mgl_options(
        const UiRequest::MglOptions& options,
        const LiveOptionLists& live
    ) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        auto slot = std::ranges::find(mgl_options_, options.id, &UiRequest::MglOptions::id);
        if (slot == mgl_options_.end()) {
            slot = std::ranges::find_if(mgl_options_, [&live](const UiRequest::MglOptions& s) {
                return s.id.none() || (s.id != live.standing && s.id != live.held);
            });
        }

        if (slot != mgl_options_.end())
            *slot = options;
    }

    [[nodiscard]] MglFolder mgl_folder(MglOptionsId id) const noexcept;

    void clear_core_name() noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        core_name_.clear();
        folders_ = {};
    }

    void note_build(std::string_view built_from);

    void note_made(bool made) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        core_live_ = made;
    }

    void note_identity(const proto::LinkEvent::IdentityMatched& w) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        terms_ = proto::SessionTerms::of(proto::fold_core_type(w.type_byte));
    }

    void forget_identity() noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        terms_ = proto::SessionTerms{};
    }

    void note_width(hal::Width width) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        link_width_ = width;
    }

    void note_lw_presence(hal::LwPresence lw) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        lw_presence_ = lw;
    }

    void note_ocram_presence(hal::OcramPresence ocram) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        ocram_presence_ = ocram;
    }

    void note_sdram_limit(std::optional<proto::FileSize> limit) noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        sdram_limit_ = limit;
    }

    void facts_sent() noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        facts_pending_ = false;
    }

    [[nodiscard]] const std::optional<proto::ConfStr>& conf_str() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return conf_str_;
    }

    [[nodiscard]] const std::optional<SaveProbe>& save_probe() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return save_probe_;
    }

    [[nodiscard]] bool save_probe_usable(proto::OsdMask m) const noexcept;

    [[nodiscard]] bool save_port_is_work_ram() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return cart_save_ == cores::CartSave::WorkRam;
    }

    void note_saved_content(std::string_view path);

    [[nodiscard]] CoreScope conf_scope() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return CoreScope{conf_str_gen_};
    }

    [[nodiscard]] bool in_scope(CoreScope s) const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return s.gen == conf_str_gen_;
    }

    [[nodiscard]] const CoreName& core_name() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return core_name_;
    }

    [[nodiscard]] const cores::CoreFolders& folders() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return folders_;
    }

    [[nodiscard]] const PathText& saved_cfg_stem() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return saved_cfg_stem_;
    }

    [[nodiscard]] proto::StatusWord saved_status() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return terms_.bursts_status ? saved_status_ : proto::StatusWord{};
    }

    [[nodiscard]] const RememberedStem& remembered_stem() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return remembered_stem_;
    }

    [[nodiscard]] const MraFacts& pending_facts() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return pending_facts_;
    }

    [[nodiscard]] bool facts_pending() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return facts_pending_;
    }

    [[nodiscard]] std::string defmra_elected(
        std::string_view text,
        const UiRequest::LoadCore& pending
    ) const;

    [[nodiscard]] std::string_view defmra_rel() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return defmra_rel_;
    }

    [[nodiscard]] const proto::SessionTerms& terms() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return terms_;
    }

    [[nodiscard]] hal::Width link_width() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return link_width_;
    }

    [[nodiscard]] hal::LwPresence lw_presence() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return lw_presence_;
    }

    [[nodiscard]] hal::OcramPresence ocram_presence() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return ocram_presence_;
    }

    [[nodiscard]] std::optional<proto::FileSize> sdram_limit() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return sdram_limit_;
    }

    [[nodiscard]] bool core_live() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return core_live_;
    }

    [[nodiscard]] bool made_with_manifest() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return made_with_manifest_;
    }

    [[nodiscard]] infra::OptRef<const cores::CoreFactory> load_row() const;

    [[nodiscard]] const cores::CoreProfile& loaded_profile() const;

    [[nodiscard]] const cores::CoreProfile& named_profile() const;
    [[nodiscard]] bool owns_loader() const;

    [[nodiscard]] const PathText& manifest_rel() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return manifest_rel_;
    }

    [[nodiscard]] std::string_view manifest_text() const noexcept;

    [[nodiscard]] const CheatCatalog& cheats() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return cheats_;
    }

    [[nodiscard]] const Tally& tally() const noexcept {
        TASTY_SEAT_BODY(NegotiatedCore);
        return tally_;
    }

private:
    void name_folders_(const cores::CoreFolders::Names& names) noexcept;
    void intern_manifest_(std::string_view rel);
    [[nodiscard]] std::vector<std::uint8_t> read_manifest_(std::string_view rel) const;
    void pack_manifest_cheats_(std::span<const std::uint8_t> doc);
    void elect_defmra_(std::string_view text, const UiRequest::LoadCore& pending);
    [[nodiscard]] proto::TxSlabId intern_saved_cfg_(
        std::string_view core_name,
        const proto::ConfStr& cs,
        const UiRequest::LoadCore& pending,
        LinkTxChannel<SeatTag::Main>& inbox
    );

    [[nodiscard]] bool apply_mgl_options_(
        const proto::ConfStr& cs,
        const UiRequest::LoadCore& pending,
        bool found,
        proto::StatusWord::Bytes& image
    ) const;

    const LinkRxChannel<SeatTag::Main>& rx_;
    ConfStrCell& conf_str_cell_;
    const svc::Vfs& vfs_;
    CheatCatalog cheats_{};

    CoreName core_name_{};

    cores::CoreFolders folders_{};
    proto::SessionTerms terms_{};

    PathText saved_cfg_stem_{};

    proto::StatusWord saved_status_{};

    RememberedStem remembered_stem_{};

    std::optional<proto::ConfStr> conf_str_{};

    std::optional<SaveProbe> save_probe_{};

    cores::CartSave cart_save_ = cores::CartSave::Unsaid;
    proto::BindGeneration conf_str_gen_{};

    bool core_live_ = false;
    hal::Width link_width_ = hal::Width::Byte;
    hal::LwPresence lw_presence_{};
    hal::OcramPresence ocram_presence_{};
    std::optional<proto::FileSize> sdram_limit_{};

    std::array<UiRequest::MglOptions, 3> mgl_options_{};

    cores::tas::RamImageRecipe pending_ram_image_{};
    bool made_with_manifest_ = false;
    PathText manifest_rel_{};
    std::vector<std::uint8_t> manifest_doc_{};
    MraFacts pending_facts_{};
    bool facts_pending_ = false;
    std::string defmra_rel_;
    Tally tally_{};
};

}
