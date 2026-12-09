const spawn = {};
spawn.data = {};

spawn.register = function (classname, func) {
    if (!spawn.data[classname]) spawn.data[classname] = func;
}

spawn.use = function (classname) {
    if (typeof spawn.data[classname] === 'function')
        return spawn.data[classname]();

    return -1;
}

// Programmatic prop spawn. Caller supplies a world transform as Vector3 values.
spawn.prop = function (model, origin, angles, options) {
    if (typeof props === "undefined") {
        console.log("#ff5spawn.prop: props module is not loaded");
        return -1;
    }
    return props.spawnAt(model, origin, angles, options);
}

openjs.folder("js/spawns", "spawn");