#include "app/Platform.h"

#include "audio/AppSettings.h"
#include "audio/AudioIO.h"
#include "core/Log.h"
#include "midi/MidiIO.h"
#include "ui/Canvas.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>

#import <Cocoa/Cocoa.h>

namespace ghovlz {

struct MacWindowState {
    AppHost* host = nullptr;
    std::unique_ptr<Canvas> canvas;
    AudioIO audio;
    MidiIO midi;
    bool reopenPending = false;
    int reopenAttempt = 0;
    std::chrono::steady_clock::time_point reopenAt {};
    bool quit = false;
};

namespace {

// The paint code lays out a fixed 1680x980 frame. The view scales that bitmap
// to the window and maps pointer coordinates back into it.
constexpr int kCanvasWidth = 1680;
constexpr int kCanvasHeight = 980;

constexpr unsigned short kKeyDelete = 51;
constexpr unsigned short kKeyEscape = 53;
constexpr unsigned short kKeyForwardDelete = 117;

void togglePlay(Engine& engine) {
    if (engine.playing())
        engine.stop();
    else
        engine.play();
}

void undoOrRedo(AppHost& host, bool redo) {
    if (!host.project)
        return;
    if (redo)
        host.undo.redo(*host.project);
    else
        host.undo.undo(*host.project);
    host.engine->setProject(host.project);
}

void routePointer(MacWindowState& state, const PointerEvent& pointer) {
    AppHost& host = *state.host;
    if (uiPointer(host.frame, host.project.get(), host.engine, host.project, host.themes, pointer))
        return;
    if (pointer.phase != PointerEvent::Phase::Down)
        return;
    const Hit hit = hitTest(pointer.x, pointer.y, kCanvasWidth, kCanvasHeight, 1.f, host.frame.view);
    if (hit == Hit::Play) {
        togglePlay(*host.engine);
    } else if (hit == Hit::Stop) {
        host.engine->stop();
        host.engine->seek(0);
    } else if (hit == Hit::Rec) {
        host.engine->setRecording(!host.engine->recording());
    } else if (hit == Hit::Loop && host.project) {
        host.project->loop = !host.project->loop;
        host.engine->setProject(host.project);
    } else if (hit == Hit::Metro && host.project) {
        host.project->metronome = !host.project->metronome;
        host.engine->setProject(host.project);
    } else {
        host.frame.view = viewFromHit(hit, host.frame.view);
    }
}

bool routeKey(MacWindowState& state, NSEvent* event) {
    AppHost& host = *state.host;
    const NSEventModifierFlags mods = event.modifierFlags;
    NSString* bare = event.charactersIgnoringModifiers.lowercaseString;
    const unichar key = bare.length > 0 ? [bare characterAtIndex:0] : 0;
    if (mods & NSEventModifierFlagCommand) {
        if (key == 'z') {
            undoOrRedo(host, (mods & NSEventModifierFlagShift) != 0);
            return true;
        }
        if (key == 'q' || key == 'w') {
            state.quit = true;
            return true;
        }
        return false;
    }
    if (event.keyCode == kKeyDelete || event.keyCode == kKeyForwardDelete) {
        if (uiKey(host.frame, host.project.get(), host.engine, host.project, host.themes, KeyEvent{0, true}))
            return true;
    } else if (event.characters.length == 1) {
        const unichar typed = [event.characters characterAtIndex:0];
        // 0xF700 and up are AppKit's arrow and function keys, not text.
        const bool text = typed >= 32 && typed != 127 && typed < 0xF700;
        if (text && uiKey(host.frame, host.project.get(), host.engine, host.project, host.themes, KeyEvent{typed, false}))
            return true;
    }
    if (event.keyCode == kKeyEscape || key == 'q') {
        state.quit = true;
    } else if (key == ' ') {
        togglePlay(*host.engine);
    } else if (key >= '1' && key <= '8') {
        host.frame.view = static_cast<View>(key - '1');
    } else {
        return false;
    }
    return true;
}

void refresh(MacWindowState& state) {
    AppHost& host = *state.host;
    const auto now = std::chrono::steady_clock::now();
    if (state.audio.wantsReopen()) {
        if (!state.reopenPending) {
            state.reopenPending = true;
            state.reopenAt = now + std::chrono::milliseconds(recoverBackoffMs(state.reopenAttempt));
        } else if (now >= state.reopenAt) {
            state.reopenPending = false;
            if (state.audio.recover()) {
                GHOVLZ_LOG_INFO("audio device reopened on " << state.audio.backendName());
                state.reopenAttempt = 0;
            } else {
                GHOVLZ_LOG_WARN("audio device reopen attempt " << state.reopenAttempt << " failed");
                ++state.reopenAttempt;
            }
            host.frame.audioBackend = state.audio.backendName();
        }
    }
    state.midi.poll();
    host.engine->pumpEditors();
    host.frame.playing = host.engine->playing();
    host.frame.recording = host.engine->recording();
    host.frame.playhead = host.engine->playhead();
    host.frame.cpu = host.engine->cpuLoad();
    state.canvas->begin();
    paintFrame(*state.canvas, host.frame);
    state.canvas->end();
}

NSMenu* makeMenuBar() {
    NSMenu* bar = [[NSMenu alloc] init];
    NSMenuItem* appItem = [[NSMenuItem alloc] init];
    [bar addItem:appItem];
    NSMenu* appMenu = [[NSMenu alloc] init];
    [appMenu addItemWithTitle:@"Quit GHOVLZ! DAW" action:@selector(terminate:) keyEquivalent:@"q"];
    appItem.submenu = appMenu;
    return bar;
}

} // namespace
} // namespace ghovlz

