// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/fb.h>
#include <linux/filter.h>
#include <linux/fs.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <linux/if_packet.h>
#include <linux/if_tun.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <linux/uinput.h>
#include <linux/vt.h>
#include <net/if.h>
#include <sys/ioctl.h>

#include <cstddef>
#include <ctime>

namespace mister::os::kernel_layout {

[[nodiscard]] consteval std::size_t by_word(std::size_t word32, std::size_t word64) noexcept {
    return sizeof(void*) == 4 ? word32 : word64;
}

static_assert(sizeof(std::time_t) == 8, "_TIME_BITS=64 is required (cmake/warnings.cmake)");
static_assert(sizeof(std::timespec) == 16);

static_assert(sizeof(::input_event) == by_word(16, 24));
static_assert(offsetof(::input_event, type) == by_word(8, 16));
static_assert(offsetof(::input_event, code) == by_word(10, 18));
static_assert(offsetof(::input_event, value) == by_word(12, 20));
static_assert(sizeof(::input_id) == 8 && EVIOCGID == 0x80084502);
static_assert(sizeof(::input_absinfo) == 24 && EVIOCGABS(0) == 0x80184540);
static_assert(offsetof(::input_absinfo, value) == 0 && offsetof(::input_absinfo, resolution) == 20);
static_assert(sizeof(::ff_effect) == by_word(44, 48));
static_assert(EVIOCSFF == by_word(0x402C4580, 0x40304580));
static_assert(offsetof(::ff_effect, id) == 2 && offsetof(::ff_effect, direction) == 4);
static_assert(offsetof(::ff_effect, trigger) == 6 && offsetof(::ff_effect, replay) == 10);
static_assert(offsetof(::ff_effect, u) == 16);
static_assert(EVIOCGNAME(0) == 0x80004506 && EVIOCGUNIQ(0) == 0x80004508);
static_assert(EVIOCGBIT(EV_FF, 0) == 0x80004535);
static_assert(EVIOCRMFF == 0x40044581 && EVIOCGEFFECTS == 0x80044584 && EVIOCGRAB == 0x40044590);
static_assert(sizeof(::uinput_setup) == 92 && UI_DEV_SETUP == 0x405C5503);
static_assert(offsetof(::uinput_setup, name) == 8);
static_assert(offsetof(::uinput_setup, ff_effects_max) == 88);
static_assert(UI_DEV_CREATE == 0x5501 && UI_SET_EVBIT == 0x40045564 && UI_SET_KEYBIT == 0x40045565);

static_assert(sizeof(::fb_fix_screeninfo) == by_word(68, 80) && FBIOGET_FSCREENINFO == 0x4602);
static_assert(offsetof(::fb_fix_screeninfo, smem_start) == 16);
static_assert(offsetof(::fb_fix_screeninfo, smem_len) == by_word(20, 24));
static_assert(offsetof(::fb_fix_screeninfo, line_length) == by_word(44, 48));
static_assert(sizeof(::fb_var_screeninfo) == 160 && FBIOGET_VSCREENINFO == 0x4600);
static_assert(offsetof(::fb_var_screeninfo, xres) == 0 && offsetof(::fb_var_screeninfo, yres) == 4);
static_assert(FBIO_WAITFORVSYNC == 0x40044620);

static_assert(sizeof(::i2c_smbus_data) == 34);
static_assert(sizeof(::i2c_smbus_ioctl_data) == by_word(12, 16));
static_assert(offsetof(::i2c_smbus_ioctl_data, command) == 1);
static_assert(offsetof(::i2c_smbus_ioctl_data, size) == 4);
static_assert(offsetof(::i2c_smbus_ioctl_data, data) == 8);
static_assert(I2C_SMBUS == 0x0720 && I2C_SLAVE == 0x0703);

static_assert(sizeof(::vt_stat) == 6 && offsetof(::vt_stat, v_active) == 0);
static_assert(sizeof(::vt_mode) == 8 && offsetof(::vt_mode, relsig) == 2);
static_assert(VT_GETSTATE == 0x5603 && VT_SETMODE == 0x5602 && VT_ACTIVATE == 0x5606);
static_assert(KDSETMODE == 0x4B3A && KDGETMODE == 0x4B3B && KDSKBMODE == 0x4B45);

static_assert(BLKGETSIZE64 == by_word(0x80041272, 0x80081272));

static_assert(sizeof(::ifreq) == by_word(32, 40) && offsetof(::ifreq, ifr_ifru) == 16);
static_assert(SIOCGIFFLAGS == 0x8913 && SIOCSIFFLAGS == 0x8914 && SIOCGIFINDEX == 0x8933);
static_assert(SIOCSIFHWADDR == 0x8924 && SIOCGIFHWADDR == 0x8927);
static_assert(TUNSETIFF == 0x400454CA);
static_assert(sizeof(::sockaddr_ll) == 20 && offsetof(::sockaddr_ll, sll_ifindex) == 4);
static_assert(sizeof(::packet_mreq) == 16 && offsetof(::packet_mreq, mr_type) == 4);
static_assert(sizeof(::sock_filter) == 8 && offsetof(::sock_filter, k) == 4);
static_assert(sizeof(::sock_fprog) == by_word(8, 16));
static_assert(offsetof(::sock_fprog, filter) == by_word(4, 8));

}
