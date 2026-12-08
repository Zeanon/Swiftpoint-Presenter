// KWin script: report the active window to Swiftpoint Presenter (automatic presentation mode).
function report(window) {
    const windowClass = window ? String(window.resourceClass) : "";
    const fullScreen = window ? Boolean(window.fullScreen) : false;
    // Only call a running instance: the call would otherwise start the application again
    // through D-Bus activation if it was killed without unloading this script.
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
             "NameHasOwner", "org.swiftpoint.Presenter", function (running) {
        if (!running) return;
        callDBus("org.swiftpoint.Presenter", "/org/swiftpoint/Presenter/Control",
                 "org.swiftpoint.Presenter", "ReportActiveWindow", windowClass, fullScreen);
    });
}

// A window can get fullscreen without being activated again (e.g. a slide show starting).
function track(window) {
    window.fullScreenChanged.connect(function () {
        if (window === workspace.activeWindow) report(window);
    });
}

workspace.windowList().forEach(track);
workspace.windowAdded.connect(track);
workspace.windowActivated.connect(report);
report(workspace.activeWindow);
