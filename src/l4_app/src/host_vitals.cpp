// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/host_vitals.h"

#include "infra/seat_owner_diag.h"
#include "infra/seat_owner_ui.h"
#include "infra/xthread/demand_status.h"

namespace mister::infra::xthread {

template class DemandViewer<app::StatusDemand, seat_owner::Ui, app::HostVitals, seat_owner::Diag>;
template class DemandServer<app::StatusDemand, seat_owner::Ui, app::HostVitals, seat_owner::Diag>;

}
