const entity = {};
const player = {};
const npc = {};
const spawnInfo = {};
const physics = {};

// playerState->stats[] indexes (game/bg_public.h statIndex_t)
const STAT = {
    HEALTH: 0,
    ARMOR: 1,
    AMMO: 2,
};

// meansOfDeath_t (game/bg_public.h)
// weapon kills come as MOD.WEAPONS + weaponID, so method - MOD.WEAPONS is the weapon id
const MOD = {
    UNKNOWN: 0,
    WEAPONS: 2048,
    WATER: 2049,
    SLIME: 2050,
    LAVA: 2051,
    CRUSH: 2052,
    TELEFRAG: 2053,
    FALLING: 2054,
    SUICIDE: 2055,
    TRIGGER_HURT: 2056,
};

// swep_list status values (game/bg_public.h)
const WS = {
    NONE: 0,
    HAVE: 1,
    NOAMMO: 2,
};

// clientConnected_t (game/g_local.h) — pers.connected values
const CON = {
    DISCONNECTED: 0,
    CONNECTING: 1,
    CONNECTED: 2,
};

// entity / player / npc api — everything is addressed by entity number,
// the same call works for players, npcs and props
entity.delete = function (entityID) {
    return qvm.call(vm.gapiEntityDelete, qvm.game, entityID);
}

// returns the new entity number
entity.spawn = function (x, y, z, ax, ay, az, modelName) {
    return qvm.call(vm.gapiEntitySpawn, qvm.game, x, y, z, ax, ay, az, modelName);
}

// Prop-only spawn. origin/angles must be Vector3; missing CFG overrides use null.
entity.spawnProp = function (modelName, origin, angles, material, mass, health, breakable, materialPreset) {
    if (typeof modelName !== "string" || !modelName || !(origin instanceof Vector3) || !(angles instanceof Vector3)) return -1;
    // qvm.call uses JS_TYPE_NONE as the end-of-arguments marker, so optional
    // values must not be passed as null in the middle of the argument list.
    // These sentinels are decoded by GAPI_PropSpawn as "use material default/CFG".
    var massValue = mass == null ? -1 : Number(mass);
    var healthValue = health == null ? -2147483647 : Number(health);
    if (!isFinite(massValue) || (massValue !== -1 && (massValue < 0 || massValue > 1000000))) return -1;
    if (!isFinite(healthValue) || (healthValue !== -2147483647 && (Math.floor(healthValue) !== healthValue || healthValue < -1))) return -1;
    return qvm.call(vm.gapiPropSpawn, qvm.game, modelName, origin, angles,
        material || "concrete", massValue,
        healthValue, breakable === false ? 0 : 1,
        materialPreset || material || "concrete");
}

