// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/recents/recent_games.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <utility>

#include "app/rbf_resolve.h"
#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "svc/card_dirs.h"
#include "svc/games_home.h"
#include "svc/vfs.h"

namespace mister::app::recents {

namespace {

using infra::ieq;

bool iless(std::string_view a, std::string_view b) noexcept {
    return infra::icompare(a, b) < 0;
}

os::RawMonotonicClock::time_point now_at(infra::OptRef<const os::IClock> clock) {
    return clock ? clock->now() : os::RawMonotonicClock::time_point{};
}

}

std::string recent_core_name(std::string_view path_or_name) {
    constexpr std::string_view kCfg = ".cfg";
    std::string_view name = infra::basename(path_or_name);
    if (name.size() > kCfg.size() && infra::iends_with(name, kCfg))
        name.remove_suffix(kCfg.size());
    return std::string{RbfStem::of(name).text};
}

RecentGames::RunningImage::RunningImage(std::string_view core_image, const svc::Vfs& files)
    : text_(svc::one_spelling(core_image, files)) {}

bool RecentGames::Record::played_in(const RunningImage& running) const {
    const std::string_view image = running.view();
    if (image.empty())
        return false;
    if (ieq(core_image, image))
        return true;
    return any_build && ieq(core, recent_core_name(image));
}

std::string RecentGames::Record::rbf_text() const {
    if (!any_build)
        return core_image;
    std::string text{infra::dir_prefix(core_image)};
    text += core;
    return text;
}

bool RecentGames::CoreName::loses_to(const CoreName& other) const noexcept {
    const auto rank_of = [](const CoreName& c) noexcept {
        std::optional<RbfStem::BuildRank> rank = RbfStem{c.stem}.rank(infra::basename(c.image));
        if (rank)
            rank->name.remove_prefix(c.stem.size());
        return rank;
    };
    return rank_of(*this) < rank_of(other);
}

const RecentGames::CoreName* RecentGames::core_named_(std::string_view stem) const noexcept {
    const auto at = std::lower_bound(
        cores_.begin(),
        cores_.end(),
        stem,
        [](const CoreName& c, std::string_view s) noexcept { return iless(c.stem, s); }
    );
    if (at == cores_.end() || !ieq(at->stem, stem))
        return nullptr;
    return &*at;
}

auto RecentGames::scan_cores_(const svc::Vfs& files) -> std::vector<CoreName> {
    std::vector<CoreName> cores;
    svc::ScanFilter dirs;
    dirs.directories = true;
    dirs.files = false;
    const auto top = files.scan("", dirs);
    if (!top)
        return cores;
    std::vector<std::string> folders;
    for (const svc::DirEntry& e : *top)
        if (e.is_dir && !e.name.empty() && e.name.front() == '_')
            folders.push_back(e.name);
    std::sort(folders.begin(), folders.end());

    svc::ScanFilter rbf;
    rbf.extensions = "RBF";
    rbf.directories = false;
    rbf.files = true;
    for (const std::string& folder : folders) {
        const auto entries = files.scan(folder, rbf);
        if (!entries)
            continue;
        for (const svc::DirEntry& e : *entries) {
            if (e.is_dir)
                continue;
            CoreName found{.stem = recent_core_name(e.name), .image = folder + "/" + e.name};
            if (found.stem.empty())
                continue;
            const auto at = std::lower_bound(
                cores.begin(),
                cores.end(),
                found.stem,
                [](const CoreName& c, const std::string& s) noexcept { return iless(c.stem, s); }
            );
            if (at != cores.end() && ieq(at->stem, found.stem)) {
                if (at->loses_to(found))
                    at->image = std::move(found.image);
            } else {
                cores.insert(at, std::move(found));
            }
        }
    }
    return cores;
}

std::string RecentGames::core_image_of(const svc::Vfs& files, std::string_view core_name) {
    if (core_name.empty())
        return {};
    for (const CoreName& c : scan_cores_(files))
        if (ieq(c.stem, core_name))
            return c.image;
    return {};
}

void RecentGames::read_sources_(const svc::Vfs& files, RecentsStore& recents) {
    sources_.clear();
    files_read_ = {};
    svc::ScanFilter cfg;
    cfg.extensions = "CFG";
    cfg.directories = false;
    cfg.files = true;
    const auto entries = files.scan(svc::kConfigDir, cfg);
    if (!entries)
        return;

    struct Found {
        std::string name;
        proto::FileRowId row;
        std::string core;
        std::chrono::sys_seconds mtime{};
    };

    std::vector<Found> found;
    for (const svc::DirEntry& e : *entries) {
        if (e.is_dir)
            continue;
        const auto list = RecentsStore::ListId::from_file_name(e.name);
        if (!list)
            continue;
        const auto m = files.probe().modified(svc::card_rel({svc::kConfigDir, e.name}));
        found.push_back(
            Found{
                .name = e.name,
                .row = list->second,
                .core = list->first,
                .mtime = m ? *m : std::chrono::sys_seconds{}
            }
        );
    }
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
        if (a.mtime != b.mtime)
            return a.mtime > b.mtime;
        return a.name < b.name;
    });
    while (found.size() > kFiles)
        found.pop_back();

    for (const Found& f : found) {
        Source s{
            .core = f.core,
            .row = f.row,
            .mtime = f.mtime,
            .entries = recents.load(f.core, RecentsStore::ListId::of(f.row))
        };
        sources_.push_back(std::move(s));
        files_read_.add();
    }
}

