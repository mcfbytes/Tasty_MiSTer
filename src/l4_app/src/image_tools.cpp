// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/image_tools.h"

#include <cstddef>

#include "infra/message_sum.h"
#include "os/file_create.h"

namespace mister::app {

ImageTools probe_image_tools(const ImageToolPaths& paths) noexcept {
    ImageTools out{};
    for (std::size_t i = 0; i < infra::ordinal(ImageTool::kCount); ++i) {
        const auto tool = static_cast<ImageTool>(i);
        if (os::path_kind(paths.of(tool)) == os::PathKind::Absent)
            out.missing.insert(tool);
    }
    return out;
}

}
