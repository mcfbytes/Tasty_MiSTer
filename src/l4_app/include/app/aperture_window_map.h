// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/load_window_map.h"
#include "hal/aperture_node_decl.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "infra/seat_owner_main.h"
#include "infra/seat_owner_ui.h"

namespace mister::app {

template <class Owner>
class ApertureWindowMap final : public ILoadWindowMap<Owner> {
    TASTY_SEAT_FROM(Owner);

public:
    explicit ApertureWindowMap(const hal::ApertureNodeDecl& node) noexcept : node_(node) {}

    [[nodiscard]] Ex<hal::FpgaMemory> map(const hal::ApertureRegion& r) const override;

private:
    hal::ApertureNodeDecl node_;
};

extern template class ApertureWindowMap<seat_owner::Main>;
extern template class ApertureWindowMap<seat_owner::Io>;
extern template class ApertureWindowMap<seat_owner::Ui>;

}
