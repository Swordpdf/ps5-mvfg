# Build native/one/gfx_labels.h from ReVIctory's graphics_menu.rs TEXT_TABLE (GPL-3.0-or-later).
import re, sys, ast
src, out = sys.argv[1], sys.argv[2]
s = open(src, encoding='utf-8').read()
items = {}
for h, txt in re.findall(r'item\(\s*0x([0-9a-fA-F_]+)\s*,\s*b"((?:[^"\\]|\\.)*)"\s*\)', s):
    h = int(h.replace('_', ''), 16)
    t = ast.literal_eval('b"' + txt + '"')
    assert t.endswith(b'\0'), hex(h)
    items[h] = t[:-1].decode('ascii')
dev = re.findall(r'pub const SYNTH_TITLE_DEV: u32 = 0x([0-9a-f_]+)', s)
assert [int(d.replace('_', ''), 16) for d in dev] == [0x71000010], dev   # the Dev title hash the cave uses
# ReVIctory's synthetic titles for four untitled BOOLs (const SYNTH_TITLE_* = 0x7100_00xx, SYNTH_ITEM_* texts); the
# widget filter in the gfxmenu patch gives those rows these hashes
consts = {n: int(v.replace('_', ''), 16) for n, v in re.findall(r'const (SYNTH_(?:TITLE|DESC)_\w+): u32 = 0x([0-9a-f_]+);', s)}
for n, txt in re.findall(r'item\(\s*(SYNTH_(?:TITLE|DESC)_\w+)\s*,\s*b"((?:[^"\\]|\\.)*)"\s*\)', s):
    items[consts[n]] = ast.literal_eval('b"' + txt + '"')[:-1].decode('ascii')
