// Map catalog and game-mode associations.
// Maps are discovered from maps/*.bsp. Metadata scripts are loaded from js/maps/*.js.
// Example: maps.addMode("q3dm1", "sandbox");

var maps = {};
maps.list = [];
maps.byName = {};
maps.initialized = false;

maps.normalizeName = function (name) {
    name = String(name || "").replace(/\\/g, "/");
    name = name.replace(/^maps\//i, "");
    name = name.replace(/\.bsp$/i, "");
    return name.toLowerCase();
};

maps.init = function (windowID, listID) {
    if (windowID < 0 || listID < 0 || listID >= limits.maxListsPerWindow) return 0;

    maps.list = [];
    maps.byName = {};
    ui.listClear(windowID, listID);
    ui.listAddFiles(windowID, listID, "maps/", ".bsp", "", LIST_PREVIEW.NONE);

    var count = ui.listCount(windowID, listID);
    for (var i = 0; i < count; i++) {
        var name = ui.listGet(windowID, listID, i, "name");
        var path = ui.listGet(windowID, listID, i, "path");
        var nameid = maps.normalizeName(name);
        if (!nameid || maps.byName[nameid]) continue;

        var entry = {
            id: maps.list.length,
            name: String(name || nameid),
            nameid: nameid,
            path: String(path || ("maps/" + name + ".bsp")),
            modes: []
        };
        maps.list.push(entry);
        maps.byName[nameid] = entry;
    }

    ui.listClear(windowID, listID);
    maps.initialized = true;
    return maps.list.length;
};

maps.addMode = function (mapName, gamemodeName) {
    var mapID = maps.normalizeName(mapName);
    var modeID = String(gamemodeName || "").toLowerCase();
    var map = maps.byName[mapID];
    var mode = gamemode.byName[modeID];

    if (!map) {
        console.log("#ff5maps.addMode: unknown map '" + mapID + "'");
        return false;
    }
    if (!mode) {
        console.log("#ff5maps.addMode: unknown gamemode '" + modeID + "'");
        return false;
    }
    if (map.modes.indexOf(modeID) < 0) map.modes.push(modeID);
    return true;
};

maps.forMode = function (gamemodeName) {
    var modeID = String(gamemodeName || "").toLowerCase();
    var result = [];

    for (var i = 0; i < maps.list.length; i++) {
        var map = maps.list[i];
        // A map without explicit metadata belongs to Sandbox only.
        if (map.modes.length === 0) {
            if (modeID === "sandbox") result.push(map);
        } else if (map.modes.indexOf(modeID) >= 0) {
            result.push(map);
        }
    }
    return result;
};
