// Graphics — window app with all renderer cvars, grouped into sections.
//
//  * left side panel with sections (selected one uses color.accent3)
//  * controls are UI-owned (unbound from renderer cvars) and keep local drafts
//  * Apply sends staged values through console `set` commands, then vid_restart
//  * Render Scale and Gamma are sent through the console immediately
//  * hovering a setting shows its description, cvar, default and flags
//    in the footer
//  * "Presets" page: Low / Medium / High / Ultra + quick settings
//
// All colours come from color.js. All strings go through translation.get(),
// Russian strings are in js/translations/ru.js.

var NG = {
    W: 940,
    H: 660,
    SIDE: 224,
    CX: 234,                // content x
    CW: 696,                // content width  (W - SIDE - 20)
    ROW_H: 30,
    ROW_PITCH: 34,
    GROUP_PITCH: 26,
    CTRL_W: 696,            // use the full content width after removing per-row badges
    FONT: 0.80,
    FOOTER_H: 102,
    WRAP: 100,              // description line width in characters (tune to your font)
    FIRST_EID: 50,
    sections: [],
    presets: []
};

// ---------------------------------------------------------------------------
// Item constructors
// ---------------------------------------------------------------------------

// Render Scale and Gamma update the live renderer immediately.
function NG_RequiresApply(cvarName) {
    return cvarName !== "r_renderScale" && cvarName !== "r_gamma";
}

function NG_Check(cvarName, name, def, desc) {
    return { type: "check", cvar: cvarName, name: name, def: def, latch: NG_RequiresApply(cvarName), desc: desc };
}

function NG_Slider(cvarName, name, def, min, max, mode, desc) {
    return { type: "slider", cvar: cvarName, name: name, def: def, latch: NG_RequiresApply(cvarName), min: min, max: max, mode: mode, desc: desc };
}

// Spin whose cvar value is the option INDEX (0, 1, 2 ...)
function NG_Spin(cvarName, name, def, options, desc, hints) {
    return { type: "spin", cvar: cvarName, name: name, def: def, latch: NG_RequiresApply(cvarName), options: options, desc: desc, hints: hints || null };
}

// Spin whose cvar value is the option TEXT itself ("1024", "GL_LINEAR" ...)
function NG_Choice(cvarName, name, def, options, desc) {
    return { type: "choice", cvar: cvarName, name: name, def: def, latch: NG_RequiresApply(cvarName), options: options, desc: desc };
}

function NG_Field(cvarName, name, def, desc) {
    return { type: "field", cvar: cvarName, name: name, def: def, latch: NG_RequiresApply(cvarName), desc: desc };
}

// Resolution list comes from the engine (displaymode.N cvars); falls back to a field.
function NG_Resolution(cvarName, name, def, desc) {
    return { type: "resolution", cvar: cvarName, name: name, def: def, latch: NG_RequiresApply(cvarName), desc: desc, noReset: true };
}

// ---------------------------------------------------------------------------
// Sections
// ---------------------------------------------------------------------------

