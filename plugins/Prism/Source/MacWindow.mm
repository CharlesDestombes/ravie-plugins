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
} // namespace prism
