  # WarmUpMod


  A Slippi Melee CSS warm-up mod built with the [Modoo](../SlippiCMods) framework.

  <p align="center">
    <img src="mod/screenshot.png" alt="Screenshot" width="900" />
  </p>

  While locked in and searching for a match on the online character select screen(Unranked, Ranked, Direct, or Teams), warm-up **opens automatically**, dropping the player onto a Battlefield-shaped practice area overlaid on the CSS. Pressing **START** toggles warm-up off/on during the search, and connecting to an opponent exits warm-up automatically.

  The mod simulates Battlefield's collision and platform shape without changing scenes. There are no textures, backgrounds, music, or hazards: the stage is flat-shaded and the player's locked-in character is loaded in the middle.

  ## Controls


  | Input | Action |
  | --- | --- |
  | Searching on the online CSS | Open warm-up automatically |
  | START while warming up | Leave warm-up |
  | START while searching (closed) | Re-enter warm-up |
  | Opponent connects | Leave warm-up automatically |

  ## Requirements


  - Slippi Melee 1.02 (GALE01)
  - [Modoo](../SlippiCMods) + devkitPPC (`powerpc-eabi-gcc`) for building
  - [Davoo](../DolphinAgentVision) for automated testing


  **Do not modify code inside `SlippiCMods` or `DolphinAgentVision`.** The mod is self-contained in `mod/` and symlinked into Modoo.


  ## Repository layout


  ```
  mod/
    mod.json          Modoo manifest: hooks, symbols, globals
    src/main.c        Entire mod implementation
  tests/
    user.json         Verified Slippi test account (sensitive; do not share)
    direct_*.json     Direct-mode scenario probes
    direct_warmup_stage.json   Main Direct-mode warm-up scenario
    visual_direct_warmup.json  Earlier visible warm-up scenario
    warmup_ledge_and_plat.json   Pass-through platform drop, shielddrop, right-ledge grab
    warmup_effects_and_items.json  Shield, lasers, shine, FireFox, turnip, parasol, SFX
    warmup_char_switch_and_dynamics.json  Cancel/switch + Marth/Sheik/Zelda dynamics settling
    warmup_roster_row1.json   Row-1 roster load test (9 characters)
    warmup_roster_row2.json   Row-2 roster load test (9 characters)
    warmup_roster_row3.json   Row-3 roster + Zelda/Sheik transform test (8 chars + transform)
    warmup_normal_slippi_load.json  Smoke test booting the normal Slippi netplay build (Ishiiruka)
    warmup_bug2_tether_teleport.json  Link/Samus z-air + Sheik chain + Zelda transform teleport test
    warmup_auto_open_and_ledge.json   Auto-open on Searching, START toggle, ledge walk-off & CliffCatch test
    warmup_bug14_bug15_mem_and_zelda.json  Zelda/Sheik re-entry, Samus missiles, and multi-character effect/heap soak test
    warmup_char_bugs_ftparts.json  Marth/Yoshi/Bowser/Kirby/Link/Young Link ftParts visibility & Yoshi guard/shield-break test
    warmup_issues_16_17_21_26.json  Ganondorf/Fox lighting, missed L-cancel red flash, CSS helper text, spawn landing input delay, and SFX test
    warmup_bug34_post_match_reenter.json  Pre-match warm-up -> real match (`stage_info + 0x6C4`) -> LRAS -> post-match warm-up reload test
    gecko_flash_red_lcancel.txt  Slippi's optional Flash Red on Failed L-Cancel Gecko code (for #27 verification)
    warmup_*.json     Earlier Unranked/CSS test scenarios
  davoo_runs/         Davoo reports, frame captures, and staged test logs
  README.md
  ```

  The source of truth is this repository. Modoo sees it via:

  ```
  ~/Projects/SlippiCMods/mods/warmup-css -> ~/Projects/WarmUpMod/mod
  ```

  ## Build & Install


  Validate and build the Gecko code with Modoo:

  ```sh
  cd ~/Projects/SlippiCMods
  ./modoo validate warmup-css --json
  ./modoo build warmup-css --json
  ```

  This outputs the ready-to-use Gecko code at:

  ```
  ~/Projects/SlippiCMods/build/warmup-css/code.txt
  ```

  To install in Slippi Dolphin, append the contents of `code.txt` under the
  `[Gecko]` section of your `GALE01r2.ini` (or enable the code in Dolphin's Gecko
  Codes tab for Melee 1.02).

  ## Test


  Headless verification (captures frames and logs without a display):

  ```sh
  cd ~/Projects/DolphinAgentVision
  ./davoo run \
    --scenario ~/Projects/WarmUpMod/tests/direct_warmup_stage.json \
    --out ~/Projects/WarmUpMod/davoo_runs/direct_warmup_stage \
    --clean-out --summary --json
  ```

  Visible run on the local display (omit frame capture in visible mode):

  ```sh
  cd ~/Projects/DolphinAgentVision
  ./davoo run \
    --scenario ~/Projects/WarmUpMod/tests/direct_warmup_stage.json \
    --visible --no-xvfb \
    --out ~/Projects/WarmUpMod/davoo_runs/final_visible \
    --clean-out --summary --json
  ```

  ## Implementation


  The mod is implemented with three Modoo C2 hooks:

  | Hook | Address | Purpose |
  | --- | --- | --- |
  | `pad_tick` | `0x80019A20` | Auto-opens warm-up while searching, ticks `mpColl_804D64AC`, handles `START` toggle, and suppresses CSS pad input |
  | `frame_tick` | `0x80375538` (`HSD_StartRender`) | Creates stage/fighter, handles respawn and opponent-connect exit |
  | `render_tail` | `0x803755A8` (`HSD_Init_803755A8`) | Clears depth, draws the flat stage and fighter over the CSS, restores camera |

  Key implementation details:

  - **Battlefield collision (`GrNBa.dat * 0.8`) at `x = 5000`.** The exact 26-vertex,
    23-line closed `MapCollData` from Battlefield (left/right `0x0200` grabbable
    ledges, center floor, three `0x0100` pass-through platforms, `6.0`-unit sloped
    upper ledge walls, underside ceilings, and lower island walls) is stored in
    the published mod state and registered via `mpLibLoad`, with wide stage blast
    zones so warm-up handles respawn cleanly. Before `Ground_801BFFB0()`,
    `warmup_load_stage()` zeros the full `stage_info` struct (`0x748` bytes)
    so trailing post-match pointers (`+0x6A8..+0x6CC`, including `stage_info.x6C4`)
    cannot linger after returning from a real match, and `warmup_init_systems()`
    clears stale particle bank tables (`warmup_clear_ptcl_banks()`) before
    loading common effects. While warm-up is active,
    `warmup_pad_tick` increments `mpColl_804D64AC` (`0x804D64AC`) once per frame so
    `mpCheckFloorRemap` runs cleanly and slow ledge walk-offs never loop on
    `mpLib_8004ED5C`'s `+1.0`-unit floor extension.
  - **`AllM`-backed split private OS heaps (`main_heap` + resettable `char_heap`).**
    Slippi Netplay relocates `lbHeap_80431FA0` via `r2 + disp` at `0x80015C00`
    (`PreloadHeapLookup`), and the online CSS keeps `AllM` (heap `4`) active for
    preloaded fighter files. Pointer checks allow extended MEM1 up to `0x84000000`
    (required on Slippi Ishiiruka, where `ArenaHi` extends to `0x81829800`). The
    mod reserves `WARMUP_DATA_HEAP_SIZE` (`0x300000`) from the top of `AllM` by
    shrinking `h->hi`—falling back to `lbDvd_80017598(4)` + `lbDvd_8001823C()`
    eviction if `AllM` is crowded—so `AllM` compaction never relocates our
    allocations, and `warmup_allm_busy` waits on `preload_persistent_heap == 4` or
    any queued/reading (`entry_state == 1 || 2`) `heap 4`/`5` preload entry. It
    splits the carved region into `main_heap` (`WARMUP_MAIN_HEAP_SIZE = 0x160000`,
    for persistent stage/system/`HSD_ObjAlloc` pools) and `char_heap`
    (`WARMUP_CHAR_HEAP_SIZE = 0x1A0000`, bound to `lbHeap[0].id` during
    `warmup_spawn_fighter_heap` so any synchronous `loadArchive()` fallback `.dat`
    buffers are isolated from `main_heap` and reclaimed cleanly on character
    reset via `OSDestroyHeap`/`OSCreateHeap`). `main_heap` stays alive across
    `START` toggles and CSS sub-overlays (such as Direct Mode `NameEntry`) until
    true CSS scene exit so global `HSD_ObjAllocData` pools never dangle.
  - **Effects, items, SFX, CrowdSFX, and dynamic bones.** `warmup_init_systems`
    initializes `lbRefract_800222A4()`, `lb_8000FCDC()`, `efLib_Init()`, common
    and fighter effect banks (`efAsync_LoadSync(0)` / `0x1F`), `crowdsfx_ptr` /
    `sfx_initCrowdSFX`, items, and character `.ssm` SFX banks via `lbAudioAx`.
    `warmup_frame_tick` ticks `lb_800115F4()` each warm-up frame so wind
    impulses decay naturally, `warmup_deactivate` resets active wind entries via
    `lb_8000FA94()`, frees fighter entities before `warmup_destroy_items` (calling
    `efLib_DestroyAll(g)` before `Item_8026A8EC(g)`), and runs
    `warmup_destroy_effects()` to clean up standalone `EF_Effect` GObjs (`p_link`
    `11..12`), `efLib_ParamTable`, active `HSD_Particle`s (`hsd_804D0908`), and
    active `HSD_Generator`s (`hsd_804D78FC`).
  - **Character switching & cache cleanup.** When returning to idle on the CSS
    after canceling a search (`!warmup_is_searching()`), `warmup_frame_tick`
    resets fighter/effect caches (`ft_800852B0`, `ft_8008549C`, `efAsync_DatEntries`,
    and particle bank tables `hsd_804D0948`..`ptclref_804D0E5C` except common
    banks `0` and `0x1F`), recreates `char_heap`, evicts parsed `AllM` preload
    entries via `lbDvd_80017700(4)`, and triggers `lbDvd_8001823C()` so
    `lbDvd_80018254()` re-queues CSS preloads even when re-selecting the same
    character.
  - **CSS `p_link = 8` isolation.** CSS `HSD_SisLib` text GObjs are initialized on
    `p_link = 8` (`HSD_GOBJ_PLINK_FIGHTER`), which fighter hit/death code scans.
    Non-fighter GObjs and `HSD_SisLib` entries on `p_link = 8` are migrated to
    `p_link = 7` before spawning the fighter.
  - **Overlay rendering and camera isolation.** `render_tail` calls
    `ftParts_800750C8(fp, 0, 0)` on active fighters each frame before drawing (in
    place of normal Melee's `lbShadow` pass, so `x5AC.cleared[0]` resets and
    `ftDrawCommon` reapplies DObj visibility changes), re-aims the CSS `HSD_CObj` at `(5000, 32, 195) -> (5000, 20, 0)` with an off-center
    `HSD_CObjSetFrustum` vertical lens shift (`+0.62` NDC) so the stage sits
    near the bottom while preserving the original camera angle and perspective,
    clears depth only via `HSD_CObjEraseScreen(cobj, 0, 0, 1)`, sets up
    lighting via `HSD_LObjSetupInit`, renders opaque/alpha-tested (`i = 0..1`)
    fighters and items first (`Camera_80031074(1)` on `gx_link` `5..6` for
    Mr. Game & Watch and his 2D items, then `Camera_80031074(0)` on `gx_link`
    `5..8`), draws the semi-transparent Battlefield stage with a 2-pass Z-prepass
    (`GXSetColorUpdate(0)` + `GX_LEQUAL`) and single-blend `GX_EQUAL` alpha pass
    (`GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_NOOP)`),
    re-runs `HSD_LObjSetupInit` and renders XLU (`i = 2`) effects cleanly over the
    stage, and restores the CSS camera via `HSD_CObjSetPerspective` before the
    next frame.
  - **Input isolation & auto-open.** `warmup_pad_tick` tracks `auto_opened` to
    trigger warm-up automatically once searching begins (and resets it when
    search ends/cancels), edge-detects `HSD_PAD_START` on `HSD_PadMasterStatus` so
    users can close and re-open warm-up manually, and zeros `HSD_PadCopyStatus`
    while warm-up is active or activating, leaving `HSD_PadGameStatus` active for
    fighter control.
  - **Fighter lighting & `HSD_ObjAlloc` slot alignment.** CSS sub-overlays
    (`NameEntry` / `Rules`) call `mn_8022F138(1, 8)`, destroying
    `ftCo_8009F4A4()`'s `p_link = 3` light `GObj` (`classifier == 12`).
    `warmup_abandon_if_needed()` clears `lights_ready`, and
    `warmup_ensure_fighter_lights_heap()` calls `ftCo_8009F4A4()` inside
    `main_heap` before spawning so subsequent characters retain proper lighting.
    Additionally, `warmup_reserve_fighter_pairs()` reserves two consecutive
    `(HSD_GObj, Fighter)` pairs (`fp == gobj + 0x60`) in `main_heap`, restoring
    them onto `gobj_alloc_data` / `fighter_alloc_data` right before
    `Player_80031AD0(0)` and reclaiming them in `warmup_destroy_fighter()`,
    keeping Slippi's `$Optional: Flash Red on Failed L-Cancel` (`gobj + 0x564 ==
    fp + 0x504`) working across every character switch.
  - **CSS helper text, spawn input delay, and start/end SFX.**
    `warmup_update_helper_text()` attaches `"Press START to toggle warmup"`
    onto Slippi's `CSSDT_TEXT_STRUCT` (`CSSDT + 0x08`) via `HSD_SisLib_803A6B98`
    at `(70.0, 152.5)` (scale `0.4`, color `0x8E9196FF`, matching `"Press Z to
    cancel"` directly above it) and toggles it visible only while
    `warmup_is_searching()`. Initial warm-up spawn defers `ftLib_EnableAllInput()`
    via `wait_first_land` until `entity0` reaches `ground_or_air == 0`
    (`fp + 0xE0`), while OOB teleports keep input enabled immediately. Warm-up
    start/end play `mainbb` (`0x117`, Bunny Hood pickup) and `mainbc` (`0x118`,
    Bunny Hood dash) via `lbAudioAx_800237A8`.

  ## Status


  - Clean Modoo validation and build (`ok: true`, `errors: []`) outputting `~/Projects/SlippiCMods/build/warmup-css/code.txt`.
  - Verified with Davoo (`Fastmem=False`, `Logger.ini` `Verbosity=4` + `MASTER=True`) across `warmup_bug34_post_match_reenter.json` (`bug34_fix_v1`), `warmup_issues_16_17_21_26.json` (`issues_16_17_21_26_v3`), `warmup_char_bugs_ftparts.json` (`char_bugs_ftparts_v1`), `warmup_bug14_bug15_mem_and_zelda.json` (`bug14_bug15_v2`), `warmup_auto_open_and_ledge.json` (`auto_open_and_ledge_v12`), `warmup_ledge_and_plat.json` (`ledge_and_plat_v7`, `stage_pos_v3`, and `stage_transp_v1`), `warmup_effects_and_items.json` (`effects_and_items_v5` and `effects_transp_v1`), `warmup_bug2_tether_teleport.json` (`bug2_tether_teleport_v2`), `warmup_char_switch_and_dynamics.json` (`char_switch_and_dynamics_v5` and `char_switch_and_dynamics_v6`), the all-26-character suite (`roster_row1_v1`, `roster_row2_v1`, `roster_row3_v2`), and the normal Slippi netplay load test (`tests/warmup_normal_slippi_load.json`, `normal_slippi_load_v7`) with `0` crashes and `0` invalid reads/writes or assertions.

  ## Notes


  - `tests/user.json` contains a verified Slippi test account. Do not print,
    commit, or share its contents.
  - Davoo's `dav-dolphin` target is required; DAV input to `dav-ishiiruka` is
    overwritten by netplay.
  - In visible mode, Davoo does not capture screenshots (`no_dump: true`).
