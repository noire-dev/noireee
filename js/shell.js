const shell = {};

// Full-screen menu registry is created before add-ons load, so scripts can
// register tabs during their top-level initialization.
shell.menu = {
    current: "main",
    applied: null,
    window: -1,
    elementStart: -1,
    spawn: {}
};

cvar.register("shell.global.scale", "1.00", CVAR.ARCHIVE);
cvar.register("shell.window.corner", "16", CVAR.ARCHIVE);
cvar.register("shell.window.outline", "1", CVAR.ARCHIVE);
cvar.register("shell.window.coloredOutline", "1", CVAR.ARCHIVE);
cvar.register("shell.element.corner", "8", CVAR.ARCHIVE);


function Shell_Init() {
    shell.width = api.glconfig(qvm.ui, "width");
    shell.height = api.glconfig(qvm.ui, "height");
    shell.onMap = api.shell("onMap");
    shell.scale = api.shell("scale");
    if (cvar.float("shell.global.scale") > api.cgui(qvm.ui, "scale")) {
        cvar.set("shell.global.scale", api.cgui(qvm.ui, "scale"));
        qvm.cmd(qvm.ui, EXEC.INSERT, "shell.restart");
    }
    color.init(qvm.ui);
    Shell_RegisterSpawnMenuCvars();

    shell.desktop = {};
    shell.desktop.window = ui.window(0, "", "Desktop", "none", UI.NOTITLE | UI.NOSCALE | UI.NOZORDER | UI.NOSAVE, shell.width, shell.height, color.white, color.empty, color.empty);
    shell.desktop.appColor = 1024 + (1024 * shell.desktop.window);
    // Backdrop/vignette are rendered in Shell_Draw. Keeping them out of the
    // element table lets page-owned controls start at the first free element.
    shell.desktop.menuElementStart = ui.getFreeElement(shell.desktop.window);

    // Full-screen pages share the desktop window, so they do not block app-window input.
    shell.menu.current = "main";
    shell.menu.applied = null;
    shell.menu.window = shell.desktop.window;
    shell.menu.elementStart = shell.desktop.menuElementStart;
    shell.menu.spawn = {
        layoutKey: null,
        panels: null,
        headerBuilt: false
    };

    shell.apps = {};
    shell.apps.window = ui.window(1, "", "App launcher", "none", UI.NOTITLE | UI.NOSAVE, 640, 508, color.white, color.empty, color.empty);
    shell.apps.appColor = 1024 + (1024 * shell.apps.window);
    shell.apps.w = api.window(shell.apps.window, "baseW") * shell.scale;
    shell.apps.h = api.window(shell.apps.window, "baseH") * shell.scale;
    shell.apps.background = ui.button(shell.apps.window, -1, 0, 0, 640, 512 - 32, "", UI.CENTER | UI.BOLD | UI.NO_TOP_LEFT | UI.NO_TOP_RIGHT, color.background, 1.00);
    shell.apps.text = ui.button(shell.apps.window, -1, 32, 12, 576, 48, "Applications:", UI.LEFT | UI.BOLD | UI.DROPSHADOW, color.empty, 1.20);
    api.element(shell.apps.window, shell.apps.text, "hoverStyle", 0);
    shell.apps.button = ui.button(shell.apps.window, -1, 320 - 80, 512 - 32, 160, 28, "Apps", UI.CENTER | UI.BOLD | UI.NO_TOP_LEFT | UI.NO_TOP_RIGHT, color.background, 0.75);
    shell.apps.buttonH = api.element(shell.apps.window, shell.apps.button, "baseH") * shell.scale;
    shell.apps.appList = ui.list(shell.apps.window, -1, 32, 48 + 12, 96, 96, 0.70, 6, 4, LSTYLE.GRID, 0);
    ui.setMargin(shell.apps.window, shell.apps.appList, 16, 16, 16, 16);
    ui.listClear(shell.apps.window, 0);
    for (var appID = 0; appID < app.list.length; appID++) {
        ui.listAddItem(shell.apps.window, 0, {
            name: app.list[appID].name,
            type: LIST_ENTRY.FILE,
            fileType: LIST_FILETYPE.APPLICATION,
            path: "",
            iconPath: app.list[appID].icon,
            previewType: LIST_PREVIEW.IMAGE
        });
    }
    shell.apps.animStatus = 0;
    shell.apps.anim = { y: 0 };
    shell.apps.anim.y = -1 - (shell.apps.h - shell.apps.buttonH);
    api.window(shell.apps.window, "x", (shell.width * 0.5) - (shell.apps.w * 0.5));

    // Build the map catalog before executing per-map metadata scripts.
    // A temporary list slot is used only to enumerate maps/*.bsp; maps.list
    // is a persistent JS array after the native list slot is cleared.
    maps.init(shell.desktop.window, limits.maxListsPerWindow - 1);
    openjs.folder("js/maps", "mapScripts");

    Shell_SetMenuPage("main");

    openjs.folder("js/startup", "startup");
}

