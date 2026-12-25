# Changelog

## 0.6.16 — December 25, 2026

- **Companion opens again after an update.** Updating an existing SNES setup to 0.6.14
  or 0.6.15 in Companion showed "The native game build changed" and closed the program.
  It now opens Game setup: choose your ROM once and play. Saves and settings stay.
  Already stuck? Double-click **Choose ROM.cmd** in your Lagoon folder, or extract the
  0.6.16 ZIP over it.
- **Moved or copied Lagoon folders can be set up again**, with saves and settings kept.
- **The X68000 soundtrack plays from any folder name**, including names with an
  apostrophe, `&`, `+` or accented letters, such as `Bob's Games`. If yours stayed
  silent, change any setting in Companion and press Apply once.
- All three fixes are by g8x0. Windows only. Both games are unchanged; the SNES engine
  stays 0.5.5.

## 0.6.15 — December 21, 2026

- **Area names show again in widescreen.** Entering a new area, the original game
  names it on the black screen between areas ("Gold Cave"). In widescreen and the
  zoomed-out views that card was painted over, so it never appeared; it now shows
  exactly as it does in 4:3, for the same moment. 4:3 is unchanged. Thanks to the
  streamer who noticed.
  Windows only; the SNES engine is now 0.5.5. Linux and macOS stay 0.5.3.
- **Updating from 0.6.14:** the new engine asks for **Game setup** once with your
  original ROM. Saves and settings stay where they are.

## 0.6.14 — December 19, 2026

- **Screen shake setting.** Options → Display → Screen shake. Turn it off and boss
  quakes keep the picture still; the quake, its sound and its timing are unchanged.
  On by default. Thanks to gabbycat4, whose fork had the idea.
  Windows only; the SNES engine is now 0.5.4. Linux and macOS stay 0.5.3.
- **Updating from 0.6.13:** the new engine asks for **Game setup** once with your
  original ROM. Saves and settings stay where they are.

## 0.6.13 — December 12, 2026

- **RecompLauncher Big Picture mode.** Pressing Play in Big Picture mode now starts
  the game straight away, full screen, instead of opening Companion's window, which
  needed a mouse. A windowed setting is used again after the game closes.
- **One Lagoon in RecompLauncher.** SNES Enhanced and X68000 Enhanced are now two
  editions of one game: RecompLauncher 0.95 Beta 2 and newer shows a single Lagoon
  and asks which edition you own. Thanks to Xarishark for the change.

## 0.6.12 — December 6, 2026

- **RecompLauncher Easy Setup.** Lagoon now shows as two games in RecompLauncher,
  SNES Enhanced and X68000 Enhanced. Easy Setup asks for your SNES ROM (checked
  against the known good copy) or your X68000 disk ZIP and sets the game up for you,
  using the same steps as Companion's own setup. A wrong file is sent back with the
  reason. Standalone Companion is unchanged.

## 0.6.11 — December 5, 2026

- Fix **Update X68000 game** instantly closing when the installed game is current.
  Manually opened updater windows now retain a readable completion status and
  log until you close them. Automatic startup/update completion still returns
  to Companion after success; failed and cancelled builds keep their result visible.
- Added a hidden-desktop regression check that reproduces the premature close,
  then verifies the actual launcher button, readable status and automatic return.
- Launcher-only hotfix. X68000 runtime remains 0.6.7; SNES remains 0.5.3.
  No game rebuild, game-file replacement, save or RecompLauncher manifest changes.

## 0.6.10 — December 5, 2026

- **One update flow:** Companion restarts after a package update and automatically
  completes a required X68000 game rebuild. Opening a freshly extracted update or
  a RecompLauncher installation performs the same local check. Cached private
  inputs and tools are reused; no rebuild when the installed recipe already matches.
- **Clear versions:** the sidebar and Updates window show Companion and X68000
  game versions separately, with **UPDATE NEEDED** on an older game. If a build
  fails or you defer it, the previous verified game stays available and the warning
  remains. Updates offers a direct way to finish the game update.
- **Faster shop and portrait UI:** remove 40 unnecessary settling frames after
  successful resource loading, about 0.72 seconds at the game's 55.46 Hz. Keep one
  settling frame, loading/retry checks, window animation and story-script timing.
- RecompLauncher still owns managed package updates. Companion only completes
  the local game build; manifest and save paths are unchanged.
- X68000 runtime 0.6.7; quick-state format and source identity unchanged. Includes
  the 0.6.9 sound-drift fix. SNES engine and Linux/macOS downloads remain 0.5.3.
- Verified focused shop/portrait replays, matching UI and quest/inventory state,
  shop cancellation, automatic update success/failure and managed-launch behavior.
  These checks are not a new full campaign or a guarantee of zero device latency.

## 0.6.9 — December 5, 2026