entity.setHealth = function (entityID, health) {
    var value = Number(health);
    if (!isFinite(value) || Math.floor(value) !== value || value < -1) return false;
    return qvm.call(vm.gapiEntitySetHealth, qvm.game, entityID, value);
}
physics.getPosition = function (id) { return qvm.call(vm.gapiPhysGetPosition, qvm.game, id); };
physics.setPosition = function (id, value) { return qvm.call(vm.gapiPhysSetPosition, qvm.game, id, value); };
physics.getAngles = function (id) { return qvm.call(vm.gapiPhysGetAngles, qvm.game, id); };
physics.setAngles = function (id, value) { return qvm.call(vm.gapiPhysSetAngles, qvm.game, id, value); };
physics.getLinearVelocity = function (id) { return qvm.call(vm.gapiPhysGetLinearVelocity, qvm.game, id); };
physics.setLinearVelocity = function (id, value) { return qvm.call(vm.gapiPhysSetLinearVelocity, qvm.game, id, value); };
physics.getAngularVelocity = function (id) { return qvm.call(vm.gapiPhysGetAngularVelocity, qvm.game, id); };
physics.setAngularVelocity = function (id, value) { return qvm.call(vm.gapiPhysSetAngularVelocity, qvm.game, id, value); };
physics.applyCentralForce = function (id, force) { return qvm.call(vm.gapiPhysApplyCentralForce, qvm.game, id, force); };
physics.applyForceAtPosition = function (id, force, position) { return qvm.call(vm.gapiPhysApplyForceAtPosition, qvm.game, id, force, position); };
physics.applyTorque = function (id, torque) { return qvm.call(vm.gapiPhysApplyTorque, qvm.game, id, torque); };
physics.freeze = function (id) { return qvm.call(vm.gapiPhysFreeze, qvm.game, id); };
physics.unfreeze = function (id) { return qvm.call(vm.gapiPhysUnfreeze, qvm.game, id); };
physics.isSleeping = function (id) { return !!qvm.call(vm.gapiPhysIsSleeping, qvm.game, id); };
physics.getAABB = function (id) {
    return { mins: qvm.call(vm.gapiPhysGetAABBMin, qvm.game, id),
             maxs: qvm.call(vm.gapiPhysGetAABBMax, qvm.game, id) };
};
physics.weld = function (a, b, point) { return qvm.call(vm.gapiPhysWeld, qvm.game, a, b, point); };
physics.setMass = function (id, mass) {
    var value = Number(mass);
    if (!isFinite(value) || value < 0 || value > 1000000) return false;
    return qvm.call(vm.gapiPhysSetMass, qvm.game, id, value);
};
physics.createShape = function (modelIndex, modelPath, centerByAABB) {
    return !!qvm.call(vm.gapiPhysCreateShape, qvm.game, modelIndex, String(modelPath), centerByAABB !== false);
};
physics.createModel = function (entityID, modelIndex, origin, mass) {
    return qvm.call(vm.gapiPhysCreateModel, qvm.game, entityID, modelIndex, origin, Number(mass));
};
physics.deleteObject = function (entityID) { return qvm.call(vm.gapiPhysDeleteObject, qvm.game, entityID); };
physics.createCapsule = function (entityID, radius, cylinderLength, axis, center, rotation, mass, linearDamping, angularDamping) {
    return qvm.call(vm.gapiPhysCreateCapsule, qvm.game, entityID, Number(radius), Number(cylinderLength), axis, center, rotation,
        Number(mass), Number(linearDamping), Number(angularDamping));
};
physics.createConeTwist = function (entityA, entityB, pivot, axis, swing1, swing2, twist) {
    return qvm.call(vm.gapiPhysCreateConeTwist, qvm.game, entityA, entityB, pivot, axis,
        Number(swing1), Number(swing2), Number(twist));
};
physics.ignoreCollisionGroup = function () {
    var args = [vm.gapiPhysIgnoreCollisionGroup, qvm.game];
    for (var i = 0; i < arguments.length; i++) {
        var id = Number(arguments[i]);
        if (!isFinite(id) || Math.floor(id) !== id) return false;
        args.push(id);
    }
    return qvm.call.apply(null, args);
};
physics.getWaterSample = function (entityID, sampleIndex) {
    return qvm.call(vm.gapiPhysGetWaterSample, qvm.game, entityID, Math.floor(Number(sampleIndex)));
};
physics.getWaterSamples = function (entityID) {
    return {
        count: 225,
        get: function (index) { return physics.getWaterSample(entityID, index); }
    };
};

// spawns an npc (bot), returns its entity number
// npc.spawn("Grunt", "sarge", 4, x, y, z, yaw) — skill 1..5, model is a bot model name
// npcs spawned here are removed automatically when they die
npc.spawn = function (npcName, npcModel, skill, x, y, z, yaw) {
    return qvm.call(vm.gapiNPCSpawn, qvm.game, npcName, npcModel, skill, x, y, z, yaw);
}

player.crosshairPoint = function (player, distance, xyz) {
    return qvm.call(vm.gapiPlayerCrosshairPoint, qvm.game, player, distance, xyz);
}

spawnInfo.int = function (key, defaultString) {
    return qvm.call(vm.gapiSpawnInt, qvm.game, key, defaultString);
}

spawnInfo.float = function (key, defaultString) {
    return qvm.call(vm.gapiSpawnFloat, qvm.game, key, defaultString);
}

spawnInfo.string = function (key, defaultString) {
    return qvm.call(vm.gapiSpawnString, qvm.game, key, defaultString);
}

spawnInfo.vector = function (key, defaultValue) {
    if (defaultValue instanceof Vector3) defaultValue = defaultValue.toString();
    return qvm.call(vm.gapiSpawnVector, qvm.game, key, defaultValue || "0 0 0");
}
