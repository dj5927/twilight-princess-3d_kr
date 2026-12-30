# Japan / Korean fan-translation compatibility experiment

This branch tests the Japanese revision-0 GameCube disc (`GZ2J01`) and locally supplied translation patches. It is not a supported release yet. The upstream main branch and the original USA/PAL handling remain unchanged.

## Why this approach

The original 3DS renderer and the companion-screen map, inventory and collection design are retained. The core already identifies Japan by its real disc header and has regional message paths (`Msgjp`, `Fontjp`). Do not change the game ID to USA, replace translated text with English, or regenerate the original game assets from external sources. The conversion uses only the user's own image. Existing 3DS beta packers have not been extended; use the current `data.twilight` format.

The local preflight identified a GameCube Japanese revision 0 image, message encoding 3 (Shift-JIS slots) and BFN font archives. A fan translation may change the glyphs in those slots, so the original font and codes must be kept together; do not blindly convert them to UTF-8 or CP949. The regional save path must stay separate from USA and EUR. The companion screen has its own labels and is not assumed to be Korean merely because the game data is.

## Experimental conversion (local only)

Use the official nodtool or Dolphin to convert an owned RVZ to ISO. Use a separate work/output directory outside the source tree. Do not upload any ISO, RVZ, `data.twilight`, extracted resources, screenshots containing private data, or saves. For host conversion take care to use UTF-8 mode on Windows, especially Korean filenames. Example using a compatible compiler and dependencies:

```sh
python3 -X utf8 -I Tools/3ds/data_twilight.py --iso /path/to/owned-japan.iso --output /path/to/private/data.twilight --work /path/to/private/cache --any-contents
```

Both the host data writer and the image-bank reader must be rebuilt from this branch; the unmodified Forge packaged programs reject Japan. `--any-contents` is an explicit opt-in because the converted bytes are not verified against a known original JP disc. It does not certify a translation or arbitrary modifications as compatible. Keep the actual region/revision, file table, bounded reads, model bank checks and final read-back checks.

## Target comparison

- New 3DS: existing native PICA200 renderer and carefully designed dual screen; verify conversion, launch, fonts, story and save on emulator and real hardware before claiming support. Old 3DS is not a target.
- Duo Lite: Linux ARM64 Dusklight is a better starting point than porting PICA200 renderer directly. Its official 2.0.4 release already accepts Japan and includes a user-confirmed modified-disc warning. The Android dual-screen fork can inform the implementation; the 3DS layout is the reference, not the desktop default. A platform-specific second-display and input bridge is required. The local JP translation still crashed shortly after startup in the stock desktop engine; this is not yet a working Linux port.
- RG DS/Plus: Linux ARM64 does not automatically imply suitable GPU and memory usage. Verify an OpenGL ES renderer, display ownership, game speed, memory and audio on both boards, especially the 1 GB Plus. Do not promise a working PortMaster package until tested.

Upstream references: https://github.com/EstebanPdN/twilight-princess-3d (3DS), https://github.com/TwilitRealm/dusklight (Linux/desktop engine), https://github.com/igawa6/dusklight (Android dual screen). No new firmware, public ROM or packaged game data is part of this branch.

## Validation status (2026-12-30, experimental v1.2)

- Japan/region/revision/short input tests passed, as did native disc bounds tests.
- The local modified Japan disc completed model preparation, image banks, data packaging and the runtime-reader full read-back checks. This verifies the conversion, not all content or gameplay.
- The v1.2 native `.3dsx` was rebuilt using devkitARM GCC 15.2 and Citro3D 1.7.1. The memory budget and link-time checks passed after the global C-linkage correction for `duskNativeLoadLockstep`.
- Azahar 2127.1.1, New 3DS mode: normal title boot, direct Ordon Village entry, menu open/close, Korean equipment/item text visually verified, native lower-screen map displayed alongside the top gameplay screen; developer-frame exit completed with code 0. The normal start-to-new-save flow, NPC text across the game, long play, real New 3DS/New 2DS XL speed and save persistence remain unverified. This is not a claim that all Japan patches work.
- The local test SD folder uses `3ds/zeldatp/zeldatp.3dsx` (Homebrew Launcher) and the user's separately converted `data.twilight`; no test automation files or game data are included in this source branch. Back up any existing saves before testing.

The source-only branch keeps the v1.2 companion layout unchanged. Further work on a native Linux dual-screen implementation is separate; no RG DS or Duo firmware was modified.

## Lower-screen Korean font follow-up

The Japanese JUTCacheFont keeps GLY1 headers in main RAM and glyph sheets in ARAM. The original companion read beyond the headers and rendered blank labels. The correction reads the bounded I4 payload from ARAM into immutable painter-owned data, uses the original BFN character map and width table, and decodes complete Shift-JIS slots rather than converting the fan translation. The final out-of-range glyph advertised by this particular BFN is skipped. Western-disc text handling is retained.