items = {h: t for h, t in items.items() if not 0x71000009 <= h < 0x72000000}   # ReVIctory's Dev Tools toggles: not ported
assert all(h in items for h in range(0x71000001, 0x71000009)), sorted(hex(h) for h in items if h >> 24 == 0x71)
# this port's own: rows ReVIctory hides that stay visible here (the owner's choice, 2026-12-06), with a warning
WARN_MEM = "\n\nWARNING: higher than the console's default can run it out of memory and crash the game."
OWN = {
    0x71000020: "Character Texture Cap", 0x71000021: "The highest texture detail used for characters." + WARN_MEM,
    0x71000022: "Character Prop Texture Cap", 0x71000023: "The highest texture detail used for characters' props and accessories." + WARN_MEM,
    0x71000024: "Texture Streaming Quality", 0x71000025: "How much texture detail is streamed in." + WARN_MEM,
    0x71000026: "Water Reflection Width", 0x71000027: "The water reflection's width in pixels.\n\nWARNING: larger values cost memory and GPU time and can crash the game.",
    # the three rows ReVIctory hides, shown here (owner, 2026-12-08)
    0x7100002a: "UI Overlay", 0x7100002b: "",
    0x7100002c: "Lens Flare Resolution Divider", 0x7100002d: "",
    0x7100002e: "Imposter Quality", 0x7100002f: "",
    0x71000028: "Water Reflection Height", 0x71000029: "The water reflection's height in pixels.\n\nWARNING: larger values cost memory and GPU time and can crash the game.",
}
# three toggles have title / description hashes of their own on PS5 (the filter's row log, console 2026-12-07) that the
# game has no text for - the filter only titles rows without a title, so they get ReVIctory's texts under those hashes
OWN.update({
    0xd6ce6581: items[0x71000001], 0xbe0d49f4: items[0x71000002],   # motionBlur
    0xdaf15de8: items[0x71000007], 0x7be69fcf: items[0x71000008],   # volumetricsRaymarchResolutionUnclamped
    0x5e402366: items[0x71000005], 0xd51762c0: items[0x71000006],   # waterReflectionSSR
})
assert not set(OWN) & set(items)
items.update(OWN)
# this port's own descriptions for every visible row (owner, 2026-12-07: "not always clear what the settings do"),
# replacing ReVIctory's one-liners. What a row does is read from its field's name and the usual meaning of such a setting
# in a renderer: only Soft Shadows / Deep Surface Quality and LOD Scale were tried on the console. Rows that can raise
# video memory use a lot carry WARN_VRAM (WARN_VRAM_ON for switches).
WARN_VRAM = "\n\nWARNING: higher than the console's default uses much more video memory and can crash the game."
WARN_VRAM_ON = "\n\nWARNING: turning this on when the console has it off uses much more video memory and can crash the game."
LATE = " Shadow rows may only take effect after you change Deep Surface Quality once."
DESC = {
    # Graphics tab
    0x07baef5d: "Moves the whole set of graphics settings between the game's Performance and Quality presets. Changing it can overwrite the rows below.",   # graphicsQualityPreset
    0xd9331a9f: "The frame rate dynamic resolution aims for: the game lowers its render resolution when it can't hold this rate. A higher target means a softer image more often.",   # desiredFPS
    0x690e11f7: "Synchronizes frames with the display's refresh. On PS5 this is a number, not on/off, and its exact meaning is unknown: best left at the console's value.",   # vSync
    0xd06f3e3c: "Keeps a third frame buffer so the GPU doesn't wait for the display: steadier frame pacing for slightly more input lag and some extra video memory.",   # tripleBuffered
    0xbc823ad0: "Keeps textures sharp on surfaces seen at a steep angle, like roads and floors in the distance. Higher = sharper, small GPU cost.",   # anisotropicFiltering
    0xda15102a: "PS5 Pro only: the quality preset of PSSR, the upscaler the game uses on the Pro. It sets the render resolution before upscaling:"
                " 1 = Ultra Quality (77%), 2 = Quality (67%), 3 = Balanced (59%, 2240x1260 at 4K), 4 = Performance (50%), 0 = native (100%)."
                " Higher number = faster but softer.\n\nA base PS5 uses the game's TAA at a fixed 2/3 and ignores this row.",   # fsrQuality (read only by PSSR's render size, 0x62e6b90)
    0x0651dd7e: "The soft indirect light that fills shadowed areas and darkens corners and creases (ambient occlusion).",   # ambientLightingQuality
    0x713dc7eb: "Resolution and reach of the sun's shadows: higher = sharper shadows that also keep their detail farther away." + WARN_VRAM,   # directionalShadowQuality
    0x4c716b1d: "Quality of the direct light from the sun, street lamps, headlights and other lights.",   # lightingQuality
    0x1c34418e: "Bounced light: light reflected from walls, the ground and objects onto their surroundings. Higher = more accurate color and brightness indoors and in shade." + WARN_VRAM,   # globalIlluminationQuality
    0x5c7bb3e9: "Detail of characters' strand hair: higher = more and finer strands." + WARN_VRAM,   # hairQuality
    0x2fe9195e: "Resolution of the shadows that street lamps, headlights and other local lights cast." + WARN_VRAM,   # localShadowQuality
    0x104ac344: "Resolution and detail of mirrors, such as bathroom and car mirrors." + WARN_VRAM,   # mirrorQuality
    0x965f44b5: "Amount and detail of particle effects: smoke, sparks, dust, debris and explosions.",   # particleQuality
    0xe8f5471e: "Reflections on shiny surfaces like wet roads, windows and car paint. Higher = sharper and more of them ray-traced." + WARN_VRAM,   # reflectionQuality
    0x4e4c6a04: "How light enters skin, leaves and similar materials and glows back out of them. Higher = softer, more natural-looking skin.",   # subsurfaceScatterQuality
    0x9016bdb5: "Temporal anti-aliasing: smooths jagged and shimmering edges by blending in earlier frames. Lower = crisper but more shimmer, higher = smoother but softer.",   # taa
    0x9e79b35c: "Adds real geometry to surfaces like rocky ground, roads and walls instead of flat textures. Higher = more depth up close, more GPU time.",   # tessellation
    0xf3ad0f6f: "Resolution of the textures across the whole game." + WARN_VRAM,   # textureQuality
    0x3591e44e: "Quality of fog, haze, clouds and light shafts." + WARN_VRAM,   # volumetricsQuality
    0x0026e7f8: "Overall quality of oceans, lakes, rivers and pools.",   # waterQuality
    # Dev tab
    0xce1eb1e5: "How light shines through thin, see-through materials like leaves, curtains and cloth.",   # alphaTransmission (desc = field hash, the filter)
    0x133ddf31: "Lets the GPU run compute work (lighting, effects) alongside drawing. Usually faster: turn it off only to test something.",   # asyncComputeEnabled
    0xcb87dff1: "Detail of the scene copy that ray tracing works on (its BVH). Higher = more objects and finer shapes in ray-traced shadows and reflections." + WARN_VRAM,   # bvhQuality
    0xa16c8c72: "Detailed dents, deformation and damage on vehicles and objects.",   # damageModelsEnabled
    0xdbb50da8: "Amount and draw distance of decals: dirt, cracks, puddles, blood, bullet holes and road markings.",   # decalQuality
    0x0406ae28: "Detail of deep, deformable ground like mud, snow and sand (tracks and footprints). Changing it also applies changed shadow rows: Low + Soft Shadows Low gives the cleanest shadows.",   # deepsurfaceQuality
    0x64b67320: "Small contact shadows from the sun, traced on screen: they fill in fine shadows the shadow maps miss, under ledges and between objects.",   # directionalScreenSpaceShadowQuality
    0xbed60833: "Detail of animal fur and furry clothing.",   # furDisplayQuality
    0xf45efb84: "How much the upscaler sharpens the upscaled image (FSR sharpening in the game's settings). Higher = crisper, but more visible grain and halos around edges."
                "\n\nNo code in the PS5 build was found that reads it: it may have no effect.",   # fsrSharpen
    0xee794b6c: "How far away grass is drawn and how dense it stays in the distance." + WARN_VRAM,   # grassLod
    0x75f80ed6: "Video memory set aside for strand hair. Lower can make hair lose detail." + WARN_VRAM,   # hairGpuMemoryBudget
    0x4cad0abe: "How accurately hair moves with wind and motion. Costs mainly GPU time.",   # hairSimulationQuality
    0x3a79f82a: "How far away objects and buildings, and the shadows they cast, keep their full detail. Higher = less pop-in and more distant detail, more GPU time."
                "\n\nWARNING: above 1.0 (the console's maximum) uses much more video memory and can crash the game.",   # lodScale
    0x8d01bf56: "Smooths the edges of lines and icons on the in-game map.",   # mapMSAA
    0x17ff61df: "How accurately smoke, dust and other particles are lit by the lights around them.",   # particleLightingQuality
    0x58c6a7b7: "Gives flat surfaces like brick, cobblestone and gravel an illusion of depth.",   # POMQuality
    0x8705a3e2: "Ray-traced shadows from the sun: more accurate shadows that are sharp up close and soften with distance. Heavy on the GPU." + LATE + WARN_VRAM,   # rtDirectionalShadows
    0xdbfcd010: "Ray-traced shadows from street lamps, headlights and other local lights. Heavy on the GPU." + LATE + WARN_VRAM,   # rtLocalShadows
    0x513d0a6c: "Ray-traced shadows from distant, low-detail lights." + LATE + WARN_VRAM_ON,   # rtLODLightShadows
    0xf8d9e6c0: "Ray-traced shadows for moving things like characters and vehicles." + LATE + WARN_VRAM_ON,   # rtDynamicShadows
    0xc4631129: "How the render resolution is scaled before it gets upscaled to the screen. Best left at the console's value.",   # scalingMode
    0xd1968c6c: "Resolution of the atmosphere's light scattering: the haze and sky color over distant land." + WARN_VRAM,   # scatteringVolumeQuality
    0x71000004: "The post-process sharpening filter, on or off. Its strength is Sharpen Intensity.",   # sharpenEnabled
    0xd8227d6b: "Strength of the sharpening filter (with Image Sharpening on). Higher = crisper, but more grain and halos.",   # sharpen intensity
    0xaa793d00: "Shadows from cut-out textures: leaves, fences, chain-link and similar." + LATE,   # shadowAlphaShadowQuality
    0x9d5c3548: "Colored shadows through tinted glass and other colored see-through surfaces." + LATE,   # shadowAlphaTintedShadows
    0xaf06fc15: "Shadows cast by grass and low plants." + LATE,   # shadowGrassShadows
    0x29c39892: "Lets shadows stretch farther when the sun is low, at sunrise and sunset." + LATE,   # shadowLongShadows
    0x41f72f8c: "Shadows cast by and onto particle effects like smoke and dust." + LATE,   # shadowParticleShadows
    0xb5203db4: "How shadow edges are softened. Low = sharp, clean edges; higher = softer edges but grainy noise, which frame generation makes worse."
                " Takes effect after you change Deep Surface Quality.",   # shadowSoftShadows
    0x6abac474: "Detail of the ground's shape and surface.",   # terrainQuality
    0xdb358169: "Shadows the landscape casts on itself: hills, cliffs and mountains." + LATE,   # terrainShadowQuality
    0xffeb863e: "Detail and density of trees and their leaves, especially in the distance." + WARN_VRAM,   # treeQuality
    0x24682e0b: "Adds real geometry to tree trunks and bark.",   # treeTessellationEnabled
    0x4cc0bc67: "Moves the distance at which vehicles switch to simpler models." + WARN_VRAM,   # vehicleLodBias
    0x06127053: "How accurately fog and clouds are lit: light shafts and the glow of fog around lamps.",   # volumetricsLightingQuality
    0xd68324f2: "Samples taken through fog and clouds: higher = smoother fog with less noise, more GPU time.",   # volumetricsRaymarchQuality
    0x71000008: "Lets fog and clouds render above their normal resolution limit." + WARN_VRAM_ON,   # volumetricsRaymarchResolutionUnclamped
    0x70a9f115: "How water is lit and how light scatters below its surface.",   # waterLightingQuality
    0x4d14a412: "Quality of reflections on water." + WARN_VRAM,   # waterReflectionQuality
    0x71000006: "Adds reflections of what's on screen (screen-space reflections) to the water's basic reflection.",   # waterReflectionSSR
    0xcf769761: "How things below the water surface are bent and distorted.",   # waterRefractionQuality
    0xa7f09a54: "Detail of water physics: wakes behind boats, ripples around swimmers, splashes.",   # waterSimulationQuality
    0x0e57fd01: "Detail of the wave pattern on open water.",   # waterSurfaceWaveSimQuality
    0x8956da84: "Adds real geometry to the water surface so waves have shape up close.",   # waterTessellationQuality
    0x7444526c: "Shadows of the far-away landscape and buildings, beyond the normal shadow range." + LATE,   # worldHeightShadowQuality
    # the texture caps / streaming and the water reflection size (titled by the filter, kept visible with a warning)
    0x71000021: "The highest texture resolution used for people: faces, skin and clothing." + WARN_VRAM,
    0x71000023: "The highest texture resolution used for what people wear and carry: hats, glasses, bags." + WARN_VRAM,
    0x71000025: "How much texture detail is kept loaded around the camera: higher = sharper textures, sooner." + WARN_VRAM,
    0x7100002b: "Going by its name, switches the game's interface layer (HUD and on-screen text) on or off. Not tested.",
    0x7100002d: "Renders lens flares at a lower resolution: the screen's divided by 2 to this power (0 = full, 1 = half, 2 = a quarter in each direction). Lower = sharper flares, more GPU time."
                "\n\nNo limit here: stay between 0 and 3.",
    0x7100002f: "Quality of imposters: flat stand-ins the game draws for distant buildings and objects instead of their models. Higher = distant objects look closer to the real thing."
                "\n\nThe console lists only one choice for it, so it may not change." + WARN_VRAM,
    0x71000027: "The water reflection's width in pixels." + WARN_VRAM,
    0x71000029: "The water reflection's height in pixels." + WARN_VRAM,
}
# the three switches whose description hash is PS5's own carry a copy of ReVIctory's text (OWN above): the same text
for ps5, synth in ((0xbe0d49f4, 0x71000002), (0x7be69fcf, 0x71000008), (0xd51762c0, 0x71000006)):
    if synth in DESC: DESC[ps5] = DESC[synth]