- **X68000 sound no longer drifts behind the game on 60 Hz screens.** The player
  kept the X68000's 61.46 Hz boot rate after Lagoon switched to its real
  55.46 Hz mode. On a 60 Hz screen, display sync then locked to the wrong rate:
  the game ran about 8% fast and sound fell further behind every minute
  (seconds of delay on sword hits, shield bumps, jumps and shop sounds). The
  player now follows the rate the game actually runs at. Screens at 75 Hz and
  above were never affected.
- X68000 runtime 0.6.6/view8. After updating Companion, run **Update X68000
  game** once. Saves, settings and quick states are kept.

## 0.6.8 — December 5, 2026

- X68000 Instant text now bypasses the common post-glyph timing routine, including animated and specially delayed text. The previous two branch patches missed those paths.
- Drawing and script/page-advance logic remain intact. Partial Instant patches in old quick states are restored before applying the shared hook.
- The text hook no longer depends on the unrelated sword/spare-code hooks. Original/hold text modes restore the exact original routine.
- Updated the text-speed help and current Companion updater labels. RecompLauncher manifest, save identity and managed-updater rules are unchanged.
- X68000 runtime 0.6.5/view7, snapshot format/view unchanged. After updating Companion, run **Update X68000 game** once. SNES remains unchanged.


Windows Companion releases. Earlier versions are described in their
[GitHub release notes](https://github.com/rages4calm/LagoonSNESRecomp/releases).
The Linux, Intel Mac and Apple Silicon downloads remain SNES-only 0.5.3.

## 0.6.7 — X68000 fixes apply on every boot, Instant text, text speed everywhere

Everything in this release is for the **X68000 Enhanced** edition. After
updating, press **Update X68000 game** once in Companion. Saves, settings and
quick states are kept. The SNES engine is unchanged (label 0.5.3).

- **X68000 text speed works on every text box.** Holding Jump now also speeds
  up plain text-box scenes such as Nasir's family at the bakery and the church,
  not only portrait conversations. The title and opening keep their own pace.
- **Instant text** (Companion's X68000 Gameplay page, Text speed): each page
  appears at once. Pages still wait for your press, and deliberate pauses in a
  scene are kept.
- **0.6.6 fixes now apply on every boot.** On some boots 0.6.6 patched the
  game before it had finished loading. Ordinary enemies then could not be hurt
  by the sword, and Minimum damage, the door step and the EXP/gold cheat
  silently stayed off, so a weak sword did nothing to Samson. The runtime now
  waits until loading is done and repairs that damage in a running game.
  Press **Update X68000 game** once.
- **X68000 setup waits for a busy tools folder** for up to two minutes, with a
  message, instead of failing when another setup or a virus scan holds it.

## 0.6.6 — X68000 doorways, Minimum damage, EXP/gold cheat, boss hints

Everything in this release is for the **X68000 Enhanced** edition. After
updating, press **Update X68000 game** once in Companion. Saves, settings and
quick states are kept. The SNES engine is unchanged (label 0.5.3).

- **Doorways no longer stall.** Nassel walks three pixels per step. If a full
  step would stop just short of a door or exit, he now takes a 2- or 1-pixel
  step instead. Before, some positions could never reach the exit from
  Samson's chamber, even with the Exorcist Blade. Walking speed is unchanged.
- **Minimum damage** (Companion's X68000 Gameplay page, off by default): a
  sword hit that would roll 0 does 1 instead, so a weak sword can still wear a
  boss down. Magic keeps its original damage, so element immunity still holds.
  Enemies the game makes immune to the sword still turn it aside.
- **Cheat: EXP and gold** (same page): enemy and boss rewards from 2x (the
  Enhanced default) up to 8x. Totals stop at 65535 instead of wrapping.
- **Boss hints in the Atlas Journal.** Each boss region now says what to do next
  and which sword and level work. For example: "Samson: Short sword from
  level 7, 8 is faster."

## 0.6.5 — X68000 original 4:3, hold-Jump text speed, smoother scrolling

Everything in this release is for the **X68000 Enhanced** edition. After
updating, press **Update X68000 game** once.

- **Original 4:3 picture** (in-game settings row or **Alt+W**), at every zoom.
- **Hold Jump to speed up text** while a page prints. Nothing is skipped or
  confirmed for you. **Text speed** on Companion's new X68000 Gameplay page
  chooses Hold Jump (default) or Normal.
- **Smoother scrolling:** Sync to display now defaults to **Locked**, so a 60 Hz
  screen no longer tears or repeats a frame about every 0.7 seconds. A choice
  you already made in the F1 menu is kept.
- **Translation fixes:** five unclear lines of the English 0.9b patch are fixed
  in memory, never on your disks. They cover the mayor's letter and 350 gold,
  Voloh's three castles, "Atland", the Tempest Staff line and Giles's Potion.
- **Giles goes home** after the potion-free rescue instead of blocking the cave.
- **Original X68000 sword contact.** The SNES edition keeps its reach.
- **Atlas notes for every area**, taken from what the characters say.
