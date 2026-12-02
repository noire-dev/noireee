// Toolgun registry. Only actual Toolgun tools belong here.
// Spawn Menu presentation is optional and never changes the Toolgun callbacks.
var tool = spawnMenuPanel.createRegistry("tool", "tools");

tool.register = function (nameid, name, initfunc, callfunc, panelOptions) {
    if (initfunc && typeof initfunc === "object" && callfunc === undefined && panelOptions === undefined) {
        console.log("#ff5tool.register: this is a settings pack; use utility.register(nameid, name, options)");
        return -1;
    }

    nameid = String(nameid || "");
    if (!nameid || tool.byName[nameid] !== undefined) {
        console.log("#ff5tool.register: nameid must be unique and non-empty");
        return -1;
    }

    if (initfunc !== undefined && initfunc !== null && typeof initfunc !== "function") {
        console.log("#ff5tool.register: initfunc must be a function");
        return -1;
    }
    if (callfunc !== undefined && callfunc !== null && typeof callfunc !== "function") {
        console.log("#ff5tool.register: callfunc must be a function");
        return -1;
    }
    if (typeof initfunc !== "function" && typeof callfunc !== "function") {
        console.log("#ff5tool.register: at least one Toolgun callback (initfunc or callfunc) is required");
        return -1;
    }
    if (panelOptions && typeof panelOptions !== "object") {
        console.log("#ff5tool.register: panelOptions must be an object");
        return -1;
    }

    panelOptions = panelOptions || {};
    if (panelOptions.group && panelOptions.group !== "tools") {
        console.log("#ff5tool.register: utilities/settings packs must use utility.register()");
        return -1;
    }

    var id = tool.list.length;
    var entry = spawnMenuPanel.createEntry(id, nameid, name, panelOptions);
    entry.initfunc = typeof initfunc === "function" ? initfunc : null;
    entry.callfunc = typeof callfunc === "function" ? callfunc : null;

    if (!tool.addEntry(entry)) return -1;
    return id;
};

tool.init = function (toolID) {
    if (tool.list[toolID] && tool.list[toolID].initfunc) tool.list[toolID].initfunc(toolID);
};

tool.call = function (toolID, targetID, playerID, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9) {
    if (tool.list[toolID] && tool.list[toolID].callfunc) {
        tool.list[toolID].callfunc(toolID, targetID, playerID, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8, arg9);
    }
};

// Built-in Toolgun scripts register here; utility/settings packs never do.
openjs.folder("js/tools", "tools");
