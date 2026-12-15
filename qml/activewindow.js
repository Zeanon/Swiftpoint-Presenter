// KWin script: report the active window and moved windows to Swiftpoint Presenter (automatic
// presentation mode).
function send(method, ...args) {
    // Only call a running instance: the call would otherwise start the application again
    // through D-Bus activation if it was killed without unloading this script.
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
             "NameHasOwner", "org.swiftpoint.Presenter", function (running) {
        if (!running) return;
        callDBus("org.swiftpoint.Presenter", "/org/swiftpoint/Presenter/Control",
                 "org.swiftpoint.Presenter", method, ...args);
    });
}

// The visible windows: the preview is only searched within those of the presentation programs.
function reportWindows() {
    const desktop = workspace.currentDesktop;
    const windows = workspace.windowList()
        .filter(w => w.normalWindow && !w.minimized
                     && (w.desktops.length === 0 || w.desktops.indexOf(desktop) >= 0))
        .map(w => [String(w.resourceClass), geometry(w), Boolean(w.fullScreen)]);
    send("ReportWindows", JSON.stringify(windows));
}

function report(window) {
    reportWindows();
    send("ReportActiveWindow", window ? String(window.resourceClass) : "",
         window ? Boolean(window.fullScreen) : false);
}

function geometry(window) {
    const g = window.frameGeometry;
    return [g.x, g.y, g.width, g.height].map(Math.round).join(",");
}

// A window can get fullscreen without being activated again (e.g. a slide show starting).
// The preview area moves with its window: report where a moved or resized window was before.
function track(window) {
    let before = geometry(window);
    function moved() {
        if (window.move || window.resize) return; // reported when the user lets go
        const now = geometry(window);
        if (now === before) return;
        reportWindows();
        send("ReportWindowMoved", String(window.resourceClass), before);
        before = now;
    }
    window.frameGeometryChanged.connect(moved);
    window.interactiveMoveResizeFinished.connect(moved);

    window.fullScreenChanged.connect(function () {
        // Also another window of the program counts: the slide show while the preview is active.
        if (window === workspace.activeWindow) report(window);
        else reportWindows();
    });
}

workspace.windowList().forEach(track);
workspace.windowAdded.connect(track);
workspace.windowAdded.connect(reportWindows);
workspace.windowRemoved.connect(reportWindows);
workspace.windowActivated.connect(report);
report(workspace.activeWindow);
