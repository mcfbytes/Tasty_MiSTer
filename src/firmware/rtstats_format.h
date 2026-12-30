// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/thread_map.h"
#include "rt_evidence.h"

#define TASTY_RTSTATS_FMT \
    "{\"t\":\"rtstats\",\"seq\":%u,\"reason\":\"%s\"," \
    "\"heartbeat\":%llu,\"drains\":%llu,\"rss_bytes\":%s," \
    "\"hb_stalls\":%u,\"rss_over\":%u," \
    "\"ring_drops\":[%u,%u,%u,%u],\"spin_timeouts\":%u," \
    "\"ev_depth\":%u,\"ev_lost\":%u,\"ev_lost_edge\":%u," \
    "\"fifo\":{\"reads\":%s,\"lines\":%s,\"unrouted\":%s,\"unrec\":%s}," \
    "\"ladder\":{\"live\":%u,\"pc\":%s,\"rungs\":%s,\"bytes\":%s," \
    "\"assets\":%s,\"bios\":%u,\"disc\":%u,\"save\":%u}," \
    "\"video\":{\"edges\":%s,\"staged\":%s,\"emitted\":%s,\"arm\":%s," \
    "\"refused\":%s,\"rf_bits\":%u,\"mode\":%u,\"fpix\":%u," \
    "\"fb\":{\"ack\":%s,\"en\":%u},\"vi\":%u,\"res\":%s," \
    "\"w\":%u,\"h\":%u," \
    "\"geo\":{\"s\":%s,\"c\":%s,\"r\":%s,\"e\":%s,\"l\":%s," \
    "\"g\":%u,\"t\":%s}," \
    "\"pre\":{\"a\":%s,\"d\":%s,\"ch\":%s,\"cw\":%s,\"pk\":%s," \
    "\"bt\":%s,\"er\":%s,\"ff\":%s," \
    "\"hi\":%s,\"gc\":%s,\"af\":%s,\"ak\":%s,\"tf\":%s,\"st\":%u}," \
    "\"i2c\":{\"o\":\"%s\",\"bus\":%u,\"w\":%s,\"e\":%s,\"reg\":%u," \
    "\"fo\":%u,\"fr\":%u,\"fe\":%u,\"le\":%u,\"ve\":%s,\"pe\":%s," \
    "\"rp\":%s,\"tr\":%s,\"bk\":%u}," \
    "\"spd\":{\"s\":%s,\"dis\":%s,\"dv\":%s,\"nn\":%s,\"reg\":%u}}," \
    "\"input\":{\"rounds\":%s,\"evts\":%s,\"keys\":%s,\"kdrop\":%s," \
    "\"sweep\":%s,\"rel\":%s,\"mouse\":%s,\"kick\":%s," \
    "\"reb\":%s,\"rref\":%s,\"evict\":%s,\"efail\":%s," \
    "\"rterr\":%s,\"dev\":%s,\"fds\":%s,\"map\":%s,\"slot\":%s," \
    "\"gate\":%u,\"mchg\":%s,\"jmax\":%u,\"jp\":%u,\"aedge\":%s," \
    "\"mrem\":%s,\"kovf\":%s,\"uik\":%s,\"uikd\":%s," \
    "\"qdrop\":%s,\"rej\":%s," \
    "\"btn\":%u,\"btnq\":%s," \
    "\"pl\":{\"live\":%s,\"gh\":%u," \
    "\"k\":[%s,%s,%s,%s,%s,%s]}}," \
    "\"mgl\":{\"fi\":%s,\"ab\":%s,\"arm\":%s,\"pub\":%s,\"r0\":%u}," \
    "\"ftx\":{\"n\":%s,\"b\":%s,\"idx\":%u," \
    "\"win\":%s,\"wref\":%s,\"wec\":%u}," \
    "\"blk\":{\"rd\":%s,\"srv\":%s,\"err\":%s,\"ec\":%u," \
    "\"ovs\":%s,\"unc\":%s,\"blank\":%s,\"wf\":%s,\"leg\":%s," \
    "\"cfg\":%s,\"dw\":%s,\"def\":%s,\"exp\":%s,\"sec\":%s," \
    "\"pfx\":%s,\"stg\":%s,\"stale\":%s}," \
    "\"db\":{\"dec\":%s,\"bnd\":%s,\"ref\":%s,\"fb\":%s," \
    "\"ret\":%s,\"drf\":%s}," \
    "\"rt\":{\"cpu\":%u,\"cov\":%u,\"ok\":%llu,\"exp\":%llu," \
    "\"nm\":%u,\"err\":%u}," \
    "\"rnd\":{\"ep\":%u,\"ems\":%u," \
    "\"sn\":%u,\"smn\":%u,\"smx\":%u,\"sp\":%u,\"so\":%u," \
    "\"sc\":%u,\"si\":%u," \
    "\"ln\":%u,\"lmx\":%u,\"lp\":%u," \
    "\"lc\":%u,\"li\":%u,\"lk\":%u," \
    "\"wn\":%u,\"wa\":%u,\"wmx\":%u,\"wp\":%u,\"tov\":%u," \
    "\"asn\":%u,\"asx\":%u,\"asc\":%u,\"asi\":%u,\"ase\":%u,\"aso\":%u," \
    "\"aln\":%u,\"alx\":%u,\"alc\":%u,\"ali\":%u,\"alk\":%u," \
    "\"awx\":%u}," \
    "\"cd\":{\"dlm\":%u,\"dls\":%u,\"pf\":%u,\"hit\":%s,\"miss\":%s," \
    "\"dec\":%s,\"seek\":%s,\"drop\":%s,\"err\":%s," \
    "\"esd\":%s,\"epk\":%s,\"eref\":%s," \
    "\"wait\":%s,\"sent\":%s," \
    "\"dsec\":%s,\"idle\":%s,\"gate\":%s," \
    "\"st\":%u,\"trk\":%u,\"lba\":%d," \
    "\"dat\":%u,\"alba\":%d," \
    "\"sub\":%s,\"ssub\":%s,\"nores\":%s,\"dus\":%u,\"ev\":%s," \
    "\"bsy\":%s,\"eab\":%s}," \
    "\"ui\":{\"depth\":%s,\"top\":%u,\"vis\":%s,\"cellref\":%s," \
    "\"pageref\":%s,\"bev\":%s,\"bedge\":%s,\"blng\":%s," \
    "\"binj\":%s,\"bcrs\":%s,\"bhold\":%u}," \
    "\"frame\":{\"seq\":%u}," \
    "\"shot\":{\"drops\":%u,\"rdrops\":%u,\"ok\":%s,\"fail\":%s," \
    "\"cap\":%s,\"ref\":%s,\"torn\":%s}," \
    "\"diag\":{\"drops\":%u,\"trunc\":%u}}"

