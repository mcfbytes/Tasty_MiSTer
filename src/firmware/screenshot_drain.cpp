// SPDX-License-Identifier: GPL-3.0-or-later
#include "screenshot_drain.h"

#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>

#include "app/picture_size.h"
#include "app/shot_name.h"
#include "app/shot_outcome.h"
#include "app/shot_ticket.h"
#include "cores/core_folders.h"
#include "infra/ascii.h"
#include "infra/file_mode.h"
#include "infra/path_parts.h"
#include "os/file_create.h"
#include "os/local_time.h"

namespace mister::fw {
namespace {

constexpr unsigned kStampNames = 10;

constexpr unsigned kUndatedNames = 9999;
constexpr std::string_view kDefaultWord = "screen";

constexpr std::size_t kWordMax = 192;
static_assert(
    cores::FolderName::kCapacity + std::string_view{"/YYYYmmdd_HHMMSS-_9999.png"}.size() + kWordMax
    <= app::ShotName::kCapacity
);

[[nodiscard]] bool dated(const std::tm& at) noexcept {
    constexpr int kFirstSetYear = 2019 - 1900;
    return at.tm_year >= kFirstSetYear;
}

[[nodiscard]] std::string_view confined(std::string_view name) noexcept {
    const std::string_view base = infra::basename(name);
    return base == "." || base == ".." ? std::string_view{} : base;
}

}

std::string shot_file_name(
    const std::tm& at,
    std::string_view word,
    app::ScreenshotQueue::Format format,
    unsigned nth
) {
    std::string name;
    if (dated(at)) {
        name = os::clock_text(at, os::ClockForm::DateUnderscoreTime).view();
        name.append("-").append(word);
        if (nth != 0)
            name += "_" + std::to_string(nth);
    } else {
        char number[16];
        (void)std::snprintf(number, sizeof number, "_%04u", nth + 1);
        name.append("NODATE-").append(word).append(number);
    }
    name += app::ScreenshotQueue::extension_of(format);
    return name;
}

void ScreenshotDrain::drain() noexcept {
    while (auto req = queue_.take()) {
        req->verdict = serve(*req);
        const bool ok = req->verdict == app::ShotVerdict::Written;
        if (ok) {
            written_.add();
        } else {
            failed_.add();
        }
        req->ok = ok;
        req.complete();
    }
}

app::ShotVerdict ScreenshotDrain::serve(app::ScreenshotQueue::Shot& shot) noexcept {
    if (!source_)
        return app::ShotVerdict::Failed;
    auto frame = source_->capture(shot.scaled);
    if (!frame)
        return app::ShotVerdict::Failed;
    const app::PictureSize size{
        app::PicturePixels::of(frame->width),
        app::PictureRows::of(frame->height)
    };
    const auto encoded = shot.format == app::ScreenshotQueue::Format::Bmp
        ? bmp_.encode(size, frame->rgb)
        : png_.encode(size, frame->rgb);
    return encoded.empty() ? app::ShotVerdict::Failed : write_file(shot, encoded);
}

app::ShotVerdict ScreenshotDrain::write_file(
    app::ScreenshotQueue::Shot& shot,
    const std::vector<std::uint8_t>& bytes
) const noexcept {
    using app::ShotVerdict;

    const std::string_view base = infra::basename(shot.path.view());
    if (dir_.empty() || base == "." || base == "..")
        return ShotVerdict::Failed;

    (void)os::make_dir(dir_.c_str(), infra::kInheritedDirMode);
    const bool whole = infra::iends_with(base, app::ScreenshotQueue::extension_of(shot.format));
    const std::string_view word = base.empty() ? kDefaultWord : base.substr(0, kWordMax);
    const std::tm now = os::local_now().value_or(std::tm{});
    std::string folder;
    if (const auto core = confined(shot.folder.view()); !whole && !core.empty()) {
        folder.assign(core).append("/");
        (void)os::make_dir((dir_ + "/" + folder).c_str(), infra::kInheritedDirMode);
    }

    const bool numbered = !whole && !dated(now);
    const bool keep = shot.ticket != app::ShotTicket{} || numbered;
    const unsigned names = numbered ? kUndatedNames : (!whole && keep ? kStampNames : 1u);
    std::string path;
    std::FILE* f = nullptr;
    for (unsigned n = 0; f == nullptr && n < names; ++n) {
        const std::string name = whole ? std::string{base}
                                       : folder + shot_file_name(now, word, shot.format, n);
        if (!shot.written.assign(name))
            return ShotVerdict::Failed;
        path = dir_ + "/" + name;
        f = std::fopen(path.c_str(), keep ? "wbx" : "wb");
        if (f == nullptr && !(keep && errno == EEXIST))
            return ShotVerdict::Failed;
    }
    if (f == nullptr)
        return ShotVerdict::Exists;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (std::fclose(f) != 0)
        ok = false;

    if (!ok && keep)
        (void)os::remove_file(path.c_str());
    return ok ? ShotVerdict::Written : ShotVerdict::Failed;
}

}
