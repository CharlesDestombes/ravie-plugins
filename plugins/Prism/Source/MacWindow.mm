#include "MacWindow.h"

#import <AppKit/AppKit.h>

namespace prism
{
void raiseAboveMenuBar (void* nativeView)
{
    NSView* view = (NSView*) nativeView;
    NSWindow* window = view != nil ? [view window] : nil;
    if (window == nil)
        return;
    // Au-dessus de la barre des menus et du Dock, sur l'écran choisi, et visible même si un
    // autre bureau (Space) ou une appli en plein écran est affiché sur cet écran.
    [window setLevel:NSStatusWindowLevel + 1];
    [window setCollectionBehavior:NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary
                                  | NSWindowCollectionBehaviorStationary];
    [window setHidesOnDeactivate:NO];
}

void keepFullSpeedDuringShow (bool on)
{
    // (fichier compilé sans ARC : retain / release à la main)
    static id activity = nil;
    if (on && activity == nil)
        activity = [[[NSProcessInfo processInfo] beginActivityWithOptions:(NSActivityUserInitiated | NSActivityLatencyCritical)
                                                                   reason:@"Prism Live : visuels et lumieres en direct"] retain];
    else if (! on && activity != nil)
    {
        [[NSProcessInfo processInfo] endActivity:activity];
        [activity release];
        activity = nil;
    }
}
} // namespace prism
