// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/audio_pump.h"
#include "app/audio_lend.h"
#include "app/bootcore_offer.h"
#include "app/ini_cell.h"
#include "app/link_tx_channel.h"
#include "app/script_output.h"
#include "app/video_geometry_record.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "proto/osd_rotation.h"
#include "ui/menu_knobs.h"
#include "ui/page_launches.h"
#include "ui/status_bar_facts.h"
#include "ui/system_facts.h"

namespace mister::app {
class DocReadLane;
class FbTerminalHost;
class IBrowseSource;
class ICmdVerbSink;
class IdentityLatch;
class InfoSink;
class INoticeEcho;
class NoticeList;
class CheatStore;
class NameConfig;
class Mt32UsbDesk;
class PicturePlaceDesk;
class UiRequestRing;
class VideoFilterDesk;
class VideoPump;
}

namespace mister::app::recents {
class PlayedHistory;
class RecentsStore;
class UiWriteLane;
}

namespace mister::app::input {
struct JoyMapEnds;
}

namespace mister::os {
class IClock;
}

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

using IBrowseSource = app::IBrowseSource;

class ConnectPort;
class ControllerPort;
class SettingsPort;
class StatusPort;
class CorePort;
class FindEntry;
class FirstBootNotice;
class FrontEndBackground;
class SlotStarts;
class KeyDecoder;
class IndicatorBoard;

struct PageContext {
    TASTY_SEAT_RESIDENT(Ui);

    app::recents::PlayedHistory& played;

    app::CheatStore& cheats;

    ConnectPort& connect;

    CorePort& core;

    const svc::Vfs& files;

    const app::IdentityLatch& identity;

    const app::BootcoreCell& bootcore;

    const app::VideoGeometryCell& video_geometry;

    app::DocReadLane& doc_reads;

    const app::ScriptOutputCell& script_output;

    xthread::WakeFlag& disk_activity;
    const app::IniCell& ini;

    infra::OptRef<app::recents::RecentsStore> recents{};
    infra::OptRef<app::NameConfig> names{};

    infra::OptRef<app::UiRequestRing> ui_requests{};

    infra::OptRef<SettingsPort> settings{};

    infra::OptRef<ControllerPort> controllers{};

    infra::OptRef<app::recents::UiWriteLane> writes{};

    infra::OptRef<app::FbTerminalHost> terminal{};

    infra::OptRef<app::VideoFilterDesk> filters{};
    std::optional<app::AudioLend> audio{};

    infra::OptRef<app::VideoPump> video{};

    infra::OptRef<app::PicturePlaceDesk> picture{};

    infra::OptRef<app::Mt32UsbDesk> mt32{};

    infra::OptRef<app::InfoSink> info{};

    infra::OptRef<app::NoticeList> notices{};
    infra::OptRef<app::INoticeEcho> notice_echo{};

    infra::OptRef<app::ICmdVerbSink> route{};

    infra::OptRef<StatusPort> status_port{};

    infra::OptRef<app::LinkTxChannel<SeatTag::Ui>> link_tx{};
    infra::OptRef<KeyDecoder> keys{};
    infra::OptRef<const os::IClock> clock{};

    infra::OptRef<const IBrowseSource> storage{};

    infra::OptRef<const app::input::JoyMapEnds> joymap{};

    infra::OptRef<FrontEndBackground> front_end_bg{};

    infra::OptRef<FirstBootNotice> first_boot{};

    infra::OptRef<FindEntry> find{};

    infra::OptRef<SlotStarts> slot_starts{};

    infra::OptRef<const IndicatorBoard> indicators{};

    PageLaunches launches{};

    bool bt_reset_before_pair = false;

    proto::OsdRotate osd_rotate = proto::OsdRotate::None;

    MenuKnobs menu{};

    SystemFacts sys{};
    StatusBarFacts status{};

    SessionFacts session{};
};

}
