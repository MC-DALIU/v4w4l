// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors
#include "MainWindow.h"
#include "ParameterControl.h"
#include "SingleInstance.h"
#include <QApplication>
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QCoreApplication::setOrganizationName("v4w4l");
    QCoreApplication::setApplicationName("v4w4l");
    const QStringList arguments=QCoreApplication::arguments();
    // --tray: start in the system tray without showing the window. The login
    // autostart entry uses it; --hidden is accepted as a synonym.
    const bool startInTray=arguments.contains("--tray")||arguments.contains("--hidden");
    const bool debugConsole=arguments.contains("--debug");
    v4w::gui::SingleInstance singleInstance;
    if(!singleInstance.acquireOrActivate(v4w::gui::SingleInstance::defaultSocketPath(),!startInTray,600,debugConsole)) {
        return 0;
    }
    // Keep the native KDE style in charge of every control. Even font/padding
    // application stylesheets install QStyleSheetStyle, which can retain stale
    // per-widget palettes when the desktop changes its colour scheme at runtime.
    // Layout spacing and navigation row geometry are handled by native layouts
    // and NavigationDelegate; do not introduce a global stylesheet here.
    v4w::gui::WheelGuard wheelGuard;app.installEventFilter(&wheelGuard);
    v4w::gui::MainWindow window(true,nullptr,startInTray);
    singleInstance.onActivateRequested=[&window]{window.showFromTray();};
    singleInstance.onDebugRequested=[&window]{window.openDebugConsole();};
    // With a tray icon (or while waiting briefly for the desktop tray host at
    // login), closing/hiding the window must keep the app running.
    app.setQuitOnLastWindowClosed(!window.trayAvailable()&&!window.trayPending());
    if(!startInTray||(!window.trayAvailable()&&!window.trayPending()))window.show();
    if(debugConsole)window.openDebugConsole();
    return app.exec();
}
