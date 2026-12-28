// The parts of the Mac that `ui` has no door for: the window's chrome, menus, file panels, files dropped
// on the window, the Keychain, and `ssh`. Everything runs on the main thread except where it says so.
#import <AppKit/AppKit.h>
#import <Security/Security.h>
#import <objc/runtime.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>

extern char **environ;

static NSString *text(const uint8_t *s, size_t n) {
    return [[NSString alloc] initWithBytes:s length:n encoding:NSUTF8StringEncoding] ?: @"";
}

// Copies all of `s`, or nothing when it does not fit.
static size_t put(NSString *s, uint8_t *out, size_t cap) {
    NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
    if (!d || d.length > cap) return 0;
    if (d.length) memcpy(out, d.bytes, d.length);
    return d.length;
}

static NSWindow *window(void);

// Where the line at the top can be pressed, from left to right in points: two stretches, each a start and an end.
static double hot[4];
static const double hot_tall = 40;

static BOOL is_hot(NSWindow *w, NSPoint p) {
    double y = NSHeight(w.contentView.frame) - p.y;
    return y >= 0 && y <= hot_tall && ((p.x >= hot[0] && p.x < hot[1]) || (p.x >= hot[2] && p.x < hot[3]));
}

// The Mac starts moving a window before the app hears of the press, so the window is held still while the pointer is over a tab or a button.
static void hold_still(NSWindow *w) {
    BOOL free = !is_hot(w, w.mouseLocationOutsideOfEventStream);
    if (w && w.movable != free) w.movable = free;
}

void snom_hot(double a, double b, double c, double d) {
    hot[0] = a; hot[1] = b; hot[2] = c; hot[3] = d;
    hold_still(window());
}

// The Mac keeps clicks at the top of a window for moving it. The ones on a tab or a button go to the app instead.
static NSEvent *title_click(NSEvent *e) {
    static NSView *held;
    NSWindow *w = window();
    if (e.type == NSEventTypeMouseMoved) { if (w) hold_still(w); return e; }
    if (e.type == NSEventTypeLeftMouseDown) {
        held = nil;
        if (!w || e.window != w || !w.isKeyWindow) return e;
        NSPoint p = e.locationInWindow;
        if (!is_hot(w, p)) return e;
        held = [w.contentView hitTest:[w.contentView.superview convertPoint:p fromView:nil]] ?: w.contentView;
        [held mouseDown:e];
        return nil;
    }
    if (!held) return e;
    NSView *v = held;
    if (e.type == NSEventTypeLeftMouseUp) { held = nil; [v mouseUp:e]; hold_still(w); } else [v mouseDragged:e];
    return nil;
}

static double pinched = 1, pinch_x, pinch_y;
// How far two fingers spread since the last time somebody asked, as a factor, and where in the window.
static double pinch_get(uint64_t what) { double was = pinched; if (what == 0) { pinched = 1; return was; } return what == 1 ? pinch_x : pinch_y; }
double snom_pinch(uint64_t what) { return pinch_get(what); }

// An empty toolbar makes the title bar as tall as the tabs, with its buttons in the middle. Full screen has no use for it.
static void tall_title(NSWindow *w) {
    NSToolbar *bar = [[NSToolbar alloc] initWithIdentifier:@"top"];
    bar.allowsUserCustomization = NO;
    w.toolbar = bar;
    w.toolbarStyle = NSWindowToolbarStyleUnifiedCompact;
    w.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
    NSNotificationCenter *c = NSNotificationCenter.defaultCenter;
    [c addObserverForName:NSWindowWillEnterFullScreenNotification object:w queue:nil usingBlock:^(NSNotification *n) { (void)n; bar.visible = NO; }];
    [c addObserverForName:NSWindowWillExitFullScreenNotification object:w queue:nil usingBlock:^(NSNotification *n) { (void)n; bar.visible = YES; }];
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskMagnify handler:^NSEvent *(NSEvent *e) { pinched *= 1 + e.magnification; pinch_x = e.locationInWindow.x; pinch_y = e.window.contentView.frame.size.height - e.locationInWindow.y; return e; }];
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskMouseMoved | NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp | NSEventMaskLeftMouseDragged handler:^NSEvent *(NSEvent *e) { return title_click(e); }];
}

static NSWindow *window(void) {
    for (NSWindow *w in NSApp.windows)
        if ((w.styleMask & NSWindowStyleMaskTitled) && ![w isKindOfClass:NSPanel.class]) return w;
    return nil;
}

