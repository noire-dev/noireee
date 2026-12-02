// Server utilities. These commands are executed through the UI VM command buffer.

function Utility_Server_Init(entry) {
    var buttonID = utility.allocElement(entry);
    if (buttonID < 0) return;

    entry.mapRestartButton = buttonID;
    ui.button(entry.windowID, buttonID, entry.x, entry.y, entry.w, 24 * entry.scale,
        "Map Restart", UI.CENTER, color.light3, 0.80 * entry.scale);
    api.element(entry.windowID, buttonID, "hoverStyle", 0);
    api.element(entry.windowID, buttonID, "hoverColor", color.accent3);
    api.element(entry.windowID, buttonID, "baseCorner", 0 * entry.scale);
}

function Utility_Server_Callback(elementID, key, entry) {
    if (elementID !== entry.mapRestartButton || key !== KEY.MOUSE1) return;
    qvm.cmd(qvm.ui, EXEC.APPEND, "map_restart 0\n");
}

utility.register("server", "Server", {
    init: Utility_Server_Init,
    callback: Utility_Server_Callback
});