@interface GhovlzView : NSView
@property(nonatomic, assign) ghovlz::MacWindowState* state;
@end

@implementation GhovlzView

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event {
    (void)event;
    return YES;
}

- (void)route:(NSEvent*)event phase:(ghovlz::PointerEvent::Phase)phase {
    if (!_state)
        return;
    const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
    const NSSize size = self.bounds.size;
    ghovlz::PointerEvent pointer;
    pointer.phase = phase;
    pointer.x = static_cast<float>(size.width > 0 ? local.x * ghovlz::kCanvasWidth / size.width : local.x);
    pointer.y = static_cast<float>(size.height > 0 ? local.y * ghovlz::kCanvasHeight / size.height : local.y);
    pointer.fine = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    ghovlz::routePointer(*_state, pointer);
}

- (void)mouseDown:(NSEvent*)event {
    [self route:event phase:ghovlz::PointerEvent::Phase::Down];
}

- (void)mouseUp:(NSEvent*)event {
    [self route:event phase:ghovlz::PointerEvent::Phase::Up];
}

- (void)mouseDragged:(NSEvent*)event {
    [self route:event phase:ghovlz::PointerEvent::Phase::Move];
}

- (void)mouseMoved:(NSEvent*)event {
    [self route:event phase:ghovlz::PointerEvent::Phase::Move];
}

- (void)keyDown:(NSEvent*)event {
    if (_state)
        ghovlz::routeKey(*_state, event);
}

- (BOOL)performKeyEquivalent:(NSEvent*)event {
    if (_state && (event.modifierFlags & NSEventModifierFlagCommand) && ghovlz::routeKey(*_state, event))
        return YES;
    return [super performKeyEquivalent:event];
}

- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    if (!_state || !_state->canvas)
        return;
    ghovlz::Canvas& canvas = *_state->canvas;
    const uint8_t* rgba = ghovlz::softwarePixels(canvas);
    if (!rgba)
        return;
    const size_t w = static_cast<size_t>(canvas.width());
    const size_t h = static_cast<size_t>(canvas.height());
    CFDataRef bytes = CFDataCreate(kCFAllocatorDefault, rgba, static_cast<CFIndex>(w * h * 4));
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(bytes);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef image = CGImageCreate(w, h, 8, 32, w * 4, space, static_cast<CGBitmapInfo>(kCGImageAlphaNoneSkipLast),
                                     provider, nullptr, false, kCGRenderingIntentDefault);
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    const NSRect bounds = self.bounds;
    CGContextSaveGState(ctx);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    // CGContextDrawImage puts row 0 at the top of a y-up space, and this view is flipped.
    CGContextTranslateCTM(ctx, 0, bounds.size.height);
    CGContextScaleCTM(ctx, 1, -1);
    CGContextDrawImage(ctx, CGRectMake(0, 0, bounds.size.width, bounds.size.height), image);
    CGContextRestoreGState(ctx);
    CGImageRelease(image);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);
    CFRelease(bytes);
}

