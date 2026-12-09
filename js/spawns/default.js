function SP_Prop_Dynamic() {
    var origin = spawnInfo.vector("origin", "0 0 0");
    var angles = spawnInfo.vector("angles", "0 0 0");
    var model = spawnInfo.string("model", "");
    if (!model) return -1;
    console.log("Loading: " + model);
    return spawn.prop(model, origin, angles, { mass: 0 });
}

function SP_Prop_Physics() {
    var origin = spawnInfo.vector("origin", "0 0 0");
    var angles = spawnInfo.vector("angles", "0 0 0");
    var model = spawnInfo.string("model", "");
    if (!model) return -1;
    console.log("Loading: " + model);
    return spawn.prop(model, origin, angles);
}

function SP_Worldspawn() { }

spawn.register("prop_dynamic", SP_Prop_Dynamic);
spawn.register("prop_physics", SP_Prop_Physics);
spawn.register("worldspawn", SP_Worldspawn);
