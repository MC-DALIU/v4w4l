// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors
#include "MainWindow.h"
#include "ParameterControl.h"
#include <QApplication>
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QCoreApplication::setOrganizationName("v4w4l");
    QCoreApplication::setApplicationName("v4w4l");
    // Keep the native KDE style in charge of every control. Even font/padding
    // application stylesheets install QStyleSheetStyle, which can retain stale
    // per-widget palettes when the desktop changes its colour scheme at runtime.
    // Layout spacing and navigation row geometry are handled by native layouts
    // and NavigationDelegate; do not introduce a global stylesheet here.
    v4w::gui::WheelGuard wheelGuard;app.installEventFilter(&wheelGuard);
    v4w::gui::MainWindow window;window.show();return app.exec();
}
