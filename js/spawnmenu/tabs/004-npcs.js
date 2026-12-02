// NPCs tab. Implement the tab here; keep registration at the bottom.
function SpawnNPCs_Init() {
}

function SpawnNPCs_Draw() {
}

function SpawnNPCs_Callback(elementID, key) {
}

function SpawnNPCs_Key(key) {
}

spawnTab.register(
    "main",
    "npcs",
    "NPCs",
    "textures/icon16/monkey",
    SpawnNPCs_Init,
    SpawnNPCs_Draw,
    SpawnNPCs_Callback,
    SpawnNPCs_Key
);
