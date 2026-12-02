// Full-screen New Game page. Mode/map data is supplied by gamemode.js and maps.js.

var shellNewGame = {
    mapListID: 1,
    mapListElement: -1,
    selectedModeID: -1,
    modeButtons: [],
    modeTitle: -1,
    mapCountText: -1,
    startButton: -1,
    backButton: -1,
    mapCount: 0,
    geometry: null
};

function Shell_NewGameCreateButton(windowID, x, y, w, h, text, style, background, textColor, fontScale, corner) {
    var id = ui.button(windowID, -1, x, y, w, h, text || "", style || 0,
        background === undefined ? color.empty : background, fontScale || 0.70);
    api.element(windowID, id, "colorText", textColor === undefined ? color.dark3 : textColor);
    api.element(windowID, id, "hoverStyle", 0);
    api.element(windowID, id, "hoverColor", -1);
    api.element(windowID, id, "hoverTextColor", -1);
    api.element(windowID, id, "baseCorner", corner || 0);
    api.element(windowID, id, "baseMargin", 0);
    return id;
}

function Shell_NewGamePanel(windowID, x, y, w, h, scale, background) {
    var id = Shell_NewGameCreateButton(windowID, x, y, w, h, "", 0,
        background, color.dark3, 0.5 * scale, 4 * scale);
    return id;
}

function Shell_NewGameUpdateModeHeader(mode) {
    var windowID = shell.menu.window;
    if (shellNewGame.modeTitle < 0 || shellNewGame.mapCountText < 0 || !shellNewGame.geometry) return;

    if (mode) api.element(windowID, shellNewGame.modeTitle, "text", mode.name);
    var titleWidth = ui.getTextWidth(windowID, shellNewGame.modeTitle);
    var scale = shellNewGame.geometry.scale;
    var titleX = shellNewGame.geometry.mapHeaderX;
    var titleY = shellNewGame.geometry.mapHeaderY;

    // Muted map counter starts immediately after the bold mode title.
    api.element(windowID, shellNewGame.mapCountText, "baseX", titleX + titleWidth + 12 * scale);
    api.element(windowID, shellNewGame.mapCountText, "baseY", titleY + 12 * scale);
}

function Shell_NewGameSetMapCount(count) {
    shellNewGame.mapCount = count;
    if (shellNewGame.mapCountText >= 0) {
        api.element(shell.menu.window, shellNewGame.mapCountText, "text", count + " maps");
    }
    if (shellNewGame.startButton >= 0) {
        api.element(shell.menu.window, shellNewGame.startButton, "colorBackground",
            count > 0 ? color.accent3 : color.light4);
    }
}

function Shell_NewGameRefreshMaps(mode) {
    var windowID = shell.menu.window;
    var matchingMaps = maps.forMode(mode.nameid);

    ui.listClear(windowID, shellNewGame.mapListID);
    for (var i = 0; i < matchingMaps.length; i++) {
        var map = matchingMaps[i];
        ui.listAddItem(windowID, shellNewGame.mapListID, {
            name: map.name,
            type: LIST_ENTRY.FILE,
            fileType: LIST_FILETYPE.MAP,
            path: map.path,
            iconPath: "levelshots/" + map.name,
            previewType: LIST_PREVIEW.IMAGE
        });
    }

    if (matchingMaps.length > 0) {
        api.window(windowID, "listSelectedItem", 0, shellNewGame.mapListID);
    }
    Shell_NewGameSetMapCount(matchingMaps.length);
    return matchingMaps.length;
}

function Shell_NewGameStart() {
    var windowID = shell.menu.window;
    var mode = gamemode.byID[shellNewGame.selectedModeID];
    var mapName = shellNewGame.mapListElement >= 0 ? api.element(windowID, shellNewGame.mapListElement, "field") : "";
    mapName = String(mapName || "").replace(/[;\r\n\\]/g, "");
    if (!mode || !mapName || shellNewGame.mapCount <= 0) return;

    qvm.cmd(qvm.ui, EXEC.INSERT, "set g_gametype " + mode.id + "; map " + mapName);
}