NG.sections = [
    {
        name: "Presets",
        preset: true
    },
    {
        name: "Display",
        groups: [
            {
                name: "Window", items: [
                    NG_Resolution("r_resolution", "Resolution", "640x480", "Window resolution, format \"WIDTHxHEIGHT\" (e.g. 1920x1080)"),
                    NG_Spin("r_fullscreen", "Fullscreen", 2, ["Windowed", "Fullscreen", "Borderless fullscreen"], "Window mode"),
                    NG_Check("r_noborder", "Borderless Window", 0, "Borderless windowed mode"),
                    NG_Check("r_swapInterval", "V-Sync", 1, "Swap interval (vsync)")
                ]
            },
            {
                name: "Image", items: [
                    NG_Slider("r_renderScale", "Render Scale", 100, 10, 100, EMODE.INT, "Internal render resolution percentage; the scene is rendered into a sub-rectangle of the framebuffer and upscaled at the end"),
                    NG_Slider("r_gamma", "Gamma", 1, 0.5, 3.0, EMODE.FLOAT, "Display gamma applied in a separate final post pass (skipped when 1.0)")
                ]
            }
        ]
    },
    {
        name: "Quality",
        groups: [
            {
                name: "Precision", items: [
                    NG_Check("r_hdr", "HDR Render Targets", 1, "Use RGBA16F floating-point render targets when supported (0 = RGBA8)"),
                    NG_Check("r_toneMapping", "Filmic Tone Mapping", 1, "Enable the filmic tone-mapping pass independently of HDR render-target precision (also works on RGBA8)"),
                    NG_Check("r_autoExposure", "Auto Exposure", 1, "Auto exposure (eye adaptation) during tone mapping; only used when Tone Mapping is on")
                ]
            },
            {
                name: "Textures", items: [
                    NG_Slider("r_picmip", "Texture Picmip", 0, 0, 16, EMODE.INT, "Texture mipmap bias"),
                    NG_Choice("r_textureMode", "Texture Mode", "GL_LINEAR_MIPMAP_LINEAR", ["GL_NEAREST", "GL_LINEAR", "GL_NEAREST_MIPMAP_NEAREST", "GL_LINEAR_MIPMAP_NEAREST", "GL_NEAREST_MIPMAP_LINEAR", "GL_LINEAR_MIPMAP_LINEAR"], "Texture filtering mode; applied to mipmap textures immediately, no restart"),
                    NG_Slider("r_ext_max_anisotropy", "Anisotropic Filtering", 8, 1, 32, EMODE.INT, "Maximum anisotropic filtering level; hardware-clamped; applied to mipmap, non-cubemap textures only")
                ]
            },
            {
                name: "Edges and geometry", items: [
                    NG_Choice("r_ext_framebuffer_multisample", "MSAA Samples", "0", ["0", "2", "4", "8", "16"], "Framebuffer multisample count (0 = off); clamped to hardware max, values below 2 disable MSAA; the renderer auto-corrects this cvar"),
                    NG_Check("r_depthPrepass", "Depth Prepass", 1, "Render a depth-only prepass for views that use cascaded sun lighting; shadow-map views always use depth fill"),
                    NG_Field("r_subdivisions", "Subdivisions", 4, "Curve (patch) tessellation size threshold")
                ]
            }
        ]
    },
    {
        name: "Shadows",
        groups: [
            {
                name: "Sun shadows", items: [
                    NG_Check("r_shadows", "Sun Shadows", 1, "Cascaded sun shadows (4 cascades)"),
                    NG_Check("r_shadowEntities", "Sun Shadows Entities", 1, "Cascaded sun shadows for entities"),
                    NG_Field("r_shadowDistance", "Shadow Distance", 8192, "Cascade far distance in world units"),
                    NG_Choice("r_shadowResolution", "Shadow Resolution", "2048", ["512", "1024", "2048", "4096"], "Shadow map resolution (also scales PCF tap distance)"),
                    NG_Check("r_shadowFilter", "Shadow Filter", 1, "9-tap rotated-disc PCF filtering on the shadow mask")
                ]
            },
            {
                name: "Cascades", items: [
                    NG_Spin("r_shadowUpdate", "Shadow Update", 3, ["0 - Eco", "1 - Low", "2 - Medium", "3 - Balanced", "4 - High", "5 - Every frame"], "Sun shadow cascade update schedule (quality/perf ladder; higher = fresher shadows). A sun direction change redraws all cascades; the 4th (world-scale fallback) cascade is never scheduled.", [
                        "Cascades refresh every 2 / 64 / 128 frames; cascades 1-2 skip entities.",
                        "Cascades refresh every 2 / 8 / 32 frames.",
                        "Cascades refresh every 2 / 4 / 16 frames.",
                        "Cascades refresh every 1 / 2 / 8 frames (default).",
                        "Cascades refresh every 1 / 2 / 4 frames.",
                        "All three cascades refresh every frame."
                    ]),
                    NG_Slider("r_shadowReceiverBias", "Receiver Bias", 1.0, 0.0, 8.0, EMODE.FLOAT, "World-space receiver position bias for cascaded sun shadows; lower values preserve thin occluders but can increase shadow acne"),
                    NG_Slider("r_shadowCascadeLambda", "Cascade Lambda", 0.85, 0.0, 1.0, EMODE.FLOAT, "Cascaded sun-shadow split distribution (0 = uniform, 1 = logarithmic)")
                ]
            }
        ]
    },
    {
        name: "Lighting",
        groups: [
            {
                name: "Dynamic lights", items: [
                    NG_Spin("r_dynamicLight", "Dynamic Lights", 1, ["0 - Off", "1 - No shadows", "2 - Full (shadow cubemaps)"], "Point dynamic lights: 0 = off, 1 = shading without per-light shadow cubemaps, 2 = full with shadow cubemaps"),
                    NG_Spin("r_dynamicLightUpdate", "Light Shadows Update", 0, ["0 - Eco", "1 - Low", "2 - Medium", "3 - High"], "Point-light shadow cubemap update schedule", [
                        "One face of one light shadow cubemap is updated every 2 frames.",
                        "One face of one light shadow cubemap is updated every frame.",
                        "One full light shadow cubemap (6 faces) is updated per frame, round-robin over the lights.",
                        "All eligible light shadow cubemaps are fully updated every frame."
                    ]),
                    NG_Check("r_dynamicLightCull", "Dynamic Light Cull", 1, "Cull dynamic lights by visibility (including shadow views)"),
                    NG_Choice("r_dynamicLightResolution", "Light Shadow Cubemap Resolution", "64", ["64", "128", "256"], "Per-light shadow cubemap resolution (depth cubemaps and dlight shadow FBO)")
                ]
            },
            {
                name: "Entity lighting", items: [
                    NG_Check("r_entityLightTrace", "Entity Light Trace", 1, "Trace line of sight from entity lighting origins to light sources"),
                    NG_Slider("r_entityLightNum", "Entity Light Count", 20, 0, 38, EMODE.INT, "Maximum number of nearest BSP map lights considered per entity; with r_entityLightByAABB selection uses model bounds"),
                    NG_Check("r_entityLightByAABB", "Entity Light By AABB", 0, "Select BSP point lights by intersection with the entity world AABB; enabled lights are evaluated per fragment so large models can be lit in separate areas"),
                    NG_Slider("r_entityFrameCount", "Entity Frame Count", 16, 0, 1024, EMODE.INT, "Max entities per frame getting runtime lighting recomputed (round-robin)")
                ]
            }
        ]
    },
    {
        name: "Reflections",
        groups: [
            {
                name: "Cube maps", items: [
                    NG_Spin("r_cubeReflections", "Cube Reflections", 2, ["0 - Off", "1 - Static", "2 - Dynamic", "3 - Dynamic fast", "4 - Dynamic max"], "Cube-map reflection update mode", [
                        "Cube-map reflections are disabled.",
                        "Probe pinned to the centre of a grid cell (see Cube Reflection Grid); one face per frame is rendered when the cell changes.",
                        "Rendered from the view position, one face every 2 frames (default).",
                        "Rendered from the view position, one face every frame.",
                        "Rendered from the view position, all 6 faces every frame."
                    ]),
                    NG_Choice("r_cubeReflectionsResolution", "Cube Reflection Resolution", "64", ["16", "32", "64", "128", "256", "512", "1024"], "Cube-map texture resolution"),
                    NG_Field("r_cubeReflectionsGrid", "Cube Reflection Grid", 64, "Reflection probe grid cell size in world units (mode 1 only)"),
                    NG_Check("r_cubeReflectionsMaterials", "Cube Reflections: Materials", 1, "Allow cube-map reflections on materials (water surfaces are always allowed)"),
                    NG_Check("r_cubeReflectionsEntities", "Cube Reflections: Entities", 1, "Allow cube-map reflections on entities"),
                    NG_Check("r_cubeReflectionsSkybox", "Cube Reflections: Skybox", 0, "Include skybox in cube reflections")
                ]
            },
            {
                name: "Planar (water)", items: [
                    NG_Check("r_planarReflections", "Planar Reflections", 1, "Mirrored water/planar reflections rendered to a separate FBO"),
                    NG_Slider("r_planarReflectionsScale", "Planar Reflection Scale", 0.50, 0.1, 1.0, EMODE.FLOAT, "Planar reflection render (texture) scale"),
                    NG_Check("r_planarReflectionsSkybox", "Planar Reflections: Skybox", 1, "Include the skybox in the planar reflection view")
                ]
            },
            {
                name: "Surface detail", items: [
                    NG_Spin("r_parallaxMapping", "Parallax Mapping", 0, ["0 - Off", "1 - Parallax", "2 - Relief"], "Parallax mapping mode: 0 = off, 1 = parallax mapping, 2 = relief mapping"),
                    NG_Check("r_parallaxMapShadows", "Parallax Map Shadows", 0, "Parallax self-shadowing")
                ]
            }
        ]
    },
    {
        name: "Atmosphere and FX",
        groups: [
            {
                name: "Sky", items: [
                    NG_Check("r_sunRays", "Sun Rays", 0, "Sun billboard plus screen-space sun flare / god-ray pass with occlusion visibility query"),
                    NG_Check("r_3dsky", "3D Skybox", 1, "Render the map's 3D skybox (also feeds reflections and portal views when their toggles allow)")
                ]
            },
            {
                name: "Fog", items: [
                    NG_Check("r_fog", "Fog", 1, "Master switch of the fog pass: volumetric fog from map fog brushes plus the global distance-fog layer controlled by the cvars below")
                ]
            },
            {
                name: "Post-processing", items: [
                    NG_Check("r_bloom", "Screen-Space Diffuse", 0, "Enable depth-independent screen-space diffuse approximation (GI-like colour bleeding and softening); true lerp, not additive highlight glow"),
                    NG_Slider("r_bloomIntensity", "Diffuse Intensity", 0.32, 0.0, 1.0, EMODE.FLOAT, "Blend strength of the screen-space diffuse colour field (0 = pass skipped)"),
                    NG_Check("r_vignette", "Vignette", 0, "Enable screen-space vignette"),
                    NG_Check("r_movementBlur", "Radial Blur", 1, "Radial screen blur from the centre towards the edges (falloff over screen radius), not velocity-based motion blur"),
                    NG_Check("r_cameraBlur", "Camera Blur", 1, "Rotational camera motion blur from per-frame yaw/pitch changes (fast flicks soft-capped, teleports ignored)"),
                    NG_Field("r_cameraBlurStrength", "Camera Blur Strength", 2, "Camera blur multiplier (0 = off; no clamp in code)")
                ]
            }
        ]
    },
    {
        name: "Occlusion, Portals",
        groups: [
            {
                name: "Occlusion", items: [
                    NG_Check("r_occlusion", "Occlusion Queries", 1, "GPU occlusion queries for func_occlusion groups, sky boxes and special occluders (requires occlusion data in the map)"),
                    NG_Check("r_occlusionAsync", "Async Occlusion", 1, "Asynchronous occlusion queries: 0 = wait for GPU results (pipeline stall, freshest data), 1 = use results from a previous frame"),
                    NG_Spin("r_occlusionEntityMode", "Occlusion Entity Mode", 0, ["0 - Bounds centre", "1 - Two corners", "2 - All 8 corners"], "Sample points used when testing animated IQM entities against func_occlusion brush bounds: 0 = centre of animated bounds, 1 = two opposite corners, 2 = all eight corners (all points must fall inside the same brush AABB)")
                ]
            },
            {
                name: "Portals", items: [
                    NG_Slider("r_portalRecursionCount", "Portal Recursion", 1, 0, 8, EMODE.INT, "Number of portal transitions allowed"),
                    NG_Check("r_portalRedrawSkybox", "Portal Redraw Skybox", 0, "Redraw the skybox through portals (only applies at recursion depth 1)"),
                    NG_Check("r_worldRunReplay", "World Run Replay", 1, "flush entity-merged batches between world run segments (forces per-segment draws)")
                ]
            }
        ]
    },
    {
        name: "Jiggle physics",
        groups: [
            {
                name: "Jiggle bones", items: [
                    NG_Check("r_jiggle", "Jiggle", 1, "Enable jiggle-bone simulation (per-bone overrides take priority over these globals)"),
                    NG_Slider("r_jiggleMoveModifier", "Jiggle Move Modifier", 0.50, 0.0, 1.0, EMODE.FLOAT, "How strongly jiggle bones are dragged along by entity movement (0 = no influence)")
                ]
            }
        ]
    }
];