uint64_t snom_zone(void) { return (uint64_t)(NSTimeZone.localTimeZone.secondsFromGMT + 86400); }
uint64_t snom_reduce_motion(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }

// The appearance the person chose for the whole Mac, whatever this window wears.
uint64_t snom_system_dark(void) {
    return [[NSUserDefaults.standardUserDefaults stringForKey:@"AppleInterfaceStyle"] isEqualToString:@"Dark"];
}

// Presses the window as a hand would, for scripts that try out what only a real window does.
void snom_try_click(double x, double y) {
    NSWindow *w = window();
    NSPoint p = NSMakePoint(x, NSHeight(w.contentView.frame) - y);
    NSEventType all[] = { NSEventTypeMouseMoved, NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp };
    for (int i = 0; i < 3; i++) [NSApp postEvent:[NSEvent mouseEventWithType:all[i] location:p modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1] atStart:NO];
}

uint64_t snom_visible(void) {
    NSWindow *w = window();
    return w && w.isVisible && !w.isMiniaturized && (w.occlusionState & NSWindowOcclusionStateVisible);
}

// The title bar melts into the content, and the window opens where it was left. One of a size that was asked for opens in the middle, and is not remembered.
void snom_window_setup(double wide, double tall) {
    NSWindow *w = window();
    w.titlebarAppearsTransparent = YES;
    w.titleVisibility = NSWindowTitleHidden;
    w.styleMask |= NSWindowStyleMaskFullSizeContentView;
    tall_title(w);
    if (wide < 1 || tall < 1) { [w setFrameAutosaveName:@"snom-sql"]; return; }
    [w setFrame:NSMakeRect(0, 0, wide, tall) display:YES];
    [w center];
}

void snom_window_title(const uint8_t *s, size_t n) { window().title = text(s, n); }

// A double click where the title bar would be does what the person set for title bars.
void snom_window_zoom(void) { [window() performZoom:nil]; }

// The app's own folder, made when missing.
size_t snom_folder(uint8_t *out, size_t cap) {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSString *path = [[fm URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject.path stringByAppendingPathComponent:@"snom-sql"];
    [fm createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil];
    return put(path, out, cap);
}

void snom_open_url(const uint8_t *s, size_t n) {
    NSURL *u = [NSURL URLWithString:text(s, n)];
    if (u) [NSWorkspace.sharedWorkspace openURL:u];
}

void snom_reveal(const uint8_t *s, size_t n) {
    [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:text(s, n)]]];
}

/// Opens a text file in whatever this person edits text with.
void snom_open_text(const uint8_t *s, size_t n) {
    [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:text(s, n)]];
}

// ---- Panels

size_t snom_pick_file(uint8_t *out, size_t cap) {
    NSOpenPanel *p = [NSOpenPanel openPanel];
    p.allowsOtherFileTypes = YES;
    p.treatsFilePackagesAsDirectories = YES;
    return [p runModal] == NSModalResponseOK ? put(p.URL.path, out, cap) : 0;
}

size_t snom_pick_folder(uint8_t *out, size_t cap) {
    NSOpenPanel *p = [NSOpenPanel openPanel];
    p.canChooseFiles = NO;
    p.canChooseDirectories = YES;
    return [p runModal] == NSModalResponseOK ? put(p.URL.path, out, cap) : 0;
}

size_t snom_save_file(const uint8_t *name, size_t n, uint8_t *out, size_t cap) {
    NSSavePanel *p = [NSSavePanel savePanel];
    p.nameFieldStringValue = text(name, n);
    p.canCreateDirectories = YES;
    return [p runModal] == NSModalResponseOK ? put(p.URL.path, out, cap) : 0;
}

// ---- Dropped files

static NSString *dropped;
static NSDragOperation drop_on(id self, SEL _cmd, id<NSDraggingInfo> info) {
    (void)self; (void)_cmd;
    return [info.draggingPasteboard canReadObjectForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}] ? NSDragOperationCopy : NSDragOperationNone;
}
static BOOL drop_yes(id self, SEL _cmd, id<NSDraggingInfo> info) { (void)self; (void)_cmd; (void)info; return YES; }
static BOOL drop_do(id self, SEL _cmd, id<NSDraggingInfo> info) {
    (void)self; (void)_cmd;
    NSURL *u = [info.draggingPasteboard readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}].firstObject;
    dropped = u.path;
    return dropped != nil;
}

