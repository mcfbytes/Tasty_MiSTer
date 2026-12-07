// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class FencedCoreSignals;
class NvramUpload;
}

namespace mister::app {

struct RebootCtx {
    FencedCoreSignals& signals;
    const NvramUpload& nvram;
};

}
