// Tools page: displays actual Toolgun tools registered through tool.register().
function SpawnTools_Init() {
    tool.initTab(spawnmenuTab.tools);
}

function SpawnTools_Draw() {
    tool.drawTab(spawnmenuTab.tools);
}

function SpawnTools_Callback(elementID, key) {
    tool.callbackTab(spawnmenuTab.tools, elementID, key);
}

function SpawnTools_Key(key) {
    tool.keyTab(key);
}

spawnTab.register(
    "right",
    "tools",
    "Tools",
    "textures/icon16/wrench",
    SpawnTools_Init,
    SpawnTools_Draw,
    SpawnTools_Callback,
    SpawnTools_Key
);
