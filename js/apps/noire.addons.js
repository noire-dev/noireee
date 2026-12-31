// Noire Addons — compact, Graphics Studio-style local addon manager.
// The left native list owns up to 4096 entries; the right side shows only
// the selected addon's details and its enabled switch.

var NA = {
    W: 940,
    H: 660,
    SIDE: 269,
    LIST_ID: 0,
    LIST_EID: 52,
    DETAIL_FIRST: 80,
    DETAIL_LAST: 99,
    MAX_DESCRIPTION: 520
};

function NoireAddons_Label(id, eid, x, y, w, h, text, scale, textColor, style) {
    var labelStyle = (style === undefined ? UI.LEFT : style) | UI.WRAP;
    var e = ui.button(id, eid, x, y, w, h, String(text || ""), labelStyle, color.empty,
        scale === undefined ? 0.78 : scale);
    api.element(id, e, "colorText", textColor === undefined ? color.light1 : textColor);
    api.element(id, e, "hoverStyle", 0);
    api.element(id, e, "hoverColor", -1);
    api.element(id, e, "hoverTextColor", -1);
    api.element(id, e, "baseCorner", 0);
    api.element(id, e, "baseMargin", 0);
    return e;
}

function NoireAddons_Rect(id, eid, x, y, w, h, background) {
    var e = ui.button(id, eid, x, y, w, h, "", 0, background, 1.0);
    api.element(id, e, "hoverStyle", 0);
    api.element(id, e, "hoverColor", -1);
    api.element(id, e, "baseCorner", 0);
    return e;
}

function NoireAddons_LimitDescription(value) {
    var text = String(value || "").replace(/\r/g, "").replace(/[\t ]+/g, " ");
    if (text.length > NA.MAX_DESCRIPTION) text = text.substring(0, NA.MAX_DESCRIPTION - 1) + "…";
    return text;
}

function NoireAddons_Read() {
    var entries = [];
    var maxAddons = (typeof limits !== "undefined" && limits.maxAddons) ? limits.maxAddons : 4096;

    for (var i = 1; i <= maxAddons; i++) {
        var prefix = "addons." + i + ".";
        var addonID = cvar.string(prefix + "name");
        if (!addonID) break;

        var metadata = {};
        var manifest = file.open("addons/" + addonID + "/mod.json");
        if (typeof manifest === "string" && manifest.length > 0) {
            try {
                metadata = JSON.parse(manifest) || {};
            } catch (error) {
                console.log("#ff5Addons: invalid mod.json for " + addonID + ": " + error);
            }
        }

        var icon = typeof metadata.icon === "string" && metadata.icon.length > 0 ? metadata.icon : "icon.png";
        if (icon.charAt(0) === "/" || icon.indexOf("..") !== -1 || icon.indexOf(":") !== -1 ||
            icon.indexOf("\\") !== -1 || ("addons/" + addonID + "/" + icon).length >= 64) {
            icon = "icon.png";
        }

        entries.push({
            index: i,
            id: addonID,
            name: typeof metadata.name === "string" && metadata.name.length ? metadata.name : addonID,
            author: typeof metadata.author === "string" && metadata.author.length ? metadata.author : "",
            version: typeof metadata.version === "string" ? metadata.version : "",
            description: NoireAddons_LimitDescription(metadata.description),
            iconPath: "addons/" + addonID + "/" + icon,
            enabled: cvar.int(prefix + "enabled") !== 0,
            order: cvar.int(prefix + "order"),
            listIndex: -1
        });
    }

    // The sidebar is the load-order UI: first entry has the highest priority.
    NoireAddons_SortEntries(entries);
    return entries;
}

function NoireAddons_SortEntries(entries) {
    entries.sort(function (a, b) {
        if (a.order !== b.order) return a.order - b.order;
        if (a.id < b.id) return -1;
        if (a.id > b.id) return 1;
        return 0;
    });
}

