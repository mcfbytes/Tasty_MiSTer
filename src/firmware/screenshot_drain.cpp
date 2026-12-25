// SPDX-License-Identifier: GPL-3.0-or-later
#include "screenshot_drain.h"

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>

#include "app/picture_size.h"
#include "app/shot_outcome.h"
#include "app/shot_ticket.h"
#include "infra/file_mode.h"
#include "infra/path_parts.h"
#include "os/file_create.h"

namespace mister::fw {
namespace {

constexpr unsigned kStampNames = 10;

[[nodiscard]] std::string stamp_now() {
    char stamp[32];
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    (void)::localtime_r(&t, &tm);
    (void)std::strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", &tm);
    return stamp;
}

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
    const std::string stem = base.empty() ? stamp_now() : std::string{base};
    const std::string_view ext = base.empty() ? app::ScreenshotQueue::extension_of(shot.format)
                                              : std::string_view{};

    const bool keep = shot.ticket != app::ShotTicket{};
    const unsigned names = keep && base.empty() ? kStampNames : 1;
    std::string path;
    std::FILE* f = nullptr;
    for (unsigned n = 0; f == nullptr && n < names; ++n) {
        std::string name = stem;
        if (n != 0)
            name += "_" + std::to_string(n);
        name += ext;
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
