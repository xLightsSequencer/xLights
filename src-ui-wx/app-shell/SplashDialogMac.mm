/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/window.h>

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

// Startup runs in the frame's constructor and never reaches the run loop, so
// wx's Update() (displayIfNeeded on a layer-backed window) leaves the splash
// unpainted. Draw it now and commit the layer to the screen.
void SplashDisplayNow(wxWindow* window)
{
    NSView* view = (NSView*)window->GetHandle();
    if (view == nil) {
        return;
    }
    [view display];
    [CATransaction flush];
}
