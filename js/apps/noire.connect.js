cvar.register("cl_serverAddress", "", CVAR.ARCHIVE);

function NoireConnect_Init(appID) {
    var id = ui.window(-1, app.list[appID].nameid, app.list[appID].name, app.list[appID].icon,
        0, 560, 260, color.white, color.windowHeader, color.window);
    if (!ctx[id]) ctx[id] = {};
    ctx[id].self = id;
    ctx[id].close = ui.windowButton(id, -1, 0, "✕", UI.BOLD, color.windowButton, 1.0);
    ui.func(id, ctx[id].close, NoireConnect_Exit);
    ctx[id].address = ui.field(id, 50, 20, 28, 520, 36, "Server address", UI.BOLD, color.windowItem, 0.85, "cl_serverAddress");
    ctx[id].connect = ui.button(id, 51, 20, 88, 520, 36, "Connect", UI.BOLD | UI.CENTER, color.accent3, 0.9);
    ui.func(id, ctx[id].connect, NoireConnect_Connect);
    ctx[id].hint = ui.button(id, 52, 20, 140, 520, 30, "Example: 192.168.1.10:27960", 0, color.windowItem, 0.72);
}

function NoireConnect_Connect(id) {
    var address = cvar.string("cl_serverAddress");
    if (!address) return;
    var allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:[]_-";
    for (var i = 0; i < address.length; i++) {
        if (allowed.indexOf(address.charAt(i)) < 0) {
            api.element(id, 52, "text", "Invalid address");
            return;
        }
    }
    qvm.cmd(qvm.ui, EXEC.INSERT, "connect " + address);
}

function NoireConnect_Exit(id) {
    ui.closeWindow(ctx[id].self);
    delete ctx[id];
}

function NoireConnect_Key(key, id) {}
function NoireConnect_Call(id, eid, key) {}
function NoireConnect_Update(id) {}
function NoireConnect_BackgroundUpdate(id) {}
function NoireConnect_Shutdown(id) {}

app.register("noire.connect", "Connect by IP", NoireConnect_Init, NoireConnect_Key, NoireConnect_Call,
    NoireConnect_Update, NoireConnect_BackgroundUpdate, NoireConnect_Shutdown);