DESC[0x71000002] = DESC[0xbe0d49f4] = "Blurs the picture with camera and object movement."   # motionBlur
for h, t in DESC.items():
    assert not t.endswith('\n'), hex(h)
    assert h in items or h in (0xce1eb1e5, 0x8705a3e2, 0xdbfcd010, 0x513d0a6c, 0xf8d9e6c0, 0x713dc7eb), hex(h)
items.update(DESC)
# the PS5 build has no FSR: the game's TAA, or PSSR when the console offers it (the selection 0x64b0940); fsrQuality is
# PSSR's quality preset (owner, 2026-12-09)
assert items[0x0b25dfcf] == 'FSR Quality' and items[0x1e97cf85] == 'FSR Sharpening'
items[0x0b25dfcf] = 'PSSR Quality'
items[0x1e97cf85] = 'PSSR Sharpening'
items[0x71000010] = 'Dev'            # the Dev tab's title (this patch's cave uses ReVIctory's synthetic hash)
items[0x9a46cdb1] = 'Graphics'       # the Graphics tab's title: a native label on Xbox, none on PS5 (console, 2026-12-06)
def cstr(t): return '"' + t.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'
L = ['/* gfx_labels.h - generated by native/one/gen_gfx_labels.py, do not edit. English labels for the hidden Graphics and',
     ' * Dev settings tabs (game patch "gfxmenu"): the game keeps their rows but has no text for them. Hash = the label hash',
     " * the game's settings data carries (157 of these are in the PS5 build's data). Text: ReVIctory",
     ' * (crates/victory-loader/src/graphics_menu.rs, GPL-3.0-or-later), which wrote it for the Xbox build; plus the two tab',
     ' * titles, 0x710000 20..2f (this port: texture caps, water reflection size and the three rows ReVIctory hides) and this port\'s own descriptions for every visible row. Sorted by hash. */', '#pragma once', '#include <stdint.h>',
     'struct gfx_label { uint32_t hash; const char *text; };', 'static const struct gfx_label GFX_LABELS[] = {']
for h in sorted(items): L.append(f'    {{0x{h:08x}u, {cstr(items[h])}}},')
L += ['};', f'#define GFX_LABEL_N {len(items)}']
open(out, 'w', newline='\n').write('\n'.join(L) + '\n')
print(len(items), 'labels,', sum(len(t) + 1 for t in items.values()), 'bytes of text')