NG.presets = [
    {
        name: "Very Low", desc: "More FPS",
        accent: "accent3", text: "dark3",
        values: {
            r_hdr: 0, r_picmip: 2, r_ext_max_anisotropy: 1, r_depthPrepass: 0, r_3dsky: 0, r_jiggle: 0,
            r_shadows: 0, r_shadowUpdate: 0, r_shadowDistance: 8192, r_shadowResolution: 512, r_shadowFilter: 1,
            r_dynamicLight: 1, r_dynamicLightUpdate: 0, r_dynamicLightResolution: 64,
            r_cubeReflections: 0, r_cubeReflectionsResolution: 16, r_cubeReflectionsSkybox: 0,
            r_planarReflections: 0, r_planarReflectionsScale: 0.25, r_planarReflectionsSkybox: 0,
            r_parallaxMapping: 0, r_parallaxMapShadows: 0,
            r_bloom: 0, r_bloomIntensity: 0.32, r_vignette: 0, r_movementBlur: 0, r_cameraBlur: 0, r_cameraBlurStrength: 2, r_sunRays: 0,
            r_entityLightNum: 5, r_entityFrameCount: 4
        }
    },
    {
        name: "Low", desc: "Fast",
        accent: "accent3", text: "dark3",
        values: {
            r_hdr: 1, r_picmip: 1, r_ext_max_anisotropy: 2, r_depthPrepass: 1, r_3dsky: 1, r_jiggle: 0,
            r_shadows: 1, r_shadowUpdate: 1, r_shadowDistance: 8192, r_shadowResolution: 512, r_shadowFilter: 1,
            r_dynamicLight: 1, r_dynamicLightUpdate: 0, r_dynamicLightResolution: 64,
            r_cubeReflections: 0, r_cubeReflectionsResolution: 32, r_cubeReflectionsSkybox: 0,
            r_planarReflections: 1, r_planarReflectionsScale: 0.25, r_planarReflectionsSkybox: 0,
            r_parallaxMapping: 0, r_parallaxMapShadows: 0,
            r_bloom: 0, r_bloomIntensity: 0.32, r_vignette: 0, r_movementBlur: 0, r_cameraBlur: 0, r_cameraBlurStrength: 2, r_sunRays: 0,
            r_entityLightNum: 10, r_entityFrameCount: 8
        }
    },
    {
        name: "Medium", desc: "Balanced",
        accent: "accent3", text: "dark3",
        values: {
            r_hdr: 1, r_picmip: 0, r_ext_max_anisotropy: 4, r_depthPrepass: 1, r_3dsky: 1, r_jiggle: 1,
            r_shadows: 1, r_shadowUpdate: 2, r_shadowDistance: 8192, r_shadowResolution: 1024, r_shadowFilter: 1,
            r_dynamicLight: 1, r_dynamicLightUpdate: 0, r_dynamicLightResolution: 64,
            r_cubeReflections: 2, r_cubeReflectionsResolution: 32, r_cubeReflectionsSkybox: 0,
            r_planarReflections: 1, r_planarReflectionsScale: 0.50, r_planarReflectionsSkybox: 1,
            r_parallaxMapping: 0, r_parallaxMapShadows: 0,
            r_bloom: 0, r_bloomIntensity: 0.32, r_vignette: 0, r_movementBlur: 1, r_cameraBlur: 0, r_cameraBlurStrength: 2, r_sunRays: 0,
            r_entityLightNum: 15, r_entityFrameCount: 16
        }
    },
    {
        name: "High", desc: "Recommended",
        accent: "accent3", text: "light1",
        values: {
            r_hdr: 1, r_picmip: 0, r_ext_max_anisotropy: 8, r_depthPrepass: 1, r_3dsky: 1, r_jiggle: 1,
            r_shadows: 1, r_shadowUpdate: 3, r_shadowDistance: 8192, r_shadowResolution: 2048, r_shadowFilter: 1,
            r_dynamicLight: 1, r_dynamicLightUpdate: 1, r_dynamicLightResolution: 64,
            r_cubeReflections: 2, r_cubeReflectionsResolution: 64, r_cubeReflectionsSkybox: 0,
            r_planarReflections: 1, r_planarReflectionsScale: 0.50, r_planarReflectionsSkybox: 1,
            r_parallaxMapping: 0, r_parallaxMapShadows: 0,
            r_bloom: 0, r_bloomIntensity: 0.32, r_vignette: 0, r_movementBlur: 1, r_cameraBlur: 1, r_cameraBlurStrength: 2, r_sunRays: 0,
            r_entityLightNum: 20, r_entityFrameCount: 16
        }
    },
    {
        name: "Very High", desc: "High detail",
        accent: "accent3", text: "light1",
        values: {
            r_hdr: 1, r_picmip: 0, r_ext_max_anisotropy: 16, r_depthPrepass: 1, r_3dsky: 1, r_jiggle: 1,
            r_shadows: 1, r_shadowUpdate: 3, r_shadowDistance: 8192, r_shadowResolution: 2048, r_shadowFilter: 1,
            r_dynamicLight: 1, r_dynamicLightUpdate: 1, r_dynamicLightResolution: 128,
            r_cubeReflections: 2, r_cubeReflectionsResolution: 128, r_cubeReflectionsSkybox: 1,
            r_planarReflections: 1, r_planarReflectionsScale: 1.00, r_planarReflectionsSkybox: 1,
            r_parallaxMapping: 0, r_parallaxMapShadows: 0,
            r_bloom: 1, r_bloomIntensity: 0.48, r_vignette: 0, r_movementBlur: 1, r_cameraBlur: 1, r_cameraBlurStrength: 2, r_sunRays: 1,
            r_entityLightNum: 25, r_entityFrameCount: 32
        }
    },
    {
        name: "Ultra", desc: "Extreme",
        accent: "accent3", text: "light1",
        values: {
            r_hdr: 1, r_picmip: 0, r_ext_max_anisotropy: 16, r_depthPrepass: 1, r_3dsky: 1, r_jiggle: 1,
            r_shadows: 1, r_shadowUpdate: 4, r_shadowDistance: 8192, r_shadowResolution: 2048, r_shadowFilter: 1,
            r_dynamicLight: 2, r_dynamicLightUpdate: 2, r_dynamicLightResolution: 128,
            r_cubeReflections: 3, r_cubeReflectionsResolution: 256, r_cubeReflectionsSkybox: 1,
            r_planarReflections: 1, r_planarReflectionsScale: 1.00, r_planarReflectionsSkybox: 1,
            r_parallaxMapping: 0, r_parallaxMapShadows: 0,
            r_bloom: 1, r_bloomIntensity: 0.48, r_vignette: 1, r_movementBlur: 1, r_cameraBlur: 1, r_cameraBlurStrength: 2, r_sunRays: 1,
            r_entityLightNum: 30, r_entityFrameCount: 64
        }
    },
    {
        name: "Ultra+", desc: "Max quality",
        accent: "accent3", text: "light1",
        values: {
            r_hdr: 1, r_picmip: 0, r_ext_max_anisotropy: 32, r_depthPrepass: 1, r_3dsky: 1, r_jiggle: 1,
            r_shadows: 1, r_shadowUpdate: 4, r_shadowDistance: 8192, r_shadowResolution: 4096, r_shadowFilter: 1,
            r_dynamicLight: 2, r_dynamicLightUpdate: 3, r_dynamicLightResolution: 256,
            r_cubeReflections: 3, r_cubeReflectionsResolution: 512, r_cubeReflectionsSkybox: 1,
            r_planarReflections: 1, r_planarReflectionsScale: 1.00, r_planarReflectionsSkybox: 1,
            r_parallaxMapping: 2, r_parallaxMapShadows: 1,
            r_bloom: 1, r_bloomIntensity: 0.48, r_vignette: 1, r_movementBlur: 1, r_cameraBlur: 1, r_cameraBlurStrength: 2, r_sunRays: 1,
            r_entityLightNum: 35, r_entityFrameCount: 128
        }
    },
    {
        name: "Unreal", desc: "Unreal lags",
        accent: "accent3", text: "light1",
        values: {
            r_hdr: 1, r_picmip: 0, r_ext_max_anisotropy: 32, r_depthPrepass: 1, r_3dsky: 1, r_jiggle: 1,
            r_shadows: 1, r_shadowUpdate: 5, r_shadowDistance: 8192, r_shadowResolution: 4096, r_shadowFilter: 1,
            r_dynamicLight: 2, r_dynamicLightUpdate: 3, r_dynamicLightResolution: 256,
            r_cubeReflections: 4, r_cubeReflectionsResolution: 1024, r_cubeReflectionsSkybox: 1,
            r_planarReflections: 1, r_planarReflectionsScale: 1.00, r_planarReflectionsSkybox: 1,
            r_parallaxMapping: 2, r_parallaxMapShadows: 1,
            r_bloom: 1, r_bloomIntensity: 0.48, r_vignette: 1, r_movementBlur: 1, r_cameraBlur: 1, r_cameraBlurStrength: 2, r_sunRays: 1,
            r_entityLightNum: 38, r_entityFrameCount: 256
        }
    }
];

