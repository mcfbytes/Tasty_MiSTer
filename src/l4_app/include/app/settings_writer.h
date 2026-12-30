// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>
#include <vector>

#include "app/ini_cell.h"
#include "app/owner_io.h"
#include "app/ui_request.h"
#include "infra/seat.h"
#include "svc/ini_file_name.h"
#include "svc/card_writer.h"
#include "svc/config/ini_document.h"
#include "svc/config/ini_edit.h"
#include "svc/config/ini_rescue_edit.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class CoreIni;

class SettingsWriter final {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Wiring {
        const svc::Vfs& vfs;
        const IniCell& ini;
    };

    explicit SettingsWriter(const Wiring& w) noexcept;
    SettingsWriter(const SettingsWriter&) = delete;
    SettingsWriter& operator=(const SettingsWriter&) = delete;

    svc::SettingVerdict on(
        const UiRequest::SetIniKey& req,
        const UiRequest::Head& head,
        CoreIni& core_ini,
        OwnerIo& io
    );

    [[nodiscard]] svc::SettingVerdict rescue(const svc::IniRescueEdit& edit, CoreIni& core_ini);

    [[nodiscard]] svc::SettingVerdict restore_backup(CoreIni& core_ini);

    [[nodiscard]] bool backed_up() const noexcept;

private:
    struct ActiveIni {
        svc::IniFileName name;
        svc::IniDocument doc;
        bool existed = false;
    };

    [[nodiscard]] std::expected<ActiveIni, svc::SettingVerdict> read_active_(CoreIni& core_ini);

    [[nodiscard]] svc::SettingVerdict replace_(
        const ActiveIni& active,
        const svc::IniDocument& after,
        CoreIni& core_ini
    );

    [[nodiscard]] svc::SettingVerdict written_(const svc::IniEdit& edit, CoreIni& core_ini);

    [[nodiscard]] static std::expected<svc::IniDocument, svc::SettingVerdict> verified_(
        const svc::IniDocument& before,
        const svc::IniEdit& edit,
        const CoreIni& core_ini
    );
    static void answer_(
        svc::SettingId id,
        svc::SettingVerdict verdict,
        CorrelationTag tag,
        OwnerIo& io
    ) noexcept;

    const svc::Vfs& vfs_;
    svc::CardWriter card_;
    const IniCell& ini_;
    std::vector<svc::IniFileName> backed_up_{};
};

}