function Shell_ApplyMenuPage() {
    var page = shell.menu.current;
    if (page !== "main" && page !== "spawn" && page !== "newgame") {
        page = "main";
        shell.menu.current = page;
    }
    if (shell.menu.applied === page) return;

    // Replace only page-owned UI elements. The desktop backdrop is drawn separately in Shell_Draw().
    // The full-screen page shares the desktop window, so clear its native list slots on every page switch.
    for (var listID = 0; listID < limits.maxListsPerWindow; listID++) ui.listClear(shell.menu.window, listID);
    ui.clearWindow(shell.menu.window, shell.menu.elementStart, limits.maxElements - 1);
    api.window(shell.menu.window, "focusedElement", -1);
    api.window(shell.menu.window, "keyCapture", -1);
    shell.menu.spawn.panels = null;
    shell.menu.spawn.layoutKey = null;
    shell.menu.spawn.geometryKey = null;
    shell.menu.spawn.geometryChanged = false;
    shell.menu.spawn.activeTabs = { left: null, right: null };
    shell.menu.applied = page;

    if (page === "spawn") Shell_SpawnMenu();
    else if (page === "newgame") Shell_NewGame();
    else Shell_MainMenu();
}

function Shell_SetMenuPage(page) {
    if (page !== "main" && page !== "spawn" && page !== "newgame") return false;
    shell.menu.current = page;
    Shell_ApplyMenuPage();
    return true;
}

function Shell_Draw() {
    Animation.update();

    if (shell.menu && shell.menu.applied !== shell.menu.current) Shell_ApplyMenuPage();

    // Draw the desktop backdrop in the JS draw phase. The desktop window has
    // no opaque background; C renders its UI elements and all other windows
    // after this function, preserving the normal z-order and hit-testing.
    if (!shell.onMap) cgui.shader(qvm.ui, 0, 0, shell.width, shell.height, "menu/animbg", color.white);
    cgui.shader(qvm.ui, 0, 0, shell.width, shell.height, "menu/vignette", color.transparent192);

    // Spawn Menu pages update their regular UI elements here; C renders those
    // elements afterwards in the desktop window's normal element order.
    if (shell.menu && shell.menu.current === "spawn") Shell_DrawSpawnMenu();

    api.window(shell.apps.window, "y", shell.apps.anim.y);
}

function Shell_Key(key, windowID) {
    if (shell.menu && windowID === shell.menu.window && shell.menu.current === "newgame" &&
        key === KEY.ESCAPE && api.window(windowID, "keyCapture") < 0) {
        Shell_SetMenuPage("main");
        return;
    }
    if (shell.menu && windowID === shell.menu.window && shell.menu.current === "spawn" &&
        key !== KEY.MOUSE1 && key !== KEY.MOUSE2 && key !== KEY.MOUSE3 && key !== KEY.MOUSE4 && key !== KEY.MOUSE5 &&
        key !== KEY.MWHEELUP && key !== KEY.MWHEELDOWN) {
        ["left", "right"].forEach(function (zone) {
            var tab = spawnTab.active[zone];
            if (tab && tab.key) {
                try { tab.key(key); }
                catch (error) { console.log("#ff5spawnTab key '" + tab.nameid + "' failed: " + error); }
            }
        });
    }
    var nameID = api.window(windowID, "nameID");
    app.key(app.getByNameID(nameID), key, windowID);
}

function Shell_Callback(windowID, elementID, key) {
    var nameID = api.window(windowID, "nameID");
    app.call(app.getByNameID(nameID), windowID, elementID, key);
    if (key != KEY.MOUSE1 && key != KEY.MOUSE2 && key != KEY.ENTER) return;

    ui.callFunc(windowID, elementID);

    if (shell.menu && windowID === shell.menu.window && shell.menu.current === "spawn") {
        var leftRange = SHELL_MENU_TAB_RANGES.left;
        var rightRange = SHELL_MENU_TAB_RANGES.right;
        var tabZone = elementID >= leftRange.start && elementID <= leftRange.end ? "left" :
            (elementID >= rightRange.start && elementID <= rightRange.end ? "right" : null);
        if (tabZone) {
            var activeTab = spawnTab.active[tabZone];
            if (activeTab && activeTab.callback) {
                try { activeTab.callback(elementID, key); }
                catch (error) { console.log("#ff5spawnTab callback '" + activeTab.nameid + "' failed: " + error); }
            }
        }
    }

    if (windowID == shell.apps.window) {
        if (elementID == shell.apps.button) {
            if (shell.apps.animStatus == 0) {
                shell.apps.animStatus = 1;
                Animation.add(shell.apps.anim, { y: 0 }, 500);
            } else {
                shell.apps.animStatus = 0;
                Animation.add(shell.apps.anim, { y: -1 - (shell.apps.h - shell.apps.buttonH) }, 500);
            }
        }
        if (elementID == shell.apps.appList) {
            Shell_Callback(shell.apps.window, shell.apps.button, KEY.MOUSE1);
            var selectedIndex = api.element(shell.apps.window, shell.apps.appList, "value");
            app.launch(selectedIndex);
        }
    }
}

function Shell_Update(windowID) {
    var nameID = api.window(windowID, "nameID");
    app.update(app.getByNameID(nameID), windowID);
}

function Shell_BackgroundUpdate(windowID) {
    var nameID = api.window(windowID, "nameID");
    app.bgupdate(app.getByNameID(nameID), windowID);
}

function Shell_Shutdown(windowID) {
    var nameID = api.window(windowID, "nameID");
    app.shutdown(app.getByNameID(nameID), windowID);
}