// Controls shown on the Presets page for fast access (same cvars as on the other pages)
NG.quickCvars = ["r_renderScale", "r_gamma", "r_swapInterval", "r_ext_framebuffer_multisample", "r_shadows", "r_dynamicLight", "r_cubeReflections", "r_planarReflections"];

// ---------------------------------------------------------------------------
// Data helpers
// ---------------------------------------------------------------------------

function NoireGraphics_ForEachItem(callback) {
    for (var s = 0; s < NG.sections.length; s++) {
        var groups = NG.sections[s].groups;
        if (!groups) continue;
        for (var g = 0; g < groups.length; g++) {
            for (var i = 0; i < groups[g].items.length; i++) callback(groups[g].items[i], s);
        }
    }
}

function NoireGraphics_FindItem(cvarName) {
    var found = null;
    NoireGraphics_ForEachItem(function (item) { if (item.cvar === cvarName) found = item; });
    return found;
}

function NoireGraphics_CountItems(section) {
    if (section.preset) return NG.quickCvars.length;
    var n = 0;
    for (var g = 0; g < section.groups.length; g++) n += section.groups[g].items.length;
    return n;
}

function NoireGraphics_DefaultText(item) {
    if (item.type === "check") return item.def ? translation.get("On") : translation.get("Off");
    if (item.type === "spin") return translation.get(item.options[item.def]);
    return String(item.def);
}

function NoireGraphics_Snapshot() {
    var snap = {};
    NoireGraphics_ForEachItem(function (item) {
        if (NG_RequiresApply(item.cvar)) snap[item.cvar] = cvar.string(item.cvar);
    });
    return snap;
}

function NoireGraphics_ValuesEqual(a, b) {
    var sa = String(a);
    var sb = String(b);
    if (sa === sb) return true;
    var na = Number(sa);
    var nb = Number(sb);
    if (sa !== "" && sb !== "" && isFinite(na) && isFinite(nb)) return Math.abs(na - nb) <= 0.0001;
    return false;
}

function NoireGraphics_EffectiveValue(id, cvarName) {
    var c = ctx[id];
    if (Object.prototype.hasOwnProperty.call(c.pendingValues, cvarName)) return c.pendingValues[cvarName];
    if (Object.prototype.hasOwnProperty.call(c.appliedValues, cvarName)) return c.appliedValues[cvarName];
    if (Object.prototype.hasOwnProperty.call(c.liveValues, cvarName)) return c.liveValues[cvarName];
    return cvar.string(cvarName);
}

function NoireGraphics_SafeCommandValue(value) {
    var text = String(value).trim();
    // All Graphics controls are numeric, enum, or resolution values. Reject
    // whitespace, quotes, semicolons and command separators from text fields.
    if (!text || !/^[A-Za-z0-9_.:+-]+$/.test(text)) return null;
    return text;
}

function NoireGraphics_ConsoleSet(cvarName, value, execType) {
    if (!/^[A-Za-z0-9_]+$/.test(cvarName)) return false;
    var safeValue = NoireGraphics_SafeCommandValue(value);
    if (safeValue === null) return false;
    qvm.cmd(qvm.ui, execType, "set " + cvarName + " " + safeValue + "\n");
    return true;
}

function NoireGraphics_SetPendingValue(id, cvarName, value) {
    var c = ctx[id];
    var text = NoireGraphics_SafeCommandValue(value);
    if (text === null) return;

    if (!NG_RequiresApply(cvarName)) {
        var live = Object.prototype.hasOwnProperty.call(c.liveValues, cvarName) ? c.liveValues[cvarName] : cvar.string(cvarName);
        if (!NoireGraphics_ValuesEqual(text, live) && NoireGraphics_ConsoleSet(cvarName, text, EXEC.NOW)) {
            c.liveValues[cvarName] = text;
        }
        return;
    }

    var base = c.snapshot[cvarName];
    if (base !== undefined && NoireGraphics_ValuesEqual(text, base)) delete c.pendingValues[cvarName];
    else c.pendingValues[cvarName] = text;
}

