# RecompLauncher integration

The Windows release includes `recomplauncher.json` at its root. In RecompLauncher
Lagoon has two editions, **SNES Enhanced** and **X68000 Enhanced**. RecompLauncher
0.95 Beta 2 and newer shows them as one Lagoon and asks in Easy Setup which edition
you own; older versions show two games. Easy Setup asks each edition for its own file:

- SNES Enhanced: your clean Lagoon (USA) ROM (`.sfc`/`.smc`, 1 MiB). It is
  checked against the known good copy (CRC32 `d2554270`).
- X68000 Enhanced: your Lagoon disk ZIP, or the folder with its four `.dim` disks.

Easy Setup then runs `lagoon.Companion.exe --recomplauncher-prepare`, which does
the same work as Companion's own setup: it verifies and selects the ROM, and builds
the X68000 game from your disks (the first time downloads verified build tools and
takes several minutes). A wrong file is sent back to its row with the reason. Every
new release runs the step again: editions that are already set up finish at once,
and an X68000 game from an older release gets the same cached rebuild as **Update
X68000 game**. Play opens Companion on that edition. Normal standalone use is
unchanged.

**Big Picture mode.** When Play is pressed in RecompLauncher's Big Picture mode
(`RECOMPLAUNCHER_MODE=bigpicture`), Companion skips its own window and starts the
edition straight away, full screen, so a controller is all you need. If your window
mode is Windowed, that run uses borderless full screen (X68000: Borderless · fit)
and your setting is put back when the game closes. If the game is stopped before
Companion can do that, the next Companion start puts it back. An edition that is
not set up yet opens Companion's setup instead. Quit with the controller from the
game's own menu: SNES **Options → Sound → Quit to desktop**, X68000 **R2 → Quit**.

If you prefer Companion's own setup, use **Skip Easy Setup**: Play then opens
Companion, where you choose SNES or X68000 and supply your game as described in
[the playing guide](PLAYING.md).

## Updates

Companion treats an installation as RecompLauncher-managed when RecompLauncher
starts it (`RECOMPLAUNCHER=1`) or when the installation contains RecompLauncher's
`recompdata` folder, so opening `lagoon.Companion.exe` by hand from a
RecompLauncher install is managed too. Managed installations hide the
package-update buttons, and package checks, downloads and apply/resume are
refused. Update that installation through RecompLauncher. A normally extracted
release has no `recompdata` folder and keeps its GitHub updater. Starting Companion
after a managed update automatically finishes any required X68000 game rebuild
using the player's private cached inputs. This is a local build, not a package
download or replacement. An unchanged game needs no rebuild. **Update X68000
game** remains available to retry or finish a deferred build; both versions and
an **UPDATE NEEDED** warning remain visible until it succeeds. Saves stay in place.

## Save locations

The manifest lists SNES saves/configuration/keybindings and the current X68000
User Disk, quick states, achievements, map history and preferences. It never
selects the generated executable, original game disks or ROM. No save format,
achievement system or game setting was changed by this integration.

RecompLauncher supports a wildcard in the final filename, not in a directory
component. The X68000 paths therefore use the current supported source identity:
`282c71a8ffd441a16144c5684d3c4fb31ea083943ca8ae032b1cc407c4334383`.
If a future conversion changes that identity, add the new save paths while
retaining the old paths for migration. Do not replace them with a whole game
folder: that would include private game media.

Setup receipts and machine-specific absolute-path profiles are not portable
saves. After moving an installation or restoring on another PC, select your own
ROM/disks again and complete setup if requested. Existing saves remain local.
RecompLauncher's backup/restore UI needs separate testing in that application;
manifest validation alone is not an end-to-end backup test.

Reference: [RecompLauncher developer guide](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md).
