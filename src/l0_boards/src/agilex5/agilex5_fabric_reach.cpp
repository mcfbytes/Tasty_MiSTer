// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_fabric_reach.h"

#include "hal/fact_field.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

FabricReach::FabricReach(
    const Programmer& programmer,
    const hal::LoaderDecl& loader,
    const os::IClock& clock,
    os::IDelay& delay
) noexcept
    : programmer_(programmer),
      quiesce_(loader.quiesce),
      settle_(loader.settle),
      clock_(clock),
      delay_(delay) {}

Ex<hal::FabricReachable> FabricReach::attest(const MintReason& why) {
    TASTY_SEAT_BODY(FabricReach);
    const Programmer::LoadRecord record = programmer_.load_record();
    if (const auto* inherited = std::get_if<Inherited>(&why)) {

        if (record.emptied || !inherited->read.holds_a_core(programmer_.loader()))
            return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
        return mint_();
    }
    if (!record.loaded)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    if (!programmer_.programmed())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    const auto quiesce = quiesce_.resolve(
        ERR_SITE(),
        hal::fact_ordinal(hal::FactField::LoadQuiesceMs)
    );
    if (!quiesce)
        return std::unexpected(quiesce.error());
    const auto settle = settle_.resolve(
        ERR_SITE(),
        hal::fact_ordinal(hal::FactField::LoadSettleMs)
    );
    if (!settle)
        return std::unexpected(settle.error());

    const auto since = clock_.now() - record.at;
    if (since < *settle) {
        delay_.sleep_for(std::chrono::duration_cast<std::chrono::microseconds>(*settle - since));
    }

    if (!programmer_.programmed())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    return mint_();
}

}
