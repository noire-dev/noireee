// Weapons tab. Implement the tab here; keep registration at the bottom.
function SpawnWeapons_Init() {
}

function SpawnWeapons_Draw() {
}

function SpawnWeapons_Callback(elementID, key) {
}

function SpawnWeapons_Key(key) {
}

spawnTab.register(
    "main",
    "weapons",
    "Weapons",
    "textures/icon16/gun",
    SpawnWeapons_Init,
    SpawnWeapons_Draw,
    SpawnWeapons_Callback,
    SpawnWeapons_Key
);
