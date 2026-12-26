// The parts of the Mac that `ui` has no door for.
#import <AppKit/AppKit.h>

uint64_t snom_reduce_motion(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }
