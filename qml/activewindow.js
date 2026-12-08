// KWin script: report the active window to Swiftpoint Presenter (automatic presentation mode).
function report(window) {
    const windowClass = window ? String(window.resourceClass) : "";
    // Only call a running instance: the call would otherwise start the application again
    // through D-Bus activation if it was killed without unloading this script.
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
             "NameHasOwner", "org.swiftpoint.Presenter", function (running) {
        if (!running) return;
        callDBus("org.swiftpoint.Presenter", "/org/swiftpoint/Presenter/Control",
                 "org.swiftpoint.Presenter", "ReportActiveWindow", windowClass);
    });
}

workspace.windowActivated.connect(report);
report(workspace.activeWindow);
