// Shared two-column presentation for Spawn Menu registries.
// Toolgun tools and settings packs keep separate registries; only their UI is shared.

var spawnMenuPanel = {
    createRegistry: function (name, tabName) {
        var registry = {
            name: name,
            tabName: tabName,
            list: [],       // Stable public IDs; removed slots are left null.
            byName: {},
            entries: [],    // Compact list used by the Spawn Menu UI.
            entryByName: {},
            active: null,
            view: null
        };

        // Shared registry API. Toolgun-specific dispatch remains in tool.js.
        registry.get = function (id) {
            return registry.list[id] && registry.list[id].nameid ? id : -1;
        };
        registry.getByNameID = function (nameID) {
            return registry.byName[nameID] !== undefined ? registry.byName[nameID] : -1;
        };
        registry.getNameID = function (id) {
            return registry.list[id] && registry.list[id].nameid ? registry.list[id].nameid : null;
        };
        registry.getName = function (id) {
            return registry.list[id] && registry.list[id].name ? registry.list[id].name : null;
        };
        registry.unregister = function (nameID) {
            var id = typeof nameID === "number" ? nameID : registry.getByNameID(nameID);
            var entry = registry.list[id];
            if (!entry || !spawnMenuPanel.unregister(registry, entry)) return false;
            delete registry.byName[entry.nameid];
            registry.list[id] = null;
            return true;
        };
        registry.select = function (entryOrNameID) {
            return spawnMenuPanel.select(registry, entryOrNameID);
        };
        registry.initTab = function (tab) {
            return spawnMenuPanel.init(registry, tab);
        };
        registry.drawTab = function (tab) {
            spawnMenuPanel.draw(registry, tab);
        };
        registry.callbackTab = function (tab, elementID, key) {
            spawnMenuPanel.callback(registry, tab, elementID, key);
        };
        registry.keyTab = function (key) {
            spawnMenuPanel.key(registry, key);
        };
        registry.allocElement = function (entry) {
            return spawnMenuPanel.allocElement(entry);
        };
        registry.addEntry = function (entry) {
            if (!entry) return false;
            registry.list.push(entry);
            registry.byName[entry.nameid] = entry.id;
            if (!spawnMenuPanel.register(registry, entry)) {
                registry.list.pop();
                delete registry.byName[entry.nameid];
                return false;
            }
            return true;
        };

        return registry;
    },

    createEntry: function (id, nameid, name, options) {
        options = options || {};
        return {
            id: id,
            nameid: nameid,
            name: String(name || nameid),
            icon: typeof options.icon === "string" ? options.icon : "",
            init: typeof options.init === "function" ? options.init : null,
            draw: typeof options.draw === "function" ? options.draw : null,
            callback: typeof options.callback === "function" ? options.callback : null,
            key: typeof options.key === "function" ? options.key : null,

            windowID: -1,
            elementStart: -1,
            elementEnd: -1,
            listStart: -1,
            x: 0, y: 0, w: 0, h: 0,
            scale: 1,
            nextElement: -1,
            listIndex: -1
        };
    },

    register: function (registry, entry) {
        if (!registry || !entry || !entry.nameid) return false;
        if (registry.entryByName[entry.nameid]) {
            console.log("#ff5" + registry.name + ".register: duplicate nameid '" + entry.nameid + "'");
            return false;
        }
        if (registry.entries.length >= limits.maxListEntries) {
            console.log("#ff5" + registry.name + ".register: maximum of " + limits.maxListEntries + " entries reached");
            return false;
        }

        registry.entries.push(entry);
        registry.entryByName[entry.nameid] = entry;
        if (!registry.active) registry.active = entry;

        if (spawnMenuPanel._isVisible(registry) && registry.view) {
            spawnMenuPanel.init(registry, registry.view.tab);
        }
        return true;
    },

    unregister: function (registry, entryOrNameID) {
        if (!registry) return false;
        var entry = typeof entryOrNameID === "string" ? registry.entryByName[entryOrNameID] : entryOrNameID;
        if (!entry) return false;
        var index = registry.entries.indexOf(entry);
        if (index < 0) return false;

        registry.entries.splice(index, 1);
        delete registry.entryByName[entry.nameid];
        var wasActive = registry.active === entry;
        if (wasActive) registry.active = registry.entries.length ? registry.entries[0] : null;

        if (spawnMenuPanel._isVisible(registry) && registry.view) {
            spawnMenuPanel.init(registry, registry.view.tab);
        }
        return true;
    },

    _isVisible: function (registry) {
        return !!(shell.menu && shell.menu.applied === "spawn" && spawnTab.active.right &&
            spawnTab.active.right.nameid === registry.tabName);
    },

    _layoutKey: function (tab) {
        return [tab.windowID, tab.x, tab.y, tab.w, tab.h, shell.scale,
            cvar.float("shell.menu.spawn.subpanel.padding"),
            cvar.float("shell.menu.spawn.subpanel.gap"),
            cvar.float("shell.menu.spawn.subpanel.listRatio")].join(":");
    },

    init: function (registry, tab) {
        if (!registry || !tab || typeof tab.windowID !== "number" || tab.windowID < 0) return false;

        var windowID = tab.windowID;
        var scale = shell.scale;
        var panelCorner = 4 * scale;
        var rawPadding = Math.max(0, cvar.float("shell.menu.spawn.subpanel.padding"));
        var rawGap = Math.max(0, cvar.float("shell.menu.spawn.subpanel.gap"));
        var rawRatio = cvar.float("shell.menu.spawn.subpanel.listRatio");
        var padding = rawPadding * scale;
        var gap = rawGap * scale;
        var ratio = Math.max(0.05, Math.min(0.75, rawRatio > 0 ? rawRatio : 0.32));
        var innerX = tab.x + padding;
        var innerY = tab.y + padding;
        var innerW = Math.max(0, tab.w - padding * 2);
        var innerH = Math.max(0, tab.h - padding * 2);
        gap = Math.min(gap, innerW * 0.25);

        var availableW = Math.max(0, innerW - gap);
        var listW = availableW * ratio;
        var contentW = Math.max(0, availableW - listW);
        var contentX = innerX + listW + gap;

        // Match the exact row height used by the Main tab's sections list.
        var rowHeight = (typeof spawnlist !== "undefined" && spawnlist.getSectionRowHeight) ?
            spawnlist.getSectionRowHeight(tab) : Math.max(1, 24 * scale);
        rowHeight = Math.min(rowHeight, innerH);
        if (rowHeight <= 0) rowHeight = Math.max(1, innerH);
        var rows = Math.max(1, Math.floor(innerH / rowHeight));
        var headerHeight = Math.min((38 / 1.5) * scale, innerH);
        var contentPadding = Math.min(14 * scale, Math.max(0, contentW * 0.08));

        var listBackgroundID = tab.elementStart;
        var listElementID = tab.elementStart + 1;
        var contentBackgroundID = tab.elementStart + 2;
        var contentHeaderID = tab.elementStart + 3;
        var contentStart = tab.elementStart + 4;
        var contentEnd = tab.elementEnd;
        var listID = tab.listStart;
        var contentListID = tab.listStart + 1;

        ui.clearWindow(windowID, tab.elementStart, tab.elementEnd);
        ui.listClear(windowID, listID);
        ui.listClear(windowID, contentListID);

        // Left column: white, text-only vertical list.
        ui.button(windowID, listBackgroundID, innerX, innerY, listW, innerH, "", 0, color.white, 1.0);
        api.element(windowID, listBackgroundID, "hoverStyle", 0);
        api.element(windowID, listBackgroundID, "baseCorner", panelCorner);

        ui.list(windowID, listElementID, innerX + 4 * scale, innerY + 4 * scale,
            Math.max(1, listW - 8 * scale), rowHeight, 0.72, 1, rows, LSTYLE.LIST, listID);
        api.element(windowID, listElementID, "baseScale", 0.72 * scale);
        api.element(windowID, listElementID, "colorText", color.dark3);
        api.element(windowID, listElementID, "hoverTextColor", color.accent3);
        api.element(windowID, listElementID, "selectColor", color.accent2);
        api.element(windowID, listElementID, "selectedStyle", 0);
        api.element(windowID, listElementID, "baseMargin", 4 * scale);
        api.element(windowID, listElementID, "baseCorner", panelCorner);
        ui.setMargin(windowID, listElementID, 2 * scale, 2 * scale, 4 * scale, 2 * scale);

        for (var i = 0; i < registry.entries.length; i++) {
            var registered = registry.entries[i];
            registered.listIndex = ui.listAddItem(windowID, listID, {
                name: registered.name,
                type: LIST_ENTRY.FILE,
                fileType: registry.name === "tool" ? LIST_FILETYPE.TOOL : LIST_FILETYPE.UNKNOWN,
                path: registered.nameid,
                iconPath: "",
                previewType: LIST_PREVIEW.NONE
            });
        }

        var activeEntry = registry.active;
        if (!activeEntry || registry.entries.indexOf(activeEntry) < 0) {
            activeEntry = registry.entries.length ? registry.entries[0] : null;
            registry.active = activeEntry;
        }
        api.window(windowID, "listSelectedItem", activeEntry ? activeEntry.listIndex : -1, listID);

        // The entire right column is a white canvas. The shared manager owns only
        // the title bar; all elements below it belong to the selected tool/pack.
        ui.button(windowID, contentBackgroundID, contentX, innerY, contentW, innerH, "", 0, color.white, 1.0);
        api.element(windowID, contentBackgroundID, "hoverStyle", 0);
        api.element(windowID, contentBackgroundID, "baseCorner", panelCorner);

        var headerTitle = activeEntry ? activeEntry.name : "";
        ui.button(windowID, contentHeaderID, contentX, innerY, contentW, headerHeight, headerTitle,
            UI.LEFT | UI.BOLD, color.accent3, 0.9 * scale);
        api.element(windowID, contentHeaderID, "hoverStyle", 0);
        api.element(windowID, contentHeaderID, "colorText", color.white);
        api.element(windowID, contentHeaderID, "baseMargin", 12 * scale);
        api.element(windowID, contentHeaderID, "baseCorner", panelCorner);

        tab.panelIDs = {
            listBackground: listBackgroundID,
            list: listElementID,
            listID: listID,
            contentBackground: contentBackgroundID,
            contentHeader: contentHeaderID,
            contentListID: contentListID,
            contentStart: contentStart,
            contentEnd: contentEnd
        };
        registry.view = {
            tab: tab,
            windowID: windowID,
            listElementID: listElementID,
            listID: listID,
            contentHeaderID: contentHeaderID,
            contentListID: contentListID,
            contentStart: contentStart,
            contentEnd: contentEnd,
            x: contentX + contentPadding,
            y: innerY + headerHeight + contentPadding,
            w: Math.max(0, contentW - contentPadding * 2),
            h: Math.max(0, innerH - headerHeight - contentPadding * 2),
            layoutKey: spawnMenuPanel._layoutKey(tab)
        };

        if (activeEntry) spawnMenuPanel._activate(registry, activeEntry);
        return true;
    },

    _activate: function (registry, entry) {
        var view = registry.view;
        if (!view || !entry) return false;

        ui.clearWindow(view.windowID, view.contentStart, view.contentEnd);
        if (typeof view.contentListID === "number" && view.contentListID >= 0) {
            ui.listClear(view.windowID, view.contentListID);
        }

        entry.windowID = view.windowID;
        entry.elementStart = view.contentStart;
        entry.elementEnd = view.contentEnd;
        entry.listStart = view.contentListID;
        entry.x = view.x;
        entry.y = view.y;
        entry.w = view.w;
        entry.h = view.h;
        entry.scale = shell.scale;
        entry.nextElement = entry.elementStart;

        if (entry.init) {
            try { entry.init(entry); }
            catch (error) { console.log("#ff5" + registry.name + " panel init '" + entry.nameid + "' failed: " + error); }
        }

        for (var textElementID = entry.elementStart; textElementID < entry.nextElement; textElementID++) {
            api.element(view.windowID, textElementID, "colorText", color.dark3);
        }
        return true;
    },

    allocElement: function (entry) {
        if (!entry || entry.nextElement < entry.elementStart) return -1;
        if (entry.nextElement > entry.elementEnd) {
            console.log("#ff5spawnMenuPanel: element range exhausted for '" + entry.nameid + "'");
            return -1;
        }
        return entry.nextElement++;
    },

    select: function (registry, entryOrNameID) {
        if (!registry) return false;
        var entry = typeof entryOrNameID === "string" ? registry.entryByName[entryOrNameID] : entryOrNameID;
        if (!entry || registry.entries.indexOf(entry) < 0) return false;
        if (registry.active === entry) return true;

        registry.active = entry;
        var view = registry.view;
        if (view) {
            if (typeof view.listID === "number" && view.listID >= 0) {
                api.window(view.windowID, "listSelectedItem", entry.listIndex, view.listID);
            }
            api.element(view.windowID, view.contentHeaderID, "text", entry.name);
            spawnMenuPanel._activate(registry, entry);
        }
        return true;
    },

    draw: function (registry, tab) {
        if (!registry) return;
        var view = registry.view;
        if (!view || view.tab !== tab) return;

        var layoutKey = spawnMenuPanel._layoutKey(tab);
        if (view.layoutKey !== layoutKey) {
            spawnMenuPanel.init(registry, tab);
            view = registry.view;
        }

        var selectedIndex = typeof view.listID === "number" ?
            Math.floor(Number(api.window(view.windowID, "listSelectedItem", undefined, view.listID))) : -1;
        var selected = selectedIndex >= 0 && selectedIndex < registry.entries.length ? registry.entries[selectedIndex] : null;
        if (selected && selected !== registry.active) spawnMenuPanel.select(registry, selected);

        var activeEntry = registry.active;
        if (activeEntry && activeEntry.draw) {
            try { activeEntry.draw(activeEntry); }
            catch (error) { console.log("#ff5" + registry.name + " panel draw '" + activeEntry.nameid + "' failed: " + error); }
        }
    },

    callback: function (registry, tab, elementID, key) {
        if (!registry) return;
        var view = registry.view;
        if (!view || view.tab !== tab) return;

        if (elementID === view.listElementID) {
            var selectedIndex = typeof view.listID === "number" ?
                Math.floor(Number(api.window(view.windowID, "listSelectedItem", undefined, view.listID))) : -1;
            var selected = selectedIndex >= 0 && selectedIndex < registry.entries.length ? registry.entries[selectedIndex] : null;
            if (selected) spawnMenuPanel.select(registry, selected);
            return;
        }

        var activeEntry = registry.active;
        if (activeEntry && elementID >= view.contentStart && elementID <= view.contentEnd && activeEntry.callback) {
            try { activeEntry.callback(elementID, key, activeEntry); }
            catch (error) { console.log("#ff5" + registry.name + " panel callback '" + activeEntry.nameid + "' failed: " + error); }
        }
    },

    key: function (registry, key) {
        if (!registry) return;
        var activeEntry = registry.active;
        if (activeEntry && activeEntry.key) {
            try { activeEntry.key(key, activeEntry); }
            catch (error) { console.log("#ff5" + registry.name + " panel key '" + activeEntry.nameid + "' failed: " + error); }
        }
    }
};
