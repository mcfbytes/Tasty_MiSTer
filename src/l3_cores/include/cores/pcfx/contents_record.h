// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "proto/types.h"
#include "svc/disc/disc_geometry.h"

namespace mister::cores::pcfx {

inline constexpr std::size_t kRecordBytes = 1024;

inline constexpr proto::WideIoIndex kRecordIndex{250};

[[nodiscard]] std::vector<std::uint8_t> contents_record(const svc::disc::DiscGeometry& disc);

}
