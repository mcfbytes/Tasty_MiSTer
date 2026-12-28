// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/reg_access.h"
#include "hal/reg_word.h"

namespace mister::hal {

template <class Layout>
    requires(writable(Layout::kAccess))
class IRegWriter {
public:
    using Reg = typename Layout::Reg;

    virtual void write(Reg r, RegWord w) const noexcept = 0;

protected:
    IRegWriter() = default;
    IRegWriter(const IRegWriter&) = default;
    IRegWriter& operator=(const IRegWriter&) = default;
    ~IRegWriter() = default;
};

template <class Layout>
    requires(readable(Layout::kAccess) && writable(Layout::kAccess))
class IRegPort : public IRegWriter<Layout> {
public:
    using Reg = typename Layout::Reg;

    [[nodiscard]] virtual RegWord read(Reg r) const noexcept = 0;

protected:
    IRegPort() = default;
    IRegPort(const IRegPort&) = default;
    IRegPort& operator=(const IRegPort&) = default;
    ~IRegPort() = default;
};

}
