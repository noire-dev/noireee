// Spawnlists tab: shared JSON-backed sections/content/search UI.
function Spawnlists_Init() {
    spawnlist.initTab(spawnmenuTab.spawnlists);
}

function Spawnlists_Draw() {
    spawnlist.drawTab(spawnmenuTab.spawnlists);
}

function Spawnlists_Callback(elementID, key) {
    spawnlist.callbackTab(spawnmenuTab.spawnlists, elementID, key);
}

function Spawnlists_Key(key) {
    spawnlist.keyTab(spawnmenuTab.spawnlists, key);
}

spawnTab.register(
    "main",
    "spawnlists",
    "Spawnlists",
    "textures/icon16/application_view_tile",
    Spawnlists_Init,
    Spawnlists_Draw,
    Spawnlists_Callback,
    Spawnlists_Key
);