function NoireAddons_Init(appID) {
    var id = ui.window(-1, app.list[appID].nameid, app.list[appID].name, app.list[appID].icon,
        0, NA.W, NA.H, color.white, color.windowHeader, color.window);
    if (!ctx[id]) ctx[id] = {};

    var state = ctx[id];
    state.self = id;
    state.entries = NoireAddons_Read();
    state.selected = state.entries.length > 0 ? 0 : -1;

    state.close = ui.windowButton(id, -1, 0, "✕", UI.BOLD, color.windowButton, 1.0);
    ui.func(id, state.close, NoireAddons_Exit);
    state.minimize = ui.windowButton(id, -1, 1, "−", UI.BOLD, color.windowButton, 1.0);
    ui.func(id, state.minimize, NoireAddons_Minimize);
    state.pin = ui.windowButton(id, -1, 2, "⚲", UI.BOLD, color.windowButton, 1.0);
    ui.func(id, state.pin, NoireAddons_Pin);
    state.link = ui.windowButton(id, -1, 3, "⌖", UI.BOLD, color.windowButton, 1.0);
    ui.func(id, state.link, NoireAddons_Link);
    state.keyboard = ui.windowButton(id, -1, 4, "⌨", UI.BOLD, color.windowButton, 1.0);
    ui.func(id, state.keyboard, NoireAddons_Keyboard);

    // Same side-panel foundation used by Graphics Studio.
    state.sidePanel = ui.button(id, -1, 0, 0, NA.SIDE, NA.H, "",
        UI.NO_TOP_LEFT | UI.NO_TOP_RIGHT | UI.NO_BOTTOM_RIGHT | UI.NO_BOTTOM_LEFT,
        color.windowSide, 1.0);
    api.element(id, state.sidePanel, "baseCorner", cvar.int("shell.window.corner"));

    NoireAddons_Label(id, 50, 14, 10, 241, 26, "Addons", 0.90, color.light1, UI.BOLD);
    state.countLabel = NoireAddons_Label(id, 51, 14, 37, 241, 20, "", 0.66, color.light3, UI.LEFT);

    // Native icon list scales to the full 4096-addon limit without spending one UI element per addon.
    // Slightly larger text also scales the row icons up proportionally.
    ui.list(id, NA.LIST_EID, 8, 68, NA.SIDE - 16, 32, 0.84, 1, 16, LSTYLE.LIST_ICON, NA.LIST_ID);
    api.element(id, NA.LIST_EID, "baseScale", 0.84);
    api.element(id, NA.LIST_EID, "colorBackground", color.windowSide);
    api.element(id, NA.LIST_EID, "style", UI.BOLD);
    api.element(id, NA.LIST_EID, "colorText", color.light4);
    api.element(id, NA.LIST_EID, "hoverColor", -1);
    api.element(id, NA.LIST_EID, "hoverTextColor", -1);
    // Selected entries stay white; all unselected entries stay gray.
    api.element(id, NA.LIST_EID, "selectColor", color.windowItem);
    api.element(id, NA.LIST_EID, "selectTextColor", color.light1);
    // Per-entry side markers communicate enabled state independently of selection.
    api.element(id, NA.LIST_EID, "selectedStyle", 0);
    api.element(id, NA.LIST_EID, "baseMargin", 8);
    api.element(id, NA.LIST_EID, "baseCorner", 4);
    ui.setMargin(id, NA.LIST_EID, 8, 2, 6, 2);

    // Reordering controls live in a fixed footer at the bottom of the sidebar.
    // The list ends well above this footer, so it never scrolls underneath the buttons.
    state.sidebarFooterDivider = NoireAddons_Rect(id, 53, 10, 594, NA.SIDE - 20, 1, color.windowItem);
    state.moveUp = ui.button(id, 54, 74, 608, 56, 34, "↑",
        UI.CENTER | UI.BOLD, color.windowItem, 1.08);
    state.moveDown = ui.button(id, 55, 139, 608, 56, 34, "↓",
        UI.CENTER | UI.BOLD, color.windowItem, 1.08);
    api.element(id, state.moveUp, "baseCorner", 4);
    api.element(id, state.moveDown, "baseCorner", 4);
    api.element(id, state.moveUp, "hoverStyle", 0);
    api.element(id, state.moveDown, "hoverStyle", 0);
    api.element(id, state.moveUp, "hoverColor", -1);
    api.element(id, state.moveDown, "hoverColor", -1);
    api.element(id, state.moveUp, "hoverTextColor", -1);
    api.element(id, state.moveDown, "hoverTextColor", -1);
    ui.func(id, state.moveUp, NoireAddons_MoveUp);
    ui.func(id, state.moveDown, NoireAddons_MoveDown);

    NoireAddons_RebuildList(id);
    NoireAddons_DrawDetails(id);
    NoireAddons_UpdateMoveButtons(id);
}

