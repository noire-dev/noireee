// Generic JSON-backed section/content/search browser for Spawn Menu tabs.
// JSON catalogs live in js/spawnlists/; this browser implementation is loaded as js/spawnlist.js.

var spawnlist = {
    catalogPath: "js/spawnlists/",
    defaultSectionIcon: "textures/icon16/page",
    searchIcon: "textures/icon16/magnifier",
    catalogs: {},
    loaded: false,
    temporaryListID: 3,
    layout: {
        padding: 10,
        sidebarRatio: 0.19,
        sidebarMinWidth: 72,
        sidebarMaxRatio: 0.30,
        columnGap: 10,
        searchTop: 10,
        searchHeight: 20,
        sectionsTop: 35,
        sectionsBottom: 10,
        searchIconSize: 18,
        corner: 4
    },

    getIconSize: function () {
        var size = cvar.float("shell.menu.spawn.items.iconSize");
        if (!isFinite(size) || size <= 0) size = 112;
        return Math.max(32, Math.min(256, size));
    },

    getGridScale: function () {
        var scale = cvar.float("shell.menu.spawn.items.gridScale");
        if (!isFinite(scale) || scale <= 0) scale = 1.0;
        return Math.max(0.65, Math.min(1.35, scale));
    },

    getGridMetrics: function (width, height, globalScale) {
        var requestedSize = spawnlist.getIconSize() * globalScale * spawnlist.getGridScale();
        var columns = Math.max(1, Math.round(width / Math.max(1, requestedSize)));

        // Keep square tiles, use the whole row width, and never let a tile
        // become taller than the available viewport on short displays.
        if (height > 0 && width > height) {
            columns = Math.max(columns, Math.ceil(width / height));
        }

        var cellSize = Math.max(1, width / columns);
        var rows = Math.max(1, Math.floor(height / cellSize));

        return {
            cellSize: cellSize,
            columns: columns,
            rows: rows
        };
    },

    normalizePreviewType: function (value) {
        if (value === undefined || value === null || value === "") return LIST_PREVIEW.AUTO;

        if (typeof value === "number" || /^\d+$/.test(String(value))) {
            var numeric = Math.floor(Number(value));
            return numeric >= LIST_PREVIEW.AUTO && numeric <= LIST_PREVIEW.NONE ? numeric : LIST_PREVIEW.AUTO;
        }

        switch (String(value).toLowerCase()) {
            case "auto": return LIST_PREVIEW.AUTO;
            case "model": return LIST_PREVIEW.MODEL;
            case "image": return LIST_PREVIEW.IMAGE;
            case "none": return LIST_PREVIEW.NONE;
            default: return LIST_PREVIEW.AUTO;
        }
    },

    normalizePreviewFile: function (value) {
        if (typeof value !== "string") return "";
        var path = value.replace(/\\/g, "/").replace(/^\s+|\s+$/g, "");
        return path.replace(/\.(png|jpe?g|tga|dds|webp)$/i, "");
    },

    loadCatalogs: function (windowID) {
        if (spawnlist.loaded) return true;
        if (typeof windowID !== "number" || windowID < 0) return false;

        // The slot is cleared immediately after scanning. The loader is called
        // before any tab claims its two list slots; applications use their own window.
        try {
            ui.listClear(windowID, spawnlist.temporaryListID);
            ui.listAddFiles(windowID, spawnlist.temporaryListID,
                spawnlist.catalogPath, ".json", "", LIST_PREVIEW.NONE);

            var count = ui.listCount(windowID, spawnlist.temporaryListID);
            for (var i = 0; i < count; i++) {
                var path = ui.listGet(windowID, spawnlist.temporaryListID, i, "path");
                if (!path) continue;

                var source = file.open(path);
                if (source === null || source === undefined || String(source).length === 0) {
                    console.log("#ff5spawnlist: cannot open catalog '" + path + "'");
                    continue;
                }

                try {
                    source = String(source).replace(/^\uFEFF/, "");
                    spawnlist.registerCatalog(JSON.parse(source), path);
                } catch (error) {
                    console.log("#ff5spawnlist: invalid JSON '" + path + "': " + error);
                }
            }
            spawnlist.loaded = true;
            return true;
        } catch (error) {
            console.log("#ff5spawnlist: catalog scan failed: " + error);
            return false;
        } finally {
            ui.listClear(windowID, spawnlist.temporaryListID);
        }
    },

    registerCatalog: function (catalog, source) {
        if (!catalog || typeof catalog.tab !== "string" || !catalog.tab || !Array.isArray(catalog.sections)) {
            console.log("#ff5spawnlist: invalid catalog" + (source ? " '" + source + "'" : ""));
            return false;
        }

        if (!spawnlist.catalogs[catalog.tab]) spawnlist.catalogs[catalog.tab] = [];
        var target = spawnlist.catalogs[catalog.tab];
        var maxEntries = (typeof limits !== "undefined" && limits.maxListEntries) ? limits.maxListEntries : 4096;
        var totalItems = 0;
        for (var existingIndex = 0; existingIndex < target.length; existingIndex++) {
            totalItems += target[existingIndex].items.length;
        }

        for (var i = 0; i < catalog.sections.length; i++) {
            if (target.length >= maxEntries) {
                console.log("#ff5spawnlist: section limit reached for tab '" + catalog.tab + "'");
                break;
            }
            var input = catalog.sections[i];
            if (!input || typeof input.id !== "string" || !input.id || !Array.isArray(input.items)) continue;

            var section = {
                id: input.id,
                name: String(input.name || input.id),
                icon: typeof input.icon === "string" && input.icon ? input.icon : spawnlist.defaultSectionIcon,
                items: []
            };

            for (var j = 0; j < input.items.length; j++) {
                if (totalItems >= maxEntries) {
                    console.log("#ff5spawnlist: item limit reached for tab '" + catalog.tab + "'");
                    break;
                }
                var item = input.items[j];
                if (!item || typeof item.item !== "string" || !item.item) continue;

                // Item names and mass are intentionally not part of the Spawnlist schema.
                // The path is used for searching and the grid renders preview-only tiles.
                var previewFile = spawnlist.normalizePreviewFile(
                    typeof item.previewFile === "string" && item.previewFile ? item.previewFile : item.icon
                );
                section.items.push({
                    item: item.item.replace(/\\/g, "/"),
                    previewType: spawnlist.normalizePreviewType(item.previewType),
                    previewFile: previewFile,
                    sectionID: section.id
                });
                totalItems++;
            }

            target.push(section);
        }
        return true;
    },

    getCatalog: function (tabID) {
        return spawnlist.catalogs[tabID] || [];
    },

    bindTab: function (tabOrID) {
        var tab = typeof tabOrID === "string" ? spawnmenuTab[tabOrID] : tabOrID;
        if (!tab || !tab.nameid) {
            console.log("#ff5spawnlist.bindTab: unknown tab '" + tabOrID + "'");
            return false;
        }

        tab._spawnlistBound = true;
        tab.init = function () { spawnlist.initTab(tab); };
        tab.draw = function () { spawnlist.drawTab(tab); };
        tab.callback = function (elementID, key) { spawnlist.callbackTab(tab, elementID, key); };
        tab.key = function (key) { spawnlist.keyTab(tab, key); };
        if (shell.menu && shell.menu.applied === "spawn" && shell.menu.spawn.panels && spawnTab.active[tab.zone] === tab) {
            Shell_ActivateSpawnTab(tab.zone, tab);
        }
        return true;
    },

    getSectionRowHeight: function (tab) {
        // Sidebar row sizing follows the global UI scale, but is deliberately
        // independent from the content-grid multiplier.
        var scale = shell.scale;
        var available = Math.max(1,
            tab.h - spawnlist.layout.sectionsTop * scale - spawnlist.layout.sectionsBottom * scale - 10 * scale);
        var rowHeight = Math.max(1, Math.min(28 * scale, available / 8));
        return Math.max(1, rowHeight / 1.5);
    },

    allocElement: function (tab) {
        if (tab._spawnlistNextElement === undefined) tab._spawnlistNextElement = tab.elementStart;
        if (tab._spawnlistNextElement > tab.elementEnd) {
            console.log("#ff5spawnlist: element range exhausted for '" + tab.nameid + "'");
            return -1;
        }
        return tab._spawnlistNextElement++;
    },

    createElement: function (tab, type, x, y, w, h, text, style, elementColor, scale) {
        var id = spawnlist.allocElement(tab);
        if (id < 0) return id;
        if (type === "button") ui.button(tab.windowID, id, x, y, w, h, text || "", style || 0, elementColor, scale || 1.0);
        else if (type === "field") ui.field(tab.windowID, id, x, y, w, h, text || "", style || 0, elementColor, scale || 1.0, "");
        else if (type === "picture") ui.picture(tab.windowID, id, x, y, w, h, text || "", style || 0, elementColor);
        else if (type === "list") return id;
        api.element(tab.windowID, id, "colorText", color.light3);
        api.element(tab.windowID, id, "hoverStyle", 0);
        api.element(tab.windowID, id, "baseCorner", spawnlist.layout.corner * shell.scale);
        return id;
    },

    initTab: function (tab) {
        var windowID = tab.windowID;
        // Each tab owns exactly two list slots: sections and flattened content.
        // Clear them here as well as during tab switching, so repeated init/rebuilds
        // can never append stale entries from a previous view.
        ui.listClear(windowID, tab.listStart);
        ui.listClear(windowID, tab.listStart + 1);
        var catalog = spawnlist.getCatalog(tab.nameid);
        var state = tab.spawnlistState = {
            sections: catalog,
            items: [],
            selectedSection: catalog.length ? 0 : -1,
            searchText: "",
            iconSize: spawnlist.getIconSize(),
            gridScale: spawnlist.getGridScale(),
            fontScale: shell.scale,
            geometryKey: ""
        };

        tab._spawnlistNextElement = tab.elementStart;
        tab.panelIDs = {};
        var scale = shell.scale;
        var layout = spawnlist.layout;
        var panelPadding = layout.padding * scale;
        var panelGap = layout.columnGap * scale;
        var searchHeight = layout.searchHeight * scale;

        // The sidebar follows the configured 19% width target. Minimums shrink
        // with the panel, so even narrow windows keep both columns inside bounds.
        var innerX = tab.x + panelPadding;
        var innerY = tab.y + layout.padding * scale;
        var innerW = Math.max(0, tab.w - panelPadding * 2);
        var innerH = Math.max(0, tab.h - panelPadding * 2);
        var minContentWidth = Math.min(160 * scale, innerW * 0.45);
        var minSidebarWidth = Math.min(layout.sidebarMinWidth * scale, innerW * 0.28);
        var maxSidebarWidth = Math.min(tab.w * layout.sidebarMaxRatio, innerW - minContentWidth - panelGap);
        maxSidebarWidth = Math.max(minSidebarWidth, maxSidebarWidth);
        var sidebarWidth = Math.max(minSidebarWidth, Math.min(tab.w * layout.sidebarRatio, maxSidebarWidth));
        var searchIconSize = Math.min(layout.searchIconSize * scale, sidebarWidth);
        var searchFieldInset = Math.min(5 * scale, Math.max(0, sidebarWidth - searchIconSize));

        var contentX = innerX + sidebarWidth + panelGap;
        var contentW = Math.max(0, innerX + innerW - contentX);
        var sectionsY = tab.y + layout.sectionsTop * scale;
        var sectionsH = Math.max(0, tab.h - layout.sectionsTop * scale - layout.sectionsBottom * scale);
        var searchY = tab.y + layout.searchTop * scale;
        var contentY = tab.y + panelPadding;
        var contentH = innerH;

        tab.layout = {
            x: innerX, y: innerY, w: innerW, h: innerH,
            sidebarW: sidebarWidth, contentX: contentX, contentY: contentY,
            contentW: contentW, contentH: contentH,
            sectionsY: sectionsY, sectionsH: sectionsH,
            searchY: searchY, searchH: searchHeight, searchIconSize: searchIconSize,
            panelPadding: panelPadding, panelGap: panelGap
        };

        // The user-facing IDs are kept on shell.menu.spawn.panelIDs for the
        // primary left tab; every other tab gets the same IDs on tab.panelIDs.
        var spawn = shell.menu.spawn;
        var panelIDs = tab.panelIDs;
        panelIDs["разделы"] = spawnlist.createElement(tab, "button", innerX, sectionsY, sidebarWidth, sectionsH, "", 0, color.white, 1.0);
        panelIDs.sections = panelIDs["разделы"];

        panelIDs.searchBackground = spawnlist.createElement(tab, "button", innerX, searchY, sidebarWidth, searchHeight, "", 0, color.white, 1.0);
        panelIDs.search = spawnlist.createElement(tab, "field", innerX + searchFieldInset, searchY,
            Math.max(0, sidebarWidth - searchIconSize - searchFieldInset), searchHeight, "", UI.LEFT, color.empty, 0.85 * scale);
        api.element(windowID, panelIDs.search, "colorText", color.dark3);
        api.element(windowID, panelIDs.search, "baseMargin", 2 * scale);
        panelIDs.searchIcon = spawnlist.createElement(tab, "picture",
            innerX + sidebarWidth - searchIconSize, searchY + (searchHeight - searchIconSize) * 0.5,
            searchIconSize, searchIconSize, spawnlist.searchIcon, 0, color.white, 1.0);

        // The content list now owns the full former content-panel rectangle.
        // The scrollbar has its own reserved lane inside that rectangle, so
        // tile sizing uses the remaining width and the list expands by gutter.
        panelIDs.itemGrid = spawnlist.allocElement(tab);
        var gridY = contentY;
        var gridH = contentH;
        var gridW = contentW;
        var scrollBarScale = Math.max(0.75, scale);
        var scrollBarGutter = 14.5 * scrollBarScale; // track + gap + right inset
        var gridMetrics = spawnlist.getGridMetrics(Math.max(0, gridW - scrollBarGutter), gridH, scale);
        var cellSize = gridMetrics.cellSize;
        var columns = gridMetrics.columns;
        var rows = gridMetrics.rows;

        var sectionsListY = sectionsY + 5 * scale;
        var sectionsListH = Math.max(0, sectionsH - 10 * scale);
        var sectionRowH = spawnlist.getSectionRowHeight(tab);
        var sectionRows = Math.max(1, Math.floor(sectionsListH / sectionRowH));
        panelIDs.sectionsList = spawnlist.allocElement(tab);
        ui.list(windowID, panelIDs.sectionsList, innerX + 4 * scale, sectionsListY,
            Math.max(1, sidebarWidth - 8 * scale), sectionRowH, 0.72, 1, sectionRows, LSTYLE.LIST_ICON, tab.listStart);
        api.element(windowID, panelIDs.sectionsList, "baseScale", 0.72 * scale);
        api.element(windowID, panelIDs.sectionsList, "colorText", color.dark3);
        api.element(windowID, panelIDs.sectionsList, "hoverTextColor", color.accent3);
        api.element(windowID, panelIDs.sectionsList, "selectColor", color.accent2);
        api.element(windowID, panelIDs.sectionsList, "selectedStyle", 0);
        api.element(windowID, panelIDs.sectionsList, "baseMargin", 4 * scale);
        api.element(windowID, panelIDs.sectionsList, "baseCorner", layout.corner * scale);
        ui.setMargin(windowID, panelIDs.sectionsList, 5 * scale, 2 * scale, 4 * scale, 2 * scale);

        ui.list(windowID, panelIDs.itemGrid, contentX, gridY,
            cellSize, cellSize, 0.80, columns, rows, LSTYLE.GRID, tab.listStart + 1);
        api.element(windowID, panelIDs.itemGrid, "baseScrollBarGutter", scrollBarGutter);
        api.element(windowID, panelIDs.itemGrid, "baseCorner", layout.corner * scale);
        api.element(windowID, panelIDs.itemGrid, "colorText", color.light3);
        api.element(windowID, panelIDs.itemGrid, "hoverColor", color.accent3);
        api.element(windowID, panelIDs.itemGrid, "hoverTextColor", color.accent2);
        api.element(windowID, panelIDs.itemGrid, "selectColor", color.accent4);
        api.element(windowID, panelIDs.itemGrid, "selectTextColor", color.light3);
        // Equal margins preserve a square preview viewport inside each square tile.
        ui.setMargin(windowID, panelIDs.itemGrid, 6 * scale, 6 * scale, 6 * scale, 6 * scale);
        api.element(windowID, panelIDs.itemGrid, "selectedStyle", api.element(windowID, panelIDs.itemGrid, "hoverStyle"));
        // Entry-specific previewType overrides this AUTO default when supplied.
        api.element(windowID, panelIDs.itemGrid, "previewType", LIST_PREVIEW.AUTO);

        var allItems = [];
        for (var s = 0; s < catalog.length; s++) {
            var section = catalog[s];
            var sectionIndex = ui.listAddItem(windowID, tab.listStart, {
                name: section.name,
                type: LIST_ENTRY.DIRECTORY,
                fileType: LIST_FILETYPE.DIRECTORY,
                path: section.id,
                iconPath: section.icon,
                previewType: LIST_PREVIEW.NONE
            });
            if (sectionIndex < 0) break;
            for (var i = 0; i < section.items.length; i++) {
                var item = section.items[i];
                var itemIsModel = item.item.toLowerCase().indexOf("models/") === 0;
                var itemIndex = ui.listAddItem(windowID, tab.listStart + 1, {
                    name: "",
                    type: LIST_ENTRY.FILE,
                    fileType: itemIsModel ? LIST_FILETYPE.MODEL : LIST_FILETYPE.UNKNOWN,
                    path: item.item,
                    iconPath: item.previewFile || "",
                    extension: "",
                    previewType: item.previewType,
                    isHidden: true
                });
                if (itemIndex < 0) break;
                item.listIndex = itemIndex;
                allItems.push(item);
            }
        }
        state.items = allItems;
        if (ui.listCount(windowID, tab.listStart + 1) !== state.items.length) {
            console.log("#ff5spawnlist: content list count mismatch for tab '" + tab.nameid + "'");
        }
        api.window(windowID, "listSelectedItem", state.selectedSection, tab.listStart);

        if (tab.zone === "left") {
            spawn.panelIDs["разделы"] = panelIDs["разделы"];
            spawn.panelIDs.sections = panelIDs.sections;
            spawn.panelIDs.search = panelIDs.search;
            spawn.panelIDs.searchBackground = panelIDs.searchBackground;
            spawn.panelIDs.searchIcon = panelIDs.searchIcon;
            spawn.panelIDs.sectionsList = panelIDs.sectionsList;
            spawn.panelIDs.itemGrid = panelIDs.itemGrid;
        }

        ui.func(windowID, panelIDs.searchIcon, function () {
            spawnlist.applySearch(tab);
        });

        spawnlist.applyFilter(tab);
    },

    applyFilter: function (tab) {
        var state = tab.spawnlistState;
        if (!state) return;
        var query = String(state.searchText || "").toLowerCase().replace(/^\s+|\s+$/g, "");
        for (var i = 0; i < state.items.length; i++) {
            var item = state.items[i];
            var visible;
            if (query) {
                // Search the model/resource path; item display names are intentionally omitted.
                visible = item.item.toLowerCase().indexOf(query) >= 0;
            } else {
                visible = state.selectedSection >= 0 && state.sections[state.selectedSection] &&
                    item.sectionID === state.sections[state.selectedSection].id;
            }
            api.window(tab.windowID, "listEntryIsHidden", !visible, tab.listStart + 1, item.listIndex);
        }
        if (tab.panelIDs && tab.panelIDs.itemGrid !== undefined) {
            api.element(tab.windowID, tab.panelIDs.itemGrid, "scroll", 0);
        }
    },

    applySearch: function (tab) {
        if (!tab.spawnlistState) return;
        tab.spawnlistState.searchText = String(api.element(tab.windowID, tab.panelIDs.search, "field") || "");
        spawnlist.applyFilter(tab);
    },

    selectSection: function (tab, sectionIndex) {
        var state = tab.spawnlistState;
        sectionIndex = Math.floor(Number(sectionIndex));
        if (!state || !isFinite(sectionIndex) || sectionIndex < 0 || sectionIndex >= state.sections.length) return false;
        state.selectedSection = sectionIndex;
        state.searchText = "";
        api.element(tab.windowID, tab.panelIDs.search, "field", "");
        api.element(tab.windowID, tab.panelIDs.search, "fieldPosition", 0);
        api.window(tab.windowID, "keyCapture", -1);
        api.window(tab.windowID, "listSelectedItem", sectionIndex, tab.listStart);
        spawnlist.applyFilter(tab);
        return true;
    },

    drawTab: function (tab) {
        var state = tab.spawnlistState;
        if (!state || !tab.panelIDs) return;

        // Rebuild the grid when the user changes its CVar at runtime.
        var configuredIconSize = spawnlist.getIconSize();
        var configuredGridScale = spawnlist.getGridScale();
        var configuredFontScale = shell.scale;
        if (state.iconSize !== configuredIconSize || state.gridScale !== configuredGridScale || state.fontScale !== configuredFontScale) {
            var previousSection = state.selectedSection;
            var previousSearch = state.searchText;
            spawnlist.initTab(tab);
            state = tab.spawnlistState;
            if (previousSection >= 0 && previousSection < state.sections.length) {
                spawnlist.selectSection(tab, previousSection);
            }
            state.searchText = previousSearch;
            api.element(tab.windowID, tab.panelIDs.search, "field", previousSearch);
            spawnlist.applyFilter(tab);
            return;
        }

        // Read the native list selection every frame as a fallback to the callback.
        // This keeps section navigation reliable across mouse and keyboard input paths.
        var selectedSection = Math.floor(Number(api.window(tab.windowID, "listSelectedItem", undefined, tab.listStart)));
        if (isFinite(selectedSection) && selectedSection >= 0 && selectedSection < state.sections.length &&
            selectedSection !== state.selectedSection) {
            spawnlist.selectSection(tab, selectedSection);
        }

        // Native field text changes while typing; apply filtering as soon as its value changes.
        var currentSearch = String(api.element(tab.windowID, tab.panelIDs.search, "field") || "");
        if (currentSearch !== state.searchText) {
            state.searchText = currentSearch;
            spawnlist.applyFilter(tab);
        }
    },

    callbackTab: function (tab, elementID, key) {
        var ids = tab.panelIDs;
        if (!ids || !tab.spawnlistState) return;
        if (elementID === ids.sectionsList) {
            spawnlist.selectSection(tab, Math.floor(Number(api.window(tab.windowID, "listSelectedItem", undefined, tab.listStart))));
            return;
        }
        if (elementID === ids.itemGrid && key === KEY.MOUSE1) {
            var state = tab.spawnlistState;
            var selected = Math.floor(Number(api.window(tab.windowID, "listSelectedItem", undefined, tab.listStart + 1)));
            if (!isFinite(selected) || selected < 0 || !state.items || selected >= state.items.length) return;
            var modelPath = state.items[selected].item;
            if (!modelPath) return;
            // Client command is handled by JS_CommandRun on the server and has a real clientNum.
            qvm.cmd(qvm.ui, EXEC.NOW, 'cmd spawnprop "' + String(modelPath).replace(/[^A-Za-z0-9_./-]/g, '') + '"\n');
        }
    },

    keyTab: function (tab, key) {
        // Text input is handled by the native field; drawTab observes its value
        // and applies filtering only when that value changes.
    }
};

// The built-in Spawnlists tab and any add-on tab can share the same JSON UI.
