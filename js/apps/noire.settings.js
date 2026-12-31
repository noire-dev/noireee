cvar.register("noire.settings.playerModelSelect", "0", 0);

function NoireSettings_StyleTab(id, index, selected) {
    var tab = ctx[id].tabs[index];
    api.element(id, tab.button, "colorText", selected ? color.light1 : color.light3);
    api.element(id, tab.button, "colorBackground", selected ? color.windowItem : color.empty);
    api.element(id, tab.button, "hoverStyle", 0);
    api.element(id, tab.button, "hoverColor", -1);
    api.element(id, tab.button, "hoverTextColor", color.accent4);
    if (tab.accent !== undefined && tab.accent !== null) {
        api.element(id, tab.accent, "colorBackground", selected ? color.accent3 : color.empty);
    }
}

function NoireSettings_SelectTab(id, index) {
    var state = ctx[id];
    if (!state || index < 0 || index >= state.tabs.length) return;

    for (var i = 0; i < state.tabs.length; i++) {
        NoireSettings_StyleTab(id, i, i === index);
    }

    state.currentTab = index;
    api.window(id, "name", translation.get("Settings") + " - " + translation.get(state.tabs[index].name));

    if (state.applyBtn !== undefined && state.applyBtn !== null && state.applyBtn >= 0) {
        ui.clearWindow(id, state.applyBtn, state.applyBtn);
        state.applyBtn = null;
    }
    ui.clearWindow(id, state.tabStartID, state.tabEndID);
    state.needsToApply = false;
    NoireSettings_UpdateTab(id);
    NoireSettings_UpdateBtn(id);
}

function NoireSettings_Init(appID) {
    var id = ui.window(-1, app.list[appID].nameid, app.list[appID].name, app.list[appID].icon, 0, 800, 600, color.white, color.windowHeader, color.window);
    if (!ctx[id]) ctx[id] = {};

    ctx[id].self = id;
    ctx[id].close = ui.windowButton(id, -1, 0, "✕", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].close, NoireSettings_Exit);
    ctx[id].minimize = ui.windowButton(id, -1, 1, "−", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].minimize, NoireSettings_Minimize);
    ctx[id].pin = ui.windowButton(id, -1, 2, "⚲", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].pin, NoireSettings_Pin);
    ctx[id].link = ui.windowButton(id, -1, 3, "⌖", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].link, NoireSettings_Link);
    ctx[id].keyboard = ui.windowButton(id, -1, 4, "⌨", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].keyboard, NoireSettings_Keyboard);

    ctx[id].sidePanel = ui.button(id, -1, 0, 0, 224, 600, "", UI.NO_TOP_LEFT | UI.NO_TOP_RIGHT | UI.NO_BOTTOM_RIGHT | UI.NO_BOTTOM_LEFT, color.windowSide, 1.00);
    api.element(id, ctx[id].sidePanel, "baseCorner", cvar.int("shell.window.corner"));

    ctx[id].tabs = [
        { name: "General", button: null, accent: null },
        { name: "Profile", button: null, accent: null },
        { name: "Controls-1", button: null, accent: null },
        { name: "Controls-2", button: null, accent: null },
        { name: "Graphics", button: null, accent: null },
        { name: "Sound", button: null, accent: null },
        { name: "Game", button: null, accent: null },
        { name: "Appearance", button: null, accent: null },
    ];

    // Match Graphics Studio navigation: quiet surface + narrow accent marker.
    for (var i = 0; i < ctx[id].tabs.length; i++) {
        var tabY = 10 + i * 30;
        ctx[id].tabs[i].button = ui.button(id, -1, 10, tabY, 204, 26,
            ctx[id].tabs[i].name, UI.BOLD, color.empty, 0.78);
        api.element(id, ctx[id].tabs[i].button, "baseCorner", 4);
        api.element(id, ctx[id].tabs[i].button, "baseMargin", 14);
        api.element(id, ctx[id].tabs[i].button, "colorText", color.light3);
        api.element(id, ctx[id].tabs[i].button, "hoverStyle", 0);
        api.element(id, ctx[id].tabs[i].button, "hoverColor", -1);
        api.element(id, ctx[id].tabs[i].button, "hoverTextColor", color.accent4);

        ctx[id].tabs[i].accent = ui.button(id, -1, 14, tabY + 6, 3, 14, "", 0, color.empty, 1.00);
        api.element(id, ctx[id].tabs[i].accent, "baseCorner", 1);
        api.element(id, ctx[id].tabs[i].accent, "baseMargin", 0);
        api.element(id, ctx[id].tabs[i].accent, "hoverStyle", 0);
        api.element(id, ctx[id].tabs[i].accent, "hoverColor", -1);
        api.element(id, ctx[id].tabs[i].accent, "hoverTextColor", -1);
    }

    ctx[id].tabStartID = 50;
    ctx[id].tabEndID = 50;
    ctx[id].currentTab = 0;
    ctx[id].applyBtn = null;
    NoireSettings_SelectTab(id, 0);
}

