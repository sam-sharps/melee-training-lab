/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pc/frame_activity.h"
#include "pc/pc.h"

#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSString.h>

#include <cstdlib>
#include <cstring>

namespace {
bool initialized = false;
bool enabled = true;
bool requested = false;
bool stopped = false;
/* This translation unit uses ARC. Retain the API's token until endActivity;
 * deallocating it early would silently end the timing request. */
id<NSObject> activity = nil;
constexpr NSActivityOptions options =
    NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical;
static_assert((options & NSActivityIdleSystemSleepDisabled) == 0);
static_assert((options & NSActivityIdleDisplaySleepDisabled) == 0);

void initialize() {
    if (initialized) return;
    const char* value = std::getenv("MELEE_MAC_TIMING_ACTIVITY");
    enabled = !value || std::strcmp(value, "0") != 0;
    initialized = true;
    pc_log_line("timing activity: enabled=%d token=inactive idle-system-sleep=allowed display-sleep=unchanged",
                enabled ? 1 : 0);
}

void release() {
    if (!activity) return;
    [NSProcessInfo.processInfo endActivity:activity];
    activity = nil;
    pc_log_line("timing activity: token=released");
}
} // namespace

extern "C" void pc_frame_activity_set_active(bool active) {
    if (stopped) return;
    initialize();
    if (requested == active) return;
    requested = active;
    if (!enabled) return;
    if (!active) {
        release();
        return;
    }
    @autoreleasepool {
        activity = [NSProcessInfo.processInfo beginActivityWithOptions:options
            reason:@"Native Melee active gameplay frame timing"];
    }
    pc_log_line("timing activity: token=%s idle-system-sleep=allowed display-sleep=unchanged",
                activity ? "active" : "unavailable");
    /* A failed request is not retried on every frame. A later inactive/active
     * transition may retry without adding work to the steady frame loop. */
}

extern "C" bool pc_frame_activity_is_active(void) {
    return activity != nil;
}

extern "C" void pc_frame_activity_shutdown(void) {
    if (stopped) return;
    release();
    requested = false;
    stopped = true;
}
