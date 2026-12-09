const jsCount = -1;
const js = {
    shellInit: jsCount += 1,
    shellDraw: jsCount += 1,
    shellKey: jsCount += 1,
    shellCallback: jsCount += 1,
    shellUpdate: jsCount += 1,
    shellBackgroundUpdate: jsCount += 1,
    shellShutdown: jsCount += 1,
    launchApp: jsCount += 1,
    HUDInit: jsCount += 1,
    HUDDraw: jsCount += 1,
    initTool: jsCount += 1,
    callTool: jsCount += 1,
    gameRunFrame: jsCount += 1,
    itemInit: jsCount += 1,
    weaponInit: jsCount += 1,
    commandRun: jsCount += 1,
    spawnUse: jsCount += 1,
    hookRun: jsCount += 1,
};

const vmCount = -1;
const vm = {
    // General
    apiItem: vmCount += 1,
    cmd: vmCount += 1,
    apiWeapon: vmCount += 1,
    apiWeaponFx: vmCount += 1,

    // game.vm
    gapiEntityDelete: vmCount += 1,
    gapiEntitySpawn: vmCount += 1,
    gapiPlayerCrosshairPoint: vmCount += 1,
    gapiSpawnInt: vmCount += 1,
    gapiSpawnFloat: vmCount += 1,
    gapiSpawnString: vmCount += 1,
    gapiSpawnVector: vmCount += 1,
    gapiNPCSpawn: vmCount += 1,
    gapiPropSpawn: vmCount += 1,
    gapiPhysGetPosition: vmCount += 1,
    gapiPhysSetPosition: vmCount += 1,
    gapiPhysGetAngles: vmCount += 1,
    gapiPhysSetAngles: vmCount += 1,
    gapiPhysGetLinearVelocity: vmCount += 1,
    gapiPhysSetLinearVelocity: vmCount += 1,
    gapiPhysGetAngularVelocity: vmCount += 1,
    gapiPhysSetAngularVelocity: vmCount += 1,
    gapiPhysApplyCentralForce: vmCount += 1,
    gapiPhysApplyForceAtPosition: vmCount += 1,
    gapiPhysApplyTorque: vmCount += 1,
    gapiPhysFreeze: vmCount += 1,
    gapiPhysUnfreeze: vmCount += 1,
    gapiPhysIsSleeping: vmCount += 1,
    gapiPhysGetAABBMin: vmCount += 1,
    gapiPhysGetAABBMax: vmCount += 1,
    gapiPhysWeld: vmCount += 1,
    gapiPhysSetMass: vmCount += 1,
    gapiEntitySetHealth: vmCount += 1,
    gapiPhysCreateShape: vmCount += 1,
    gapiPhysDeleteObject: vmCount += 1,
    gapiPhysCreateModel: vmCount += 1,
    gapiPhysCreateCapsule: vmCount += 1,
    gapiPhysCreateConeTwist: vmCount += 1,
    gapiPhysIgnoreCollisionGroup: vmCount += 1,
    gapiPhysGetWaterSample: vmCount += 1,

    // cgame.vm + ui.vm
    apiCGUI: vmCount += 1,
    apiGLConfig: vmCount += 1,
    drawString: vmCount += 1,
    drawStringAdjusted: vmCount += 1,
    drawRectangle: vmCount += 1,
    drawShader: vmCount += 1,

    // cgame.vm
    apiHUD: vmCount += 1,
    apiClientPlayer: vmCount += 1,
    HUDCounter: vmCount += 1,
    notify: vmCount += 1,

    // ui.vm
    apiShell: vmCount += 1,
    apiWindow: vmCount += 1,
    apiElement: vmCount += 1,
    itemFocused: vmCount += 1,
    cursorInWindow: vmCount += 1,
    closeWindow: vmCount += 1,
    clearWindow: vmCount += 1,
    teleportWindowToPlayer: vmCount += 1,
    getFreeElement: vmCount += 1,
    createWindow: vmCount += 1,
    createWindowButton: vmCount += 1,
    createPicture: vmCount += 1,
    createButton: vmCount += 1,
    createCheckbox: vmCount += 1,
    createSlider: vmCount += 1,
    createAction: vmCount += 1,
    createSpin: vmCount += 1,
    createField: vmCount += 1,
    createList: vmCount += 1,
    listAddFiles: vmCount += 1,
    listClear: vmCount += 1,
    setMargin: vmCount += 1,
    getElementTextWidth: vmCount += 1,
};

