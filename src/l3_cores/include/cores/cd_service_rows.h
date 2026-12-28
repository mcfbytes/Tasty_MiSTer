// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::proto::link {
class Wire;
}

namespace mister::cores {

class ICdServiceRows {
public:
    virtual ~ICdServiceRows() = default;

    virtual void service_command_edge(proto::link::Wire& wire) noexcept = 0;
    virtual void service_tick(proto::link::Wire& wire) noexcept = 0;

protected:
    ICdServiceRows() = default;
    ICdServiceRows(const ICdServiceRows&) = default;
    ICdServiceRows& operator=(const ICdServiceRows&) = default;
};

}