void snom_drop_setup(void) {
    NSView *view = window().contentView;
    if (!view) return;
    Class cls = object_getClass(view);
    class_addMethod(cls, @selector(draggingEntered:), (IMP)drop_on, "Q@:@");
    class_addMethod(cls, @selector(draggingUpdated:), (IMP)drop_on, "Q@:@");
    class_addMethod(cls, @selector(prepareForDragOperation:), (IMP)drop_yes, "c@:@");
    class_addMethod(cls, @selector(performDragOperation:), (IMP)drop_do, "c@:@");
    [view registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
}

size_t snom_drop_take(uint8_t *out, size_t cap) {
    size_t n = dropped ? put(dropped, out, cap) : 0;
    dropped = nil;
    return n;
}

// ---- Menus. Every item of ours carries a number; Blood asks for the last one chosen.

static uint64_t chosen, quitting, unsaved;

@interface SnomShell : NSObject
@end
@implementation SnomShell
- (void)choose:(NSMenuItem *)item { chosen = (uint64_t)item.tag; }
@end

static SnomShell *shell(void) {
    static SnomShell *one;
    if (!one) one = [SnomShell new];
    return one;
}

// Files opened from the Finder arrive like dropped ones.
static void opened(id self, SEL _cmd, NSApplication *app, NSArray<NSURL *> *urls) {
    (void)self; (void)_cmd; (void)app;
    for (NSURL *u in urls) if (u.isFileURL) { dropped = u.path; break; }
}

// Quitting and closing are only noted. The app saves its tabs, asks about changes that are not saved, and then goes by itself.
static NSApplicationTerminateReply leaving(id self, SEL _cmd, NSApplication *app) {
    (void)self; (void)_cmd; (void)app;
    // Holding back would call off a log out or a restart, so that only happens when there is something to lose.
    if (!unsaved && [NSAppleEventManager.sharedAppleEventManager.currentAppleEvent attributeDescriptorForKeyword:kAEQuitReason]) return NSTerminateNow;
    quitting = 1;
    if (unsaved) { [NSApp activateIgnoringOtherApps:YES]; [window() makeKeyAndOrderFront:nil]; }
    return NSTerminateCancel;
}
static BOOL closing(id self, SEL _cmd, NSWindow *w) { (void)self; (void)_cmd; (void)w; quitting = 1; return NO; }

// The window's framework owns the app, so it is taught this before the window opens: a file opened from the Finder is handed over while the app is still starting.
void snom_early(void) {
    Class owner = objc_getClass("UiAppDelegate");
    if (owner) class_addMethod(owner, @selector(application:openURLs:), (IMP)opened, "v@:@@");
    if (owner) class_replaceMethod(owner, @selector(applicationShouldTerminate:), (IMP)leaving, "Q@:@");
}

static NSMenuItem *item(NSMenu *m, NSString *title, SEL action, NSString *key) { return [m addItemWithTitle:title action:action keyEquivalent:key]; }
static void own(NSMenu *m, NSString *title, NSInteger tag, NSString *key, NSEventModifierFlags mods) {
    NSMenuItem *i = item(m, title, @selector(choose:), key);
    i.target = shell();
    i.tag = tag;
    if (key.length) i.keyEquivalentModifierMask = mods;
}

void snom_menu_setup(void) {
    if (!NSApp) return;
    id owner = window().delegate;
    if (owner) class_replaceMethod(object_getClass(owner), @selector(windowShouldClose:), (IMP)closing, "c@:@");
    [NSUserDefaults.standardUserDefaults registerDefaults:@{ @"NSDisabledDictationMenuItem": @YES, @"NSDisabledCharacterPaletteMenuItem": @YES }];
    NSWindow.allowsAutomaticWindowTabbing = NO;
    const NSEventModifierFlags cmd = NSEventModifierFlagCommand, shift = NSEventModifierFlagShift;
    NSMenu *bar = [NSMenu new];

    NSMenu *app = [[NSMenu alloc] initWithTitle:@"snom-sql"];
    item(app, @"About snom-sql", @selector(orderFrontStandardAboutPanel:), @"");
    own(app, @"Check for Updates…", 17, @"", 0);
    [app addItem:NSMenuItem.separatorItem];
    own(app, @"Settings…", 1, @",", cmd);
    [app addItem:NSMenuItem.separatorItem];
    item(app, @"Hide snom-sql", @selector(hide:), @"h");
    item(app, @"Hide Others", @selector(hideOtherApplications:), @"h").keyEquivalentModifierMask = cmd | NSEventModifierFlagOption;
    item(app, @"Show All", @selector(unhideAllApplications:), @"");
    [app addItem:NSMenuItem.separatorItem];
    item(app, @"Quit snom-sql", @selector(terminate:), @"q");
    item(bar, @"snom-sql", NULL, @"").submenu = app;

    NSMenu *file = [[NSMenu alloc] initWithTitle:@"File"];
    own(file, @"New Query", 2, @"t", cmd);
    own(file, @"New Connection…", 3, @"n", cmd);
    [file addItem:NSMenuItem.separatorItem];
    own(file, @"Import…", 4, @"", 0);
    own(file, @"Export…", 5, @"e", cmd | shift);
    [file addItem:NSMenuItem.separatorItem];
    own(file, @"Back Up…", 8, @"", 0);
    own(file, @"Restore…", 9, @"", 0);
    [file addItem:NSMenuItem.separatorItem];
    own(file, @"Close Tab", 6, @"w", cmd);
    own(file, @"Disconnect", 7, @"", 0);
    item(bar, @"File", NULL, @"").submenu = file;

    NSMenu *edit = [[NSMenu alloc] initWithTitle:@"Edit"];
    item(edit, @"Undo", @selector(undo:), @"z");
    item(edit, @"Redo", @selector(redo:), @"Z");
    [edit addItem:NSMenuItem.separatorItem];
    item(edit, @"Cut", @selector(cut:), @"x");
    item(edit, @"Copy", @selector(copy:), @"c");
    item(edit, @"Paste", @selector(paste:), @"v");
    item(edit, @"Select All", @selector(selectAll:), @"a");
    item(bar, @"Edit", NULL, @"").submenu = edit;

    NSMenu *view = [[NSMenu alloc] initWithTitle:@"View"];
    own(view, @"Command Palette", 10, @"k", cmd);
    own(view, @"Go to Table", 11, @"p", cmd);
    own(view, @"History", 12, @"y", cmd);
    [view addItem:NSMenuItem.separatorItem];
    own(view, @"Sidebar", 13, @"b", cmd);
    own(view, @"Row Details", 14, @"i", cmd);
    own(view, @"Reload", 15, @"r", cmd);
    [view addItem:NSMenuItem.separatorItem];
    own(view, @"Light or Dark", 16, @"l", cmd | shift);
    item(bar, @"View", NULL, @"").submenu = view;

    NSMenu *win = [[NSMenu alloc] initWithTitle:@"Window"];
    item(win, @"Minimise", @selector(performMiniaturize:), @"m");
    item(win, @"Zoom", @selector(performZoom:), @"");
    item(bar, @"Window", NULL, @"").submenu = win;

    NSMenu *help = [[NSMenu alloc] initWithTitle:@"Help"];
    own(help, @"Keyboard Shortcuts", 20, @"/", cmd);
    item(bar, @"Help", NULL, @"").submenu = help;

    NSApp.mainMenu = bar;
    NSApp.windowsMenu = win;
}

uint64_t snom_menu_take(void) { uint64_t c = chosen; chosen = 0; return c; }
uint64_t snom_quitting(uint64_t waiting) { uint64_t was = quitting; quitting = 0; unsaved = waiting; return was; }

// ---- The Keychain. One item for each connection and kind of secret, under the service "snom-sql".

// Settings kept in another folder have passwords of their own. The name is in the environment for the copy that `ssh` starts.
void snom_secret_room(const uint8_t *s, size_t n) { setenv("SNOM_ROOM", text(s, n).UTF8String, 1); }
static NSString *service(void) {
    const char *room = getenv("SNOM_ROOM");
    return room && *room ? [@"snom-sql " stringByAppendingString:@(room)] : @"snom-sql";
}
static NSMutableDictionary *item_for(const uint8_t *name, size_t n) {
    return [@{ (id)kSecClass: (id)kSecClassGenericPassword, (id)kSecAttrService: service(), (id)kSecAttrAccount: text(name, n) } mutableCopy];
}

// 1 when saved. An empty secret removes the item.
uint64_t snom_secret_set(const uint8_t *name, size_t n, const uint8_t *secret, size_t len) {
    NSMutableDictionary *q = item_for(name, n);
    if (len == 0) { SecItemDelete((CFDictionaryRef)q); return 1; }
    NSData *d = [NSData dataWithBytes:secret length:len];
    OSStatus s = SecItemUpdate((CFDictionaryRef)q, (CFDictionaryRef)@{ (id)kSecValueData: d });
    if (s == errSecItemNotFound) {
        q[(id)kSecValueData] = d;
        q[(id)kSecAttrLabel] = @"snom-sql connection";
        s = SecItemAdd((CFDictionaryRef)q, NULL);
    }
    return s == errSecSuccess;
}

size_t snom_secret_get(const uint8_t *name, size_t n, uint8_t *out, size_t cap) {
    NSMutableDictionary *q = item_for(name, n);
    q[(id)kSecReturnData] = @YES;
    CFTypeRef got = NULL;
    if (SecItemCopyMatching((CFDictionaryRef)q, &got) != errSecSuccess) return 0;
    NSData *d = CFBridgingRelease(got);
    if (d.length > cap) return 0;
    memcpy(out, d.bytes, d.length);
    return d.length;
}

// ---- SSH. Called from a connection's own thread.

typedef struct { pid_t pid; int log; bool done; int code; } Ssh;

void snom_nap(uint64_t ms) { usleep((useconds_t)(ms * 1000)); }

// A port nobody is using right now.
uint64_t snom_free_port(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t n = sizeof a;
    uint64_t port = 0;
    if (bind(s, (struct sockaddr *)&a, n) == 0 && getsockname(s, (struct sockaddr *)&a, &n) == 0) port = ntohs(a.sin_port);
    close(s);
    return port;
}

// Starts `ssh` with arguments that each end in a zero byte. `ask` names the Keychain item that answers
// when ssh wants a password: ssh then runs this very program, which prints it.
uint64_t snom_ssh_start(const uint8_t *args, size_t n, const uint8_t *ask, size_t ask_n) {
    char *copy = malloc(n + 1);
    memcpy(copy, args, n);
    copy[n] = 0;
    char *argv[64] = { "/usr/bin/ssh" };
    int c = 1;
    // For trying things out without the person's own config and known hosts.
    char *config = getenv("SNOM_SSH_CONFIG");
    if (config) { argv[c++] = "-F"; argv[c++] = config; }
    for (size_t i = 0; i < n && c < 63; i += strlen(copy + i) + 1) argv[c++] = copy + i;
    int out[2];
    if (pipe(out) != 0) { free(copy); return 0; }
    fcntl(out[0], F_SETFL, O_NONBLOCK);
    fcntl(out[0], F_SETFD, FD_CLOEXEC);
    @autoreleasepool {
        NSMutableArray<NSString *> *env = [NSMutableArray array];
        for (char **e = environ; *e; e++) if (strncmp(*e, "SSH_ASKPASS", 11) != 0) [env addObject:@(*e)];
        if (ask_n) {
            [env addObject:[NSString stringWithFormat:@"SSH_ASKPASS=%@", NSBundle.mainBundle.executablePath ?: @""]];
            [env addObject:@"SSH_ASKPASS_REQUIRE=force"];
            [env addObject:[NSString stringWithFormat:@"SNOM_ASK=%@", text(ask, ask_n)]];
        }
        char **envp = calloc(env.count + 1, sizeof *envp);
        for (NSUInteger i = 0; i < env.count; i++) envp[i] = strdup(env[i].UTF8String);
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_adddup2(&fa, out[1], 2);
        posix_spawnattr_t at;
        posix_spawnattr_init(&at);
        posix_spawnattr_setflags(&at, POSIX_SPAWN_CLOEXEC_DEFAULT);
        Ssh *s = calloc(1, sizeof *s);
        int bad = posix_spawn(&s->pid, argv[0], &fa, &at, argv, envp);
        posix_spawn_file_actions_destroy(&fa);
        posix_spawnattr_destroy(&at);
        for (NSUInteger i = 0; i < env.count; i++) free(envp[i]);
        free(envp);
        free(copy);
        close(out[1]);
        if (bad) { close(out[0]); free(s); return 0; }
        s->log = out[0];
        return (uint64_t)s;
    }
}

// 1 while it runs.
uint64_t snom_ssh_alive(uint64_t h) {
    Ssh *s = (Ssh *)h;
    if (!s->done && waitpid(s->pid, &s->code, WNOHANG) == s->pid) s->done = true;
    return !s->done;
}

size_t snom_ssh_log(uint64_t h, uint8_t *out, size_t cap) {
    ssize_t n = read(((Ssh *)h)->log, out, cap);
    return n > 0 ? (size_t)n : 0;
}

void snom_ssh_stop(uint64_t h) {
    Ssh *s = (Ssh *)h;
    if (!s->done) { kill(s->pid, SIGTERM); waitpid(s->pid, &s->code, 0); }
    close(s->log);
    free(s);
}