function NoireGraphics_SetControlValue(id, control, value) {
    var text = String(value);
    if (control.type === "check") {
        api.element(id, control.eid, "value", Number(text) > 0 ? 1 : 0);
    } else if (control.type === "slider") {
        var sliderMod = Number(api.element(id, control.eid, "valueMod")) || 1;
        api.element(id, control.eid, "value", Number(text) / sliderMod);
    } else if (control.type === "spin") {
        api.element(id, control.eid, "value", Number(text));
    } else if (control.type === "choice" || control.type === "resolution") {
        var options = control.options || [];
        for (var i = 0; i < options.length; i++) {
            if (String(options[i]) === text) {
                api.element(id, control.eid, "value", i);
                break;
            }
        }
    } else if (control.type === "field") {
        api.element(id, control.eid, "field", text);
        api.element(id, control.eid, "fieldPosition", text.length);
    }
}

function NoireGraphics_ReadControlValue(id, control) {
    var value;
    if (control.type === "field") return String(api.element(id, control.eid, "field"));
    value = Number(api.element(id, control.eid, "value"));

    if (control.type === "check") return value > 0 ? "1" : "0";
    if (control.type === "slider" || control.type === "spin") {
        var valueMod = Number(api.element(id, control.eid, "valueMod")) || 1;
        return String(value * valueMod);
    }
    if (control.type === "choice" || control.type === "resolution") {
        var options = control.options || [];
        var index = Math.round(value);
        return index >= 0 && index < options.length ? String(options[index]) : null;
    }
    return null;
}

function NoireGraphics_CaptureControl(id, control) {
    var value = NoireGraphics_ReadControlValue(id, control);
    if (value !== null && value !== undefined) NoireGraphics_SetPendingValue(id, control.item.cvar, value);
}

function NoireGraphics_CaptureVisibleControls(id) {
    var controls = ctx[id].controls;
    for (var i = 0; i < controls.length; i++) NoireGraphics_CaptureControl(id, controls[i]);
}

function NoireGraphics_CaptureFocusedControl(id) {
    var controls = ctx[id].controls;
    for (var i = 0; i < controls.length; i++) {
        if (ui.itemFocused(id, controls[i].eid)) NoireGraphics_CaptureControl(id, controls[i]);
    }
}

// Wrap text to at most maxLines lines of maxChars characters.
function NoireGraphics_Wrap(text, maxChars, maxLines) {
    var words = String(text || "").split(" ");
    var lines = [];
    var line = "";
    for (var i = 0; i < words.length; i++) {
        var candidate = line.length ? line + " " + words[i] : words[i];
        if (candidate.length > maxChars && line.length) {
            lines.push(line);
            line = words[i];
        } else {
            line = candidate;
        }
    }
    if (line.length) lines.push(line);
    if (lines.length > maxLines) {
        lines = lines.slice(0, maxLines);
        lines[maxLines - 1] = lines[maxLines - 1].replace(/\s+$/, "") + "...";
    }
    while (lines.length < maxLines) lines.push("");
    return lines;
}

// ---------------------------------------------------------------------------
// Small UI builders
// ---------------------------------------------------------------------------

// Static text. Every piece of plain text in this app goes through here.
// Uses ui.label when it exists (assumed signature, same as ui.button:
// windowID, elementID, x, y, w, h, text, style, textColor, scale);
// otherwise falls back to a transparent button without hover effects.
function NoireGraphics_Text(id, eid, x, y, w, h, text, style, scale, textColor) {
    if (typeof ui.label === "function") {
        var l = ui.label(id, eid, x, y, w, h, text, style, textColor, scale);
        api.element(id, l, "colorText", textColor);
        return l;
    }
    var e = ui.button(id, eid, x, y, w, h, text, style, color.empty, scale);
    api.element(id, e, "colorText", textColor);
    api.element(id, e, "hoverStyle", 0);
    api.element(id, e, "hoverColor", -1);
    api.element(id, e, "hoverTextColor", -1);
    api.element(id, e, "baseCorner", 0);
    api.element(id, e, "baseMargin", 0);
    return e;
}

// Flat coloured rectangle (lines, accent bars)
function NoireGraphics_Rect(id, eid, x, y, w, h, background) {
    var e = ui.button(id, eid, x, y, w, h, "", 0, background, 1.00);
    api.element(id, e, "hoverStyle", 0);
    api.element(id, e, "hoverColor", -1);
    api.element(id, e, "hoverTextColor", -1);
    api.element(id, e, "baseCorner", 0);
    return e;
}

function NoireGraphics_NextEID(id) {
    var c = ctx[id];
    if (c.eid >= limits.maxElements) {
        console.log("#ff5noire.graphics: out of element ids");
        return limits.maxElements - 1;
    }
    return c.eid++;
}

function NoireGraphics_Group(id, name, y) {
    var x = NG.CX;
    var title = translation.get(name).toUpperCase();

    // Create title and measure its actual rendered width.
    var titleEID = NoireGraphics_NextEID(id);
    var titleElement = NoireGraphics_Text(id, titleEID, x, y, NG.CW, 20, title, UI.BOLD, 0.62, color.accent4);

    var titleWidth = Number(ui.getTextWidth(id, titleElement)) || 0;
    titleWidth = Math.max(0, Math.min(NG.CW, Math.ceil(titleWidth)));

    // Full-width separator.
    NoireGraphics_Rect(id, NoireGraphics_NextEID(id), x, y + 20, NG.CW, 1, color.transparent32);

    // Accent underline matching the actual title width.
    NoireGraphics_Rect(id, NoireGraphics_NextEID(id), x, y + 19, titleWidth + 2, 2, color.accent3);
}

// One setting row: unbound control with a JS-owned value, stretched across content
function NoireGraphics_Row(id, item, y) {
    var c = ctx[id];
    var x = NG.CX;
    var eid = NoireGraphics_NextEID(id);
    var type = item.type;
    var options = null;
    var i;

    if (type === "resolution" && cvar.string("displaymode.0") === "") type = "field";

    if (type === "check") {
        ui.checkbox(id, eid, x, y, NG.CTRL_W, NG.ROW_H, item.name, UI.BOLD, color.windowItem, NG.FONT, "");
    } else if (type === "slider") {
        ui.slider(id, eid, x, y, NG.CTRL_W, NG.ROW_H, item.name, UI.BOLD, color.windowItem, NG.FONT, "", item.min, item.max, item.mode);
    } else if (type === "spin" || type === "choice") {
        options = item.options;
        ui.spin(id, eid, x, y, NG.CTRL_W, NG.ROW_H, item.name, UI.BOLD, color.windowItem, NG.FONT, "", type === "spin" ? EMODE.NUMBER : EMODE.STRING);
        for (i = 0; i < options.length; i++) api.element(id, eid, "options", options[i], i);
        api.element(id, eid, "optionsCount", options.length);
    } else if (type === "resolution") {
        options = [];
        ui.spin(id, eid, x, y, NG.CTRL_W, NG.ROW_H, item.name, UI.BOLD, color.windowItem, NG.FONT, "", EMODE.STRING);
        for (i = 0; i < 64; i++) {
            var mode = cvar.string("displaymode." + i);
            if (mode === "") break;
            options.push(mode);
            api.element(id, eid, "options", mode, i);
        }
        api.element(id, eid, "optionsCount", options.length);
    } else {
        ui.field(id, eid, x, y, NG.CTRL_W, NG.ROW_H, item.name, UI.BOLD, color.windowItem, NG.FONT, "");
    }

    api.element(id, eid, "baseCorner", 4);
    api.element(id, eid, "hoverColor", -1);
    api.element(id, eid, "hoverTextColor", color.accent3);

    var control = { eid: eid, item: item, type: type, options: options };
    c.controls.push(control);
    NoireGraphics_SetControlValue(id, control, NoireGraphics_EffectiveValue(id, item.cvar));

    return eid;
}