function Shell_NewGameHighlightMode(index) {
    var windowID = shell.menu.window;
    for (var i = 0; i < shellNewGame.modeButtons.length; i++) {
        var id = shellNewGame.modeButtons[i];
        var selected = (i === index);
        api.element(windowID, id, "colorBackground", selected ? color.accent3 : color.accent1);
        api.element(windowID, id, "colorText", selected ? color.light1 : color.dark3);
        api.element(windowID, id, "hoverColor", selected ? color.accent3 : color.accent2);
        api.element(windowID, id, "hoverTextColor", selected ? color.light1 : color.dark3);
    }
}

function Shell_NewGameSelectMode(index) {
    if (index < 0 || index >= gamemode.list.length) return;

    var mode = gamemode.list[index];
    shellNewGame.selectedModeID = mode.id;
    Shell_NewGameHighlightMode(index);
    Shell_NewGameUpdateModeHeader(mode);
    Shell_NewGameRefreshMaps(mode);
}

function Shell_NewGameBindMode(windowID, elementID, index) {
    ui.func(windowID, elementID, function () { Shell_NewGameSelectMode(index); });
}

function Shell_NewGameMapCallback(id) {
    if (shellNewGame.selectedMap === api.element(id, shellNewGame.mapListElement, "field")) Shell_NewGameStart();
    shellNewGame.selectedMap = api.element(id, shellNewGame.mapListElement, "field");
}

