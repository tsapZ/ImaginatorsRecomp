# Status

Updated at the end of every session. Only record what a build actually did.

## Current state (2026-10-21)

| Area | State |
|---|---|
| Repository | scaffolded from GiantsRecomp: build, app, portal (emulated, USB, hybrid), portal / player / settings menus, achievements, input scripts and test tools; none of its game hooks or file readers |
| Game data | disc extracted into `rom/` (5287 files), `default.xex` hash pinned |
| SDK | our fork `tsapZ/rexglue-sdk`, branch `skylanders`, shared with the other games |
| Codegen | works with 30 `config/default.toml` entries (function starts the analyzer put one instruction late) and one hook (the movie skip) |
| Boot | the Activision and Toys for Bob logos (skipped by default, `skip_intro`), the title screen ("Pulsa START", version 1.0.0), the licence agreement (48 pages in Spanish, 52 in German, accepted with **Y**), the save slots, the difficulty, a new game's opening cutscene (Y skips; `skip_opening_movie` skips it, off by default) |
| In-game | the first level with a figure on the emulated portal: Spyro (a Spyro's Adventure figure) in the jungle with the HUD (portrait, health bar), checked by script |
| Portal menu | opens with Guide; shows the game's own collection icons for every toy, each figure's variant where the game has one; opens by itself when the game asks for a Skylander, the portal check on the "too many" screens; a sensei's card shows its battle class (the game's medallion and name), a vehicle's its terrain; the details view shows the hat (name and stats; the disc has only three hat pictures) and every Skylander's upgrade tree with the game's pictures and prices |
| Languages | this disc has **Spanish and Italian only**; English or German (menus, texts, subtitles, the title screen, the licence, voices, movies) from a PS3 disc: in Core of Light (Settings > Imaginators language, also French) or with tools/add_language.py (called german_text.py before; both make the same files, checked byte for byte 2026-10-26); docs/game/imaginators.md |

## 2026-10-21: session log

- **Own repository**, like the other games: each playable on its own, later through the hub
  (Skylanders: Core of Light).
- **Scaffold:** GiantsRecomp's tracked files, renamed; its Giants-specific parts left out.
- **First boot:** "Call to invalid or unregistered function at guest address 0x82562CB8": a three-instruction setter (clrldi r11,r4,32; std r11,8(r3); blr) whose second instruction the analyzer had taken as the start. The same shape searched in the whole code (a dump of guest memory with the input script's `save`) gave 30 such starts, all registered; then the game boots to the licence agreement after the title.
- **Languages:** the target disc is Spanish / Italian; the owner's PS3 disc of the game (not encrypted, the same archive format) has all ten languages with a German twin for every Italian file. What a German version needs: docs/game/imaginators.md.
- **The licence agreement doesn't take the script's input:** the game runs at 30 FPS there, but neither A (Aceptar) nor the next-page button react to the input script, also held for 600 ms and with key events (the script device now sends them like the SDL driver; the SDK answers XInputGetKeystroke for any user with player 1). Next: try it with a real controller, then find what the screen polls.
- **Solved the same morning: the licence is accepted with Y, not A.** The page's hints are "(Y) Aceptar" and "(RB) Página siguiente" (seen enlarged in a screenshot). With `tap y` the game goes on to "Elige ranura de guardado" (four empty slots, "Nueva partida"), "Elige tu dificultad" and the opening cutscene of a new game, which shows "Pulsa (Y) para omitir".
- **First level:** from a fresh user data folder, Y on the licence, A on the slot and the difficulty, Y through the cutscenes and a Spyro figure on the emulated portal: the game goes through the portal's swirl into the first level, Spyro runs in the jungle with his portrait and health bar in the HUD (screenshots 150-220 s into the run). One Y too many opened the pause menu's "restart the level?", which A answered with No.

- **The game's pictures in the portal menu** (src/game/toy_images.cpp, taken over from
  SuperChargersRecomp with its Alchemy readers): this disc has the same toy data layout,
  permanent.pak with ToyData/<Name>_ToyData.igz (IGZ version 9) and ToyCollectionMaterials.pak with
  the collection icons. 281 toys, 308 variants, 565 icons in 435 ms. Checked by script in the first
  level: the pages of every game show their pictures, the Imaginators page its creation crystals.
- **The portal menu opens by itself** (src/game/magic_moment_watch.cpp, SuperChargers' watch with
  this game's values): Ghidra project imported this morning; CMagicMoment's field names and u16
  offsets from the executable (state +0x40, reason +0x158, error type +0x1CC, player +0x1D0), the
  states numbered as in Swap Force (Idle 5, Error 16), the instance pointer 0x837F649C from
  snapshots of .data and the physical heap at "Coloca tu Skylander" and in play. Checked by script:
  the menu came up by itself at the prompt, A and A put Double Trouble on, and he played in the
  first level with his HUD portrait.
- **German text from the PS3 disc** (tools/german_text.py, stdlib Python + 7-Zip for the ISO):
  the 360 archives' Spanish .lng files get the PS3 archives' German twins appended and the entries
  pointed at them (1304 of 1306, in 13 s). A test with three archives first, then all: the menus,
  the cutscene hints, the portal prompt and the figure intro are German; "Pulsa START" / "Nueva
  partida" (the 360's own platform strings) and the licence text stay Spanish. Applied to this
  machine's rom/ (undo: `--restore`).
- **German voices, experimental** (`tools/german_text.py --voices`): the PS3's German voice
  banks are MP3 (FSB5 codec 11); the executable has FMOD's MP3 codec ("FMOD MPEG Codec",
  fmod_codec_mpeg.cpp), so the banks go in as they are, matched by name up to ".wav" (the encoding
  settings after it differ, 32000 / 48000 Hz). 17917 voices in 396 of 398 archives. A run through
  the intro, the cutscenes and the first level with them works (no error, same timing); one of
  them decoded with ffmpeg is a valid 22 s voice. Whether the game plays them is for the owner to
  hear. Applied to this machine's rom/ (undo: `--restore`, then text only without `--voices`).
- **Logo movies skipped** (src/hooks/intro_skip_hook.cpp, SuperChargers' hook): BinkOpen reads
  the 44-byte movie header into r1+112 in sub_8329E078 (`li r6,44` and the "KB2f" compare after
  it); the hook at 0x8329E248 sets the frame count of the two logo movies to 1 (`skip_intro`, on)
  and, with `skip_opening_movie` (off), of FMV01_Cinematic.bk2, the new game's opening movie. The
  movies are recognised by their header's size and frame count, unique among the disc's 133.
  Checked by script: the title screen 8 s after the start, all three skipped and the game goes on
  to the portal prompt.
- **The last Spanish texts German** (tools/german_text.py): the licence agreement is on the 360
  disc in German already (softwareLicense.pak, licenseAgreement_de.igz), so its Spanish entry now
  points there; the 360's own platform strings (xenonPlatformStrings_es.lng: "Pulsa START",
  "Nueva partida", the Xbox Live messages) get a German copy, built by key from the PS3 disc's PS3
  and PC platform strings where their Spanish matches the 360's (273 of 282) and 9 texts written
  for the tool. The .lng writer reproduces the game's files byte for byte; `--restore` now undoes
  several steps on one archive. Checked by script: "Drücke START", the licence in German,
  "Neues Spiel" and "Lizenz" on the save slots. Applied to this machine's rom/.
