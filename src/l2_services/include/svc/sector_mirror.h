// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "infra/error.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/file.h"
#include "svc/g64_synthesis.h"
#include "svc/gcr_types.h"
#include "svc/mirror_source.h"

namespace mister::svc {

class SectorMirror final : public IMirrorSource {
    TASTY_SEAT_RESIDENT(Main);

public:
    [[nodiscard]] static SectorMirror of_file(IFile& file, proto::FileSize size);

    explicit SectorMirror(std::vector<std::byte> disk);

    [[nodiscard]] Ex<std::optional<MirrorPiece>> next() override;

private:
    SectorMirror(proto::FileSize size, const gcr::DiskId& id, std::vector<std::byte> sectors);

    std::vector<std::byte> sectors_;
    G64Synthesis synth_;
    bool header_out_ = false;
};

}