// ---------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------

function NoireGraphics_PageHeader(id, section) {
    NoireGraphics_Text(id, NoireGraphics_NextEID(id), NG.CX, 8, NG.CW - 160, 32,
        translation.get(section.name), UI.BOLD, 1.10, color.accent3);
    NoireGraphics_Text(id, NoireGraphics_NextEID(id), NG.CX + NG.CW - 160, 8, 160, 32,
        NoireGraphics_CountItems(section) + " " + translation.get("settings"), UI.RIGHT, 0.60, color.dark1);
}

function NoireGraphics_BuildSettingsPage(id, section) {
    var y = 52;
    for (var g = 0; g < section.groups.length; g++) {
        var group = section.groups[g];
        NoireGraphics_Group(id, group.name, y);
        y += NG.GROUP_PITCH;
        if (group.note) {
            NoireGraphics_Text(id, NoireGraphics_NextEID(id), NG.CX, y - 4, NG.CW, 14, translation.get(group.note), 0, 0.50, color.dark1);
            y += 14;
        }
        for (var i = 0; i < group.items.length; i++) {
            NoireGraphics_Row(id, group.items[i], y);
            y += NG.ROW_PITCH;
        }
    }
}

function NoireGraphics_BindPreset(id, eid, index) {
    ui.func(id, eid, function () { NoireGraphics_ApplyPreset(id, index); });
}

function NoireGraphics_BuildPresetsPage(id, section) {
    var c = ctx[id];
    var count = NG.presets.length;
    var gap = 8;
    var tileW = (NG.CW - gap * (count - 1)) / count;
    var y = 48;

    NoireGraphics_Group(id, "Graphics presets", y);
    y += NG.GROUP_PITCH;

    c.presetTiles = [];
    for (var i = 0; i < count; i++) {
        var p = NG.presets[i];
        var x = NG.CX + i * (tileW + gap);
        var eid = ui.button(id, NoireGraphics_NextEID(id), x, y, tileW, 54,
            p.name, UI.BOLD | UI.CENTER, color.windowItem, 0.68);
        api.element(id, eid, "baseCorner", 5);
        api.element(id, eid, "baseMargin", 2);
        api.element(id, eid, "colorText", color.light3);
        api.element(id, eid, "hoverColor", color.accent5);
        api.element(id, eid, "hoverTextColor", color.light1);
        NoireGraphics_BindPreset(id, eid, i);
        c.presetTiles.push(eid);

        // One genuine, non-interactive label per preset (not stacked text buttons).
        NoireGraphics_Text(id, NoireGraphics_NextEID(id), x, y + 58, tileW, 16,
            translation.get(p.desc), UI.CENTER, 0.44, color.dark1);
    }

    c.presetStatus = NoireGraphics_Text(id, NoireGraphics_NextEID(id), NG.CX, y + 80,
        NG.CW, 18, "", UI.CENTER | UI.BOLD, 0.65, color.accent4);
    c.activePreset = -2;
    NoireGraphics_RefreshPresetMarks(id);

    y += 110;
    NoireGraphics_Group(id, "Quick settings", y);
    y += NG.GROUP_PITCH;
    for (var q = 0; q < NG.quickCvars.length; q++) {
        var item = NoireGraphics_FindItem(NG.quickCvars[q]);
        if (!item) continue;
        NoireGraphics_Row(id, item, y);
        y += NG.ROW_PITCH;
    }
}

function NoireGraphics_BuildPage(id) {
    var c = ctx[id];
    var section = NG.sections[c.tab];
    c.eid = NG.FIRST_EID;
    c.controls = [];
    c.presetTiles = null;
    c.presetStatus = -1;

    NoireGraphics_PageHeader(id, section);
    if (section.preset) NoireGraphics_BuildPresetsPage(id, section);
    else NoireGraphics_BuildSettingsPage(id, section);

    c.pageEnd = c.eid - 1;
}

function NoireGraphics_Rebuild(id) {
    var c = ctx[id];
    ui.clearWindow(id, NG.FIRST_EID, c.pageEnd);
    NoireGraphics_BuildPage(id);
}

// ---------------------------------------------------------------------------
// Presets / reset / apply
// ---------------------------------------------------------------------------

function NoireGraphics_PresetMatches(id, preset) {
    for (var key in preset.values) {
        var current = NoireGraphics_EffectiveValue(id, key);
        if (!NoireGraphics_ValuesEqual(current, preset.values[key])) return false;
    }
    return true;
}

function NoireGraphics_ActivePreset(id) {
    for (var i = 0; i < NG.presets.length; i++) if (NoireGraphics_PresetMatches(id, NG.presets[i])) return i;
    return -1;
}

function NoireGraphics_RefreshPresetMarks(id) {
    var c = ctx[id];
    if (!c.presetTiles) return;
    var active = NoireGraphics_ActivePreset(id);
    if (active === c.activePreset) return;
    c.activePreset = active;

    for (var i = 0; i < c.presetTiles.length; i++) {
        var selected = i === active;
        api.element(id, c.presetTiles[i], "colorBackground", selected ? color.accent3 : color.windowItem);
        api.element(id, c.presetTiles[i], "colorText", selected ? color.light1 : color.light3);
    }
    if (active >= 0) api.element(id, c.presetStatus, "text", translation.get("Active preset") + ": " + translation.get(NG.presets[active].name));
    else api.element(id, c.presetStatus, "text", translation.get("Custom settings"));
}

function NoireGraphics_ApplyPreset(id, index) {
    var preset = NG.presets[index];
    if (!preset) return;
    NoireGraphics_CaptureVisibleControls(id);
    for (var key in preset.values) NoireGraphics_SetPendingValue(id, key, preset.values[key]);
    ctx[id].rebuild = true;     // rebuild from Update, not inside the click callback
    ctx[id].lastTick = 0;
}

function NoireGraphics_ResetSection(id) {
    var c = ctx[id];
    var all = NG.sections[c.tab].preset === true;
    NoireGraphics_CaptureVisibleControls(id);
    NoireGraphics_ForEachItem(function (item, sectionIndex) {
        if (item.noReset) return;
        if (all || sectionIndex === c.tab) NoireGraphics_SetPendingValue(id, item.cvar, item.def);
    });
    c.rebuild = true;
    c.lastTick = 0;
}

