// Spawn Menu layout and simple add-on tab registry. All visible UI uses ui.*.

// Spawn Menu cvars are registered after color.init(), so color IDs are valid defaults.
var shellSpawnCvarsRegistered = false;
function Shell_RegisterSpawnMenuCvars() {
    if (shellSpawnCvarsRegistered) return;
    shellSpawnCvarsRegistered = true;

    // Current settings use main/tools to match the add-on-facing terminology.
    cvar.register("shell.menu.spawn.mainRatio", "0.75", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.marginX", "96", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.marginY", "24", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.marginTop", "64", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.gap", "8", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.corner", "6", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.mainColor", String(color.smBG), CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.toolsColor", String(color.smBG), CVAR.ARCHIVE);

    // Previous left/right cvars remain registered for existing configs.
    cvar.register("shell.menu.spawn.leftRatio", "0.75", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.leftColor", String(color.smBG), CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.rightColor", String(color.smBG), CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.height", "48", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.topOffset", "0", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.iconSize", "32", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.padding", "16", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.iconGap", "12", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.gap", "0", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.minWidth", "72", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.textScale", "1.25", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.tabs.inactiveColor", String(color.smBGinactive), CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.subpanel.padding", "10", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.subpanel.gap", "8", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.subpanel.listRatio", "0.32", CVAR.ARCHIVE);
    // Migrate the previous default split (30/70) to the new 32/68 layout,
    // while preserving any custom ratio chosen by the user.
    if (Math.abs(cvar.float("shell.menu.spawn.subpanel.listRatio") - 0.30) < 0.0001) {
        cvar.set("shell.menu.spawn.subpanel.listRatio", "0.32");
    }
    cvar.register("shell.menu.spawn.items.iconSize", "64", CVAR.ARCHIVE);
    cvar.register("shell.menu.spawn.items.gridScale", "1.0", CVAR.ARCHIVE);
}

function Shell_GetSpawnMenuRatio() {
    var current = cvar.float("shell.menu.spawn.mainRatio");
    var previous = cvar.float("shell.menu.spawn.leftRatio");
    if (current === 0.75 && previous !== 0.75) return previous;
    return current;
}

function Shell_GetSpawnMenuColor(primaryName, legacyName, legacyDefault) {
    var current = cvar.int(primaryName);
    var previous = cvar.int(legacyName);
    // Preserve a non-default color chosen in an older build, but replace its old default.
    if (current === color.smBG && previous !== legacyDefault && previous !== color.smBG) return previous;
    return current;
}

// Tab headers: 16..79. Panels use menuElementStart and +1.
const SHELL_MENU_TAB_HEADER_START = 16;
const SHELL_MENU_TAB_HEADER_END = 79;
const SHELL_MENU_TAB_MAX_PER_ZONE = 16;
const SHELL_MENU_TAB_SIZE = 0.5;
const SHELL_MENU_LEFT_TAB_RANGE = { start: 80, end: 295, listStart: 0 };
const SHELL_MENU_RIGHT_TAB_RANGE = { start: 296, end: 511, listStart: 2 };
const SHELL_MENU_TAB_RANGES = {
    left: SHELL_MENU_LEFT_TAB_RANGE,
    main: SHELL_MENU_LEFT_TAB_RANGE,
    right: SHELL_MENU_RIGHT_TAB_RANGE,
    tools: SHELL_MENU_RIGHT_TAB_RANGE
};

// Accept both the current left/right names and the older main/tools names.
// Internally all tabs use left/right so there is only one source of truth.
function Shell_NormalizeSpawnZone(zone) {
    if (zone === "left" || zone === "main") return "left";
    if (zone === "right" || zone === "tools") return "right";
    return null;
}

function Shell_SetActiveSpawnTab(zone, tab) {
    zone = Shell_NormalizeSpawnZone(zone);
    if (!zone) return false;
    var active = spawnTab.active;
    active[zone] = tab || null;
    active[zone === "left" ? "main" : "tools"] = tab || null;
    return true;
}

// spawnTab.register(zone, nameid, name, icon, init, draw, callback, key)
// The returned object is also available as spawnmenuTab.<nameid>.
const spawnmenuTab = {};
const spawnTab = {
    list: [],
    active: { left: null, right: null, main: null, tools: null },

    register: function (zone, nameid, name, icon, initFunc, drawFunc, callbackFunc, keyFunc) {
        var requestedZone = zone;
        zone = Shell_NormalizeSpawnZone(zone);
        if (!zone) {
            console.log("#ff5spawnTab.register: invalid zone '" + requestedZone + "' (use left/right or main/tools)");
            return null;
        }
        nameid = String(nameid || "");
        if (!nameid || spawnmenuTab[nameid]) {
            console.log("#ff5spawnTab.register: nameid must be unique and non-empty");
            return null;
        }
        var zoneCount = spawnTab.list.filter(function (tab) { return tab.zone === zone; }).length;
        if (zoneCount >= SHELL_MENU_TAB_MAX_PER_ZONE) {
            console.log("#ff5spawnTab.register: maximum of " + SHELL_MENU_TAB_MAX_PER_ZONE + " tabs reached for " + zone);
            return null;
        }
        var range = SHELL_MENU_TAB_RANGES[zone];
        if (!range || typeof range.start !== "number" || typeof range.end !== "number" || typeof range.listStart !== "number") {
            console.log("#ff5spawnTab.register: no element/list range configured for zone '" + zone + "'");
            return null;
        }
        var tab = {
            nameid: nameid,
            zone: zone,
            name: String(name || nameid),
            icon: typeof icon === "string" ? icon : "",
            init: typeof initFunc === "function" ? initFunc : null,
            draw: typeof drawFunc === "function" ? drawFunc : null,
            callback: typeof callbackFunc === "function" ? callbackFunc : null,
            key: typeof keyFunc === "function" ? keyFunc : null,
            windowID: -1,
            elementStart: range.start,
            elementEnd: range.end,
            listStart: range.listStart,
            x: 0, y: 0, w: 0, h: 0,
            buttonID: -1,
            iconID: -1
        };
        spawnmenuTab[nameid] = tab;
        spawnTab.list.push(tab);
        // During startup, defer default selection until all tab files are loaded.
        // If a tab is registered while the menu is already open, activate it only
        // when this zone does not yet have an active tab.
        if (!spawnTab.active[zone] && shell.menu.applied === "spawn") Shell_SetActiveSpawnTab(zone, tab);
        if (shell.menu.applied === "spawn") Shell_RefreshSpawnTabs(zone);
        return tab;
    },

    unregister: function (tabOrNameID) {
        var tab = typeof tabOrNameID === "string" ? spawnmenuTab[tabOrNameID] : tabOrNameID;
        if (!tab) return false;
        var index = spawnTab.list.indexOf(tab);
        if (index < 0) return false;
        spawnTab.list.splice(index, 1);
        delete spawnmenuTab[tab.nameid];
        var wasActive = spawnTab.active[tab.zone] === tab;
        if (wasActive) Shell_SetActiveSpawnTab(tab.zone, Shell_GetFirstSpawnTab(tab.zone));
        if (shell.menu.applied === "spawn") {
            Shell_BuildSpawnTabHeaders();
            shell.menu.spawn.layoutKey = null;
            Shell_LayoutSpawnMenu();
            if (wasActive) Shell_ActivateSpawnTab(tab.zone, spawnTab.active[tab.zone]);
        }
        return true;
    },

    select: function (zone, tabOrNameID) {
        zone = Shell_NormalizeSpawnZone(zone);
        if (!zone) return false;
        var tab = typeof tabOrNameID === "string" ? spawnmenuTab[tabOrNameID] : tabOrNameID;
        if (tab && (tab.zone !== zone || spawnTab.list.indexOf(tab) < 0)) return false;
        if (spawnTab.active[zone] === tab) return true;
        Shell_SetActiveSpawnTab(zone, tab);
        if (shell.menu.applied === "spawn") {
            shell.menu.spawn.layoutKey = null;
            Shell_LayoutSpawnMenu();
            Shell_ActivateSpawnTab(zone, spawnTab.active[zone]);
        }
        return true;
    }
};

function Shell_GetFirstSpawnTab(zone) {
    // Explicit defaults are stable regardless of folder enumeration order.
    if (zone === "left" && spawnmenuTab.spawnlists) return spawnmenuTab.spawnlists;
    if (zone === "right" && spawnmenuTab.tools) return spawnmenuTab.tools;
    for (var i = 0; i < spawnTab.list.length; i++) {
        if (spawnTab.list[i].zone === zone) return spawnTab.list[i];
    }
    return null;
}

function Shell_RefreshSpawnTabs(zone) {
    zone = Shell_NormalizeSpawnZone(zone);
    if (!zone || !shell.menu || shell.menu.applied !== "spawn") return;
    if (!shell.menu.spawn.activeTabs) shell.menu.spawn.activeTabs = { left: null, right: null };
    if (spawnTab.list.filter(function (tab) { return tab.zone === zone; }).length > SHELL_MENU_TAB_MAX_PER_ZONE) {
        console.log("#ff5spawnTab: maximum of " + SHELL_MENU_TAB_MAX_PER_ZONE + " tabs reached for " + zone);
        return;
    }
    Shell_BuildSpawnTabHeaders();
    shell.menu.spawn.layoutKey = null;
    Shell_LayoutSpawnMenu();
    if (spawnTab.active[zone] && shell.menu.spawn.activeTabs[zone] !== spawnTab.active[zone]) {
        Shell_ActivateSpawnTab(zone, spawnTab.active[zone]);
    }
}

function Shell_ClearSpawnTabZone(zone) {
    zone = Shell_NormalizeSpawnZone(zone);
    var range = zone ? SHELL_MENU_TAB_RANGES[zone] : null;
    if (!range || typeof range.start !== "number" || typeof range.end !== "number" || typeof range.listStart !== "number") {
        console.log("#ff5spawnTab: cannot clear unknown zone '" + zone + "'");
        return false;
    }
    ui.clearWindow(shell.menu.window, range.start, range.end);
    ui.listClear(shell.menu.window, range.listStart);
    ui.listClear(shell.menu.window, range.listStart + 1);
    return true;
}

function Shell_ActivateSpawnTab(zone, tab) {
    zone = Shell_NormalizeSpawnZone(zone);
    if (!zone) return false;
    Shell_ClearSpawnTabZone(zone);
    shell.menu.spawn.activeTabs[zone] = tab || null;
    if (zone === "left" && shell.menu.spawn.panelIDs) {
        // Clear the shared aliases; a bound spawnlist tab repopulates them in init().
        ["разделы", "sections", "search", "searchBackground", "searchIcon",
            "sectionsList", "itemGrid"].forEach(function (key) {
            delete shell.menu.spawn.panelIDs[key];
        });
    }
    if (!tab) return true;
    tab.windowID = shell.menu.window;
    if (tab.init) {
        try { tab.init(); }
        catch (error) { console.log("#ff5spawnTab init '" + tab.nameid + "' failed: " + error); }
    }
    return true;
}

function Shell_BuildSpawnTabHeaders() {
    if (!shell.menu || shell.menu.window < 0) return;
    ui.clearWindow(shell.menu.window, SHELL_MENU_TAB_HEADER_START, SHELL_MENU_TAB_HEADER_END);
    var elementID = SHELL_MENU_TAB_HEADER_START;
    for (var i = 0; i < spawnTab.list.length; i++) {
        var tab = spawnTab.list[i];
        if (spawnTab.list.filter(function (item) { return item.zone === tab.zone; }).length > SHELL_MENU_TAB_MAX_PER_ZONE) continue;
        if (elementID + 1 > SHELL_MENU_TAB_HEADER_END) break;
        tab.buttonID = elementID++;
        tab.iconID = elementID++;
        ui.button(shell.menu.window, tab.buttonID, 0, 0, 1, 1, tab.name,
            UI.LEFT | UI.BOLD | UI.NO_BOTTOM_LEFT | UI.NO_BOTTOM_RIGHT,
            color.windowHeader, cvar.float("shell.menu.spawn.tabs.textScale") * SHELL_MENU_TAB_SIZE * shell.scale);
        api.element(shell.menu.window, tab.buttonID, "colorText", color.light5);
        api.element(shell.menu.window, tab.buttonID, "hoverTextColor", color.light4);
        api.element(shell.menu.window, tab.buttonID, "baseCorner", cvar.float("shell.menu.spawn.corner") * shell.scale);
        (function (currentTab, buttonID, iconID) {
            var onClick = function () { spawnTab.select(currentTab.zone, currentTab); };
            ui.func(shell.menu.window, buttonID, onClick);
            if (currentTab.icon) {
                ui.picture(shell.menu.window, iconID, 0, 0, 1, 1, currentTab.icon, 0, color.white);
                api.element(shell.menu.window, iconID, "hoverStyle", 0);
                ui.func(shell.menu.window, iconID, onClick);
            }
        })(tab, tab.buttonID, tab.iconID);
    }
}

function Shell_SpawnMenu() {
    var windowID = shell.menu.window;
    var spawn = shell.menu.spawn;
    spawn.layoutKey = null;
    spawn.geometryKey = null;
    spawn.geometryChanged = false;
    spawn.activeTabs = { left: null, right: null };
    spawn.panels = {
        left: { x: 0, y: 0, w: 0, h: 0, color: color.windowSide, corner: 0, tabHeight: 0, content: { x: 0, y: 0, w: 0, h: 0 } },
        right: { x: 0, y: 0, w: 0, h: 0, color: color.window, corner: 0, tabHeight: 0, content: { x: 0, y: 0, w: 0, h: 0 } }
    };
    spawn.panelIDs = { left: shell.menu.elementStart, right: shell.menu.elementStart + 1 };

    // Panel backgrounds are ordinary UI elements, created before headers/content.
    ui.button(windowID, spawn.panelIDs.left, 0, 0, 1, 1, "", 0, color.windowSide, 1.0);
    ui.button(windowID, spawn.panelIDs.right, 0, 0, 1, 1, "", 0, color.window, 1.0);
    api.element(windowID, spawn.panelIDs.left, "hoverStyle", 0);
    api.element(windowID, spawn.panelIDs.right, "hoverStyle", 0);

    // JSON catalogs are loaded once before any tab initializes and claims its list slots.
    if (typeof spawnlist !== "undefined" && spawnlist.loadCatalogs) {
        spawnlist.loadCatalogs(windowID);
    }

    Shell_BuildSpawnTabHeaders();
    // Resolve the initial active tabs before layout so their headers receive
    // the selected colors on the very first frame.
    ["left", "right"].forEach(function (zone) {
        if (!spawnTab.active[zone] || spawnTab.active[zone].zone !== zone || spawnTab.list.indexOf(spawnTab.active[zone]) < 0) {
            Shell_SetActiveSpawnTab(zone, Shell_GetFirstSpawnTab(zone));
        }
    });
    Shell_LayoutSpawnMenu();
    ["left", "right"].forEach(function (zone) {
        Shell_ActivateSpawnTab(zone, spawnTab.active[zone]);
    });
    spawn.geometryChanged = false;
}

function Shell_LayoutSpawnTabZone(zone, panel, inactiveColor, rawPadding, rawIconSize, rawIconGap, rawTabGap, rawMinWidth, rawTextScale, rawCorner) {
    var tabs = spawnTab.list.filter(function (tab) { return tab.zone === zone; });
    panel.content.x = panel.x;
    panel.content.y = panel.y;
    panel.content.w = panel.w;
    panel.content.h = panel.h;

    for (var t = 0; t < tabs.length; t++) {
        tabs[t].x = panel.content.x;
        tabs[t].y = panel.content.y;
        tabs[t].w = panel.content.w;
        tabs[t].h = panel.content.h;
    }
    if (!tabs.length) return;

    var sizeScale = SHELL_MENU_TAB_SIZE * shell.scale;
    var padding = rawPadding * sizeScale;
    var iconGap = rawIconGap * sizeScale;
    var iconSize = rawIconSize * sizeScale;
    var minWidth = rawMinWidth * sizeScale;
    var textScale = rawTextScale * sizeScale;
    var corner = rawCorner * sizeScale;
    var tabGap = rawTabGap * shell.scale;
    var desiredWidths = [];
    var totalWidth = 0;

    // Set the actual rendered text scale before asking C for the text width.
    // C reads the translated string, style and effective render scale from elementID.
    for (var i = 0; i < tabs.length; i++) {
        var tab = tabs[i];
        api.element(shell.menu.window, tab.buttonID, "baseScale", textScale);
        var textWidth = ui.getTextWidth(shell.menu.window, tab.buttonID);
        var iconPart = tab.icon ? iconSize + iconGap : 0;
        var width = Math.max(minWidth, padding * 2 + iconPart + textWidth);
        desiredWidths.push(width);
        totalWidth += width;
    }

    totalWidth += Math.max(0, tabs.length - 1) * tabGap;
    var tabInset = Math.min(Math.max(0, rawCorner) * shell.scale, panel.w * 0.5);
    var tabAreaX = panel.x + tabInset;
    var tabAreaWidth = Math.max(0, panel.w - tabInset * 2);
    var widthScale = totalWidth > tabAreaWidth && totalWidth > 0 ? tabAreaWidth / totalWidth : 1;
    var cursorX = tabAreaX;

    for (var j = 0; j < tabs.length; j++) {
        var current = tabs[j];
        var width = desiredWidths[j] * widthScale;
        var currentPadding = padding * widthScale;
        var currentIconGap = iconGap * widthScale;
        var currentIconSize = Math.min(iconSize * widthScale, panel.tabHeight * 0.62);
        var textMargin = currentPadding + (current.icon ? currentIconSize + currentIconGap : 0);

        api.element(shell.menu.window, current.buttonID, "baseX", cursorX);
        api.element(shell.menu.window, current.buttonID, "baseY", panel.tabsY);
        api.element(shell.menu.window, current.buttonID, "baseW", width);
        api.element(shell.menu.window, current.buttonID, "baseH", panel.tabHeight);
        api.element(shell.menu.window, current.buttonID, "baseCorner", corner * widthScale);
        api.element(shell.menu.window, current.buttonID, "baseMargin", textMargin);
        api.element(shell.menu.window, current.buttonID, "baseScale", textScale * widthScale);
        api.element(shell.menu.window, current.buttonID, "colorText", spawnTab.active[zone] === current ? color.light3 : color.light5);
        api.element(shell.menu.window, current.buttonID, "colorBackground", spawnTab.active[zone] === current ? panel.color : inactiveColor);

        if (current.icon) {
            api.element(shell.menu.window, current.iconID, "baseX", cursorX + currentPadding);
            api.element(shell.menu.window, current.iconID, "baseY", panel.tabsY + (panel.tabHeight - currentIconSize) * 0.5);
            api.element(shell.menu.window, current.iconID, "baseW", currentIconSize);
            api.element(shell.menu.window, current.iconID, "baseH", currentIconSize);
        }
        cursorX += width + tabGap * widthScale;
    }
}

function Shell_LayoutSpawnMenu() {
    if (!shell.menu || shell.menu.current !== "spawn" || shell.menu.applied !== "spawn" || !shell.menu.spawn.panels) return;
    var scale = shell.scale;
    var rawRatio = Shell_GetSpawnMenuRatio();
    var rawMarginX = cvar.float("shell.menu.spawn.marginX");
    var rawMarginY = cvar.float("shell.menu.spawn.marginY");
    var rawMarginTop = cvar.float("shell.menu.spawn.marginTop");
    var rawGap = cvar.float("shell.menu.spawn.gap");
    var rawCorner = cvar.float("shell.menu.spawn.corner");
    var rawTabHeight = cvar.float("shell.menu.spawn.tabs.height") * SHELL_MENU_TAB_SIZE;
    var rawTabTopOffset = cvar.float("shell.menu.spawn.tabs.topOffset");
    var rawIconSize = cvar.float("shell.menu.spawn.tabs.iconSize");
    var rawPadding = cvar.float("shell.menu.spawn.tabs.padding");
    var rawIconGap = cvar.float("shell.menu.spawn.tabs.iconGap");
    var rawTabGap = cvar.float("shell.menu.spawn.tabs.gap");
    var rawMinWidth = cvar.float("shell.menu.spawn.tabs.minWidth");
    var rawTextScale = cvar.float("shell.menu.spawn.tabs.textScale");
    var inactiveColor = Math.max(0, Math.min(1023, Math.floor(cvar.int("shell.menu.spawn.tabs.inactiveColor"))));
    var leftColor = Math.max(0, Math.min(1023, Math.floor(Shell_GetSpawnMenuColor(
        "shell.menu.spawn.mainColor", "shell.menu.spawn.leftColor", 603))));
    var rightColor = Math.max(0, Math.min(1023, Math.floor(Shell_GetSpawnMenuColor(
        "shell.menu.spawn.toolsColor", "shell.menu.spawn.rightColor", 601))));
    var tabSignature = spawnTab.list.map(function (tab) { return tab.nameid + ":" + tab.name + ":" + tab.icon; }).join(",");
    var activeSignature = String(spawnTab.active.left ? spawnTab.active.left.nameid : "") + "|" + String(spawnTab.active.right ? spawnTab.active.right.nameid : "");
    var layoutKey = [shell.width, shell.height, scale, rawRatio, rawMarginX, rawMarginY, rawMarginTop, rawGap, rawCorner,
        rawTabHeight, rawTabTopOffset, rawIconSize, rawPadding, rawIconGap, rawTabGap, rawMinWidth, rawTextScale,
        inactiveColor, leftColor, rightColor, tabSignature, activeSignature].join(":");
    var geometryKey = [shell.width, shell.height, scale, rawRatio, rawMarginX, rawMarginY, rawMarginTop, rawGap].join(":");
    if (shell.menu.spawn.layoutKey === layoutKey) return;
    shell.menu.spawn.layoutKey = layoutKey;
    shell.menu.spawn.geometryChanged = shell.menu.spawn.geometryKey !== geometryKey;
    shell.menu.spawn.geometryKey = geometryKey;

    var marginX = Math.max(0, rawMarginX) * scale;
    var marginY = Math.max(0, rawMarginY) * scale;
    var marginTop = Math.max(0, rawMarginTop) * scale;
    var gap = Math.max(0, rawGap) * scale;
    var ratio = Math.max(0.05, Math.min(0.95, rawRatio > 0 ? rawRatio : 0.75));
    marginX = Math.min(marginX, Math.max(0, shell.width * 0.25));
    marginY = Math.min(marginY, Math.max(0, shell.height * 0.25));
    marginTop = Math.min(marginTop, Math.max(0, shell.height * 0.40));
    if (marginTop + marginY > shell.height) marginTop = Math.max(0, shell.height - marginY);
    gap = Math.min(gap, Math.max(0, (shell.width - marginX * 2) * 0.25));

    var contentWidth = Math.max(0, shell.width - marginX * 2 - gap);
    var tabHeight = Math.max(0, rawTabHeight) * scale;
    var tabTopOffset = Math.max(0, rawTabTopOffset) * scale;
    var contentHeight = Math.max(0, shell.height - marginTop - marginY);
    // Panel geometry is fixed and does not depend on the presence or count of tabs.
    // The top margin is independently configurable from the bottom margin.
    var panelY = marginTop;
    var tabsY = panelY - tabHeight + tabTopOffset;
    var leftWidth = contentWidth * ratio;
    var rightWidth = contentWidth - leftWidth;
    var rightX = marginX + leftWidth + gap;
    var corner = Math.max(0, rawCorner) * scale;
    var panels = shell.menu.spawn.panels;

    panels.left.x = marginX; panels.left.y = panelY; panels.left.w = leftWidth; panels.left.h = contentHeight;
    panels.left.tabsY = tabsY; panels.left.tabHeight = tabHeight;
    panels.left.color = leftColor; panels.left.corner = corner;
    panels.right.x = rightX; panels.right.y = panelY; panels.right.w = rightWidth; panels.right.h = contentHeight;
    panels.right.tabsY = tabsY; panels.right.tabHeight = tabHeight;
    panels.right.color = rightColor; panels.right.corner = corner;

    var windowID = shell.menu.window;
    var leftID = shell.menu.spawn.panelIDs.left;
    var rightID = shell.menu.spawn.panelIDs.right;
    api.element(windowID, leftID, "baseX", panels.left.x);
    api.element(windowID, leftID, "baseY", panels.left.y);
    api.element(windowID, leftID, "baseW", panels.left.w);
    api.element(windowID, leftID, "baseH", panels.left.h);
    api.element(windowID, leftID, "baseCorner", corner);
    api.element(windowID, leftID, "colorBackground", leftColor);
    api.element(windowID, rightID, "baseX", panels.right.x);
    api.element(windowID, rightID, "baseY", panels.right.y);
    api.element(windowID, rightID, "baseW", panels.right.w);
    api.element(windowID, rightID, "baseH", panels.right.h);
    api.element(windowID, rightID, "baseCorner", corner);
    api.element(windowID, rightID, "colorBackground", rightColor);

    Shell_LayoutSpawnTabZone("left", panels.left, inactiveColor,
        Math.max(0, rawPadding), Math.max(0, rawIconSize), Math.max(0, rawIconGap), Math.max(0, rawTabGap),
        Math.max(0, rawMinWidth), Math.max(0, rawTextScale), rawCorner);
    Shell_LayoutSpawnTabZone("right", panels.right, inactiveColor,
        Math.max(0, rawPadding), Math.max(0, rawIconSize), Math.max(0, rawIconGap), Math.max(0, rawTabGap),
        Math.max(0, rawMinWidth), Math.max(0, rawTextScale), rawCorner);
}

function Shell_DrawSpawnMenu() {
    if (!shell.menu || shell.menu.current !== "spawn" || shell.menu.applied !== "spawn" || !shell.menu.spawn.panels) return;
    Shell_LayoutSpawnMenu();
    if (shell.menu.spawn.geometryChanged) {
        shell.menu.spawn.geometryChanged = false;
        ["left", "right"].forEach(function (zone) {
            if (spawnTab.active[zone]) Shell_ActivateSpawnTab(zone, spawnTab.active[zone]);
        });
    }
    ["left", "right"].forEach(function (zone) {
        var tab = spawnTab.active[zone];
        if (tab && tab.draw) {
            try { tab.draw(); }
            catch (error) { console.log("#ff5spawnTab draw '" + tab.nameid + "' failed: " + error); }
        }
    });
}
