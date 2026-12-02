// Utilities registry for settings packs. Utilities are NOT Toolgun tools.
var utility = spawnMenuPanel.createRegistry("utility", "utilities");

// utility.register(nameid, name, { icon, init, draw, callback, key })
utility.register = function (nameid, name, options) {
    nameid = String(nameid || "");
    if (!nameid || utility.byName[nameid] !== undefined) {
        console.log("#ff5utility.register: nameid must be unique and non-empty");
        return -1;
    }
    if (!options || typeof options !== "object") {
        console.log("#ff5utility.register: options object is required");
        return -1;
    }

    var entry = spawnMenuPanel.createEntry(utility.list.length, nameid, name, options);

    if (!utility.addEntry(entry)) return -1;
    return entry.id;
};

