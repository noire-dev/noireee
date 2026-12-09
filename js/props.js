// Prop configuration, material presets, breakable classes and runtime debris.
// Per-model .cfg files are the source of truth and are read directly from the
// game VFS. Global Source/GMod databases remain in js/props/*.json.
var props = {
    cache: {},
    materialData: null,
    propdataData: null,

    normalizeModelPath: function (model) {
        return String(model || "").replace(/\\/g, "/").replace(/\.iqm$/i, "");
    },

    readJson: function (path, fallback) {
        var text = file.open(path);
        if (text === null || text === undefined || !String(text).length) return fallback;
        try {
            var parsed = JSON.parse(String(text).replace(/^\uFEFF/, ""));
            return parsed && typeof parsed === "object" ? parsed : fallback;
        } catch (error) {
            console.log("#ff5props: failed to parse " + path + ": " + error);
            return fallback;
        }
    },

    loadMaterials: function () {
        if (props.materialData === null) {
            props.materialData = props.readJson("js/props/materials.json", { surfaceprops: {} });
        }
        return props.materialData;
    },

    loadPropdata: function () {
        if (props.propdataData === null) {
            props.propdataData = props.readJson("js/props/propdata.json", {
                default_source: "base", sources: {}, debris_groups: {}
            });
        }
        return props.propdataData;
    },


    findKey: function (object, name) {
        if (!object || typeof object !== "object") return null;
        var wanted = String(name || "").toLowerCase();
        for (var key in object) {
            if (Object.prototype.hasOwnProperty.call(object, key) && key.toLowerCase() === wanted)
                return object[key];
        }
        return null;
    },

    parseConfigLine: function (config, key, value, path, lineNumber) {
        if (!value) return;
        if (key === "material") {
            config.material = value.toLowerCase();
        } else if (key === "material_preset") {
            config.materialPreset = value.toLowerCase();
        } else if (key === "propdata") {
            config.propdata = value;
        } else if (key === "propdata_source") {
            config.propdataSource = value.toLowerCase();
        } else if (key === "mass") {
            var mass = Number(value);
            if (isFinite(mass) && mass >= 0) config.mass = mass;
            else console.log("#ff5props: invalid mass in " + path + ".cfg: " + value);
        } else if (key === "health") {
            var health = Number(value);
            if (isFinite(health) && Math.floor(health) === health && health >= -1) config.health = health;
            else console.log("#ff5props: invalid health in " + path + ".cfg: " + value);
        } else if (key === "breakable_model") {
            config.breakableModel = value;
        } else if (key === "breakable_count") {
            var count = Number(value);
            if (isFinite(count) && Math.floor(count) === count && count >= 0) config.breakableCount = count;
            else console.log("#ff5props: invalid breakable_count in " + path + ".cfg: " + value);
        } else if (key === "breakable_skin") {
            var skin = Number(value);
            if (isFinite(skin) && Math.floor(skin) === skin && skin >= 0) config.breakableSkin = skin;
        } else if (key === "breakable") {
            config.breakable = !/^(0|false|no|off)$/i.test(value);
        } else if (key === "debris_model") {
            var parts = value.split(/\s+/);
            var modelPath = String(parts[0] || "").replace(/\\/g, "/");
            var weight = parts.length > 1 ? Number(parts[1]) : 1;
            if (modelPath) {
                if (!isFinite(weight) || weight <= 0) weight = 1;
                config.debrisModels.push({ model: modelPath, weight: weight });
            }
        } else {
            console.log("#ff5props: unknown key '" + key + "' in " + path + ".cfg line " + lineNumber);
        }
    },

    loadConfig: function (model) {
        var path = props.normalizeModelPath(model);
        if (props.cache[path]) return props.cache[path];

        var config = {
            material: null,
            materialPreset: null,
            mass: null,
            health: null,
            propdata: null,
            propdataSource: null,
            breakableModel: null,
            breakableCount: null,
            breakableSkin: null,
            breakable: true,
            debrisModels: []
        };

        // The IQM exporter writes <model>.cfg next to <model>.iqm. Read that
        // sidecar directly through the game VFS; no extra per-model index
        // or registry is required when new assets are added.
        var text = file.open(path + ".cfg");
        if (text !== null && text !== undefined) {
            var lines = String(text).replace(/^\uFEFF/, "").split(/\r?\n/);
            for (var i = 0; i < lines.length; i++) {
                var line = lines[i].replace(/^\s+|\s+$/g, "");
                if (!line || line.charAt(0) === "#" || line.indexOf("//") === 0) continue;
                var split = line.search(/\s/);
                if (split < 0) {
                    console.log("#ff5props: malformed CFG line " + (i + 1) + " in " + path + ".cfg");
                    continue;
                }
                props.parseConfigLine(config, line.substring(0, split).toLowerCase(),
                    line.substring(split).replace(/^\s+|\s+$/g, ""), path, i + 1);
            }
        }

        props.cache[path] = config;
        return config;
    },

    getPropdataClass: function (config) {
        var className = config && config.propdata;
        if (!className) return null;
        var data = props.loadPropdata();
        var sources = data.sources || {};
        var preferredName = (config && config.propdataSource) || data.default_source || "base";
        var preferred = props.findKey(sources, preferredName);
        var found = preferred && preferred.classes ? props.findKey(preferred.classes, className) : null;
        if (found) return found;

        // The model's QC names a propdata class, not the file it came from.
        // If it is not in the default file, search the remaining script sources.
        for (var sourceName in sources) {
            if (!Object.prototype.hasOwnProperty.call(sources, sourceName) || sourceName === preferredName) continue;
            var source = sources[sourceName];
            found = source && source.classes ? props.findKey(source.classes, className) : null;
            if (found) return found;
        }
        return null;
    },

    getMaterialPreset: function (presetName) {
        var data = props.loadMaterials();
        return props.findKey(data.surfaceprops, presetName);
    },

    spawnAt: function (model, origin, angles, options) {
        if (!(origin instanceof Vector3) || !(angles instanceof Vector3)) {
            console.log("#ff5props.spawnAt: origin and angles must be Vector3");
            return -1;
        }
        var cfg = props.loadConfig(model);
        var propdata = props.getPropdataClass(cfg);
        options = options || {};

        // Per-model Source metadata lives beside the IQM in CFG. Global
        // surface presets and propdata classes come from scripts-only JSON.
        var presetName = options.materialPreset || cfg.materialPreset || cfg.material || "concrete";
        var preset = props.getMaterialPreset(presetName);
        var material = options.material || cfg.material || (preset && preset.material) || "concrete";
        var mass = options.mass === undefined ? cfg.mass : (options.mass == null ? null : Number(options.mass));
        var health = options.health == null ? null : Number(options.health);
        if (health === null && cfg.health !== null && cfg.health !== undefined)
            health = Number(cfg.health);
        if (health === null && propdata && propdata.health !== null && propdata.health !== undefined)
            health = Number(propdata.health);

        if (mass !== null && (!isFinite(mass) || mass < 0 || mass > 1000000)) {
            console.log("#ff5props.spawnAt: invalid mass override for " + model);
            return -1;
        }
        if (health !== null && (!isFinite(health) || Math.floor(health) !== health || health < -1)) {
            console.log("#ff5props.spawnAt: invalid health override for " + model);
            return -1;
        }

        var breakable = options.breakable !== false && cfg.breakable !== false &&
            !(propdata && propdata.breakable === false);
        // In Source propdata, health=0 denotes a non-breakable base class.
        if (health === 0 || health === -1) breakable = false;
        return entity.spawnProp(model, origin, angles, material, mass, health, breakable, presetName);
    },

    chooseDebris: function (list) {
        if (!Array.isArray(list) || !list.length) return null;
        var total = 0;
        var i;
        for (i = 0; i < list.length; i++) {
            var weight = typeof list[i] === "string" ? 1 : Number(list[i] && list[i].weight);
            if (!isFinite(weight) || weight <= 0) weight = 1;
            total += weight;
        }
        var pick = Math.random() * total;
        for (i = 0; i < list.length; i++) {
            var item = list[i];
            var itemWeight = typeof item === "string" ? 1 : Number(item && item.weight);
            if (!isFinite(itemWeight) || itemWeight <= 0) itemWeight = 1;
            pick -= itemWeight;
            if (pick <= 0) return typeof item === "string" ? item : (item && item.model);
        }
        var last = list[list.length - 1];
        return typeof last === "string" ? last : (last && last.model);
    },

    onBreak: function (entityID, model, origin, materialID) {
        if (!(origin instanceof Vector3)) return;
        var path = props.normalizeModelPath(model);
        var cfg = props.loadConfig(path);
        var propdata = props.getPropdataClass(cfg);
        var list = cfg.debrisModels && cfg.debrisModels.length ? cfg.debrisModels.slice(0) : [];

        // A model-local $collisiontext list takes priority. An explicit
        // model-level breakable_model override comes next, then the inherited
        // propdata class/group from scripts/.
        var data = props.loadPropdata();
        var sourceName = (cfg.propdataSource || (propdata && propdata.source) || data.default_source || "base");
        var source = props.findKey(data.sources, sourceName);
        var groups = (source && source.debris_groups) || data.debris_groups || {};
        if (!list.length && cfg.breakableModel) {
            list = props.findKey(groups, cfg.breakableModel) || [];
        }
        if (!list.length && propdata && Array.isArray(propdata.debris)) list = propdata.debris;
        if (!list.length) {
            var groupName = propdata && propdata.breakable_model;
            list = props.findKey(groups, groupName) || [];
        }
        if (!Array.isArray(list) || !list.length) return;

        var configuredCount = cfg.breakableCount;
        if (configuredCount === null || configuredCount === undefined) {
            configuredCount = cfg.debrisModels && cfg.debrisModels.length ? cfg.debrisModels.length :
                (propdata ? propdata.breakable_count : null);
        }
        var fragmentCount = configuredCount === null || configuredCount === undefined ? list.length : Number(configuredCount);
        if (!isFinite(fragmentCount) || fragmentCount <= 0) return;
        fragmentCount = Math.min(Math.floor(fragmentCount), 64);

        // Collisiontext is an explicit per-model list: do not repeat a piece
        // until every listed model has been used once.
        var uniquePool = cfg.debrisModels && cfg.debrisModels.length ? list.slice(0) : null;
        for (var i = 0; i < fragmentCount; i++) {
            var selectionList = uniquePool && uniquePool.length ? uniquePool : list;
            var fragmentModel = props.chooseDebris(selectionList);
            if (uniquePool && uniquePool.length) {
                for (var j = 0; j < uniquePool.length; j++) {
                    var candidate = uniquePool[j];
                    var candidateModel = typeof candidate === "string" ? candidate : candidate && candidate.model;
                    if (candidateModel === fragmentModel) {
                        uniquePool.splice(j, 1);
                        break;
                    }
                }
            }
            if (typeof fragmentModel !== "string" || !fragmentModel) continue;

            var spawnOrigin = origin.clone().add(new Vector3(
                Math.random() * 12 - 6,
                Math.random() * 12 - 6,
                Math.random() * 10 - 2
            ));
            var fragmentAngles = new Vector3(
                Math.random() * 360,
                Math.random() * 360,
                Math.random() * 360
            );
            var fragmentID = props.spawnAt(fragmentModel, spawnOrigin, fragmentAngles, { breakable: false });
            if (fragmentID < 0) continue;

            var direction = new Vector3(
                Math.random() * 2 - 1,
                Math.random() * 2 - 1,
                Math.random() * 1.6 + 0.3
            ).normalize();
            direction.scale(90 + Math.random() * 130);
            physics.setLinearVelocity(fragmentID, direction);
            physics.setAngularVelocity(fragmentID, new Vector3(
                Math.random() * 5 - 2.5,
                Math.random() * 5 - 2.5,
                Math.random() * 5 - 2.5
            ));
        }
    }
};

hook.register("propBreak", props.onBreak);
