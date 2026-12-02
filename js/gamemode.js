// Game mode registry. IDs are assigned automatically in registration order.
// The numeric ID is stored in the server SYSTEMINFO CVar g_gametype.
//
// gamemode.register("sandbox", "Sandbox");
// gamemode.check("sandbox");

const gamemode = {};
gamemode.list = [];
gamemode.byName = {};
gamemode.byID = [];

gamemode.register = function (nameid, name) {
    var displayName = String(nameid || "");
    nameid = displayName.toLowerCase();
    if (!nameid || gamemode.byName[nameid] !== undefined) {
        console.log("#ff5gamemode.register: nameid must be unique and non-empty");
        return -1;
    }

    var id = gamemode.list.length;
    var entry = {
        id: id,
        nameid: nameid,
        name: String(name || displayName)
    };

    gamemode.list.push(entry);
    gamemode.byName[nameid] = entry;
    gamemode.byID[id] = entry;
    return id;
};

gamemode.check = function (nameid) {
    nameid = String(nameid || "").toLowerCase();
    var entry = gamemode.byName[nameid];
    return !!entry && cvar.int("g_gametype") === entry.id;
};

gamemode.getID = function (nameid) {
    nameid = String(nameid || "").toLowerCase();
    var entry = gamemode.byName[nameid];
    return entry ? entry.id : -1;
};

gamemode.getCurrent = function () {
    return gamemode.byID[cvar.int("g_gametype")] || null;
};