- **Native 3D picture, experimental** (src/hooks/scene_size_hook.cpp, `scene_size`, Graphics page,
  off by default): the 360 draws the 3D scene at 1040x620 (mainScene in standard_renderer.igz in
  LooseFiles.pak) and stretches it to 720p. SwapForceRecomp's hook, the same render code: the target
  size function (0x826F96D0) and the three EDRAM places (planning heap, tiling decision, depth base)
  found in a dump of this game's code by their instructions. With it on the scene is drawn at
  1264x704 with the SDK's 4096-tile EDRAM (D3D12). Checked by script in the first level: the target
  goes 1040x620 -> 1264x704, the scene draws right, the edges about 7 % sharper (mean gradient of
  the same frame), no crash. Loading the save three times with it (where Swap Force had crashed at
  the screen's exact size): loaded and played on each time.
- **Ultrawide** (src/hooks/ultrawide_hook.cpp, `ultrawide_fov`, on): a window wider than 16:9
  (`resolution`) shows more to the sides instead of black bars, as in SwapForceRecomp. The
  perspective builder (sub_82547C30) found by Swap Force's instructions in a dump of this game's
  code; the scene camera's call with a probe, a hook at each of the builder's callers logging its
  arguments in play: 0x82BA84D0 runs every frame with 16:9 and the camera's horizontal FOV. The hook
  widens the aspect and the FOV there, keeping the vertical FOV; the app turns the letterbox off.
  Checked by script: the first level in a 2560x1080 window: Spyro and the stones in their
  proportions, more of the jungle at both sides; the HUD stretched.
- **The portal menu's pictures the right way up and sharper** (src/game/toy_images.cpp): the
  collection icons are stored upside down, which the menu showed (the owner saw it, 2026-10-21; the
  code's comment had called them upright). They are flipped when read. The disc has only 88x88 of
  each figure (the HUD portraits, ui/HealthHud_2015/Portraits, are the same size), shown about twice
  as large, so the first time the menu asks for an icon it is enlarged 2x with a Lanczos-3 filter
  (on premultiplied alpha) and kept. Checked by script: Double Trouble and the magic items upright
  and crisper.
- **60 FPS and more** (src/hooks/frame_rate_hook.cpp, `present_interval`, F4 > Bildrate, off by
  default): the game swaps with presentation interval 2 like Swap Force (30.0 FPS with
  frame_rate_limit 60, 72.0 with 144); Swap Force's hook on the D3D library's swap (0x8287A750,
  found by its instructions) sets 1. With it, 144.0 FPS with frame_rate_limit 144 in the first
  level, and the game keeps its speed: the magic moment's states around a figure's arrival last as
  long as at 30 FPS (the figure's intro 5.36 against 5.42 s). The magic moment watch logs its state
  changes at info level now (a few lines per figure change), which is how the speed was timed.
- **The menus in the game's own fonts** (src/game/game_fonts.cpp from SuperChargersRecomp,
  skylanders-portal 465b4c1, SwapForceRecomp #54): fonts/ProximaNova-Title.igz (permanent.pak, 93
  glyphs, the rounded title letters of the game's own prompts; a 1024x1024 page with a second mip
  level) and fonts/ProximaNova-Body.igz (essentialui.pak, 172 glyphs with ä ö ü ß). The portal
  library draws the menus' titles and text with them, Segoe UI filling in missing glyphs. Checked
  by script: the portal menu's title in the same letters as the game's "BITTE PLATZIERE DEINEN"
  behind it; names, tabs and hints in ProximaNova.
- **The game's element badges and coin in the portal menu** (src/game/toy_images.cpp): the
  menu drew its own; the HUD's element badges (skystonesSmashPortraits.pak, ui/HealthHud_2016/
  Portraits/Elements, 128x128) and the ability shop's coin (JuiceDomain_ActionPacks.pak) are
  handed to it now. This disc has nine of the ten badges: Air's is in none of its archives (the
  other element sets lack it or Light, Dark or Water too), so the menu draws its own Air
  medallion.
- **Sharper icons where the disc has them:** the collection tracker (CollectibleTrackerIcons.pak)
  has 128x128 copies of 49 characters' icons (SuperChargers' and this game's senseis); those are
  taken instead of the 88x88 ones, and every icon is enlarged 2x.
- **The later games' characters in their element groups:** the portal library knew the elements
  of the first three games only, so this game's senseis, villains and creation crystals (and
  Trap Team's and SuperChargers' characters) were under none. Its table now has them, read from
  the games' own files (here: the toy data's +0x0C); the crystals by toy id. Checked by script:
  the SuperChargers tab shows Splat, Soda Skimmer, Splatter Splasher under Magic.
- **The HUD at the window's edges with ultrawide** (`ultrawide_hud`, on; F4 > Grafik > "HUD bei
  Ultrawide"): the owner found the stretched HUD squashed. The UI (Juice) lays itself out on its
  contexts' expected screen width, as in Swap Force (whose hook was found first); the hook sets it
  to the window's width at the UI's height where the sizes are read for drawing, so the HUD and the
  menus keep their proportions at the window's edges. Checked by script in a 2560x1080 window:
  the pause menu (its progress screen), nothing left uncovered.
- **Movies on ultrawide** (2026-10-21): the logo movies and the opening movie are 16:9 Bink
  movies; while one plays the presenter shows it with black bars at the sides instead of
  stretched (present_use_actual_aspect off and present_letterbox on for that time, not saved).
  Start: BinkOpen's header hook; end: a hook at the start of BinkClose (sub_832A04B8, called only
  from the game's movie close). Checked by script in a 2560x1080 window with skip_intro off: the
  logos 16:9 in the middle, the screen after them fills the window again.

## 2026-10-22: session log (night)