@end

@interface GhovlzAppDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@property(nonatomic, assign) ghovlz::MacWindowState* state;
@end

@implementation GhovlzAppDelegate

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender {
    (void)sender;
    if (_state)
        _state->quit = true;
    return NSTerminateCancel;
}

- (void)windowWillClose:(NSNotification*)notification {
    (void)notification;
    if (_state)
        _state->quit = true;
}

@end

namespace ghovlz {

int runWindow(AppHost& host) {
    @autoreleasepool {
        MacWindowState state;
        state.host = &host;

        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        GhovlzAppDelegate* delegate = [[GhovlzAppDelegate alloc] init];
        delegate.state = &state;
        NSApp.delegate = delegate;
        NSApp.mainMenu = makeMenuBar();
        [NSApp finishLaunching];

        const NSRect visible =
            NSScreen.mainScreen ? NSScreen.mainScreen.visibleFrame : NSMakeRect(0, 0, kCanvasWidth, kCanvasHeight);
        const CGFloat fit = std::min({1.0, visible.size.width * 0.95 / kCanvasWidth, visible.size.height * 0.9 / kCanvasHeight});
        const NSRect content = NSMakeRect(0, 0, std::floor(kCanvasWidth * fit), std::floor(kCanvasHeight * fit));
        NSWindow* window = [[NSWindow alloc]
            initWithContentRect:content
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                                NSWindowStyleMaskResizable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        window.releasedWhenClosed = NO;
        window.title = @"GHOVLZ! DAW";
        window.contentAspectRatio = NSMakeSize(kCanvasWidth, kCanvasHeight);
        window.acceptsMouseMovedEvents = YES;
        window.delegate = delegate;
        GhovlzView* view = [[GhovlzView alloc] initWithFrame:content];
        view.state = &state;
        window.contentView = view;
        [window makeFirstResponder:view];
        [window center];
        [window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];

        const AppSettings saved = AppSettings::load(AppSettings::userPath());
        const OpenFallback opened =
            openOrFallback(saved, [&](const AudioSettings& settings) { return state.audio.open(host.engine, settings); });
        host.frame.audioBackend = state.audio.backendName();
        host.frame.prefBackend = opened.used.backend;
        host.frame.prefDevice = opened.used.device.empty() ? "Default" : opened.used.device;
        host.frame.prefRate = opened.used.sampleRate;
        host.frame.prefFrames = opened.used.frames;
        host.frame.prefMessage = opened.message;
        GHOVLZ_LOG_INFO("audio " << state.audio.backendName() << " at " << opened.used.sampleRate << " Hz, "
                                 << opened.used.frames << " frames");
        if (!opened.message.empty())
            GHOVLZ_LOG_WARN(opened.message);
        state.midi.open();
        host.frame.midiPort = state.midi.portName();
        GHOVLZ_LOG_INFO("midi " << (state.midi.portName().empty() ? "no input port" : state.midi.portName()));
        host.frame.backend = "CPU";
        state.canvas = makeSoftwareCanvas(kCanvasWidth, kCanvasHeight);

        const auto framePeriod = std::chrono::milliseconds(16);
        auto lastFrame = std::chrono::steady_clock::now() - framePeriod;
        while (!state.quit) {
            @autoreleasepool {
                NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                    untilDate:[NSDate dateWithTimeIntervalSinceNow:0.004]
                                                       inMode:NSDefaultRunLoopMode
                                                      dequeue:YES];
                while (event) {
                    [NSApp sendEvent:event];
                    event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES];
                }
                const auto now = std::chrono::steady_clock::now();
                if (now - lastFrame >= framePeriod) {
                    lastFrame = now;
                    refresh(state);
                    [view display];
                }
            }
        }

        GHOVLZ_LOG_INFO("window closed");
        window.delegate = nil;
        NSApp.delegate = nil;
        [window close];
        state.audio.close();
        state.midi.close();
    }
    return 0;
}

} // namespace ghovlz