function NoireGraphics_Apply(id) {
    var c = ctx[id];
    NoireGraphics_CaptureVisibleControls(id);
    NoireGraphics_RefreshPending(id);
    if (!c.pendingCount) return;

    var applied = {};
    var commandCount = 0;
    for (var key in c.pendingValues) {
        if (!Object.prototype.hasOwnProperty.call(c.snapshot, key)) continue;
        var value = String(c.pendingValues[key]);
        if (NoireGraphics_ValuesEqual(value, c.snapshot[key])) continue;
        var safeValue = NoireGraphics_SafeCommandValue(value);
        if (safeValue === null) continue;

        // The JS bridge has a per-call argument limit. Queue each setting in
        // its own short command and terminate it explicitly; APPEND preserves
        // FIFO order across consecutive bridge calls.
        qvm.cmd(qvm.ui, EXEC.APPEND, "set " + key + " " + safeValue + ";");
        applied[key] = value;
        commandCount++;
    }

    if (!commandCount) return;
    // Restart is a separate final command, after all staged set commands.
    qvm.cmd(qvm.ui, EXEC.APPEND, "vid_restart;");

    // Advance the UI baseline only after the complete command batch was queued.
    for (var changed in applied) {
        c.snapshot[changed] = applied[changed];
        c.appliedValues[changed] = applied[changed];
        delete c.pendingValues[changed];
    }
    c.pendingCount = -1;
    c.lastTick = 0;
    NoireGraphics_RefreshPending(id);
    c.rebuild = true;
}

function NoireGraphics_RefreshPending(id) {
    var c = ctx[id];
    var n = 0;
    for (var key in c.snapshot) {
        if (Object.prototype.hasOwnProperty.call(c.pendingValues, key) &&
            !NoireGraphics_ValuesEqual(c.pendingValues[key], c.snapshot[key])) n++;
    }
    if (n === c.pendingCount) return;
    c.pendingCount = n;

    if (n > 0) {
        api.element(id, c.applyBtn, "text", translation.get("Apply changes") + " (" + n + ")");
        api.element(id, c.applyBtn, "colorBackground", color.accent3);
        api.element(id, c.applyBtn, "colorText", color.light1);
        api.element(id, c.applyBtn, "hoverColor", color.accent4);
    } else {
        api.element(id, c.applyBtn, "text", translation.get("Nothing to apply"));
        api.element(id, c.applyBtn, "colorBackground", color.windowItem);
        api.element(id, c.applyBtn, "colorText", color.dark1);
        api.element(id, c.applyBtn, "hoverColor", -1);
    }
}

// ---------------------------------------------------------------------------
// Footer (description of the hovered setting)
// ---------------------------------------------------------------------------

function NoireGraphics_SetFooter(id) {
    var c = ctx[id];
    var item = c.hover;
    var title, meta, desc;

    if (!item) {
        title = translation.get("Graphics");
        meta = translation.get("Hover a setting to see what it does");
        desc = "";
    } else {
        title = translation.get(item.name);
        meta = item.cvar + "     " + translation.get("default") + ": " + NoireGraphics_DefaultText(item) + "     " +
            (item.latch ? translation.get("needs vid_restart") : translation.get("applies instantly"));
        desc = translation.get(item.desc);
        if (item.hints) {
            var hintValue = NoireGraphics_EffectiveValue(id, item.cvar);
            var v = parseInt(hintValue, 10);
            if (item.hints[v]) desc += "  >> " + translation.get(item.hints[v]);
        }
    }

    var lines = NoireGraphics_Wrap(desc, NG.WRAP, 4);
    var key = title + "|" + meta + "|" + lines.join("|");
    if (key === c.footerKey) return;
    c.footerKey = key;

    api.element(id, c.footer.title, "text", title);
    api.element(id, c.footer.meta, "text", meta);
    api.element(id, c.footer.meta, "colorText", item && item.latch ? color.accent4 : color.dark1);
    for (var i = 0; i < c.footer.lines.length; i++) api.element(id, c.footer.lines[i], "text", lines[i]);
}

function NoireGraphics_FindHover(id) {
    var controls = ctx[id].controls;
    for (var i = 0; i < controls.length; i++) {
        if (ui.itemFocused(id, controls[i].eid)) return controls[i].item;
    }
    return null;
}

// ---------------------------------------------------------------------------
// Tabs
// ---------------------------------------------------------------------------

function NoireGraphics_BindTab(id, eid, index) {
    ui.func(id, eid, function () { NoireGraphics_SelectTab(id, index); });
}

function NoireGraphics_SelectTab(id, index) {
    var c = ctx[id];
    if (index < 0 || index >= NG.sections.length) return;

    // Capture every visible control before the page is destroyed.
    if (c.controls && c.controls.length) NoireGraphics_CaptureVisibleControls(id);

    for (var i = 0; i < c.tabs.length; i++) {
        var selected = i === index;
        // A quiet selected surface plus a narrow accent marker reads cleaner
        // than filling the entire navigation button with the accent colour.
        api.element(id, c.tabs[i], "colorText", selected ? color.light1 : color.light3);
        api.element(id, c.tabs[i], "colorBackground", selected ? color.windowItem : color.empty);
        if (c.tabAccents && c.tabAccents[i] !== undefined) {
            api.element(id, c.tabAccents[i], "colorBackground", selected ? color.accent3 : color.empty);
        }
    }
    api.window(id, "name", translation.get("Graphics") + " - " + translation.get(NG.sections[index].name));

    ui.clearWindow(id, NG.FIRST_EID, c.pageEnd);
    c.tab = index;
    c.hover = null;
    c.footerKey = "";
    NoireGraphics_BuildPage(id);
    NoireGraphics_SetFooter(id);

    api.element(id, c.resetBtn, "text", translation.get(NG.sections[index].preset ? "Reset all to defaults" : "Reset section"));
}

// ---------------------------------------------------------------------------
// App entry points
// ---------------------------------------------------------------------------