function NoireAddons_ColorTag(colorID) {
    var hex = "0123456789abcdef";
    var tag = "#";

    // The text renderer accepts #rgb inline colors. Read the actual theme color
    // so the enabled marker follows the user's current accent selection.
    for (var component = 0; component < 3; component++) {
        var value = Number(api.cgui(qvm.ui, "colors", null, colorID, component));
        if (!isFinite(value)) value = 0.5;
        var nibble = Math.max(0, Math.min(15, Math.round(value * 15)));
        tag += hex.charAt(nibble);
    }

    return tag;
}

function NoireAddons_RowName(addon, enabledMarker, disabledMarker) {
    // #rgb colors only the small divider; &r restores the row's own text color
    // (gray normally, white while selected) and the list's bold style.
    return (addon.enabled ? enabledMarker : disabledMarker) + "|&r " + addon.name;
}

function NoireAddons_RebuildList(id) {
    var state = ctx[id];
    ui.listClear(id, NA.LIST_ID);

    var enabledMarker = NoireAddons_ColorTag(color.accent3);
    var disabledMarker = NoireAddons_ColorTag(color.light5);
    var enabledCount = 0;
    for (var i = 0; i < state.entries.length; i++) {
        var addon = state.entries[i];
        if (addon.enabled) enabledCount++;
        addon.listIndex = ui.listAddItem(id, NA.LIST_ID, {
            name: NoireAddons_RowName(addon, enabledMarker, disabledMarker),
            type: LIST_ENTRY.FILE,
            fileType: LIST_FILETYPE.APPLICATION,
            path: "addons/" + addon.id + "/",
            iconPath: addon.iconPath,
            previewType: LIST_PREVIEW.IMAGE
        });
        if (addon.listIndex < 0) {
            console.log("#ff5Addons: UI list capacity reached at addon " + addon.id);
            break;
        }
    }

    api.element(id, state.countLabel, "text", state.entries.length + " installed  ·  " + enabledCount + " enabled");

    if (state.entries.length > 0) {
        if (state.selected < 0) state.selected = 0;
        if (state.selected >= state.entries.length) state.selected = state.entries.length - 1;
        api.window(id, "listSelectedItem", state.entries[state.selected].listIndex, NA.LIST_ID);
    } else {
        state.selected = -1;
        api.window(id, "listSelectedItem", -1, NA.LIST_ID);
    }
    NoireAddons_UpdateMoveButtons(id);
}