#define TASTY_RTSTATS_U8_MAX 255u
#define TASTY_RTSTATS_U16_MAX 65535u
#define TASTY_RTSTATS_U32_MAX 4294967295u
#define TASTY_RTSTATS_U64_MAX 18446744073709551615ull
#define TASTY_RTSTATS_BOOL_MAX 1u

#define TASTY_RTSTATS_I32_WIDEST (-2147483647 - 1)

namespace mister::fw {

inline constexpr const char* kRtstatsReasonWorstCase = "alarm";

inline constexpr const char* kFileSizeWorstCase = "18446744073709551615";

inline constexpr const char* kReplyWordWorstCase = "65535";

inline constexpr const char* kTallyWorstCase = "4294967295";

}

#define TASTY_RTSTATS_WORST_ARGS \
    TASTY_RTSTATS_U32_MAX, ::mister::fw::kRtstatsReasonWorstCase, TASTY_RTSTATS_U64_MAX, \
        TASTY_RTSTATS_U64_MAX, ::mister::fw::kFileSizeWorstCase, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, 256u, \
        TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U8_MAX, "255", ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kFileSizeWorstCase, ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_BOOL_MAX, \
        TASTY_RTSTATS_BOOL_MAX, TASTY_RTSTATS_BOOL_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, 511u, TASTY_RTSTATS_U8_MAX, \
        TASTY_RTSTATS_U32_MAX, ::mister::fw::kReplyWordWorstCase, TASTY_RTSTATS_BOOL_MAX, \
        TASTY_RTSTATS_BOOL_MAX, ::mister::fw::kReplyWordWorstCase, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kReplyWordWorstCase, \
        ::mister::fw::kReplyWordWorstCase, ::mister::fw::kReplyWordWorstCase, \
        ::mister::fw::kReplyWordWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kReplyWordWorstCase, TASTY_RTSTATS_U8_MAX, "configured", \
        TASTY_RTSTATS_U8_MAX, ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        TASTY_RTSTATS_U8_MAX, TASTY_RTSTATS_U8_MAX, TASTY_RTSTATS_U8_MAX, TASTY_RTSTATS_U16_MAX, \
        TASTY_RTSTATS_U16_MAX, ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_BOOL_MAX, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U8_MAX, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, \
        TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, \
        ::mister::fw::kTallyWorstCase, "63", 6u, "4294967295", "4294967295", "4294967295", \
        "4294967295", "4294967295", "4294967295", ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kFileSizeWorstCase, TASTY_RTSTATS_U16_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U16_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U16_MAX, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_BOOL_MAX, \
        static_cast<unsigned long long>(::mister::fw::kRtEvidenceAllApplied), \
        static_cast<unsigned long long>(::mister::fw::kRtEvidenceAllApplied), \
        (1u << ::mister::hal::kThreadSeats) - 1u, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, 536871u, TASTY_RTSTATS_U32_MAX, 4u, 23u, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, 536871u, 4u, 23u, 7u, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, 536871u, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, 4u, 23u, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, 4u, 23u, 7u, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, 16777215u, 2u, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, 255u, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_I32_WIDEST, 1u, \
        TASTY_RTSTATS_I32_WIDEST, ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, 41u, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX, TASTY_RTSTATS_U32_MAX, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, \
        ::mister::fw::kTallyWorstCase, ::mister::fw::kTallyWorstCase, TASTY_RTSTATS_U32_MAX, \
        TASTY_RTSTATS_U32_MAX
