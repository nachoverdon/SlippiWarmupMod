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
    gecko_flash_red_lcancel.txt  Slippi's optional Flash Red on Failed L-Cancel Gecko code (for #17 verification)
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

  ## Todo


  These are either tasks we have to do or possible changes/features that we thought about and might or might not implement in the future.

  ~~Strikethrough~~ means discarded, not implementing.

  ### Bugs


  - [ ] **#30 BUG (?)**: Perspective looks different with different configurations: Widescreen gecko, dolphins fullscreen 73:60, 4:3, etc...

  ### Changes & UX


  - [ ] **#18 CHANGE** Scale the stage (and character) down?
  - [ ] ~~**#19 CHANGE** Just load Battlefield as it is? (without background)~~
  - [ ] **#28 CHANGE** Override D-pad controls to avoid showing Chat while warmup is active.
  - [ ] **#32 CHANGE** Available even without search? (With another input or with visual UI button)

  ### Features


  - [ ] **#22 FEATURE** Add damage calculation/knockback? Makes sense for Link/ylink bomb tricks, peach bomb, maybe. Roy neutralb, pichu electric moves... do these have a use?
  - [ ] **#23 FEATURE** Eggsercise? Spawn first egg on D-pad up. Despawn sandbag from #25 if implemented.
  - [ ] **#25 FEATURE** Add sandbag. Spawn on D-pad down. Despawn eggs from #23 if implemented.
  - [ ] ~~**#27 FEATURE** Replace sound effects: "Training Mode" (`nr_select02`) sound on warmup start and Game! (`nr_name25`) on end sound effects, only when the warmup finishes by connecting to an opponent.~~
  - [ ] **#31 FEATURE** Being able to hit the hand cursor. Hitting it several times loads Crazy Hand.
  - [ ] **#33 FEATURE** Add shadows

  ### Testing / Tooling


  - [ ] **#20 COMODITY Connection transition multi-instance tests:** Add a multi-instance test scenario covering what happens on opponent connection while warming up across **Unranked**, **Ranked**, **Direct**, and **Teams**, using Davoo's local matchmaking instead of Slippi servers.

  ## Done


  All completed items below have been verified headless via Davoo with `Fastmem=False` and verbose `MASTER=True` logging:

  ### Core Systems & Visuals


  - [x] **Ledges and pass-through platforms:** Added `0x0200` (`LINE_FLAG_LEDGE`) outer floor segments linked to `CollLine_RightWall`/`CollLine_LeftWall` walls and `0x0100` (`LINE_FLAG_PLATFORM`) soft platforms. Verified landing, drop-through, Axe shielddrop, and right-ledge grab in `tests/warmup_ledge_and_plat.json` (`davoo_runs/ledge_and_plat_v7`, `0` log errors).
  - [x] **Effects, items, and sounds:** Added `lbRefract_800222A4`, `efAsync_LoadSync(0x1F)`, `gx_link` `7..8` rendering, `.ssm` SFX bank loading, `crowdsfx_ptr` / `sfx_initCrowdSFX` initialization, and fighter-before-item teardown order. Verified shield bubble, Fox lasers/shine/FireFox, and Peach turnip/parasol cleanly in `tests/warmup_effects_and_items.json` (`davoo_runs/effects_and_items_v5`, `0` log errors).
  - [x] **Character switching crash:** Kept the `AllM` `h->hi` private heap and system allocations alive across CSS sub-overlays (`NameEntry`) and evicted parsed `AllM` entries via `lbDvd_80017700(4)` once search cancels. Verified canceling search and switching fighters across `effects_and_items_v5`, `char_switch_and_dynamics_v5`, and all three roster suites with `0` log errors.
  - [x] **Full-roster coverage:** Added `tests/warmup_roster_row1.json`, `tests/warmup_roster_row2.json`, and `tests/warmup_roster_row3.json` covering all 26 playable characters (including Ice Climbers Popo/Nana, Sheik/Zelda Down-B transform, and Mr. Game & Watch via the `Camera_80031074(1)` 2D render pass in `warmup_render_tail`). Verified `0` crashes and `0` invalid reads/writes across `roster_row1_v1`, `roster_row2_v1`, and `roster_row3_v2`.
  - [x] **Dynamic bone physics (cape/hair) settling:** Added per-frame `lb_800115F4()` wind updates during warm-up and `lb_8000FA94()` reset on deactivate. Verified Marth Neutral-B cape and Sheik Down-B / Zelda Up-B hair decay and settle naturally across paired still frames in `tests/warmup_char_switch_and_dynamics.json` (`davoo_runs/char_switch_and_dynamics_v5`, `0` log errors).
  - [x] **Normal Slippi Ishiiruka extended-MEM1 boot & load:** Widened `warmup_valid_ptr` to `< 0x84000000u` so Slippi Ishiiruka's `ArenaHi = 0x81829800` `AllM` heap is accepted (plus `lbDvd_80017598(4)` eviction fallback and `preload_persistent_heap == 4`), and added `tests/warmup_normal_slippi_load.json` (`davoo_runs/normal_slippi_load_v4`, `0` log errors).
  - [x] **Stage & platform visuals:** Rendered the stage and platforms semi-transparently using a 2-pass depth prepass (`GX_LEQUAL` with `GXSetColorUpdate(0)`) + single-blend `GX_EQUAL` alpha pass ordered between opaque (`i = 0..1`) and XLU (`i = 2`) passes, keeping CSS elements readable underneath with zero double-blending seams (`davoo_runs/stage_transp_v1`, `davoo_runs/effects_transp_v1`, `0` log errors).
  - [x] **Stage positioning:** Moved the warm-up stage closer to the bottom of the screen while preserving the original camera angle and perspective (`(5000, 32, 195) -> (5000, 20, 0)`) using an off-center `HSD_CObjSetFrustum` vertical lens shift (`+0.62` NDC) and `HSD_CObjSetPerspective` restoration (`davoo_runs/stage_pos_v3`, `0` log errors).
  - [x] **Open automatically on Searching...:** Added `auto_opened` tracking in `warmup_pad_tick()` so warm-up activates automatically once matchmaking search begins (including returning from Direct Mode `NameEntry`), stays closed if dismissed with `START` (allowing manual `START` re-open), and resets when search ends or cancels. Verified initial auto-open, `START` close/re-open, and post-cancel re-search auto-open in `tests/warmup_auto_open_and_ledge.json` (`davoo_runs/auto_open_and_ledge_v7`, `0` log errors).

  ### Bugs


  - [x] **BUG #1 (HIGH PRIORITY):** Incremented `mpColl_804D64AC` (`0x804D64AC`) per active frame in `warmup_pad_tick()` (fixing the missing `Ground_801C1CD0` frame tick that forced `mpCheckFloor` / `mpLib_8004ED5C` to extend floors `+1.0` unit past ledges and snap slow-walking fighters back onto `Wait`/`Teeter` in a loop), and replaced the simplified 12-vert / 8-line box with real Battlefield's exact 26-vert / 23-line closed `MapCollData` (`GrNBa.dat * 0.8`: `6.0`-unit sloped upper ledge walls, underside ceilings, and lower island geometry). Verified clean right-ledge walk-off (`ms=29` `Fall` with `dx=0.81/f`), clean left-ledge `Ottotto`/`OttottoWait` teeter (`ms=245/246`) and push-off (`dx=0.30/f` -> `Fall`), platform drop, and `CliffCatch`/`CliffWait` (`ms=252/253`) ledge grab in `tests/warmup_auto_open_and_ledge.json` (`davoo_runs/auto_open_and_ledge_v7`, `0` log errors).
  - [x] **BUG #2 (HIGH PRIORITY):** Tether/chain/rope items (`Link`/`Young Link`/`Samus` Z-air, `Sheik` Side-B chain, `Ice Climbers` Up-B rope) are freed by calling `ftCo_800D331C(entity)` (which triggers `death2_cb`/`death3_cb`/`death1_cb`), and out-of-bounds deaths now teleport the active fighter back to center stage `(5000, 0, 0)` via `Fighter_Spawn` + `ftCommon_8007D92C` instead of destroying/respawning (also calls `ftCo_800D331C` on warm-up exit). Verified Link Z-air death -> Samus Z-air death -> Sheik Side-B chain death -> Zelda transform preservation cleanly in `tests/warmup_bug2_tether_teleport.json` (`davoo_runs/bug2_tether_teleport_v2`, `0` log errors).
  - [x] **BUG #14 (HIGH PRIORITY):** Fixed the Zelda/Sheik warm-up re-entry crash (`assertion "adr" failed in memory.c` on `PlZdNr.dat`): `warmup_release_parsed_allm_entries()` now calls `lbDvd_8001823C()` after `lbDvd_80017700(4)` so CSS re-preloads into `AllM` even on the same character, `warmup_allm_busy()` waits for queued (`entry_state == 1`) as well as reading (`entry_state == 2`) `heap 4`/`5` preloads, and `char_heap` isolation prevents any fallback `loadArchive()` allocations from leaking. Verified repeated Zelda/Sheik enter -> transform -> cancel -> unselect/reselect -> re-enter cleanly in `tests/warmup_bug14_bug15_mem_and_zelda.json` (`davoo_runs/bug14_bug15_v1`, `0` log errors).
  - [x] **BUGS #15 (HIGH PRIORITY):** Fixed the character-switch `main_heap` leak and lingering effect teardown: un-preloaded `loadArchive()` fallbacks (`lbHeap_80015BD0(0, size)`) now allocate inside a separate resettable `char_heap` (`WARMUP_CHAR_HEAP_SIZE = 0x1A0000`) that is destroyed and recreated via `OSDestroyHeap`/`OSCreateHeap` in `warmup_reset_character_caches()` alongside clearing `efAsync_DatEntries` and particle bank tables (`hsd_804D0948`..`ptclref_804D0E5C`, preserving banks `0`/`0x1F`), while `warmup_deactivate()` destroys all item effects (`efLib_DestroyAll` before `Item_8026A8EC`), standalone `EF_Effect` GObjs (`p_link` `11..12`), `efLib_ParamTable` slots, active `HSD_Particle`s (`hsd_804D0908`), and active `HSD_Generator`s (`hsd_804D78FC`). Verified across 7 consecutive character switches with heavy effects/items (Zelda/Sheik x3, Samus missiles/bombs, Link items, Peach turnip/parasol, Fox lasers/shine/FireFox) in `tests/warmup_bug14_bug15_mem_and_zelda.json` (`davoo_runs/bug14_bug15_v1`, `0` log errors).
  - [x] BUG #16 Only the first selected character has proper lighting, but subsequentially selected characters should have it too. Most notably on Ganondorf's Neutral B. CSS `NameEntry` (`mn_8022F138(1, 8)`) destroyed `ftCo_8009F4A4()`'s `p_link = 3` light `GObj`; `warmup_ensure_fighter_lights_heap()` now recreates it inside `main_heap` after sub-overlays. Verified matching Ganondorf idle brightness (`19289` vs `19234` bright px) and Neutral-B purple lighting across Character 1 -> Fox -> Character 3 (`davoo_runs/issues_16_17_21_26_v1`, `0` log errors).
  - [x] BUG #17 Only the first selected character has the red flash on missed l-cancel (if gecko code is activated), but subsequentially selected characters should have it too. Seems related to lighting bug. Slippi's `$Optional: Flash Red on Failed L-Cancel` indexes `ColorOverlay` from `Fighter_GObj*` assuming `fp == gobj + 0x60`; `warmup_reserve_fighter_pairs()` now holds two consecutive `(HSD_GObj, Fighter)` pairs off the free lists and restores/reclaims them around each fighter spawn/destroy. Verified `fp - gobj == 0x60` (`0x81563840 - 0x815637e0`) across Character 1, 2, and 3 plus missed L-cancel `ColorOverlay` `0x91` red flash on Character 2 (`davoo_runs/issues_16_17_21_26_v1`, `0` log errors).
  - [x] **#34 BUG (HIGH PRIORITY):** Game froze/crashed when re-entering warm-up after returning from a real match (`Invalid read ..., PC = 0x801c213c` / `0x801c2140` / `0x801c2144`). Real matches populate `stage_info + 0x6A8..+0x6CC` (including `stage_info + 0x6C4`, stage light descriptor) and free the stage heap on match exit without clearing those tail fields, whereas `Ground_801BFFB0()` only zeros `stage_info` up to `0x6A4`; `warmup_init_systems()` -> `ftCo_8009F4A4()` -> `Ground_801C49B4()` then dereferenced freed `stage_info + 0x6C4` inside `Ground_801C20E0()`. Fixed by zeroing all `0x748` bytes of `stage_info` (`gecko_memset(stage_info, 0, WARMUP_STAGE_INFO_SIZE)`) before `Ground_801BFFB0()` and clearing stale particle bank pointers via `warmup_clear_ptcl_banks()` inside `warmup_init_systems()`. Reproduced the crash in `davoo_runs/bug34_repro_v2` and verified cleanly fixed in `tests/warmup_bug34_post_match_reenter.json` (`davoo_runs/bug34_fix_v1`, `0` crashes, `0` log errors).

  #### Character bugs (#3–#13)


  There seems to be several bugs about the same topic; not properly resetting props/models/things after certain actions or animations. Maybe there's a way to fix them all at once.

  **Fix & verification:**

  - **Shared root cause for #3 (Marth), #4 (Young Link), #5 (Link), #10 (Bowser), #11 (Kirby), and #12 (Yoshi):**
    - `Fighter_ChangeMotionState` calls `ftParts_80074A8C(gobj)` and item pickup/drop (`ftlink.c` / `ftclink.c`) calls `ftParts_80074A4C(gobj, model_idx, val)`. Neither function calls `ftParts_80074D7C(&fp->x5AC, 0, &fp->dobj_list)`, leaving `fp->x5AC.cleared[0] == 1` (stale), so `ftParts_80074B6C` skips reapplying `DObj` visibility flags from `fp->x5F4_arr[i].idx` unless `ftParts_80074B0C` is called with a different `val != idx`.
    - In normal Melee, `lbShadow` resets `x5AC.cleared[0]` every frame via `ftDrawCommon_80081200()` / `ftDrawCommon_80081168()` (`ftParts_800750C8(fp, 0, 0)`). Because warm-up has no `lbShadow` pass, hidden or swapped model parts remain stuck (Marth's sword after `GuardOn` -> `Guard`/`GuardOff`, Link/Young Link's shield on back after dropping a bomb, Bowser's tucked head/limbs after double-jump or air-dodge cancel, Kirby's open mouth after nair, and Yoshi's egg visual after `GuardOff`/shield break—where `ftYs_Init_8012BE3C` calls `ftParts_80074B0C(gobj, 0, 0)` after `ftParts_80074A8C` already reset `idx = 0`, skipping the refresh).
    - **Implemented fix:** `warmup_render_tail()` now calls `ftParts_800750C8(entity->user_data, 0, 0)` on active non-sleeping slot-0 entities (`i = 0..1`) each frame before rendering. Verified in `tests/warmup_char_bugs_ftparts.json` (`davoo_runs/char_bugs_ftparts_v1`, `0` log errors), including Yoshi exiting the egg and moving (`Walk`/`Dash`/`Run`/`JumpAerial`, `x: 5000.0 -> 5051.85`) after shield release as well as recovering cleanly out of the egg after shield break.
  - **Other character bugs (separate causes):**
    - **#6 (Samus):** Confirmed vanilla Melee's Samus Bomb Jump (`ftSs_Init_80128944` -> `ftSs_Init_80128B1C`); verified in `davoo_runs/bug14_bug15_v2` (`03_samus_missiles`) that no morph-ball visual persists.
    - **#7 (Samus Side-B missile crash) & #8 (Zelda/Sheik Pikachu portrait texture glitch):** Resolved by **#14/#15** (`char_heap` isolation, `AllM` preload wait/eviction, and `EF_Effect`/`HSD_Particle`/`HSD_Generator` cleanup); re-verified in `davoo_runs/bug14_bug15_v2` (`03_samus_missiles`, `05_css_portraits_clean`, `0` log errors).
    - **#13 (Ness Neutral-B):** Confirmed vanilla Melee behavior (`itnesspkflash.c` `itNesspkflash_UnkMotion0_Coll`: floor/wall contact transitions to fizzle `Motion 2` with SFX `0x86`; explosion only spawns in `Motion 1` on button release or lifetime expiry).

  - [x] Marth:
      - [x] **BUG #3 VISUAL** Sword shouldn't disappear when he shields but does. Fixed by `ftParts_800750C8(fp, 0, 0)` (`davoo_runs/char_bugs_ftparts_v1`, `01_marth_idle`..`03_marth_post_guard`).
  - [x] Young Link:
      - [x] **BUG #4 VISUAL**: Shield shouldn't stay on his back after he z-drops a bomb. Fixed by `ftParts_800750C8(fp, 0, 0)` (`davoo_runs/char_bugs_ftparts_v1`, `12_ylink_post_zdrop`).
  - [x] Link:
      - [x] **BUG #5 VISUAL**: Shield shouldn't stay on his back after he z-drops a bomb. Same as Young Link bug. Fixed by `ftParts_800750C8(fp, 0, 0)` (`davoo_runs/char_bugs_ftparts_v1`, `11_link_post_zdrop`).
  - [x] Samus:
      - [x] **BUG #6 BEHAVIOUR**: Standing on top of a down-b mine puts Samus into a weird animation for a few frames. Confirmed vanilla Melee Bomb Jump (`ftSs_Init_80128944` -> `ftSs_Init_80128B1C`); no stuck morph-ball visual (`davoo_runs/bug14_bug15_v2`, `03_samus_missiles`).
      - [x] **BUG #7 CRASHES **: Side-b missile crashes the game when hitting the edges of the screen. Fixed by #15 (`char_heap` isolation + effect/item cleanup); verified with repeated off-screen missiles in `davoo_runs/bug14_bug15_v2` (`03_samus_missiles`, `0` crashes, `0` log errors).
  - [x] Zelda/Sheik:
      - [x] **BUG #8 VISUAL** Glitch happened where Pikachu's portrait was replaced with a messedup textures. Fixed by #14/#15; verified clean CSS portraits across repeated Zelda/Sheik transforms, needles, and re-entries in `davoo_runs/bug14_bug15_v2` (`05_css_portraits_clean`).
      - [x] **BUG #9 BEHAVIOUR ** If you start the warmup as Sheik, and change to Zelda and die, you'll respawn as Sheik instead of as Zelda. Fixed by center-stage teleport (`davoo_runs/bug2_tether_teleport_v2`, `04_zelda_transform_kept`).
  - [x] Bowser:
      - [x] **BUG #10 VISUAL**: Changing to another animation during the first few frames of his double jump (while he's hiding his head and limbs) or air dodging keeps him in that stage until he does another moves that shows them after the animation finishes or respawns. Fixed by `ftParts_800750C8(fp, 0, 0)` (`davoo_runs/char_bugs_ftparts_v1`, `09_bowser_post_djump_airdodge`).
  - [x] Kirby:
      - [x] **BUG #11 VISUAL**: Mouth remains open after nair or other animations until other move or respawn resets it. Fixed by `ftParts_800750C8(fp, 0, 0)` (`davoo_runs/char_bugs_ftparts_v1`, `10_kirby_post_nair`).
  - [x] Yoshi:
      - [x] **BUG #12 BEHAVIOUR (HIGH PRIORITY)**: Shielding keeps Yoshi as an egg until he rolls and is not able to move. Breaking shield keeps him as an egg but allows him to move around. Fixed by `ftParts_800750C8(fp, 0, 0)`; verified clean egg exit, movement (`Walk`/`Dash`/`Run`/`JumpAerial`), and shield-break recovery in `davoo_runs/char_bugs_ftparts_v1` (`04_yoshi_idle`..`08_yoshi_post_shield_break`).
  - [x] Ness:
      - [x] **BUG #13 VISUAL**: Neutral-B doesn't show explosion when it ends by touching the floor. Confirmed vanilla Melee behavior (`itnesspkflash.c`: floor/wall contact fizzles via `Motion 2` with SFX `0x86`).

  ### Changes & Features


  - [x] **FEATURE #21** Helper text on screen "Press START to toggle warmup" (only when character is selected and searching). Use same font, color and layer as "Press Z to cancel", put it below it. Added subtext on `CSSDT + 0x08` (`HSD_SisLib_803A6B98`) at `(70.0, 152.5)` with scale `0.4` and color `0x8E9196FF`, shown only while `warmup_is_searching()` (`davoo_runs/issues_16_17_21_26_v1`, `0` log errors).
  - [x] **CHANGE #24** Move character closer to the stage. Moved both initial spawn and OOB teleport in `warmup_reset_spawn_pos()` to `(5000.0, 0.0, 0.0)` and switched `warmup_teleport_entity()` from `ftCo_Fall_Enter` to `ftCommon_8007D92C` so fighters spawn directly at stage level in `Wait` (`GA_Ground`). Verified in `tests/warmup_auto_open_and_ledge.json` (`davoo_runs/auto_open_and_ledge_v10`, `0` log errors).
  - [x] **CHANGE #26** Character should not start immediately reading inputs on the first spawn, only after it lands on stage. Subsequential spawn/teleports should act normally. Deferred `ftLib_EnableAllInput()` on initial `warmup_activate()` spawns via `wait_first_land` until `entity0` lands (`fp + 0xE0 == 0`), leaving OOB teleports and emergency respawns immediate. Verified initial-fall input ignore (`ms=29` `ga=1` `x=5000.0` -> `ms=42` `ga=0`) and immediate post-teleport input (`ms=14` -> `ms=347`) in `tests/warmup_issues_16_17_21_26.json` (`davoo_runs/issues_16_17_21_26_v1`).
  - [x] **FEATURE #29** Add sound effects: `mainbb` sound on warmup start (Bunny Hood pickup) and `mainbc` on warmup end (Bunny Hood dash). Plays `0x117` in `warmup_activate()` and `0x118` in `warmup_deactivate()` via `lbAudioAx_800237A8` (`davoo_runs/issues_16_17_21_26_v2`, `0` audio/log errors).

  ## Status


  - Clean Modoo validation and build (`ok: true`, `errors: []`) outputting `~/Projects/SlippiCMods/build/warmup-css/code.txt`.
  - Verified with Davoo (`Fastmem=False`, `Logger.ini` `Verbosity=4` + `MASTER=True`) across `warmup_bug34_post_match_reenter.json` (`bug34_fix_v1`), `warmup_issues_16_17_21_26.json` (`issues_16_17_21_26_v3`), `warmup_char_bugs_ftparts.json` (`char_bugs_ftparts_v1`), `warmup_bug14_bug15_mem_and_zelda.json` (`bug14_bug15_v2`), `warmup_auto_open_and_ledge.json` (`auto_open_and_ledge_v12`), `warmup_ledge_and_plat.json` (`ledge_and_plat_v7`, `stage_pos_v3`, and `stage_transp_v1`), `warmup_effects_and_items.json` (`effects_and_items_v5` and `effects_transp_v1`), `warmup_bug2_tether_teleport.json` (`bug2_tether_teleport_v2`), `warmup_char_switch_and_dynamics.json` (`char_switch_and_dynamics_v5` and `char_switch_and_dynamics_v6`), the all-26-character suite (`roster_row1_v1`, `roster_row2_v1`, `roster_row3_v2`), and the normal Slippi netplay load test (`tests/warmup_normal_slippi_load.json`, `normal_slippi_load_v7`) with `0` crashes and `0` invalid reads/writes or assertions.

  ## Notes


  - `tests/user.json` contains a verified Slippi test account. Do not print,
    commit, or share its contents.
  - Davoo's `dav-dolphin` target is required; DAV input to `dav-ishiiruka` is
    overwritten by netplay.
  - In visible mode, Davoo does not capture screenshots (`no_dump: true`).