function NoireAddons_DrawDetails(id) {
    var state = ctx[id];
    var addon = state.selected >= 0 && state.selected < state.entries.length ? state.entries[state.selected] : null;

    ui.clearWindow(id, NA.DETAIL_FIRST, NA.DETAIL_LAST);

    if (!addon) {
        NoireAddons_Label(id, 80, 297, 28, 600, 34, "No addons installed", 1.02, color.light1, UI.BOLD);
        NoireAddons_Label(id, 81, 297, 76, 600, 90,
            "Place addon folders in the addons directory. Each folder needs a mod.json manifest and can contain loose files or ZIP archives.",
            0.78, color.light3, UI.LEFT);
        return;
    }

    // Header: icon, name and concise metadata.
    NoireAddons_Rect(id, 80, 297, 24, 3, 92, color.accent3);
    ui.picture(id, 81, 315, 28, 80, 80, addon.iconPath, 0, color.white);

    NoireAddons_Label(id, 82, 415, 28, 315, 48, addon.name, 1.12, color.light1, UI.BOLD);
    var meta = addon.author;
    if (addon.version) meta += (meta ? "  ·  " : "") + "v" + addon.version;
    NoireAddons_Label(id, 83, 417, 80, 310, 24, meta, 0.76, color.light3, UI.LEFT);

    // The enabled state is also the only toggle control, placed at the right of the header.
    state.toggle = ui.button(id, 84, 756, 52, 126, 36,
        addon.enabled ? "Enabled" : "Disabled",
        UI.CENTER | UI.BOLD, addon.enabled ? color.accent3 : color.windowButton, 0.78);
    api.element(id, state.toggle, "baseCorner", 4);
    api.element(id, state.toggle, "hoverStyle", 0);
    api.element(id, state.toggle, "hoverColor", addon.enabled ? color.accent4 : color.windowHeader);
    api.element(id, state.toggle, "colorText", color.white);
    ui.func(id, state.toggle, NoireAddons_Toggle);

    // Divider and wrapped description. UI.WRAP is the engine's native auto-wrap style.
    NoireAddons_Rect(id, 85, 297, 164, 601, 1, color.windowSide);
    NoireAddons_Label(id, 86, 297, 184, 601, 22, "Description", 0.72, color.accent4, UI.BOLD);
    NoireAddons_Label(id, 87, 297, 214, 601, 142,
        addon.description || "No description provided.", 0.78, color.light1, UI.LEFT);
}

function NoireAddons_SelectFromList(id) {
    var state = ctx[id];
    if (!state || state.entries.length === 0) return;

    var listIndex = Math.floor(Number(api.window(id, "listSelectedItem", undefined, NA.LIST_ID)));
    if (!isFinite(listIndex) || listIndex < 0) return;

    for (var i = 0; i < state.entries.length; i++) {
        if (state.entries[i].listIndex === listIndex) {
            if (state.selected !== i) {
                state.selected = i;
                NoireAddons_DrawDetails(id);
                NoireAddons_UpdateMoveButtons(id);
            }
            return;
        }
    }
}

function NoireAddons_Toggle(id) {
    var state = ctx[id];
    if (!state || state.selected < 0 || state.selected >= state.entries.length) return;

    var addon = state.entries[state.selected];
    addon.enabled = !addon.enabled;
    cvar.set("addons." + addon.index + ".enabled", addon.enabled ? "1" : "0");

    NoireAddons_RebuildList(id);
    NoireAddons_DrawDetails(id);
}

function NoireAddons_UpdateMoveButtons(id) {
    var state = ctx[id];
    if (!state || !state.moveUp || !state.moveDown) return;

    var hasSelection = state.selected >= 0 && state.selected < state.entries.length;
    var canMoveUp = hasSelection && state.selected > 0;
    var canMoveDown = hasSelection && state.selected < state.entries.length - 1;
    api.element(id, state.moveUp, "colorBackground", canMoveUp ? color.windowItem : color.windowSide);
    api.element(id, state.moveDown, "colorBackground", canMoveDown ? color.windowItem : color.windowSide);
    api.element(id, state.moveUp, "colorText", canMoveUp ? color.light1 : color.light5);
    api.element(id, state.moveDown, "colorText", canMoveDown ? color.light1 : color.light5);

    // Only available directions receive hover feedback.
    api.element(id, state.moveUp, "hoverColor", canMoveUp ? color.accent3 : -1);
    api.element(id, state.moveDown, "hoverColor", canMoveDown ? color.accent3 : -1);
    api.element(id, state.moveUp, "hoverTextColor", canMoveUp ? color.light1 : -1);
    api.element(id, state.moveDown, "hoverTextColor", canMoveDown ? color.light1 : -1);
}

