// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class FencedCoreSignals;
class NvramUpload;
}

namespace mister::proto::link {
class Wire;
}

namespace mister::app {

struct RebootCtx {
    proto::link::Wire& wire;
    FencedCoreSignals& signals;
    const NvramUpload& nvram;
};

}
