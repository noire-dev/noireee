// Entities tab. Implement the tab here; keep registration at the bottom.
function SpawnEntities_Init() {
}

function SpawnEntities_Draw() {
}

function SpawnEntities_Callback(elementID, key) {
}

function SpawnEntities_Key(key) {
}

spawnTab.register(
    "main",
    "entities",
    "Entities",
    "textures/icon16/bricks",
    SpawnEntities_Init,
    SpawnEntities_Draw,
    SpawnEntities_Callback,
    SpawnEntities_Key
);