function NoireGraphics_Init(appID) {
    var id = ui.window(-1, app.list[appID].nameid, app.list[appID].name, app.list[appID].icon, 0, NG.W, NG.H, color.white, color.windowHeader, color.window);
    if (!ctx[id]) ctx[id] = {};
    var c = ctx[id];

    c.self = id;
    c.close = ui.windowButton(id, -1, 0, "✕", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, c.close, NoireGraphics_Exit);
    c.minimize = ui.windowButton(id, -1, 1, "−", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, c.minimize, NoireGraphics_Minimize);
    c.pin = ui.windowButton(id, -1, 2, "⚲", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, c.pin, NoireGraphics_Pin);
    c.link = ui.windowButton(id, -1, 3, "⌖", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, c.link, NoireGraphics_Link);
    c.keyboard = ui.windowButton(id, -1, 4, "⌨", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, c.keyboard, NoireGraphics_Keyboard);

    // side panel + sections
    c.sidePanel = ui.button(id, -1, 0, 0, NG.SIDE, NG.H, "", UI.NO_TOP_LEFT | UI.NO_TOP_RIGHT | UI.NO_BOTTOM_RIGHT | UI.NO_BOTTOM_LEFT, color.windowSide, 1.00);
    api.element(id, c.sidePanel, "baseCorner", cvar.int("shell.window.corner"));

    c.tabs = [];
    c.tabAccents = [];
    for (var i = 0; i < NG.sections.length; i++) {
        var tabY = 10 + i * 30;
        var tab = ui.button(id, -1, 10, tabY, NG.SIDE - 20, 26, NG.sections[i].name, UI.BOLD, color.empty, 0.78);
        api.element(id, tab, "baseCorner", 4);
        api.element(id, tab, "baseMargin", 14);
        api.element(id, tab, "colorText", color.light3);
        api.element(id, tab, "hoverStyle", 0);
        api.element(id, tab, "hoverColor", -1);
        api.element(id, tab, "hoverTextColor", color.accent4);
        NoireGraphics_BindTab(id, tab, i);
        c.tabs.push(tab);

        // 3x14px vertical marker: centered in the 26px navigation row.
        // It has the same callback as the row so the marker remains clickable.
        var accent = ui.button(id, -1, 14, tabY + 6, 3, 14, "", 0, color.empty, 1.00);
        api.element(id, accent, "baseCorner", 1);
        api.element(id, accent, "baseMargin", 0);
        api.element(id, accent, "hoverStyle", 0);
        api.element(id, accent, "hoverColor", -1);
        api.element(id, accent, "hoverTextColor", -1);
        NoireGraphics_BindTab(id, accent, i);
        c.tabAccents.push(accent);
    }

    // reset / apply buttons at the bottom of the side panel
    c.resetBtn = ui.button(id, -1, 10, NG.H - 112, NG.SIDE - 20, 26, translation.get("Reset section"), UI.BOLD, color.windowItem, 0.75);
    api.element(id, c.resetBtn, "baseCorner", 4);
    api.element(id, c.resetBtn, "hoverColor", -1);
    api.element(id, c.resetBtn, "hoverTextColor", color.accent3);
    ui.func(id, c.resetBtn, NoireGraphics_ResetSection);

    c.applyBtn = ui.button(id, -1, 10, NG.H - 80, NG.SIDE - 20, 34, translation.get("Nothing to apply"), UI.BOLD, color.windowItem, 0.85);
    api.element(id, c.applyBtn, "baseCorner", 4);
    api.element(id, c.applyBtn, "colorText", color.dark1);
    api.element(id, c.applyBtn, "hoverColor", -1);
    api.element(id, c.applyBtn, "hoverTextColor", -1);
    ui.func(id, c.applyBtn, NoireGraphics_Apply);

    // footer: description of the hovered setting
    var fy = NG.H - NG.FOOTER_H - 10;
    var panel = ui.button(id, -1, NG.CX, fy, NG.CW, NG.FOOTER_H, "", 0, color.windowSide, 1.00);
    api.element(id, panel, "baseCorner", 4);
    api.element(id, panel, "hoverStyle", 0);
    api.element(id, panel, "hoverColor", -1);
    NoireGraphics_Rect(id, -1, NG.CX, fy + 8, 3, NG.FOOTER_H - 16, color.accent3);
    c.footer = { lines: [] };
    c.footer.title = NoireGraphics_Text(id, -1, NG.CX + 14, fy + 6, NG.CW - 24, 18, "", UI.BOLD, 0.80, color.accent3);
    c.footer.meta = NoireGraphics_Text(id, -1, NG.CX + 14, fy + 25, NG.CW - 24, 12, "", 0, 0.52, color.dark1);
    for (var l = 0; l < 4; l++) {
        c.footer.lines.push(NoireGraphics_Text(id, -1, NG.CX + 14, fy + 41 + l * 13, NG.CW - 24, 13, "", 0, 0.58, color.light3));
    }

    c.pendingValues = {};
    c.appliedValues = {};
    c.liveValues = {};
    NoireGraphics_ForEachItem(function (item) {
        if (!NG_RequiresApply(item.cvar) && !Object.prototype.hasOwnProperty.call(c.liveValues, item.cvar)) {
            c.liveValues[item.cvar] = cvar.string(item.cvar);
        }
    });
    c.snapshot = NoireGraphics_Snapshot();
    c.pendingCount = -1;                // forces the first RefreshPending to set the button state
    c.pageEnd = NG.FIRST_EID;
    c.controls = [];
    c.hover = null;
    c.footerKey = "";
    c.lastTick = 0;
    c.rebuild = false;
    c.tab = 0;

    NoireGraphics_SelectTab(id, 0);
    NoireGraphics_RefreshPending(id);
}

function NoireGraphics_Key(key, id) {
}

function NoireGraphics_Call(id, eid, key) {
    var c = ctx[id];
    for (var i = 0; i < c.controls.length; i++) {
        if (c.controls[i].eid === eid) {
            var control = c.controls[i];
            if (key == KEY.MOUSE2) {
                var original = NG_RequiresApply(control.item.cvar) ? c.snapshot[control.item.cvar] :
                    (Object.prototype.hasOwnProperty.call(c.liveValues, control.item.cvar) ? c.liveValues[control.item.cvar] : cvar.string(control.item.cvar));
                NoireGraphics_SetControlValue(id, control, original);
            }
            NoireGraphics_CaptureControl(id, control);
            break;
        }
    }
    if (key == KEY.MOUSE1 || key == KEY.MOUSE2 || key == KEY.ENTER || key == KEY.ESCAPE) c.lastTick = 0;
    NoireGraphics_RefreshPending(id);
    NoireGraphics_RefreshPresetMarks(id);
}

function NoireGraphics_Update(id) {
    var c = ctx[id];
    if (!c) return;

    if (api.window(id, "minimized")) api.element(id, c.minimize, "colorBackground", color.accent3);
    else api.element(id, c.minimize, "colorBackground", color.windowButton);
    if (api.window(id, "pinned")) api.element(id, c.pin, "colorBackground", color.accent3);
    else api.element(id, c.pin, "colorBackground", color.windowButton);
    if (api.window(id, "linked")) api.element(id, c.link, "colorBackground", color.accent3);
    else api.element(id, c.link, "colorBackground", color.windowButton);
    if (api.window(id, "keyboardCapture")) api.element(id, c.keyboard, "colorBackground", color.accent3);
    else api.element(id, c.keyboard, "colorBackground", color.windowButton);

    if (api.window(id, "minimized")) return;

    if (c.rebuild) {
        c.rebuild = false;
        NoireGraphics_Rebuild(id);
    }

    var hovered = NoireGraphics_FindHover(id);
    if (hovered && hovered !== c.hover) {
        c.hover = hovered;
        NoireGraphics_SetFooter(id);
    }

    var now = Date.now();
    if (now - c.lastTick >= 200) {
        c.lastTick = now;
        NoireGraphics_CaptureFocusedControl(id);
        NoireGraphics_RefreshPending(id);
        if (c.hover && c.hover.hints) NoireGraphics_SetFooter(id);     // current option hint can change
        NoireGraphics_RefreshPresetMarks(id);
    }
}

function NoireGraphics_BackgroundUpdate(id) {
}

function NoireGraphics_Shutdown(id) {
}

function NoireGraphics_Exit(id) {
    NoireGraphics_Shutdown(id);
    ui.closeWindow(ctx[id].self);
    delete ctx[id];
}

function NoireGraphics_Minimize(id) {
    if (api.window(id, "minimized")) api.window(id, "minimized", false);
    else api.window(id, "minimized", true);
}

function NoireGraphics_Pin(id) {
    if (api.window(id, "pinned")) api.window(id, "pinned", false);
    else api.window(id, "pinned", true);
}

function NoireGraphics_Link(id) {
    if (api.window(id, "linked")) {
        api.window(id, "linked", false);
    } else {
        ui.teleportWindowToPlayer(id, 128);
        api.window(id, "linked", true);
    }
}

function NoireGraphics_Keyboard(id) {
    if (api.window(id, "keyboardCapture")) api.window(id, "keyboardCapture", false);
    else api.window(id, "keyboardCapture", true);
}

app.register("noire.graphics", "Graphics Studio", NoireGraphics_Init, NoireGraphics_Key, NoireGraphics_Call, NoireGraphics_Update, NoireGraphics_BackgroundUpdate, NoireGraphics_Shutdown);
app.list[app.list.length - 1].icon = "js/apps/noire.settings/appicon";
