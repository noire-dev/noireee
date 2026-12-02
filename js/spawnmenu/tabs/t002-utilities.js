// Utilities page: displays settings packs registered through utility.register().
function SpawnUtilities_Init() {
    utility.initTab(spawnmenuTab.utilities);
}

function SpawnUtilities_Draw() {
    utility.drawTab(spawnmenuTab.utilities);
}

function SpawnUtilities_Callback(elementID, key) {
    utility.callbackTab(spawnmenuTab.utilities, elementID, key);
}

function SpawnUtilities_Key(key) {
    utility.keyTab(key);
}

spawnTab.register(
    "right",
    "utilities",
    "Utilities",
    "textures/icon16/wrench2",
    SpawnUtilities_Init,
    SpawnUtilities_Draw,
    SpawnUtilities_Callback,
    SpawnUtilities_Key
);