function Shell_NewGame() {
    var windowID = shell.menu.window;
    var screenW = shell.width;
    var screenH = shell.height;
    var rawScale = shell.scale || 1.0;
    var scale = Math.max(0.55, Math.min(rawScale, screenW / 900, screenH / 540));
    var marginX = Math.min(22 * scale, screenW * 0.035);
    var marginY = Math.min(16 * scale, screenH * 0.03);
    var gap = Math.min(16 * scale, screenW * 0.018);
    var footerH = 46 * scale;
    var contentX = marginX;
    var contentY = marginY;
    var contentW = Math.max(1, screenW - marginX * 2);
    var contentH = Math.max(90, screenH - contentY - footerH - marginY);
    var panelPad = 10 * scale;
    var panelCorner = 4 * scale;

    var settingsW = Math.min(250 * scale, Math.max(150 * scale, screenW * 0.22));
    var combinedW = Math.max(1, contentW - settingsW - gap);
    var modeW = Math.min(210 * scale, Math.max(112 * scale, combinedW * 0.25));
    if (combinedW - modeW < 150 * scale) modeW = Math.max(96 * scale, combinedW - 150 * scale);
    var mapPaneW = Math.max(1, combinedW - modeW);
    var settingsX = contentX + combinedW + gap;
    var mapPaneX = contentX + modeW;

    ui.listClear(windowID, shellNewGame.mapListID);

    shellNewGame.selectedModeID = -1;
    shellNewGame.modeButtons = [];
    shellNewGame.mapListElement = -1;
    shellNewGame.modeTitle = -1;
    shellNewGame.mapCountText = -1;
    shellNewGame.startButton = -1;
    shellNewGame.backButton = -1;
    shellNewGame.mapCount = 0;

    // One combined mode + map panel, plus a narrow server settings panel (both white).
    Shell_NewGamePanel(windowID, contentX, contentY, combinedW, contentH, scale, color.white);
    Shell_NewGamePanel(windowID, settingsX, contentY, settingsW, contentH, scale, color.white);

    // Left side: game modes as pills with a map-count badge.
    var modeCount = gamemode.list.length;
    var modeListX = contentX + panelPad;
    var modeListY = contentY + panelPad;
    var modeListH = Math.max(1, contentH - panelPad * 2);
    var modePitch = modeCount > 0 ? Math.min(32 * scale, modeListH / modeCount) : 32 * scale;
    var pillH = modePitch * 0.8;
    var pillW = Math.max(1, modeW - panelPad * 2);

    for (var modeIndex = 0; modeIndex < modeCount; modeIndex++) {
        var gameMode = gamemode.list[modeIndex];
        var pillY = modeListY + modeIndex * modePitch;

        var pill = Shell_NewGameCreateButton(windowID, modeListX, pillY, pillW, pillH,
            gameMode.name, UI.LEFT | UI.BOLD, color.accent1, color.dark3, 0.60 * scale, 3 * scale);
        api.element(windowID, pill, "baseMargin", 6 * scale);
        shellNewGame.modeButtons.push(pill);
        Shell_NewGameBindMode(windowID, pill, modeIndex);

        var count = maps.forMode(gameMode.nameid).length;
        var digits = String(count).length;
        var badgeH = pillH * 0.75;
        var badgeInset = (pillH - badgeH) / 2;
        var badgeW = digits <= 2 ? badgeH : badgeH + (digits - 2) * 6 * scale;
        var badge = Shell_NewGameCreateButton(windowID,
            modeListX + pillW - badgeInset - badgeW, pillY + badgeInset, badgeW, badgeH,
            String(count), UI.CENTER | UI.BOLD, color.white, color.grey, 0.56 * scale, 2 * scale);
        api.element(windowID, badge, "baseCorner", 4 * scale);
        Shell_NewGameBindMode(windowID, badge, modeIndex);
    }

    // The title and muted map count.
    var mapPanePad = 8 * scale;
    var mapHeaderX = mapPaneX + mapPanePad;
    var mapHeaderY = contentY + 20 * scale;
    shellNewGame.modeTitle = Shell_NewGameCreateButton(windowID,
        mapHeaderX, mapHeaderY, Math.max(100 * scale, mapPaneW * 0.64),
        30 * scale, "", UI.LEFT,
        color.empty, color.dark5, 1.50 * scale, 0);
    shellNewGame.mapCountText = Shell_NewGameCreateButton(windowID,
        (mapHeaderX + 12) * scale, (mapHeaderY + 12) * scale,
        96 * scale, 18 * scale, "0 maps", UI.LEFT,
        color.empty, color.grey, 0.70 * scale, 0);

    var listGutter = 14.5 * Math.max(0.75, scale);
    var mapListX = mapPaneX + mapPanePad;
    var mapListY = contentY + 60 * scale;
    var mapListH = Math.max(1, contentH - 58 * scale);
    var mapGutter = listGutter;
    var mapGridW = Math.max(1, mapPaneW - mapPanePad * 2 - mapGutter);
    // Map cards are square. Use as many columns as fit at the target tile size.
    var targetMapTile = 160 * scale;
    var mapColumns = Math.max(1, Math.ceil(mapGridW / targetMapTile));
    var mapItemW = Math.max(1, mapGridW / mapColumns);
    var mapItemH = mapItemW;
    var mapRows = Math.max(1, Math.floor(mapListH / mapItemH));

    shellNewGame.mapListElement = ui.list(windowID, -1, mapListX, mapListY,
        mapItemW, mapItemH, 0.50 * scale, mapColumns, mapRows, LSTYLE.GRID, shellNewGame.mapListID);
    api.element(windowID, shellNewGame.mapListElement, "baseScrollBarGutter", mapGutter);
    api.element(windowID, shellNewGame.mapListElement, "colorText", color.dark5);
    api.element(windowID, shellNewGame.mapListElement, "selectColor", color.accent2);
    api.element(windowID, shellNewGame.mapListElement, "selectedStyle", 0);
    api.element(windowID, shellNewGame.mapListElement, "textY", 0.90);
    api.element(windowID, shellNewGame.mapListElement, "baseCorner", panelCorner);
    ui.setMargin(windowID, shellNewGame.mapListElement,
        9 * scale, 6 * scale, 9 * scale, 18 * scale);
    ui.func(windowID, shellNewGame.mapListElement, Shell_NewGameMapCallback);

    // Server settings: one narrow column, only the four fields. Panel is white, fields are gray.
    var serverFields = [
        { label: "Server Name", cvar: "sv_hostname" },
        { label: "Max entities", cvar: "g_maxEntities" },
        { label: "Max clients", cvar: "g_maxClients" },
        { label: "Gravity", cvar: "g_gravity" }
    ];
    var settingsInnerX = settingsX + panelPad;
    var settingsInnerW = Math.max(1, settingsW - panelPad * 2 - 5 * scale);
    var settingsY = contentY + panelPad;
    var fieldGap = 8 * scale;
    var fieldH = Math.min(24 * scale, Math.max(12 * scale,
        (contentH - panelPad * 2 - fieldGap * (serverFields.length - 1)) / serverFields.length));
    var fieldFont = 0.64 * scale;

    for (var fieldIndex = 0; fieldIndex < serverFields.length; fieldIndex++) {
        var fieldY = settingsY + fieldIndex * (fieldH + fieldGap);

        var borderID = ui.button(windowID, -1, settingsInnerX - 1, fieldY - 1,
            settingsInnerW + 2, fieldH + 2, "", UI.LEFT, color.black, scale);
        api.element(windowID, borderID, "baseCorner", 5 * scale);
        api.element(windowID, borderID, "baseMargin", 0);

        var fieldID = ui.field(windowID, -1, settingsInnerX, fieldY,
            settingsInnerW, fieldH, serverFields[fieldIndex].label, UI.LEFT,
            color.light3, fieldFont, serverFields[fieldIndex].cvar);
        api.element(windowID, fieldID, "colorText", color.dark4);
        api.element(windowID, fieldID, "hoverColor", -1);
        api.element(windowID, fieldID, "hoverTextColor", -1);
        api.element(windowID, fieldID, "hoverStyle", 0);
        api.element(windowID, fieldID, "baseCorner", 4 * scale);
        api.element(windowID, fieldID, "baseMargin", 4 * scale);
    }

    // Start game: bottom of the settings panel (as in the C layout).
    var startH = 48 * scale;
    shellNewGame.startButton = Shell_NewGameCreateButton(windowID,
        settingsX + panelPad, contentY + contentH - panelPad - startH,
        settingsW - panelPad * 2, startH, "Start Game",
        UI.CENTER, color.disabled, color.white, 1.24 * scale, panelCorner);
    api.element(windowID, shellNewGame.startButton, "hoverColor", color.accent4);
    api.element(windowID, shellNewGame.startButton, "hoverTextColor", color.white);
    ui.func(windowID, shellNewGame.startButton, Shell_NewGameStart);

    // Footer: Back.
    var footerY = screenH - marginY - 34 * scale;
    shellNewGame.backButton = Shell_NewGameCreateButton(windowID,
        marginX, footerY, 112 * scale, 32 * scale, "Back",
        UI.CENTER | UI.BOLD, color.light2, color.dark3, 0.68 * scale, panelCorner);
    ui.func(windowID, shellNewGame.backButton, function () { Shell_SetMenuPage("main"); });

    shellNewGame.geometry = {
        width: screenW,
        height: screenH,
        scale: scale,
        mapHeaderX: mapHeaderX,
        mapHeaderY: mapHeaderY,
        combined: { x: contentX, y: contentY, w: combinedW, h: contentH },
        modes: { x: modeListX, y: modeListY, w: pillW, h: modeListH },
        maps: { x: mapListX, y: mapListY, w: mapItemW, h: mapListH, columns: mapColumns, rows: mapRows },
        settings: { x: settingsX, y: contentY, w: settingsW, h: contentH }
    };

    // Select the current mode (falls back to the first one).
    if (modeCount > 0) {
        var activeMode = gamemode.getCurrent();
        var activeIndex = 0;
        if (activeMode) {
            for (var m = 0; m < modeCount; m++) {
                if (gamemode.list[m].id === activeMode.id) { activeIndex = m; break; }
            }
        }
        Shell_NewGameSelectMode(activeIndex);
    } else {
        Shell_NewGameSetMapCount(0);
    }
}