function NoireSettings_UpdateTab(id) {
    var y = 10;
    ctx[id].tabEndID = 50;
    ctx[id].elementHeight = 32;
    ctx[id].elementSpace = 4;
    ctx[id].elementFontScale = 0.80;

    if (ctx[id].tabs[ctx[id].currentTab].name === "General") {
        ctx[id].lang = ctx[id].tabEndID;
        api.element(id, ctx[id].lang, "options", "en", 0);
        api.element(id, ctx[id].lang, "options", "ru", 1);
        api.element(id, ctx[id].lang, "optionsCount", 6);
        ui.spin(id, ctx[id].lang, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Language", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "language", EMODE.STRING);
        ctx[id].scaleFactor = ctx[id].tabEndID += 1;
        ui.slider(id, ctx[id].scaleFactor, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Shell scale", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "", 1, api.cgui(qvm.ui, "scale") * 5, EMODE.INT);
        ui.func(id, ctx[id].scaleFactor, NoireSettings_ApplyScale);
        api.element(id, ctx[id].scaleFactor, "value", cvar.float("shell.global.scale") * 10);
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Profile") {
        ctx[id].playerName = ui.field(id, ctx[id].tabEndID, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Player name", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "name");
        ctx[id].playerModelSelect = ctx[id].tabEndID += 1;
        api.element(id, ctx[id].playerModelSelect, "options", "All", 0);
        api.element(id, ctx[id].playerModelSelect, "options", "Torso", 1);
        api.element(id, ctx[id].playerModelSelect, "options", "Head", 2);
        api.element(id, ctx[id].playerModelSelect, "options", "Legs", 3);
        api.element(id, ctx[id].playerModelSelect, "optionsCount", 4);
        ui.spin(id, ctx[id].playerModelSelect, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Player model select", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "noire.settings.playerModelSelect", EMODE.INT);
        ctx[id].playerModelListBG = ui.button(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, 92 * 4, "", 0, color.windowItem, 0.00);
        ctx[id].playerModelList = ui.list(id, ctx[id].tabEndID += 1, 236, y, 92, 92, 0.65, 6, 4, LSTYLE.GRID, 0);
        ui.setMargin(id, ctx[id].playerModelList, 6, 6, 6, 6);
        api.element(id, ctx[id].playerModelList, "colorText", color.empty);
        api.element(id, ctx[id].playerModelList, "selectColor", -1);
        api.element(id, ctx[id].playerModelList, "selectTextColor", color.accent3);
        NoireSettings_FillPlayerModels(id);
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Controls-1") {
        ui.action(id, ctx[id].tabEndID, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Move forward", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+forward");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Move left", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+moveleft");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Move back", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+back");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Move right", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+moveright");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Run / Walk", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+speed");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Up / Jump", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+moveup");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Down / Crouch", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+movedown");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Attack", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "vstr attackBtn");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Secondary Attack / Zoom", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+zoom");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Use", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+button2");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Gesture", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+button3");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Show scores", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "+scores");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Prev weapon", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "weapprev");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Next weapon", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "weapnext");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Undone", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "undo");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Flashlight", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "flashlight");
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Controls-2") {
        ui.action(id, ctx[id].tabEndID, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Chat", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "messagemode");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Chat - Team", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "messagemode2");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Chat - Target", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "messagemode3");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Undone", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "undo");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Noclip", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "noclip");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Toggle run", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "toggle cl_run");
        ui.action(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Switch toolgun mode", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "vstr uitoolmode");
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Graphics") {
        ctx[id].graphicsStudio = ui.button(id, ctx[id].tabEndID, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Open Graphics Studio  →", UI.BOLD, color.accent3, 0.82);
        ui.func(id, ctx[id].graphicsStudio, NoireSettings_OpenGraphics);
        ctx[id].renderScale = ui.slider(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Render scale", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "r_renderScale", 25, 100, EMODE.INT);
        ctx[id].hdr = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "HDR render targets", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "r_hdr");
        ctx[id].toneMapping = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Filmic tone mapping", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "r_toneMapping");
        ctx[id].autoExposure = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Auto exposure", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "r_autoExposure");
        ctx[id].gamma = ui.field(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Gamma", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "r_gamma");
        ctx[id].vsync = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Vertical sync", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "r_swapInterval");
        ctx[id].picmip = ui.slider(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Texture mip bias", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "r_picmip", 0, 16, EMODE.INT);
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Sound") {
        ctx[id].soundVolume = ui.slider(id, ctx[id].tabEndID, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Sound volume", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "s_volume", 0.00, 1.50, EMODE.FLOAT);
        ctx[id].musicVolume = ui.slider(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Music volume", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "s_musicVolume", 0.00, 1.50, EMODE.FLOAT);
        ctx[id].soundDriver = ui.spin(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Sound driver", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "", EMODE.NUMBER);
        api.element(id, ctx[id].soundDriver, "options", "dsound", 0);
        api.element(id, ctx[id].soundDriver, "options", "wasapi", 1);
        api.element(id, ctx[id].soundDriver, "optionsCount", 2);
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Game") {
        ctx[id].thirdPerson = ui.checkbox(id, ctx[id].tabEndID, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Third person", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_thirdPerson");
        ctx[id].thirdPersonOffset = ui.slider(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Third person offset", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_thirdPersonOffset", -50, 50, EMODE.INT);
        ctx[id].thirdPersonRange = ui.slider(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Third person range", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_thirdPersonRange", 20, 100, EMODE.INT);
        ctx[id].cameraEyes = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Camera eyes", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_cameraEyes");
        ctx[id].cameraShake = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Camera shake", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_enableBobbing");
        ctx[id].marks = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Marks", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_addMarks");
        ctx[id].blood = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Blood", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "com_blood");
        ctx[id].fov = ui.field(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "FoV", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_fov");
        ctx[id].zoomFov = ui.field(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Zoom FoV", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "cg_zoomfov");
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Appearance") {
        ctx[id].accentColor = ui.button(id, ctx[id].tabEndID, 234, y, 800 - 224 - 20, ctx[id].elementHeight, "Accent color:", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "");
        ctx[id].accentColors = [
            { selcolor: color.blue3, button: null },
            { selcolor: color.green3, button: null },
            { selcolor: color.yellow3, button: null },
            { selcolor: color.orange3, button: null },
            { selcolor: color.red3, button: null },
            { selcolor: color.purple3, button: null },
            { selcolor: color.brown3, button: null },
            { selcolor: color.dark3, button: null },
            { selcolor: color.magenta3, button: null },
            { selcolor: color.ultraviolet3, button: null },
        ];
        for (var i = 0; i < ctx[id].accentColors.length; i++) {
            ctx[id].accentColors[i].button = ui.button(id, ctx[id].tabEndID += 1, (800 - 10 - ctx[id].elementHeight) - (i * ctx[id].elementHeight), y + (ctx[id].elementHeight * 0.15), ctx[id].elementHeight * 0.70, ctx[id].elementHeight * 0.70, "", UI.BOLD, ctx[id].accentColors[i].selcolor, 1.00);
        }
        ctx[id].windowCorner = ui.slider(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Window corner", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "shell.window.corner", 0, 20, EMODE.INT);
        ctx[id].windowOutline = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Window outline", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "shell.window.outline");
        ctx[id].windowColoredOutline = ui.checkbox(id, ctx[id].tabEndID += 1, 234, y += ctx[id].elementHeight + ctx[id].elementSpace, 800 - 224 - 20, ctx[id].elementHeight, "Window colored outline", UI.BOLD, color.windowItem, ctx[id].elementFontScale, "shell.window.coloredOutline");
    }

    for (var i = ctx[id].tabStartID; i <= ctx[id].tabEndID; i++) {
        api.element(id, i, "baseCorner", 4);
        api.element(id, i, "hoverColor", -1);
        api.element(id, i, "hoverTextColor", color.accent3);
    }
    if (ctx[id].tabs[ctx[id].currentTab].name === "Appearance") {
        for (var i = 0; i < ctx[id].accentColors.length; i++) {
            api.element(id, ctx[id].accentColors[i].button, "baseCorner", 999999);
        }
    }
}

function NoireSettings_FillPlayerModels(id) {
    ui.listClear(id, 0);
    ui.listClear(id, 1);
    ui.listClear(id, 2);
    ui.listAddFiles(id, 1, "models/players/", "/", "", LIST_PREVIEW.NONE);

    for (var i = 0; i < ui.listCount(id, 1); i++) {
        var folderEntry = ui.listGet(id, 1, i, "type");
        if (folderEntry !== LIST_ENTRY.DIRECTORY) continue;
        var folderName = ui.listGet(id, 1, i, "name");
        var folderPath = ui.listGet(id, 1, i, "path");

        ui.listClear(id, 2);
        ui.listAddFiles(id, 2, folderPath, "", "", LIST_PREVIEW.NONE);
        for (var j = 0; j < ui.listCount(id, 2); j++) {
            var skinName = ui.listGet(id, 2, j, "name");
            if (skinName.substring(0, 5).toLowerCase() !== "icon_") continue;

            var skinPath = ui.listGet(id, 2, j, "path");
            var skinExtension = ui.listGet(id, 2, j, "extension");
            var extensionIndex = skinPath.lastIndexOf(".");
            var iconPath = extensionIndex >= 0 ? skinPath.substring(0, extensionIndex) : skinPath;
            var modelName = folderName + "/" + skinName.substring(5);

            ui.listAddItem(id, 0, {
                name: modelName,
                type: LIST_ENTRY.FILE,
                fileType: LIST_FILETYPE.PLAYERMODEL,
                path: skinPath,
                iconPath: iconPath,
                extension: skinExtension,
                previewType: LIST_PREVIEW.IMAGE
            });
        }
    }
}

function NoireSettings_OpenGraphics(id) {
    var graphicsApp = app.getByNameID("noire.graphics");
    if (graphicsApp >= 0) app.launch(graphicsApp);
}

function NoireSettings_ApplyScale(id) {
    cvar.set("shell.global.scale", api.element(id, ctx[id].scaleFactor, "value") / 10);
    api.shell("scale", cvar.float("shell.global.scale"));
    qvm.cmd(qvm.ui, EXEC.INSERT, "shell.restart");
}

function NoireSettings_UpdateBtn(id) {
    if (ctx[id].needsToApply) {
        ctx[id].applyBtn = ui.button(id, -1, 10, 10 + 19 * 29, 204, 24, "Apply", UI.BOLD, color.windowItem, 0.80);
        api.element(id, ctx[id].applyBtn, "baseCorner", 4);
        ui.func(id, ctx[id].applyBtn, NoireSettings_Apply);
    }
}

function NoireSettings_Apply(id) {
    if (ctx[id].tabs[ctx[id].currentTab].name === "Graphics") {
        qvm.cmd(qvm.ui, EXEC.INSERT, "vid_restart");
    }
    if (ctx[id].tabs[ctx[id].currentTab].name === "Appearance") {
        qvm.cmd(qvm.ui, EXEC.INSERT, "shell.restart");
    }
}

function NoireSettings_Key(key, id) {
}

function NoireSettings_Call(id, eid, key) {
    if (key != KEY.MOUSE1 && key != KEY.MOUSE2) return;
    for (var i = 0; i < ctx[id].tabs.length; i++) {
        if (eid == ctx[id].tabs[i].button || eid == ctx[id].tabs[i].accent) {
            NoireSettings_SelectTab(id, i);
            return;
        }
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Profile") {
        if (eid == ctx[id].playerModelList) {
            if (cvar.int("noire.settings.playerModelSelect") == 0) {
                qvm.cmd(qvm.ui, EXEC.APPEND, "set headmodel " + api.element(id, ctx[id].playerModelList, "field") + ";");
                qvm.cmd(qvm.ui, EXEC.APPEND, "set model " + api.element(id, ctx[id].playerModelList, "field") + ";");
                qvm.cmd(qvm.ui, EXEC.APPEND, "set legsmodel " + api.element(id, ctx[id].playerModelList, "field") + ";");
            }
            if (cvar.int("noire.settings.playerModelSelect") == 1) qvm.cmd(qvm.ui, EXEC.APPEND, "set model " + api.element(id, ctx[id].playerModelList, "field") + ";");
            if (cvar.int("noire.settings.playerModelSelect") == 2) qvm.cmd(qvm.ui, EXEC.APPEND, "set headmodel " + api.element(id, ctx[id].playerModelList, "field") + ";");
            if (cvar.int("noire.settings.playerModelSelect") == 3) qvm.cmd(qvm.ui, EXEC.APPEND, "set legsmodel " + api.element(id, ctx[id].playerModelList, "field") + ";");
        }
    }

    if (ctx[id].tabs[ctx[id].currentTab].name === "Appearance") {
        for (var i = 0; i < ctx[id].accentColors.length; i++) {
            if (eid == ctx[id].accentColors[i].button) {
                cvar.set("shell.global.accentColor", String(ctx[id].accentColors[i].selcolor));
                color.init(qvm.ui);
            }
        }
    }

    if (!ctx[id].tabs[ctx[id].currentTab]) return;

    if (ctx[id].tabs[ctx[id].currentTab].name === "Graphics") {
        if (eid == ctx[id].hdr || eid == ctx[id].vsync || eid == ctx[id].picmip) ctx[id].needsToApply = true;
    }
    if (ctx[id].tabs[ctx[id].currentTab].name === "Appearance") {
        if (eid == ctx[id].windowCorner) ctx[id].needsToApply = true;
        if (eid == ctx[id].windowOutline) ctx[id].needsToApply = true;
        if (eid == ctx[id].windowColoredOutline) ctx[id].needsToApply = true;
    }

    if (ctx[id].applyBtn) ui.clearWindow(id, ctx[id].applyBtn, ctx[id].applyBtn);
    NoireSettings_UpdateBtn(id);
}

function NoireSettings_Update(id) {
    // Shell-button state is updated by the button callbacks; no per-frame API polling is needed.
}

function NoireSettings_BackgroundUpdate(id) {
}

function NoireSettings_Shutdown(id) {
}

function NoireSettings_Exit(id) {
    NoireSettings_Shutdown(id);
    ui.closeWindow(ctx[id].self);
    delete ctx[id];
}

function NoireSettings_Minimize(id) {
    var value = !api.window(id, "minimized");
    api.window(id, "minimized", value);
    api.element(id, ctx[id].minimize, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireSettings_Pin(id) {
    var value = !api.window(id, "pinned");
    api.window(id, "pinned", value);
    api.element(id, ctx[id].pin, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireSettings_Link(id) {
    var value = !api.window(id, "linked");
    if (value) ui.teleportWindowToPlayer(id, 128);
    api.window(id, "linked", value);
    api.element(id, ctx[id].link, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireSettings_Keyboard(id) {
    var value = !api.window(id, "keyboardCapture");
    api.window(id, "keyboardCapture", value);
    api.element(id, ctx[id].keyboard, "colorBackground", value ? color.accent3 : color.windowButton);
}

app.register("noire.settings", "Settings", NoireSettings_Init, NoireSettings_Key, NoireSettings_Call, NoireSettings_Update, NoireSettings_BackgroundUpdate, NoireSettings_Shutdown);