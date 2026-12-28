// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {

class IBoardReset {
public:
    virtual ~IBoardReset() = default;
    virtual void board_reset() = 0;

protected:
    IBoardReset() = default;
    IBoardReset(const IBoardReset&) = default;
    IBoardReset& operator=(const IBoardReset&) = default;
};

}
