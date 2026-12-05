// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "boards/agilex5/agilex5_load_token.h"
#include "hal/fpga_programmer.h"
#include "hal/loader_decl.h"
#include "infra/errno.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"

namespace mister::boards::agilex5 {

[[nodiscard]] Error load_error(infra::Errno e) noexcept;

class Programmer final : public hal::IFpgaProgrammer {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr std::string_view kStagedName = "mister-staged.core.rbf";

    static constexpr std::string_view kOperating = "operating";

    Programmer(const hal::LoaderDecl& loader, const os::IClock& clock) noexcept;
    ~Programmer() override;
    Programmer(const Programmer&) = delete;
    Programmer& operator=(const Programmer&) = delete;

    struct LoadRecord {
        bool loaded;
        bool emptied;
        os::RawMonotonicClock::time_point at;
        std::optional<LoadToken> token;
    };

    [[nodiscard]] LoadRecord load_record() const noexcept;

    [[nodiscard]] std::optional<std::string_view> probe() const noexcept;

    void report_missing(std::string_view missing) const noexcept;

    [[nodiscard]] Ex<bool> program_begin() override;
    [[nodiscard]] Ex<void> program_chunk(std::span<const std::byte> chunk) override;
    [[nodiscard]] Ex<bool> program_end() override;
    [[nodiscard]] Ex<bool> program_step() override;

    [[nodiscard]] bool gates_entry() const noexcept override {
        TASTY_SEAT_BODY(Programmer);
        return true;
    }

    [[nodiscard]] Ex<hal::EntryVerdict> admit(hal::ISourceImage& source) override;
    void program_abort() noexcept override;

    [[nodiscard]] Ex<void> adopt_boot_load();

    [[nodiscard]] const hal::LoaderDecl& loader() const noexcept { return loader_; }

    bool programmed() const override;

private:
    void report_staging_unavailable_() const noexcept;

    [[nodiscard]] Ex<void> refuse_unpaired_base_() const noexcept;
    [[nodiscard]] Ex<void> check_base_() const noexcept;
    [[nodiscard]] bool state_operating_() const noexcept;
    void drop_staged_() noexcept;

    hal::LoaderDecl loader_;
    const os::IClock& clock_;
    std::optional<UniqueFd> staged_;
    bool staged_file_ours_ = false;
    LoadRecord record_{.loaded = false, .emptied = false, .at = {}, .token = std::nullopt};
};

}
