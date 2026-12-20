#import <AppKit/AppKit.h>
#include <QWidget>

/* Keep a floating Audio Console dock at NSNormalWindowLevel on macOS so Audio Unit,
 * VST3, VST2, and OBS Filter windows naturally sit on top of it without patching OBS. */
void obsConsoleLowerFloatingDockLevel(QWidget *dockWidget)
{
	if (!dockWidget)
		return;
	QWidget *top = dockWidget->window();
	if (!top)
		return;
	if (NSView *nsView = (__bridge NSView *)reinterpret_cast<void *>(top->winId())) {
		if (NSWindow *nsWin = [nsView window]) {
			if (nsWin.level > NSNormalWindowLevel) {
				nsWin.level = NSNormalWindowLevel;
			}
		}
	}
}
