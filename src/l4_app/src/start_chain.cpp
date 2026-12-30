// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/start_chain.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "app/bitstream_programmer.h"
#include "app/stream_io.h"
#include "cores/asset_sweep.h"
#include "infra/path_parts.h"
#include "svc/games_home.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr std::string_view kBootRom = "boot.rom";

}

StartChain StartChain::plan(const Facts& f, const svc::Vfs& vfs) {
    StartChain c;
    c.pace_ = f.pace;
    switch (f.rule) {
        case cores::StartRule::None:
            break;
        case cores::StartRule::Assets:
            c.plan_assets_(f, vfs);
            break;
        case cores::StartRule::Chain:
            c.plan_chain_(f, vfs);
            break;
    }
    return c;
}

void StartChain::yield_to_ladder() noexcept {
    if (hold_)
        return;
    files_.clear();
    cheat_reset_ = false;
}

void StartChain::plan_assets_(const Facts& f, const svc::Vfs& vfs) {
    cheat_reset_ = !f.manifest_load;
    const std::string home = svc::find_games_dir(f.home, vfs);
    for (const cores::BootAsset& row : f.declared) {
        if (!cores::start_row_sends(row, f.index0_taken))
            continue;

        if (row.unless
            && cores::host_value(f.status, f.host_bits, *row.unless) != proto::FieldValue{})
            continue;
        const auto path = vfs.find_in({.dir = home, .name = row.name});
        if (path)
            add_(*path, row.dest);
    }
}

void StartChain::plan_chain_(const Facts& f, const svc::Vfs& vfs) {
    if (!f.generic_identity || f.manifest_load)
        return;
    const std::string home = svc::find_games_dir(f.home, vfs);
    const std::span<const cores::BootAsset> rows = f.declared.empty()
        ? std::span<const cores::BootAsset>(cores::kCoreHomeChain)
        : f.declared;
    const bool composite = !f.rbf.empty() && plan_composite_(f.rbf, vfs);
    cheat_reset_ = !composite;

    const auto add_present = [&](std::string_view name, proto::WideIoIndex dest) {
        std::string path(home);
        path += '/';
        path.append(name);
        if (vfs.probe().file_exists(path))
            add_(path, dest);
    };

    const auto boot_rom_missing = [&] {
        if (composite || f.index0_taken)
            return false;
        const auto row = std::ranges::find(rows, kBootRom, &cores::BootAsset::name);
        if (row != rows.end() && !sends_(*row, f))
            return false;
        return home.empty() || !vfs.probe().file_exists(home + '/' + std::string(kBootRom));
    };
    for (const cores::BootAsset& row : rows) {
        if (home.empty())
            break;
        switch (row.sweep) {
            case cores::AssetSweep::None:
                if (!composite && sends_(row, f))
                    add_present(row.name, row.dest);
                break;
            case cores::AssetSweep::HexPage:
                for (cores::HexPagePlace page{}; page != cores::HexPagePlace::end();
                     page = page.next()) {
                    const auto suffix = page.suffix();
                    std::string name(row.name);
                    name.append(suffix.data(), suffix.size());
                    add_present(name, row.dest);
                }
                break;
        }
    }
    if (boot_rom_missing()) {
        if (const auto own = named_(f, {.ext = ".ROM", .last_dir = "bootrom/"}, vfs))
            add_(*own, proto::WideIoIndex{0});
    }
    hold_ = !files_.empty() || f.remembered;
    plan_boot_images_(f, home, vfs);
}

bool StartChain::sends_(const cores::BootAsset& row, const Facts& f) noexcept {
    if (!cores::start_row_sends(row, f.index0_taken))
        return false;
    return std::ranges::none_of(f.remembered_exts, [&row](std::string_view ext) {
        return row.dropped_by(ext);
    });
}

void StartChain::plan_boot_images_(const Facts& f, std::string_view home, const svc::Vfs& vfs) {
    const auto image = [&](std::string_view path, proto::WideIoIndex dest) {
        if (images_.size() == images_.capacity())
            return;
        if (auto s = file_(path, dest, proto::kFileStart))
            images_.push_back(*s);
    };

    const auto in_home = [&](std::string_view name) -> std::optional<std::string> {
        if (home.empty())
            return std::nullopt;
        std::string path(home);
        path += '/';
        path.append(name);
        if (!vfs.probe().file_exists(path))
            return std::nullopt;
        return path;
    };

    for (std::uint8_t i = f.slot0_held ? std::uint8_t{1} : std::uint8_t{0}; i < kNumberedBootImages;
         ++i) {
        std::string name = "boot";
        name += static_cast<char>('0' + i);
        name += ".vhd";
        if (const auto path = in_home(name))
            image(*path, proto::WideIoIndex::of(proto::IoIndex{}, i));
    }
    if (f.slot0_held)
        return;
    if (const auto path = in_home("boot.vhd")) {
        image(*path, proto::WideIoIndex{});
    } else if (const auto own = named_(f, {.ext = ".VHD"}, vfs)) {
        image(*own, proto::WideIoIndex{});
    }
}

std::optional<std::string> StartChain::named_(
    const Facts& f,
    const OwnFile& own,
    const svc::Vfs& vfs
) {
    if (f.settings_name.empty())
        return std::nullopt;
    const std::string file = std::string(f.settings_name) + std::string(own.ext);
    const auto at = [&](std::string_view dir) -> std::optional<std::string> {
        std::string path = std::string(dir) + file;
        if (!vfs.probe().file_exists(path))
            return std::nullopt;
        return path;
    };

    const std::string_view beside = f.mgl_dir ? *f.mgl_dir : infra::dir_prefix_any_sep(f.rbf);
    if (!beside.empty()) {
        if (auto found = at(beside))
            return found;
    }
    if (auto found = at({}))
        return found;
    return own.last_dir.empty() ? std::nullopt : at(own.last_dir);
}

bool StartChain::plan_composite_(std::string_view rbf, const svc::Vfs& vfs) {
    auto src = stream_open(vfs, rbf, svc::OpenMode::Read);
    if (!src)
        return false;
    const auto w = read_payload_window(*src->f, src->size);
    if (!w || w->base != kPayloadAt)
        return false;
    const proto::FileOffset tail = w->base + w->length;
    if (src->size.holds(tail))
        add_(rbf, proto::WideIoIndex{0}, tail);
    return true;
}

void StartChain::add_(std::string_view path, proto::WideIoIndex dest, proto::FileOffset at) {
    if (auto s = file_(path, dest, at))
        files_.push_back(*s);
}

std::optional<StartFile> StartChain::file_(
    std::string_view path,
    proto::WideIoIndex dest,
    proto::FileOffset at
) {
    StartFile s{};
    if (!s.path.assign(path))
        return std::nullopt;
    s.dest = dest;
    s.at = at;
    return s;
}

}