void RecentGames::reread_source_(
    const svc::Vfs& files,
    RecentsStore& recents,
    const RecentGames::Played& session
) {
    if (!session.row)
        return;
    const std::string core{
        session.core_name.empty() ? recent_core_name(session.core_image)
                                  : std::string{session.core_name}
    };
    if (core.empty())
        return;
    const proto::FileRowId row = *session.row;
    const RecentsStore::ListId id = RecentsStore::ListId::of(row);

    bool found = false;
    for (Source& s : sources_) {
        if (!ieq(s.core, core) || s.row != row)
            continue;
        s.entries = recents.load(s.core, id);
        const auto m = files.probe().modified(
            svc::card_rel({svc::kConfigDir, RecentsStore::file_name(s.core, id)})
        );
        if (m)
            s.mtime = *m;
        rereads_.add();
        found = true;
    }
    if (found) {
        sort_sources_();
        return;
    }

    const auto m = files.probe().modified(
        svc::card_rel({svc::kConfigDir, RecentsStore::file_name(core, id)})
    );
    Source s{
        .core = core,
        .row = row,
        .mtime = m ? *m : std::chrono::sys_seconds{},
        .entries = recents.load(core, id)
    };
    rereads_.add();
    if (s.entries.empty())
        return;
    sources_.push_back(std::move(s));
    sort_sources_();
}

void RecentGames::sort_sources_() {
    std::stable_sort(sources_.begin(), sources_.end(), [](const Source& a, const Source& b) {
        if (a.mtime != b.mtime)
            return a.mtime > b.mtime;
        return a.core < b.core;
    });
}

