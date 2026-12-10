// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::ui {

class OptionItem;

class IValueSheet {
public:
    virtual ~IValueSheet() = default;

    virtual void open_sheet(const OptionItem& item) = 0;

    virtual void close_sheet() = 0;

protected:
    IValueSheet() = default;
    IValueSheet(const IValueSheet&) = default;
    IValueSheet& operator=(const IValueSheet&) = default;
};

}