const CVAR = {
    ARCHIVE: 0x0001,        // 1
    USERINFO: 0x0002,       // 2
    SERVERINFO: 0x0004,     // 4
    SYSTEMINFO: 0x0008,     // 8
    INIT: 0x0010,           // 16
    LATCH: 0x0020,          // 32
    ROM: 0x0040,            // 64
    USER_CREATED: 0x0080,   // 128
    TEMP: 0x0100,           // 256
    CHEAT: 0x0200,          // 512
    NORESTART: 0x0400,      // 1024
    SERVER_CREATED: 0x0800, // 2048
    VM_CREATED: 0x1000,     // 4096
    PROTECTED: 0x2000,      // 8192
    NODEFAULT: 0x4000,      // 16384
    PRIVATE: 0x8000,        // 32768
    DEVELOPER: 0x10000,     // 65536
    NOTABCOMPLETE: 0x20000, // 131072
    MODIFIED: 0x40000000,   // 1073741824
    NONEXISTENT: 0x80000000 // 2147483648
};

const limits = {
    maxElements: 512,
    maxListsPerWindow: 4,
    maxListEntries: 4096,
    maxAddons: 4096,
};

const EXEC = {
    NOW: 0,
    INSERT: 1,
    APPEND: 2
};

qvm.cmd = function (vmIndex, type, command) {
    qvm.call(vm.cmd, vmIndex, type, command);
}

cvar.register("hud.module", "default", CVAR.ARCHIVE);

openjs.file("js/cvar");
openjs.file("js/gamemode"); // game mode registry; IDs are assigned in registration order
openjs.folder("js/gamemodes", "gamemodes"); // built-in and add-on game modes
openjs.file("js/translation");
openjs.file("js/vectors"); // shared Vector3 / Vector4 value types for all JS APIs
openjs.file("js/api");
openjs.file("js/color");
openjs.file("js/command");
openjs.file("js/hooks");
openjs.file("js/cgui");
openjs.file("js/bodygroups"); // getBodygroups() / setBodygroups() for the UI
openjs.file("js/ui");
openjs.file("js/maps"); // map catalog and map-to-gamemode metadata API
openjs.file("js/utils");
openjs.file("js/shell");
openjs.file("js/shell/mainmenu");
openjs.file("js/shell/newgame"); // full-screen New Game page, driven by gamemode registry
openjs.file("js/shell/spawnmenu"); // defines spawnTab before add-on/app scripts load
openjs.file("js/spawnmenu/panel"); // shared two-column presentation; registries stay independent
openjs.file("js/tool"); // Toolgun registry only
openjs.file("js/utility"); // settings-pack registry only
openjs.file("js/app"); // app scripts can now register settings packs
openjs.folder("js/utilities", "utilities"); // built-in settings packs; separate from Toolgun tools
openjs.file("js/weapons"); // sets weapon.railgun for examples
openjs.file("js/item"); // uses weapon.railgun for link weapon to item pickup
openjs.file("js/spawn");
openjs.file("js/cg");
openjs.file("js/hud/" + cvar.string("hud.module"));
openjs.file("js/game");
openjs.file("js/props"); // model CFG, material overrides and debris definitions
openjs.file("js/gameMain");
openjs.file("js/spawnlist");
openjs.folder("js/spawnmenu/tabs", "spawnmenuTabs"); // built-in Spawn Menu tabs, each self-registers

// game mods: js/mods/*.js (hooks, npc, entity api, commands)
openjs.folder("js/mods", "mods");