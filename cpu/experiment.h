#include "common.h"
static int experiment(void) {
    int stage=1, misc_attempt=0, ctl_attempt=0, failed=0;
    if (!preflight() || !measure(0)) return 1;
    misc_attempt=1;
    if (!set_eist(1)) goto restore;
    stage=2;
    if (!measure(1)) goto restore;
    stage=3;
    ctl_attempt=1;
    if (!set_target(1)) goto restore;
    stage=4;
    if (measure(2)) stage=0;
restore:
    if (ctl_attempt && !set_target(0) && !set_target(0)) failed=1;
    if (misc_attempt && !set_eist(0) && !set_eist(0)) failed=1;
    if (!restored()) failed=1;
    if (failed) return 6;
    if (!measure(3)) return 5;
    return stage;
}
