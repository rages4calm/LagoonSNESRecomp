# RecompLauncher integration

The Windows release includes `recomplauncher.json` at its root. RecompLauncher
opens **Lagoon Companion**, which still handles edition selection, original-game
verification, first setup, display options and Play. Extract the whole release.
Normal standalone use is unchanged.

This is launch and save-location integration. It deliberately does not advertise
Easy Setup, settings editing or mod management inside RecompLauncher. Those
remain in Companion; a six-of-six support badge is not the goal.

If a cached catalogue profile offers a different setup flow, use **Skip Easy
Setup**, then **Manage Game Executable** and select `lagoon.Companion.exe` from
the extracted release. Choose SNES or X68000 inside Companion and supply your
own game as described in [the playing guide](PLAYING.md).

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
