// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/cart_save.h"

namespace mister::svc {
class IFile;
}

namespace mister::cores {

[[nodiscard]] CartSave read_cart_save(CartHeader header, svc::IFile& file);

}
