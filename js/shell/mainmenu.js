// Main full-screen menu page.

function Shell_MainMenu() {
    var windowID = shell.menu.window;

    var scaleFactor = shell.scale * 1.25;
    var x = 72 * scaleFactor;
    var y = 200 * scaleFactor;
    var space = 28 * scaleFactor;
    var pagespace = 32 * scaleFactor;
    var size = 1.00 * scaleFactor;

    var logox = x + (8 * scaleFactor);
    var logobgx = x - (8 * scaleFactor);
    var logotextx = x + (120 * scaleFactor);
    var logoy = 64 * scaleFactor;
    var logobgy = (64 + 16) * scaleFactor;
    var logosize = 96 * scaleFactor;
    var logotextsize = 1.16 * scaleFactor;
    var logobgw = 320 * scaleFactor;
    var logotextw = 174 * scaleFactor;
    var logobgh = 64 * scaleFactor;
    var logocorner = 8 * scaleFactor;

    color.logobg = color.create(qvm.ui, shell.desktop.appColor + 0, 0, 0, 0, 164);
    color.logobgOutline = color.create(qvm.ui, shell.desktop.appColor + 1, 192, 192, 192, 48);

    shell.desktop.logobgOut = ui.button(windowID, -1, logobgx - 1, logobgy - 1, logobgw + 2, logobgh + 2, "", 0, color.logobgOutline);
    api.element(windowID, shell.desktop.logobgOut, "baseCorner", logocorner);
    shell.desktop.logobg = ui.button(windowID, -1, logobgx, logobgy, logobgw, logobgh, "", 0, color.logobg);
    api.element(windowID, shell.desktop.logobg, "baseCorner", logocorner);
    shell.desktop.logoText = ui.button(windowID, -1, logotextx, logobgy, logotextw, logobgh, "noire's mod", UI.CENTER | UI.BOLD, color.empty, logotextsize);
    api.element(windowID, shell.desktop.logoText, "baseCorner", logocorner);
    api.element(windowID, shell.desktop.logoText, "hoverStyle", 0);
    shell.desktop.logo = ui.picture(windowID, -1, logox, logoy, logosize, logosize, "menu/logo", 0, color.white);

    if (shell.onMap) {
        shell.desktop.resume = ui.button(windowID, -1, x, y, 338, 28, "Resume game", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.resume, "colorText", color.white);
        api.element(windowID, shell.desktop.resume, "hoverTextColor", color.accent3);
        ui.func(windowID, shell.desktop.resume, function () { qvm.cmd(qvm.ui, EXEC.INSERT, "shell.close"); });
        y += space;
        y += pagespace;
    }
    shell.desktop.create = ui.button(windowID, -1, x, y, 338, 28, "Start New Game", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.create, "colorText", color.white);
        api.element(windowID, shell.desktop.create, "hoverTextColor", color.accent3);
    ui.func(windowID, shell.desktop.create, function () { Shell_SetMenuPage("newgame"); });

    shell.desktop.spawnMenu = ui.button(windowID, -1, x, y += space, 338, 28, "Spawn Menu", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.spawnMenu, "colorText", color.white);
        api.element(windowID, shell.desktop.spawnMenu, "hoverTextColor", color.accent3);
    ui.func(windowID, shell.desktop.spawnMenu, function () { Shell_SetMenuPage("spawn"); });

    shell.desktop.connect = ui.button(windowID, -1, x, y += space, 338, 28, "Connect by IP", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.connect, "colorText", color.white);
        api.element(windowID, shell.desktop.connect, "hoverTextColor", color.accent3);
    ui.func(windowID, shell.desktop.connect, function () { app.launch(app.getByNameID("noire.connect")); });
    y += pagespace;
    shell.desktop.profile = ui.button(windowID, -1, x, y += space, 338, 28, "Profile", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.profile, "colorText", color.white);
        api.element(windowID, shell.desktop.profile, "hoverTextColor", color.accent3);
    shell.desktop.mods = ui.button(windowID, -1, x, y += space, 338, 28, "Addons", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.mods, "colorText", color.white);
        api.element(windowID, shell.desktop.mods, "hoverTextColor", color.accent3);
    ui.func(windowID, shell.desktop.mods, function () { app.launch(app.getByNameID("noire.addons")); });
    shell.desktop.demos = ui.button(windowID, -1, x, y += space, 338, 28, "Demos", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.demos, "colorText", color.white);
        api.element(windowID, shell.desktop.demos, "hoverTextColor", color.accent3);
    y += pagespace;
    shell.desktop.options = ui.button(windowID, -1, x, y += space, 338, 28, "Options", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.options, "colorText", color.white);
        api.element(windowID, shell.desktop.options, "hoverTextColor", color.accent3);
    ui.func(windowID, shell.desktop.options, function () { app.launch(app.getByNameID("noire.settings")); });
    y += pagespace;
    if (shell.onMap) {
        shell.desktop.disconnect = ui.button(windowID, -1, x, y += space, 338, 28, "Disconnect", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.disconnect, "colorText", color.white);
        api.element(windowID, shell.desktop.disconnect, "hoverTextColor", color.accent3);
        ui.func(windowID, shell.desktop.disconnect, function () { qvm.cmd(qvm.ui, EXEC.INSERT, "disconnect"); });
    }
    shell.desktop.quit = ui.button(windowID, -1, x, y += space, 338, 28, "Quit", UI.LEFT | UI.BOLD, color.empty, size);
        api.element(windowID, shell.desktop.quit, "colorText", color.white);
        api.element(windowID, shell.desktop.quit, "hoverTextColor", color.accent3);
    ui.func(windowID, shell.desktop.quit, function () { qvm.cmd(qvm.ui, EXEC.INSERT, "quit"); });
}
