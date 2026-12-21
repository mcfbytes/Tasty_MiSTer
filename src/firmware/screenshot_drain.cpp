// SPDX-License-Identifier: GPL-3.0-or-later
#include "screenshot_drain.h"

#include <cstdio>
#include <ctime>
#include <string_view>

#include "app/picture_size.h"
#include "infra/file_mode.h"
#include "infra/path_parts.h"
#include "os/file_create.h"

namespace mister::fw {

void ScreenshotDrain::drain() noexcept {
    while (auto req = queue_.take()) {
        const bool ok = serve(*req);
        if (ok) {
            written_.add();
        } else {
            failed_.add();
        }
        req->ok = ok;
        req.complete();
    }
}

bool ScreenshotDrain::serve(const app::ScreenshotQueue::Shot& shot) noexcept {
    if (!source_)
        return false;
    auto frame = source_->capture(shot.scaled);
    if (!frame)
        return false;
    const app::PictureSize size{
        app::PicturePixels::of(frame->width),
        app::PictureRows::of(frame->height)
    };
    const auto encoded = shot.format == app::ScreenshotQueue::Format::Bmp
        ? bmp_.encode(size, frame->rgb)
        : png_.encode(size, frame->rgb);
    return !encoded.empty() && write_file(shot, encoded);
}

bool ScreenshotDrain::write_file(
    const app::ScreenshotQueue::Shot& shot,
    const std::vector<std::uint8_t>& bytes
) const noexcept {

    const std::string_view base = infra::basename(shot.path.view());
    if (dir_.empty() || base == "." || base == "..")
        return false;

    (void)os::make_dir(dir_.c_str(), infra::kInheritedDirMode);
    std::string path = dir_ + "/";
    if (base.empty()) {
        char stamp[32];
        std::time_t t = std::time(nullptr);
        std::tm tm{};
        (void)::localtime_r(&t, &tm);
        (void)std::strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", &tm);
        path += stamp;
        path += app::ScreenshotQueue::extension_of(shot.format);
    } else {
        path.append(base);
    }
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (f == nullptr)
        return false;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (std::fclose(f) != 0)
        ok = false;
    return ok;
}

}