function NoireAddons_Move(id, direction) {
    var state = ctx[id];
    if (!state || state.selected < 0 || state.selected >= state.entries.length) return;

    var from = state.selected;
    var to = from + direction;
    if (to < 0 || to >= state.entries.length) return;

    var moving = state.entries[from];
    var neighbor = state.entries[to];

    // Orders are normally unique. Normalize only if an old/manual config has a tie.
    if (moving.order === neighbor.order) {
        for (var i = 0; i < state.entries.length; i++) {
            state.entries[i].order = (i + 1) * 10;
            cvar.set("addons." + state.entries[i].index + ".order", String(state.entries[i].order));
        }
    }

    var oldOrder = moving.order;
    moving.order = neighbor.order;
    neighbor.order = oldOrder;
    cvar.set("addons." + moving.index + ".order", String(moving.order));
    cvar.set("addons." + neighbor.index + ".order", String(neighbor.order));

    var selectedID = moving.id;
    NoireAddons_SortEntries(state.entries);
    state.selected = 0;
    for (var j = 0; j < state.entries.length; j++) {
        if (state.entries[j].id === selectedID) {
            state.selected = j;
            break;
        }
    }

    NoireAddons_RebuildList(id);
    NoireAddons_DrawDetails(id);
}

function NoireAddons_MoveUp(id) {
    NoireAddons_Move(id, -1);
}

function NoireAddons_MoveDown(id) {
    NoireAddons_Move(id, 1);
}

function NoireAddons_Call(id, elementID, key) {
    var state = ctx[id];
    if (!state || (key !== KEY.MOUSE1 && key !== KEY.MOUSE2 && key !== KEY.ENTER)) return;
    if (elementID === NA.LIST_EID) NoireAddons_SelectFromList(id);
}

function NoireAddons_Key(key, id) {
}

function NoireAddons_Update(id) {
    var state = ctx[id];
    if (!state) return;

    var minimized = api.window(id, "minimized");
    api.element(id, state.minimize, "colorBackground", minimized ? color.accent3 : color.windowButton);
    var pinned = api.window(id, "pinned");
    api.element(id, state.pin, "colorBackground", pinned ? color.accent3 : color.windowButton);
    var linked = api.window(id, "linked");
    api.element(id, state.link, "colorBackground", linked ? color.accent3 : color.windowButton);
    var keyboard = api.window(id, "keyboardCapture");
    api.element(id, state.keyboard, "colorBackground", keyboard ? color.accent3 : color.windowButton);

    NoireAddons_SelectFromList(id);
}

function NoireAddons_BackgroundUpdate(id) {
}

function NoireAddons_Shutdown(id) {
}

function NoireAddons_Exit(id) {
    NoireAddons_Shutdown(id);
    ui.closeWindow(ctx[id].self);
    delete ctx[id];
}

function NoireAddons_Minimize(id) {
    var value = !api.window(id, "minimized");
    api.window(id, "minimized", value);
    api.element(id, ctx[id].minimize, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireAddons_Pin(id) {
    var value = !api.window(id, "pinned");
    api.window(id, "pinned", value);
    api.element(id, ctx[id].pin, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireAddons_Link(id) {
    var value = !api.window(id, "linked");
    if (value) ui.teleportWindowToPlayer(id, 128);
    api.window(id, "linked", value);
    api.element(id, ctx[id].link, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireAddons_Keyboard(id) {
    var value = !api.window(id, "keyboardCapture");
    api.window(id, "keyboardCapture", value);
    api.element(id, ctx[id].keyboard, "colorBackground", value ? color.accent3 : color.windowButton);
}

app.register("noire.addons", "Addons", NoireAddons_Init, NoireAddons_Key, NoireAddons_Call,
    NoireAddons_Update, NoireAddons_BackgroundUpdate, NoireAddons_Shutdown);