- **Senseis' battle classes and vehicles' terrain** (79c87b6): the game's class table LooseData/CYOSClassDataList.igz in JuiceDomain_FrontEnd.pak (ten classes, 30 senseis; Kaos has a class of his own without a symbol), the medallions cut out of the sensei shrine pictures in CRM.pak, the German class names from the game's text (Ritter, Bogenkämpfer, Zauberer, ...); the terrain at CVehicleToyData +0x34 with the blueprint screen's colour symbols from E3PressStart.pak. Checked: Buckshot "Bogenkämpfer", Mysticat a sorcerer, Pain-Yatta a smasher, Soda Skimmer the sea symbol.
- **Hats in the details view** (src/game/hats.cpp, the same code as SuperChargers' with this disc's offsets: number at +0x9C, attributes +0x98, icon +0x10): 266 hats, 32 attribute names; only three hats have a picture on this disc (the game shows hats as 3D models), the others get a plain hat symbol.
- **Upgrades in the details view** (src/game/toy_upgrades.cpp, shared with SuperChargers; this disc's character data has the same layout, King Pen and Spyro checked). Checked on a copy of a Chop Chop: the whole tree with the pictures, German texts and prices. A sensei's Sky-Chi is shown as the Soul Gem path's second upgrade.
- **Portal library** (83cc22e, 141d32e): German card subtitles in the singular ("Sensei", "Schurken-Sensei", "Kreationskristall"); the hat symbol.
- **New issues:** #3 bloom and motion blur options, #4 a creation crystal's class, #5 the game's controller picture (on the disc: Controller_SchemeXenon.pak).

## 2026-10-22: later the same night

- The settings example and the installer's template set skip_intro twice (an invalid file); fixed, and the example says 60 FPS.
- **Settings file read even with a repeated key** (SDK fork 8761248): a key set twice in a table makes the whole TOML file invalid, and the game then ignored every setting in it without a visible error (the error went to a log that didn't exist yet). The SDK now reads such a file with the repeats left out and logs which key was repeated.
- **`--settings_schema=<file>`** (skylanders-portal 4521ced): the game writes its F4 menu's pages with their values and quits before a window opens; the Core of Light launcher shows them as the game's settings and writes into this game's settings file.
- **Figure pictures for the launcher** (skylanders-portal e17786b): while the game runs, every figure picture it reads from the disc goes into `Documents\Skylanders\Pictures\<game>` once, for the launcher's figure library; later the same night (skylanders-portal 6c3c6a3) also the hats it knows (hats.txt, their pictures) and the upgrade trees of the figures in the figure folder; and
(skylanders-portal f571d26) the game's achievement list with the title's own pictures, for the
launcher's achievements screen.
- **Bloom strength (F4 > Grafik > Leuchten (Bloom)), as in Swap Force and SuperChargers:** the
  same environment class (`_bloomScale` at +0x3A4), the hooks at the end of its zone blend
  (`sub_82A92408`, 0x82A94FC0) and after the per-zone blend (`sub_82A94FC8`, 0x82A95A18;
  `src/hooks/post_effects_hook.cpp`). Checked in the first level: the hook runs every frame, and
  a low cutoff set through it made the scene glow; with the level's cutoff of 5 the setting shows
  most in bright scenes.
- **Motion blur (F4 > Grafik > Bewegungsunschärfe), as in Swap Force and SuperChargers, off by
  default:** the motion blur material's `ig_motion_blur_exposure_params` (+96), scaled at the start
  of its parameter setter (`sub_82899870`, 0x82899870), the same function as SuperChargers'.
  Checked in the first level, Spyro running with the camera turning: the picture's mean gradient
  3.53 at 0, 3.29 at the game's 1, 3.14 at 2 (the leaves visibly softer), and equal while standing.
- **Skylander-Vorstellung: Kurz (F4 > Spiel), as in Swap Force (SwapForceRecomp #60):** the
  figure's intro after the placement ends after 1.5 s. The intro's time check (`sub_829FF1F0`,
  0x829FF268) alone doesn't end it: the magic moment's update in state 2 (`sub_82A4BC28`) waits
  for the figure's intro animation (`sub_82D90538`) and then sets the state (+68) to 4; a write
  watch on the state found that, as in SuperChargers. The hooks shorten the time and, once the
  intro ran 1.5 s, answer "over" for the animation (0x82A4C114, 0x82A4BE58), so the game's own
  ending runs. Checked in the first level with Spyro placed, a screenshot a second: the name
  shows for one picture instead of four and the game starts about 2 s earlier.
- **Nothing skipped by default** (the owner's choice, 2026-10-22): `skip_intro` is off, the logo
  movies play as on the console (the option skips them); the settings templates say so too. The
  16x texture filter now comes from skylanders-portal (`ApplyGraphicsDefaults`), so the Core of
  Light launcher shows 16x as the game uses it.

## 2026-10-23: session log (night)

- **Title music from the disc** for the Core of Light launcher (skylanders-portal 6e5c284,
  rexglue-sdk 63e87be): `--export_title_music=<file.wav>` decodes the track the title screen
  streams (found with a run logging the game's file reads) from XMA2 with the SDK's FFmpeg and
  quits before a window opens, in under a second; each normal start leaves `title_music.wav` in
  the game's picture folder once. Checked: mu_main_menu_2016_apm_heroes_all of archives/INTER_Streamed_bank.pak (43.9 s); identical to FFmpeg 8.1's own decode of the
  track (-63 dB).
- **Leaving the game with the pad:** F4 > Spiel ends with "Spiel beenden" and "Spiel neu
  starten" (both ask, "Nein" first; restart not offered when the launcher started the game; the
  new instance waits for the old one), the player menu is a row on the Portal page, the settings
  menu's buttons have no "Aus" any more (it locked a pad out), "Alle Einstellungen" says it is for
  keyboard and mouse (skylanders-portal 5fff7aa).
- **HD texture packs:** rexglue-sdk 37d3e77 dumps the game's BC1-BC3 textures
  (`texture_dump_dir`) and loads `<hash>.dds` replacements of any size (`texture_replace_dir`);
  a pack in `Documents\Skylanders\Textures\Imaginators` is used by itself (skylanders-portal 94175f0).
  Checked in Swap Force's hub (see SwapForceRecomp docs/texture-packs.md, #62).
- **F4 > Grafik:** "Schärfe-Stärke" (CAS's additional sharpness) and "Farbverläufe glätten
  (Dithering)", dithering on by default.
- **Installer:** its own AppId (all six shared one); `/NOROM=1` installs without the disc for the
  launcher (the settings file is still written); reasons a silent install stops go into its log.
  Silent install from the owner's ISO, start (German title screen), silent uninstall: checked.
- No "Figuren späterer Spiele" row (there is no later game).
- The installer from the Es/It ISO gives a Spanish game ("Pulsa START"); German needs the
  German-patched ISO (tools/german_text.py), as before.
- **German names of the magic items and traps** in the portal menu (it showed the catalog's
  English ones): from the toys' own text files next to their toy data
  (ToyData/<Name>_ToyData_de.lng, else _es; "Kampfhammer", "Schicksalshand", "Sonnenkratzer
  (LightCore)"). The German disc keeps the Skylanders' and vehicles' English names, so those stay.
  Checked by script in F6 > Magische Objekte (91 names).
- **Long falls fixed (`fix_stuck_falling`, on), as in Swap Force and SuperChargers:** the player's
  jump component (sub_82EEB308) counts a fall as stuck when the player moved less than 20 units
  (or the component's own override) since the last frame, and after 3 s of that puts the player
  back; 20 per frame was tuned for 30 FPS. Measured in the first level, the player launched with
  the jump component's bounce pad fields at about 155 FPS: without the fix a launch at 5000 and one
  at 8000 each ended with the player put back after 3 s; with it never (normal jumps 0.06-0.35 s
  counted as stuck instead of 0.43-0.45 s).

## 2026-10-23: session log (day)

- **This game's toys only with a file of them** (skylanders-portal 3844b6f): senseis, creation
  crystals and Mystery Chests carry a 32-byte Ed25519 signature in sector 0 (blocks 2 and 4) that
  the game checks (TweetNaCl in the game, see docs/portal.md); a blank one the menu made was
  "damaged". The menu now lists them only when there is a file (e.g. from the real portal in
  hybrid mode). Checked: with one Air Strike file the Imaginators tab shows only Air Strike; a real
  Bronze Mystery Chest opens and gives its parts (Ohrenwärmer, Doomlander-Barbaren-Beine); blank
  Air Strike, blank crystal, blank chest and a real Air Strike with zeroed blocks 2 and 4 are all
  "damaged".
- **Swapper builder** as picture grids, LB / RB on a recent swapper (skylanders-portal b2e7d07).

## 2026-10-24: 0.1.0-beta.7 (a colleague's evening on SteamOS)

- **Ultrawide by itself in fullscreen** (skylanders-portal bd1b318): the ultrawide camera and the
  presenter take the aspect from `resolution`, so "Fenstergröße: Automatisch" stayed 16:9 on a
  21:9 screen. `ResolutionFromScreenIfAutomatic`, first thing in OnPreSetup, sets it for the start
  to the primary screen's mode (nothing written; not for the launcher's schema).
- **Window sizes** add 2560x1080 and 3440x1440 (21:9), 3840x1600 (24:10) and 5120x1440 (32:9).
- **"Tastatur spielt als"** is greyed and can't be changed while "Tastatur und Maus" is off
  (skylanders-portal 10a00cd, `enabled_by`, also in the schema for Core of Light).

## 2026-10-24: 0.1.0-beta.8

- **Later games' versions in the portal menu's version choice** (skylanders-portal 202b4df): Y on a
  Skylander lists its versions from the later games too (Spyro in Spyro's Adventure: Series 2 and
  3, LightCore, Eon's Elite; the game plays them by their id as its own; the owner's wish). The
  tabs stay this game's own; "Figuren späterer Spiele" now only adds the later games' tabs.
- Ultrawide checked in a 2560x1080 window from the title to the first menus in Spyro's Adventure,
  Giants, Swap Force, SuperChargers and Imaginators (menus centred, nothing stretched, movies with
  bars); Trap Team's window couldn't be captured here (black at 16:9 too), so not by picture.

## 2026-10-24: 0.1.0-beta.9

- **One data folder for every game** (the owner's call; skylanders-portal data_folder.h): the saves,
  achievements and shader cache are in `Documents\Skylanders\Imaginators` now, next to Figures and
  Pictures, or in the folder picked in Core of Light (`%APPDATA%\Skylanders\data-folder.txt`). The
  first start copies the old `Documents\imaginatorsrecomp` there (complete or not at all) and leaves a
  note in it; Core of Light asks before the old folder goes. `--user_data_root` works as before.
- **Keyboard keys changeable in F4** (SwapForceRecomp #63): a "Tastatur" page after "Steuerung", a
  row per controller button; A and then the key. Y also saves with a German keyboard now (the
  menu reads keys by their US place, where that key is Z).
- The portal menu's Portal of Power: a band of light round its side, ridges on the rim, rings of
  light running out over the floor (SwapForceRecomp #57).
- Checked: every game boots to its first menus on fresh scratch data with the new data folder
  code (with --user_data_root, so the copy itself was checked in the launcher on a scratch
  Documents).

## 2026-10-25: 0.2.0-beta.1

- **Vehicles next to the Skylander** (SuperChargersRecomp #6; skylanders-portal 2278b99): each
  player's vehicle goes in a slot of its own and no longer lifts the player's Skylander.
- **The old sidekicks are Minis here** (Core of Light #32): they go on as a player's Skylander.
- **Bowser, Donkey Kong and their vehicles hidden** (#7): the 360 disc doesn't have them;
  `portal_menu_nintendo = true` lists them.
- **One "Bildrate" row as in the other games**: the "60 FPS und mehr" switch is gone.
- **Mouse wheel in the menus** (SwapForceRecomp #65; skylanders-portal ccc7009): F4's rows, the
  portal menu's cards and its variant list scroll a row per notch; the chosen row stays, and the view
  follows it again once the keys or the pad move it.
- **A chosen 4x texture filter stays 4x** (Core of Light #21, a colleague's report and fix;
  skylanders-portal 23be5f2): 4x is the SDK's own default, so it counted as unset and became 16x.

## 2026-10-25 (night): portal requests

- **A Skylander's death opens the menu** (#10): this game has no FirstVehicleSequence state, so
  its states from IdleOutro on are one lower than SuperChargers' (IdleOutro 7, Error 16): Dead is
  13. The owner's log of 2026-10-25 had 34 s in 13 until he put another Skylander on by hand.
- **The vehicle request opens the menu** as in SuperChargers (Idle with no player), on the vehicles
  by terrain, without lifting the Skylander.
- **Hats** (#11): the right name for SuperChargers-era hats (number minus 256), and pictures from
  SuperChargers' picture folder where this disc has none (it has three; the game shows hats as 3D
  models). Checked: Enigma's "Gold Rusher-Zahnradkappe" and Chop Chop's "Blumenhut" with pictures.
- **Portal overview, F4 > Controller** (skylanders-portal f2c4940, 6e96c16; SwapForceRecomp #70,
  #71, #73): Back + Y / F5 show what is on the portal and take single figures off; button jobs and
  vibration strength per player. Not yet tried with a real controller.
- **Nightmare from the start** (SwapForceRecomp #74, `nightmare_from_start`, off by default, F4 >
  Spiel): the difficulty screen (sub_8317D680 / sub_8317D888) locks level 3 unless sub_829BE430 reads
  the profile value "nightmare_difficulty_unlocked" as 1 (Swap Force's check, same shape); the hook
  answers yes without reading, nothing is written. Checked on a copied save: without the setting
  Albtraum has the padlock and "Besiege Kaos auf jedem Schwierigkeitsgrad zum Freischalten", with it
  the plain text, and A on it starts a new game.

## 2026-10-25: 0.2.0-beta.2

- The setup's version for what came since 0.2.0-beta.1: the vehicle request and a Skylander's death open the portal menu (#10), hats with pictures (#11), Nightmare from the start as an option (SwapForceRecomp #74). Also in every game: the portal overview (Back + Y / F5: what is on the portal, taken off one by one without lifting the
  Skylander) and F4 > Controller (button jobs, vibration strength per player; not yet tried with a
  real controller), skylanders-portal f2c4940 / 6e96c16; an A press right after the menu opened by
  itself no longer picks a figure (SwapForceRecomp #72); one bad command-line option no longer drops
  the others (rexglue-sdk 605000d).

## 2026-10-25 (morning): the game checks toy files for the launcher

- **`--check_figures=<list>`** (Core of Light #34, `src/game/figure_check.cpp`): the toy parser
  sub_831F27C0 checks signed toys (id 600-698, or block 1's word at 28 from 0x5000 on) with
  Ed25519: blocks 2, 4, 34, 62 as R||S over blocks 0 and 1, the key from sub_831FDA90 (byte 63,
  table at 0x82203CC0), the check sub_831FD948 (TweetNaCl crypto_sign_open, 0 = valid). The option
  runs those two functions on each listed file once the image is loaded (OnPostLoadXexImage, a
  guest stack of its own), writes `<list>.result` and quits. Checked: 472 real dumps "ok"; a
  flipped UID byte and zeroed R "bad signature", a 512-byte file "not 1024 bytes", two Swap Force
  figures "unsigned"; 5.2 s with the start, the window hidden (`--window_hidden=true`).

## 2026-10-25: 0.2.0-beta.3

- The setup's version for `--check_figures` (above): Core of Light's Imaginators figure import
  asks this game which toy files it accepts. Nothing else changed since 0.2.0-beta.2.

## 2026-10-25 (morning): German movies (#9)

- **`tools/german_text.py --movies`**: the story movies (Bink 2) carry a music track (id 0) and a
  spoken track per language; this disc has ids 5 and 6, the PS3 disc 5-16. The audio packets are
  byte for byte the same on both discs: this disc's 5 is the PS3's 9, its 6 the PS3's 7, which
  fits the usual order from 5 (English, French, Italian, German, Spanish): German is the PS3's 8.
  The tool rebuilds each movie with the PS3's German packets in both spoken slots (frame table,
  file size and largest frame recomputed; picture and music track untouched), after checking
  every frame's packets match; the original goes to german_text_backup/movies (`--restore`).
  Applied to this PC's rom/: 78 of 79 spoken movies; C500_BazookaFireFoxMoM left as it is (frame
  183's packets differ between the discs). Checked: ffmpeg decodes the new German track (speech
  level, -25.8 dB mean), the opening movie plays in a new game, `skip_opening_movie` still skips it
  (now matched by its 5308 frames alone; its size changed). Whether it is German is for the
  owner's ears; the track choice rests on the packet match and the language order.

## 2026-10-25: afternoon (after 0.2.0-beta.3)

- **A Skylander dies** (state 13): the figure is marked tired as the menu opens.
- **The portal overview holds the game** while it is open (rexglue-sdk adf2a90, a frame gate in
  VdSwap: the guest waits before handing over its next frame while the menus keep drawing;
  skylanders-portal ab11cbc). It closes when the portal menu opens and after a vehicle is taken
  off there (the game's next request took the Skylander off with the same A, SuperChargersRecomp).
  Its cards stand just above the portal, and the portal's band of light goes all the way round.
- **Tired Skylanders** (skylanders-portal `PlayerSkylanderTired`): when the game says a player's
  Skylander is out of health, the menu opens and that figure gets a red cross until it has been on
  the portal a while again (a new level). It stays pickable, so a wrong guess can't lock a figure.
- **A hat shows only in a game that knows it** (Enigma's SuperChargers hat showed as "Hut Nr. 269").
- **F4 opens on "Spiel"**, which now has the game's **volume** (0-100 %, SwapForceRecomp #68) and
  the **frame rate display** (the SDK's F3 window, Core of Light #28). **F4 > Tastatur** names each
  key as this PC's keyboard prints it ("Ö / Leertaste", "Umschalt+Pfeil hoch") and has "Alle
  Tasten zurücksetzen" (SwapForceRecomp #66). skylanders-portal 218defd.
- The "who's talking" circle sits higher, above the game's health bar.
- **Air creation crystals have their pictures, all ten element symbols come from the game**
  (#14): the Air crystals' toy data file is spelled `CYOS_Air_toyData.igz` (small t), and the
  toy data files were matched by case, so toy 682 had no picture. Matched without case now: Air
  Ninja, Air Lantern and the unreleased third show their 172x172 collection icons. The HUD's
  bronze-ring badges have no Air one anywhere on the disc (every texture searched by content:
  26,674 images, the nine badges score 0.998, nothing else above 0.82; the Skystones Smash Air card
  uses an enemy portrait), so the menu takes the game menus' element icons now (`UI_TFB!
  MenuComponents!ElementIcon_<Element>`, juicedomain_permanent.pak, the only archive with all
  ten). Checked: the Imaginators tab's Air group shows both crystals with pictures and the Air chip
  the game's swirl.
- **Settings descriptions broken into lines** (SwapForceRecomp #69): one line on what a setting does,
  the choices on lines of their own, notes ("Kostet ...", "Braucht D3D12") after a blank line;
  the same wording in every game where the setting is the same. The Back + Y row is called
  "Portal-Übersicht" now (it opens the portal overview since skylanders-portal f2c4940).
  skylanders-portal 2a97055.
- **Hints in the pad's own buttons** (Core of Light #29, skylanders-portal 39ab210): after a press on a
  PlayStation pad the menus' hints show its symbols and L1 / R1 / Options, on a Nintendo pad its
  letters in their places and L / R / ZL / ZR / +; Xbox-like pads stay as they were.

## 2026-10-25: 0.2.0-beta.4

- The setup's version for what came since the last one: the Air creation crystals' pictures and all ten element symbols from the game (#14). Also in every game: the portal overview holds the game while open, a Skylander out of health gets the menu and a red cross, hats only where the game knows them, F4 opens on "Spiel" with volume and frame rate rows, key names as the keyboard prints them and a reset row, descriptions in short lines, hints in a PlayStation or Nintendo pad's own buttons, and figure changes with an HD pack without the stutter (skylanders-portal 39ab210, rexglue-sdk ce9dbb6).

## 2026-10-26

- **Portal menu loop with a figure already on** (skylanders-portal d4ce7b6): with a Skylander on the
  emulated portal before the game asked (here put on at start by the input script), the game is in
  its prompt state (5) for about 0.1 s and then loads the figure (7, 8). The menu that opens by
  itself after 100 ms lifted the figure during that load, the game went back to 5 and asked again,
  over and over (263 state changes in one run, the swirl repeating). The menu now waits 1.5 s while
  the player's Skylander is on and opens only if the game still asks. Checked: the same run goes
  8 -> 10 at once and into the first level.
- **Pixelated shadows (#12), first look:** a RenderDoc capture and a texture-cache trace in the first
  level at resolution scale 2: the cascade shadow map (512x2048, k_24_8) and the character's
  (256x512) are loaded as scaled textures, so they do follow the resolution scale; scale 1, 2 and 3
  look the same side by side. The blocky look is more likely the game's own filtering in console
  texels; the lighting shader's sampling is the next thing to read.
- English and German from the PS3 disc in Core of Light (Settings > Imaginators language), the same
  files as tools/add_language.py (german_text.py before); the tool asks for --language now.
- rexglue-sdk 07f1106 (no presenter null read when the window moves to another monitor at start).

## 2026-10-26: 0.2.0-beta.5

- The setup's version for what came since the last one: tools/german_text.py is tools/add_language.py now (the old name still works), and Core of Light 0.2.0-beta.8 adds the language from a PS3 disc by itself. Also in every game: no crash at start when the window moves to another monitor (rexglue-sdk 07f1106), and the portal menu no longer lifts a Skylander the game is still loading from the portal (skylanders-portal d4ce7b6).

## 2026-10-26: night

- rexglue-sdk 90f3bad: an XMA input counts as used up only once its output is out (the cut-off ends of Trap Team's portal lines, TrapTeamRecomp #15).
- skylanders-portal 8cbf30d: the picture cache also leaves the game's element symbols for the launcher's figure library (SkylandersCoreOfLight #38). Checked: all ten.

## 2026-10-26: 0.2.0-beta.6

- The setup's version for what came since the last one: In every game: a sound the game stops right at its end keeps its last 1024 samples (rexglue-sdk 90f3bad), and the game leaves its element symbols for the launcher (skylanders-portal 8cbf30d).

## 2026-10-27: night

- rexglue-sdk 5201aa3: an option for the pixel position shaders read at resolution scale 2 and up (each host pixel's centre instead of its corner), off by default and here: this game's title screen lines up with scale 1 as it is (SSARecomp #40).

## 2026-10-27: shadows, start-up

- **Softer shadows and blur at resolution scale 2 and up** (ImaginatorsRecomp #12): skylanders-portal afba1dd sets draw_resolution_scaled_texture_offsets = false unless it was set. The SDK divided texture fetch offsets by the resolution scale, so the games' fixed blur kernels (the shadow mask's 9-tap blur, bloom) shrank with the scale. Compared here at scale 2, on and off: the figure's shadow in the first level soft again instead of stair-stepped (#12). Scale 1 is the same either way.
- **A start-up crash less** (rexglue-sdk 807af87): SDL's audio subsystem starts on the UI thread before the game's audio driver asks for it. Started from the audio thread it could race SDL_UpdateAudio in the UI thread's event pump and end in exception C0000264 (once in Trap Team, 2026-10-27).

## 2026-10-27: 0.2.0-beta.7

- The setup's version for what came since the last one: softer shadows and blur at resolution scale 2 and up (texture fetch offsets in the console's texels, skylanders-portal afba1dd) and SDL's audio started on the UI thread against a rare start-up crash (rexglue-sdk 807af87).

## 2026-10-27: shared libraries

- SDK 7be1eb2: two upstream fixes (kernel objects freed again, saved-game results checked properly) and resolved memory read back on request.

## 2026-10-27: Imaginator portraits

- **The portraits of the player's own Imaginators** (creation crystals, HUD and menus) were black (ImaginatorsRecomp #15). The game renders the character into a full-screen render target and copies the picture out on the CPU with XGUntileSurface (sub_83646FB8); here the resolve was only in the GPU's copy. src/hooks/portrait_readback_hook.cpp asks the GPU for that surface right before the copy (rexglue-sdk 7be1eb2, ReadBackResolvedMemory): one 3.5 MB read back per portrait instead of readback_resolve's fifth of the frame rate. Found with guard pages on every resolved range (the only CPU reader, while a level loads). Checked: Fire Knight 0, then Water Ninja 0 swapped in mid-level, both portraits right, 74 FPS uncapped as before.

## 2026-10-27: shared libraries

- SDK 642311f: menus over a held game (the portal overview) present at the frame cap instead of every 100 ms: no more 10 FPS stutter in the overview.

## 2026-10-27: 0.3.0-beta.1

- The setup's version for what came since the last one: one version for all six games from now on; the portal overview (Back + Y, F5) runs smoothly while it holds the game (rexglue-sdk 642311f), and two upstream SDK fixes: kernel objects freed again, saved-game results checked properly (rexglue-sdk 4a34314, 3cb725a).
- **No streaky seam round the character at resolution scale 2 and up**: a pixelated, striped edge ran round Chop Chop and his shadow in the first level (the owner, 2026-10-27). draw_resolution_scaled_pixel_position_centered (rexglue-sdk 5201aa3, as in SSARecomp #40) is on now unless set: with each host pixel's centre as the shaders' pixel position the seam is gone. Compared at scale 2 on im_new, off and on, crops side by side: the edges clean, the shadow and bloom blurs as before; the title screen as at scale 1.

## 2026-10-27: shared libraries

- SDK cf59726: the portrait read back writes only the requested range, newest resolve last (a review finding, resolution scale 2 and up).

## 2026-10-28: shared libraries

- Library 433cb9f: the crash report also logs where the SDK's fatal errors happen (SSARecomp #42), and developer tools (pollwatch, the write watch works in Trap Team).

## 2026-10-28: shared libraries

- SDK 88d6730: cheaper register writes on the GPU thread (Spyro's Adventure Chapter 1: 51-55 -> 60 FPS at 1080p, frame cap off).

## 2026-10-28: 0.3.0-beta.2

- The setup's version for what came since the last one: the GPU thread writes registers more cheaply (rexglue-sdk 88d6730: Spyro's Adventure's Chapter 1 51-55 -> 60 FPS at 1080p), the crash report also says where the SDK's fatal errors happen (skylanders-portal 433cb9f, SSARecomp #42), and the XMA "no bits to copy" line is debug only (rexglue-sdk 7d147fe).

## 2026-10-28: 0.3.0-beta.3

- The setup's version for what came since the last one: setjmp/longjmp are wired up for codegen, so an error the game catches no longer runs into exit() and a crash (SSARecomp #42, Oilspill Island)

## 2026-10-28: 0.3.0-beta.4

- The setup's version for what came since the last one: an XMA sound stream stuck past the end of its buffer goes on (ImaginatorsRecomp #16), who a trap holds in the portal menu (TrapTeamRecomp #17), the log's Where lines (Spyro's Adventure)

## 2026-10-29: shared libraries

- SDK 86a0e8e: the audio queue follows the device's buffer, a warning when sound runs dry

## 2026-10-29: 0.3.0-beta.5

- The setup's version for what came since the last one: 0.3.0-beta.5: the audio queue follows the device's buffer

## 2026-10-29: shared libraries

- SDK 6430f40: the sound-ran-dry warning from 10 a minute on

## 2026-10-29: 0.3.0-beta.6

- The setup's version for what came since the last one: 0.3.0-beta.6: the log's "Where:" line (level and player 1's place) in Swap Force, SuperChargers and Imaginators; the SDK tells the game's code which files it opens

## 2026-10-30: shared libraries

- portable data next to Core of Light (#47); the portal menu says which Skylander the game wants back

## 2026-10-30: shared libraries

- The log keeps your user name, user folder and PC name out, and its first line names the game's version and build and the machine; less work per draw on the graphics thread.

## 2026-10-30: 0.3.0-beta.7

- The setup's version for what came since the last one: smoother where the graphics thread is the limit, no user name, user folder or PC name in the log, and its first line names the version, the build and the machine

## 2026-10-31: shared libraries

- Smooth shadow edges at resolution scale 2; the Discord status's text in the log

## 2026-10-31: 0.3.0-beta.8

- The setup's version for what came since the last one: a Discord status (off unless you switch it on, F4 > Game), smooth shadow edges at resolution scale 2 and above, a little less work per draw

## 2026-10-31: shared libraries

- Water ripples where a Skylander wades are smooth at resolution scale 2 and above (they were grainy)

## 2026-10-31: shared libraries

- Files the game overwrites are cut short in place instead of deleted and made anew: safer on exFAT/FAT drives such as USB sticks (portable data).

## 2026-10-31: shared libraries

- The FidelityFX library is built into each build folder (a test build's could end up in another one).

## 2026-10-31: 0.3.0-beta.9

- The setup's version for what came since the last one: smooth water ripples at resolution scale 2 and above, files overwritten in place (safer on USB sticks), a profile-guided build (faster where the CPU is the limit)

## 2026-10-31: Other pressings

- The disc check also compares the code: another pressing with the same code (another language set) runs too, and a refused disc's message names its title, region and hash.

## 2026-10-31: 0.4.0-beta.1

- The setup's version for what came since the last one: Another pressing of the disc with the same code (another European language set) runs too, and the setup's message for a refused disc names its title, region and hash.

## 2026-11-01: 0.4.0-beta.2

- The setup's version for what came since the last one: 0.4.0-beta.2: level music layers switch again (SC/SF/IM), setups extract ISOs without the VC++ runtime, Extras page, menus smooth over loading, pipeline and AMD fixes

## 2026-11-01: shared libraries

- SDK: outdated texture bindings reload only when used, unchanged register writes skipped

## 2026-11-01: 0.4.0-beta.3

- The setup's version for what came since the last one: A bit faster renderer (unchanged shader constants skipped, only changed textures reloaded); Trap Team also gets the villain time cheat (#18)

## 2026-11-02: No health loss

- Extras > No health loss (`cheat_no_health_loss`, off), the setting Spyro's Adventure, Giants and Trap
  Team have. Imaginators has a programmer's god mode of its own: the debug byte "GodMode"
  (0x837F83EC, PROGRAMMER_VARS) that its damage check sub_82A11758 reads first; with it set the check zeroes
  the damage of the players' Skylanders ("Damage reduced when in God-Mode"). src/hooks/god_mode_hook.cpp
  reports the byte as set while the cheat is on (midasm hook at 0x82A11794); enemies lose health as before.
- The god mode lets hits through whose description forces the damage (lava, burning); a second
  hook makes that byte 0 for a spared victim, a third logs the first kept-off hit. Kit sweep: the lava arena ea_02: HUD 100 of 450 before the force-byte hook, 450 of 450 with it (27 of 27 hits kept off); enemy hits don't go through this check.

## 2026-11-03: shared libraries

- Xbox 360 portal over WinUSB: each read can hold two 32-byte frames (the portal sends full packets), each now goes to the game; the first 12 commands are logged (TrapTeamRecomp #19)

## 2026-11-03: 0.4.0-beta.6

- The setup's version for what came since the last one: Xbox 360 portal: every frame of a WinUSB read reaches the game (TrapTeamRecomp #19)

## 2026-11-03: shared libraries

- Quick swap: portal_quick_swap_buttons (Back+X) / bind_portal_quick_swap (F2) put the newest Recent entry not on the portal back on without the menu; Xbox 360 portal commands padded to 32 bytes, pipes reset on open (TrapTeamRecomp #19)

## 2026-11-03: 0.4.0-beta.7

- The setup's version for what came since the last one: Quick swap (Back+X / F2) and the Xbox 360 portal's third try (TrapTeamRecomp #19)

## 2026-11-03: shared libraries

- Xbox 360 portal: overlapped reads and writes, the first 12 commands' write results logged (TrapTeamRecomp #19)

## 2026-11-03: 0.4.0-beta.8

- The setup's version for what came since the last one: Xbox 360 portal fourth try (TrapTeamRecomp #19)

## 2026-11-03: shared libraries

- Xbox 360 portal: every endpoint logged at open, every non-status reply logged (TrapTeamRecomp #19)

## 2026-11-03: 0.4.1-beta.1

- The setup's version for what came since the last one: Xbox 360 portal diagnostics (TrapTeamRecomp #19); Trap Team's Traptanium boost cheat reaches the others' bundle

## 2026-11-03: shared libraries

- The Xbox 360 portal gets the game's frames as they are again, no longer padded to 32 bytes (TrapTeamRecomp #19); Extras > Full gold, shared (SkylandersCoreOfLight #48).

## 2026-11-03: 0.4.1-beta.2

- The setup's version for what came since the last one: the Xbox 360 portal gets the game's frames as they are (TrapTeamRecomp #19), Extras > Full gold (SkylandersCoreOfLight #48).

## 2026-11-03: shared libraries

- The command processor checks the shared memory's valid pages before taking a lock every draw asked for: Spyro's Adventure Level 6 52.8-56.8 -> 59.6-62.8 FPS uncapped, Level 36 +4 %.

## 2026-11-03: 0.4.1-beta.3

- The setup's version for what came since the last one: the graphics command thread no longer waits for a lock on almost every draw (up to 12 % more FPS where the CPU is the limit).

## 2026-11-03: shared libraries

- GPU commands are replayed and submitted on a thread of their own (SDK ec3bdbf): Spyro's Adventure Level 36 about +6 % FPS where the CPU is the limit

## 2026-11-03: shared libraries

- Direct resolve (SDK 45280bf): most copies from the emulated render memory skip the dump, +3-4 % FPS at scale 2; Extras > Show cheats (lib f4e72e1)

## 2026-11-03: shared libraries

- Render target updates of unchanged draws skip the lookups and EDRAM ownership walks (SDK ef9c6f9): Spyro's Adventure Level 36 about +4 % FPS where the CPU is the limit

## 2026-11-03: 0.4.1-beta.6

- The setup's version for what came since the last one: Less CPU work per draw: render target updates of unchanged draws are skipped (about +4 % FPS where the CPU is the limit)

## 2026-11-04: shared libraries

- Draws wait up to 4 ms per frame for a shader pipeline still being created instead of being skipped (SDK 9e359ad): far fewer objects missing for a frame the first time they show

## 2026-11-04: 0.4.1-beta.7

- The setup's version for what came since the last one: Fewer objects missing for a moment the first time they show (draws wait briefly for new shaders)

## 2026-11-04: shared libraries

- Full-screen passes that overwrite whole tile rows no longer get the old EDRAM contents transferred in first (SDK 36d9239): about 1 % more FPS at scale 2 in Trap Team

## 2026-11-04: 0.4.1-beta.8

- The setup's version for what came since the last one: Less copying before full-screen passes (about 1 % more FPS at 2x in Trap Team)

## 2026-11-04: shared libraries

- Overwritten-transfer skip also for full-screen triangles drawn with culling on (SDK 463a021): SuperChargers +1.5 %, Imaginators +0.7 % at scale 2; the portal menu says why the Imaginators tab is empty (lib 6424139, ImaginatorsRecomp #17)

## 2026-11-04: 0.4.1-beta.9

- The setup's version for what came since the last one: Less copying before full-screen passes in SuperChargers and Imaginators too; the portal menu explains the missing Imaginators toys

## 2026-11-04: shared libraries

- Overwritten-transfer skip also for full-screen rectangle lists (SDK c7d8aba): with the skip on vs off at scale 2, Swap Force +2.8 %, Trap Team +1.8 %

## 2026-11-04: 0.4.2-beta.1

- The setup's version for what came since the last one: Less copying before full-screen passes drawn as rectangles (Swap Force, Trap Team)

## 2026-11-04: shared libraries

- No wait at the swap for the submit thread (SDK 00bf733): Spyro's Adventure l036 61.6 -> 68.5 FPS where the CPU is the limit

## 2026-11-04: 0.4.2-beta.2

- The setup's version for what came since the last one: No more waiting at the end of each frame (Spyro's Adventure about 11 % faster where the CPU is the limit)

## 2026-11-04: shared libraries

- Less CPU work per frame (SDK 0ddcfc4: logger asked once per primary buffer, texture extents cached at a scale): Spyro's Adventure l036 68.2 -> 70.8 FPS

## 2026-11-04: 0.4.2-beta.3

- The setup's version for what came since the last one: A bit less CPU work per frame (Spyro's Adventure about 4 % faster where the CPU is the limit)

## 2026-11-05: shared libraries

- Far fewer copies to the graphics card (SDK fa164f6, clear_memory_page_state off as in Xenia): hubs at scale 2 +9 to +37 %, SuperChargers GPU-bound; Imaginators: every crystal and chest file in the portal menu (portal feee2f5, ImaginatorsRecomp #18)

## 2026-11-05: 0.4.2-beta.4

- The setup's version for what came since the last one: Far fewer copies to the graphics card (the hubs 9 to 37 % faster where the CPU is the limit); Imaginators: every crystal and chest file in the portal menu (#18)

## 2026-11-05: shared libraries

- Less CPU work per draw (SDK a0fa267: render state register blocks stored in one go, the scaled resolve answer kept per texture): Spyro's Adventure Level_036 80.8 -> 84.3, Level_006 91.1 -> 94.8 FPS at scale 2; the dev kit's shot <name> full (portal 0599229)

## 2026-11-05: 0.4.2-beta.5

- The setup's version for what came since the last one: Less CPU work per draw (Spyro's Adventure about 4 % faster where the CPU is the limit); the setup starts at 1x on weak graphics cards

## 2026-11-06: shared libraries

- Fewer copies into depth buffers at higher resolutions (SDK 20dd8d1, transfer_skip_overwritten_depth): hubs at scale 2 Trap Team 109.7 -> 112.1, Swap Force 115.8 -> 117.4, Imaginators 122.0 -> 123.3 FPS; the shared Extras rows can be cheats with options (gold and XP multipliers, portal 7be41de)

## 2026-11-06: more cheats

- Extras: always crit, elemental power everywhere, gold and XP multipliers (x2, x3, x5, x10), behind Show cheats (CoL #48, TT #20). src/hooks/attribute_cheats_hook.cpp, four midasm hooks on the game's own character attribute code, found in generated/ (debug tools: binding names beside their wrappers, listings with addresses anchored at labels and call returns): the damage code sub_82F40670 rolls 0..100 against the attack's crit chance plus the attacker's (from sub_82F39B20, with its bonus against the target's kind; the hook at 0x82F40718 makes it 100), sub_82F1E698 is the element check of the attribute bonuses (0x82F1E764, r3 = 1), sub_82F39A30 / sub_82F39940 the gold / XP multipliers of the pickup code sub_82F45FC8 (their blr, f1 times the setting). Developer kit run in level_501 with all four on: element check 0 -> 1, crit chance 2 -> 100, gold multiplier 1.03 -> 5.15, XP multiplier 1.01 -> 5.03.

## 2026-11-06: 0.4.2-beta.6

- The setup's version for what came since the last one: Fewer copies into depth buffers at higher resolutions (Trap Team about 2 % faster at 2x); Swap Force, SuperChargers and Imaginators: always crit, elemental power everywhere, gold and XP multipliers as cheats

## 2026-11-06: shared libraries

- Fewer copies before narrow full-screen passes at higher resolutions (SDK b23e3f8, transfer_skip_overwritten_partial): hubs at scale 2 Swap Force 119.4 -> 120.4, Trap Team 112.1 -> 112.5, Imaginators 123.2 -> 123.9 FPS; the RenderDoc dumps tool prints dispatch sizes (portal ffe4030)

## 2026-11-06: 0.4.2-beta.7

- The setup's version for what came since the last one: Fewer copies before narrow full-screen passes at higher resolutions (Swap Force about 1 % faster at 2x); Trap Team: always crit and elemental power everywhere as cheats

## 2026-11-06: shared libraries

- Settings are read again when the Windows user name has an accent or umlaut (SDK 62929a0); a real portal's traffic goes into the log (lib d48858a).

## 2026-11-06: 0.4.2-beta.8

- The setup's version for what came since the last one: Settings are read again with an accent or umlaut in the Windows user name; portal traffic in the log.

## 2026-11-06: shared libraries

- Any movie can be skipped with a button (Start; F4 > Game), and the settings texts read better.

## 2026-11-07: 0.4.2-beta.9

- The setup's version for what came since the last one: Any movie can be skipped with a button (Start; F4 > Game); clearer settings texts.

## 2026-11-07: shared libraries

- Raising the frame rate in F4 takes effect at once (it needed a restart).

## 2026-11-07: shared libraries

- Portal menu, Recent tab: R3 pins a figure on top, L3 removes it (keyboard F and Delete).

## 2026-11-07: 0.5.0-beta.1

- The setup's version for what came since the last one: Raising the frame rate in F4 takes effect at once; Recent tab: pin and remove figures.

## 2026-11-07: shared libraries

- 2026-11-07: release bundle: frame rate in F4, Recent pins, Enter no longer opens the pause menu, DS4Windows twin left out, idle cursor, Discord on by default.

## 2026-11-08: shared libraries

- 2026-11-08: SDK 3395338: HD texture files load in the background, Intel Arc takes the faster render target path.

## 2026-11-08: shared libraries

- The portal fixes from Core of Light #58 and #60: a portal on the WinUSB driver (set up for Dolphin or Cemu) is found, the portal menu says when no real portal is found, F4 > Portal shows the mode when Core of Light started the game, and TheBiemGamer's six portal bugs (figure names outside the code page, dumps, replugging, one file in one slot, failed saves, swaps). skylanders-portal 6f272ee.

## 2026-11-08: shared libraries

- Hybrid mode (Automatic) with a real portal (Core of Light #62, TheBiemGamer): a portal that misses the activate right after it is plugged in is set up again, a stale status no longer starts a read too early, Trap Team's J and L lights reach the real portal, and a toy whose backup file is already on the portal through the menu is left out with a message. skylanders-portal 214aed4.

## 2026-11-09: graphics

- More FPS where the graphics card is the limit: the console's 4x clears run at the sample count of the picture they clear, and a resolve copies its result straight into the textures that view it (6 to 13 % at 3x resolution). gpu_msaa_fill_at_1x = false and gpu_native_resolves = false go back. SDK 4c8f3b3.

## 2026-11-09: 0.5.0-beta.3

- The setup's version for what came since the last one: a real portal used by itself (Automatic), the Xbox 360 portal and portals on the WinUSB driver found, TheBiemGamer's portal fixes (Core of Light #60, #62), and more FPS where the graphics card is the limit (4x clears at their picture's sample count, resolves straight into the textures).

## 2026-11-09: shared libraries

- Sound output setting: Stereo for headphones on a 5.1/7.1 output (movie voices on the center channel were lost, Core of Light #61)

## 2026-11-11: shared libraries

- SDK 9e32a59: the resolution scale threshold, direct resolves from depth, integer and full-format colour targets, lazy resolve copies on by default (also at 1x). skylanders-portal 5bbc6f3: missing language folder check (Core of Light #64), portal_audio = pc (#67), older portals light up in the newer games, quicker swaps and the menu lock with a real portal (TrapTeamRecomp #22), the Monitor row (#75).

## 2026-11-11: 0.5.0-beta.4

- The setup's version for what came since the last one: more FPS where the graphics card is the limit (small render targets at 1x, direct resolves, lazy copies, native surfaces), the native 3D picture and Automatic sharpening (FSR 1 when enlarging) by default, As on the console in the presets (Core of Light #72), the Monitor row (#75), older portals light up, quicker swaps and the menu lock with a real portal (TrapTeamRecomp #22), Nederlands (#68).

## 2026-11-12: what's tested, for the README

The README's "What's tested" table (bundle/next4). Story sweep with the developer kit the night before: all 13 story
levels loaded, none failed, pictures alike to the night before. Smoke (the save route and the menus) on D3D12 and on
Vulkan with the SDK's native-surfaces fix (Core of Light #76): both ok. The other rows come from the entries
above and docs/roadmap.md.

## 2026-11-18: shared libraries

- The menus' stone frame and nicer settings rows; controller in the background with real pads.

## 2026-11-19: shared libraries

- On Vulkan at a resolution scale above 1 the depth-of-field no longer reads a pixel off (a haze round the characters).
- On Vulkan, depth a shader writes itself into a float24 depth target is no longer twice too large (Imaginators' hub light cone was missing).

## 2026-11-20: shared libraries

- Laytonator2's PlayStation button prompts (Core of Light #112).

## 2026-11-21: shared libraries

- Spyro's Adventure's key gate prompt (Core of Light #112), Series 2 Double Trouble (#117).

## 2026-11-23: shared libraries

- Vehicles' elements (CoL #56), Linux arm64 recipe (lib PR #2), the XEX image check at start-up (CoL #118), discs with other code refused (CoL #135), real portals on Linux (CoL #128), Trap Team portal speaker in Automatic (CoL #137).

## 2026-11-23: shared libraries

- F10's Save to config writes only your own choices; the games' own defaults stay out of the settings file.

## 2026-11-23: shared libraries

- Figure files ending .dmp show up in the portal menu (Core of Light Discussions #79); F4 > Mods lists the mods when Core of Light started the game (Wheels56).

## 2026-11-24: shared libraries

- Automatic reads a newly placed real figure first (SF #42).

## 2026-11-25: shared libraries

- Stereo by default, Linux start crash (/dev/shm) fixed, Linux reports private, portal driver hint, HID speaker test switch, CAS/FSR 1 on Linux.

## 2026-11-26: shared libraries

- Real portal lights during reads, off on closing, light log lines; Linux waits on time; swapper half from the menu.

## 2026-11-27: shared libraries

- The fast graphics card on laptops with two; Traptanium speaker on Windows' HID driver splits its packets by itself.

## 2026-11-28: gong for everyone

- Extras > Gong for everyone (`cheat_gong_for_everyone`, off, #20): the script binding isSensei answers yes
  (src/hooks/gong_cheat_hook.cpp, a midasm hook in its native sub_82DFA750). Developer kit runs in level_501
  with Chop Chop: the gong lights up as for a real Sensei (Ambush, the same route); ten scripts also ask at a
  figure's arrival, no Sky-Chi meter appears, and the figure file is byte for byte the one of a run with the
  cheat off. A whole gong battle with a non-Sensei is not played yet.

## 2026-11-28: shared libraries

- The portal menu next to a real swapper half; the trap light's log; Vulkan's card pick by kind.

## 2026-11-29: the launcher's pictures anew

- The figure pictures this game leaves for Core of Light (Documents\Skylanders\Pictures\Imaginators) were
  written once and kept, so the softer ones from before 0.7.0-beta.4 stayed in the launcher's profile picture
  choice and on the game's card (Core of Light #171). The portal library's picture cache takes a pictures
  version now (skylanders-portal 79aa989); this game passes 2, and pictures written before are written anew
  once. Checked by script on a folder from an older version: 591 pictures written anew, the 100 that were
  128x128 or 256x256 now 344x344 like the rest, pictures-version.txt says 2.

## 2026-11-29: shared libraries

- All six: SDK fixes from upstream (fewer hitches while shaders build on D3D12, a crash with protected memory pages, XMA music loops, textures the game changed before they were watched) and controllers: the game hears when one comes or goes, and 'press A to join' takes any controller's A.

## 2026-11-30: shared libraries

- Subspace mode (Core of Light #71): start with the game's starters, a Soul Gem frees its Skylander, the others come with first level finishes; one run across all six games.

## 2026-11-30: shared libraries

- Soul Gem run: earlier games' starters stay free; Cheats pause achievements (option, on by default); the FPS display shows only the frame rate; a plain dcbz clears the whole 128-byte cache line, as on the console; the co-op network pad (harmless without the co-op add-on).

## 2026-12-01: shared libraries

- Faster on the CPU: the recompiled code no longer takes a global lock for every atomic operation; the hybrid portal logs every light command (Core of Light #153).

## 2026-12-01: shared libraries

- Frame rate details (min/avg/max) under the FPS display; data folders with non-English letters work from settings; fresh PGO profiles.

## 2026-12-02: shared libraries

- Soul Gem run: the Minis and Imaginators' Kaos start locked, every Imaginators Soul Gem frees its own Sensei; the Kaos element in the portal menu; Spyro's Adventure: Russian text import.

## 2026-12-03: shared libraries

- Trap Team: a Wii U-style trap light option. Imaginators: creation crystals in the Soul Gem run.

## 2026-12-04: shared libraries

- All six: less CPU use (a waiting game thread naps instead of spinning; PR #4's GPU thread changes).

## 2026-12-04: shared libraries

- IM: Sky Fortress's wrecking ball works at any frame rate (30 FPS in that part).

## 2026-12-05: shared libraries

- Full gold for never-played figures (all six). SSA: player 3 plays and saves his own figure, with a HUD panel. TT: the Wii U trap light goes out with the voice. IM: Golden Arcade's duck game at 30 FPS.

## 2026-12-05: shared libraries

- Unreleased figures in Create where the game has their data (Giants, Swap Force, Trap Team, SuperChargers; Imaginators from your own files). SSA: players 1 and 2 can't leave player 3 behind. SDK: upstream memory race fix.

## 2026-12-06: shared libraries

- Spyro's Adventure's chase figures in Create; the log says why a figure file wasn't placed; a Trap Team portal's speaker no longer drops to the PC; player 3's ring in the world and a gather button (Spyro's Adventure); automatic button prompts follow the controller used last; button combinations pressed at once no longer reach the game.

## 2026-12-07: shared libraries

- a pch template change rebuilds in one build; the swapper details say how to switch halves; English upgrade text in Imaginators and SuperChargers after an English import; one-off figures known by a file's name; no red blocks in Imaginators' Creation menu at resolution scale 2

## 2026-12-07: shared libraries

- no game input while the name box is open; less CPU at a frame cap on Windows; the FPS and GPU wait lines for the whole run

## 2026-12-08: shared libraries

- player 3's own nickname; no portal check over the game's join screen

## 2026-12-08: shared libraries

- player 3 joins with A (SSA); Soul Gems for Core of Light

## 2026-12-09: shared libraries

- Soul Gems page in the game's achievements list

## 2026-12-09: shared libraries

- Menu tab rows fit inside the menu; clearer F4 labels

## 2026-12-10: shared libraries

- Trap Team minis as sidekicks; chase figures at level 5; real chase figures keep their name; the game's own icon; villain traps in the portal menu

## 2026-12-11: shared libraries

- Ended threads released (long sessions keep less), failed allocations logged

## 2026-12-11: shared libraries

- Linux builds start again (an ended thread joined once)

## 2026-12-12: shared libraries

- Native Vulkan (experimental) under Graphics interface

## 2026-12-13: shared libraries

- Native Vulkan faster readbacks; setups take /LANGUAGE=auto

## 2026-12-13: shared libraries

- Automatic render path (older Intel graphics draw right)

## 2026-12-14: shared libraries

- One copy of a game at a time (no second copy on the same saves)

## 2026-12-15: shared libraries

- Trap Team and SuperChargers: the title update (USA disc) and the portal menu keeps your Skylander on; Imaginators: a card per Imaginator; Trap Team portal speaker from the first line

## 2026-12-16: shared libraries

- Portal menu: a trap's list shows the villains you have caught first; the card stands for the trap put on last

## 2026-12-17: gong for everyone, only the gong

- Extras > Gong for everyone answers isSensei with yes for the gong's own script only (Core of Light #260: with a
  yes for every script the floor buttons of Cradle of Creation and of level 509 did nothing). The hook moved to the
  wrapper sub_82B3DCD8, where the asking script's class is known (src/hooks/gong_cheat_hook.cpp)

## 2026-12-17: shared libraries

- Much faster on Intel graphics before Arc (Direct3D 12); the Vulkan presenter keeps its pipeline between frames; the Native renderer uses its images again; hiding games in the portal menu with a trap or item on the portal no longer crashes

## 2026-12-17: shared libraries

- The portal menu shows this game's own figure pictures again when several games are installed; the log says when the graphics driver was lost with every renderer

## 2026-12-18: shared libraries

- Settings tidied up: the everyday rows first, a new run asks first; Trap Team shows a trap's villain bigger; Imaginators shows 18 more variants with their own picture

## 2026-12-21: shared libraries

- After a skipped movie the next one plays in full; the log says when a save is made or could not be made

## 2026-12-22: shared libraries

- Online co-op: a friend's own figures show their own level and gold, and up to 1024 of them are listed

## 2026-12-22: shared libraries

- New look for the portal menu and the F4 menus; a swap wheel; left and right click attack; a magic item can be chosen when the game asks for a Skylander

## 2026-12-23: shared libraries

- Faster on Intel graphics, and a faster preset for laptops; the normal version of a Skylander on its card; marks for special toys; player 2 can leave the game again; better problem reports

## 2026-12-23: shared libraries

- The Nuzlocke run; Dragon's Peak's third star; dots for a Skylander's versions

## 2026-12-24: shared libraries

- The game as a still picture behind the portal menu, a fixed order in it, the settings menu in rows

## 2026-12-25: shared libraries

- No old picture data after a level's memory is used again, Show cheats at once, Performance for new installs at 1x

## 2026-12-27: shared libraries

- Game mode switches with random Soul Gems and Adventure Packs, photo mode in all six games, safer figure saves

## 2026-12-29: shared libraries

- Our menus in ten more languages, the rules of a run are chosen before it starts, Spyro shadows without blocks, the balls of Midnight Museum roll as on the console