For the port's own 49 labels, the optional `sdmc:/3ds/zeldatp/kr-companion.txt` marker selects Korean on the Japanese-disc branch only. The first revision used NanumGothic Bold; the intermediate polished revision used Galmuri11 Bold BDF; the current revision uses native Galmuri7 and Galmuri11 regular BDF (SIL OFL 1.1; license and pinned source in the generator). They are stored separately from original BFN data and cannot collide with normal Shift-JIS pairs. The game disc's translated glyphs are never packaged in this source repository. To regenerate, run `python Tools/3ds/generate_kr_companion_font.py --font8 /path/to/Galmuri7.bdf --font12 /path/to/Galmuri11.bdf` (standard library only).

Validation: devkitARM native link and shared-state audit passed; host synthetic test passed I4 pixel decoding, two-byte slots, label lookup and glyph-safe truncation. Azahar 2127.1.1 loaded 2701 of 2702 advertised glyphs, entered F_SP103 room 0, rendered Korean Collection/Map/Items/Reset tabs and normal map in the dual-screen screenshot, and exited normally. Existing converted data is unchanged. Dynamic item descriptions and every story scene have not been individually checked; real New 3DS performance, audio, saves and long-duration use remain unverified.

### Readability pass

The first Korean screenshot used the original 8px label height and the downsampled outline font was fuzzy. The new 12px primary labels use exact doubled BDF pixels (no fractional resampling); shared tab baseline and centered map/reset buttons preserve the original layout and touch targets. Inactive labels use higher contrast. The native-size synthetic check verifies a 22x11 ink box centered on the 320x240 panel, with only black/white pixels. Korean body text retains the existing layout, and original two-byte dialog slots are not remapped.

### Original-size tiers and upper-screen investigation

Restore the original 8px lower tabs and secondary buttons using Galmuri7; 12px text uses regular Galmuri11. All 109 required Hangul glyphs exist in both pinned BDFs. Their 8x8 or 12x12 masks are expanded exactly 3x or 2x into the 24x24 internal cell. Synthetic checks verify both native sizes have only black/white pixel coverage and centered bounds; tab positions and touch targets remain unchanged.

The upper game uses the owner-supplied 24x24 I4 BFN with a patched two-byte glyph map. The native J2D font batch used linear min/mag sampling. Optional local markers permit font-only A/B comparison: `font-nearest.txt` selects nearest sampling, `font-area.txt` enables a 24-to-12 area-coverage experiment for a mutable 24x24 I4 cache page; both together test prefiltred nearest. No source game glyphs are embedded or remapped. These experiments leave the default linear rendering unchanged.

The four actual 400x240 frame-1000 captures in the same Ordon collection menu show the trade-off: nearest makes edges sharp but drops strokes; area+linear softens the small description further; area+nearest does not reliably recover readability. The default remains linear. A subsequent improvement should address the native physical size of the smallest text boxes and their line wrapping, rather than replacing a font whose patch-specific character mapping is not available. No claim of a solved upper-screen typography issue is made.

### Korean glyph alignment follow-up

The lower-screen Galmuri bitmap converter now respects the BDF horizontal and vertical bearings (`BBX`) and fixed advance (`DWIDTH`). The 7/11-pixel ink is placed on a common baseline inside each 8/12-pixel cell; short Hangul (e.g. U+ADF8 and U+B3C4) retains its original one-pixel vertical bearing rather than being independently centered. Narrow glyphs keep their original pen origin. The host renderer test checks the top row, bottom row and pen grid for MAP and ITEMS at both physical sizes. No upper-screen source font or original game assets were changed.

### Latin/numeric consistency and collection description contrast

Korean companion mode now uses the same Galmuri7/11 BDF tiers for all 95 printable ASCII characters, including digits, letters, spaces and punctuation. The generator respects each character's real advance and bearings, including a one-pixel descender overflow for Galmuri11. The width, clipping, cache and raster checks use the same tier. The original JP two-byte slots and non-Korean mode are unaffected. Both sizes passed native-pixel raster tests for all ASCII characters (190 cases).

The top collection description used white vertex colours but a muted authored TEV intensity ramp (foreground RGB 122/119/100, shadow black). Merely changing vertex colours did not improve its rendered contrast. In Korean companion mode, the existing two-pane description now uses a constant white foreground and dark shadow RGB with glyph intensity applied only to coverage. This preserves the source message encoding, font, text placement, and the game menu's fade. The same 400x240 Azahar frame showed foreground peak grayscale brightness rising from 130 to 255 and the crop's 95th percentile from 99.7 to 201.3; the description is visibly clearer without scaling the text. Native build and normal emulated game shutdown passed. Only the collection description is modified, not every in-game dialog. Physical 3DS validation is still needed.

## KR trial distribution

The independent offline Windows converter and separate New 3DS CIA/3DSX packaging scripts are in [Tools/converter/kr_windows](../Tools/converter/kr_windows). The CIA uses the same native ELF as the tested 3DSX, with its own homebrew title ID 000400000D592700 (internal title version 1.0.1). No RomFS, ROM, converted data, DSP firmware or original banner music is included. A user must supply a compatible owned Korean-patched GZ2J01 revision-0 GameCube ISO/RVZ; the Windows package creates and checks data.twilight locally. Copy the included kr-companion.txt and generated data.twilight to /3ds/zeldatp on the SD card. This is an experimental release, not proof of full game compatibility or physical installation.