void RecentGames::assemble_(
    const svc::Vfs& files,
    const RecentGames::Played& session,
    std::span<const PlayedHistory::Record> played
) {
    std::vector<Record> out;
    out.reserve(kRecords);

    struct Listed {
        std::string core;
        std::string file;

        [[nodiscard]] bool same_game(const Listed& other) const noexcept {
            return ieq(core, other.core) && file == other.file;
        }
    };

    std::vector<Listed> listed;
    listed.reserve(kRecords);

    std::vector<Listed> filed;
    filed.reserve(played.size());
    const auto holds = [](const std::vector<Listed>& in, const Listed& game) {
        return std::ranges::any_of(in, [&](const Listed& have) { return have.same_game(game); });
    };
    const auto emit = [&](Record r) {
        if (out.size() >= kRecords)
            return;
        Listed game{.core = r.core, .file = svc::one_spelling(r.path, files)};
        if (holds(listed, game))
            return;
        listed.push_back(std::move(game));

        if (r.load == XmlKind::Rbf && !r.any_build && !r.core_image.empty()) {
            const auto there = files.probe().presence(r.core_image);
            r.any_build = there && *there == svc::StorageProbe::Presence::Absent;
        }
        out.push_back(std::move(r));
    };

    hidden_ = infra::Tally{};
    if (session.names_a_game()) {
        Record r{
            .core = {},
            .core_image = {},
            .path = {},
            .title = {},
            .row = *session.row,
            .session = true
        };
        r.core = recent_core_name(session.core_image);
        r.core_image = svc::one_spelling(session.core_image, files);
        r.path.assign(session.path);
        r.title.assign(session.title);
        emit(std::move(r));
    }

    for (const PlayedHistory::Record& h : played) {
        if (h.core_image.empty()) {
            hidden_.add();
            continue;
        }
        Record r{.core = {}, .core_image = {}, .path = {}, .title = {}, .row = h.row};
        if (xml_kind_of(h.core_image) == XmlKind::Mra) {
            r.load = XmlKind::Mra;
            r.core.assign(kManifestCore);
            r.core_image = h.core_image;
            r.path = h.path;
            r.title = h.title;
            emit(std::move(r));
            continue;
        }
        r.core = recent_core_name(h.core_image);
        r.core_image = svc::one_spelling(h.core_image, files);
        r.path = h.path;
        r.title = h.title;
        if (!h.core_name.empty())
            filed.push_back(Listed{.core = h.core_name, .file = svc::one_spelling(h.path, files)});
        emit(std::move(r));
    }

    std::size_t depth = 0;
    bool more = true;
    while (more) {
        more = false;
        for (const Source& src : sources_) {
            if (depth >= src.entries.size())
                continue;
            more = true;
            std::string path = RecentsStore::join(src.entries[depth].dir, src.entries[depth].name);
            if (holds(filed, Listed{.core = src.core, .file = svc::one_spelling(path, files)}))
                continue;
            const CoreName* core = core_named_(src.core);
            if (core == nullptr) {
                hidden_.add();
                continue;
            }
            Record r{.core = {}, .core_image = {}, .path = {}, .title = {}, .row = src.row};
            r.core = core->stem;
            r.core_image = core->image;
            r.any_build = true;
            r.path = std::move(path);
            emit(std::move(r));
        }
        ++depth;
    }
    records_ = std::move(out);
}

void RecentGames::refresh(
    const svc::Vfs& files,
    RecentsStore& recents,
    const RecentGames::Played& session,
    infra::OptRef<const os::IClock> clock,
    std::span<const PlayedHistory::Record> played
) {
    TASTY_SEAT_BODY(RecentGames);
    if (built_)
        return;
    built_ = true;
    const os::RawMonotonicClock::time_point start = now_at(clock);
    cores_ = scan_cores_(files);
    read_sources_(files, recents);
    assemble_(files, session, played);
    build_ns_ = (now_at(clock) - start).count();
}

void RecentGames::update(
    const svc::Vfs& files,
    RecentsStore& recents,
    const RecentGames::Played& session,
    infra::OptRef<const os::IClock> clock,
    std::span<const PlayedHistory::Record> played
) {
    TASTY_SEAT_BODY(RecentGames);
    if (!built_)
        return;
    const os::RawMonotonicClock::time_point start = now_at(clock);
    reread_source_(files, recents, session);
    assemble_(files, session, played);
    update_ns_max_ = std::max(update_ns_max_, (now_at(clock) - start).count());
}

void RecentGames::relist(
    const svc::Vfs& files,
    const RecentGames::Played& session,
    infra::OptRef<const os::IClock> clock,
    std::span<const PlayedHistory::Record> played
) {
    TASTY_SEAT_BODY(RecentGames);
    if (!built_)
        return;
    const os::RawMonotonicClock::time_point start = now_at(clock);
    assemble_(files, session, played);
    update_ns_max_ = std::max(update_ns_max_, (now_at(clock) - start).count());
}

}
