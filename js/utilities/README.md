# Built-in Utilities settings packs

Place each built-in settings-pack module in this directory. Scripts are loaded separately from `js/tools/` and register through `utility.register(nameid, name, options)`.

Utilities are settings panels, not Toolgun tools; do not call `tool.register()` for them.
