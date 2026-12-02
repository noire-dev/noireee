// Post Process tab. Implement the tab here; keep registration at the bottom.
function SpawnPostProcess_Init() {
}

function SpawnPostProcess_Draw() {
}

function SpawnPostProcess_Callback(elementID, key) {
}

function SpawnPostProcess_Key(key) {
}

spawnTab.register(
    "main",
    "postprocess",
    "Post Process",
    "textures/icon16/picture",
    SpawnPostProcess_Init,
    SpawnPostProcess_Draw,
    SpawnPostProcess_Callback,
    SpawnPostProcess_Key
);
