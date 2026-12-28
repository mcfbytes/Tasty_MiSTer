// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "cores/save_owners.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"

namespace mister::cores::msx {

[[nodiscard]] std::string_view pack_name(std::string_view picked) noexcept;

[[nodiscard]] std::string save_file_of(
    const SaveOwners& owners,
    std::size_t at,
    std::string_view picked
);

inline constexpr SaveOwnersRow kSaveOwners{
    .file_of = &save_file_of,
    .named_by = proto::FileRowId::file(proto::IoIndex{1}),
    .ack = proto::UioOp::NvramAck
};

}
