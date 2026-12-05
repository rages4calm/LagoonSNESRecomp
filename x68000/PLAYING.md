# X68000 Enhanced

See [the controls guide](../docs/PLAYING.md#x68000-enhanced) and
[automatic setup instructions](../docs/BUILDING.md#x68000-local-build-and-setup).

Choose **X68000 Enhanced** in Companion, select your supported four-disk Lagoon
**ZIP or folder**, and press **Set up game**. Compatible firmware and verified
portable Python/build tools download automatically. No manual Python, compiler,
administrator installation or firmware-file hunt is required. The setup window
shows progress; leave it open until setup finishes, then press **Play**.

Setup never downloads Lagoon disks. Your local executable embeds the supplied
game and stays private. Custom IPL/CGROM files remain optional under **Use
custom firmware (advanced)**. **Setup X68000.cmd** also works with your game
ZIP or extracted disks under **Inputs/X68000/**.

## Controls at a glance

These are Xbox-style physical controller labels; other pads may print different
symbols. The full guide explains guest keyboard mode and all Atlas controls.

| Action | Keyboard | Controller |
| --- | --- | --- |
| Move | Arrows | D-pad |
| Sword | Hold S, then move into an enemy | Hold A, then move into an enemy |
| Jump / talk / original dialogue confirm | D | B |
| Skip opening | Enter | Start |
| Items / Equipment | I / E | LB / RB |
| Original Save / Load | Guest F1 | Y |
| Atlas | Ctrl+M | R3 |
| World zoom: 1x / 1.25x / 1.5x | Ctrl+Z | L2 |
| Widescreen / original 4:3 | Alt+W | Settings |
| Settings / Quit | Ctrl+comma | R2 |
| Quick save / quick load | F8 / F9 | Use keyboard shortcuts |

Original conversations and Save/Load confirm with **B / D**. Sword cancels a
yes/no question to No. Atlas/Settings confirm with **A / Enter**. **LB/RB**
switches Atlas tabs; **L2/R2** browses visited rooms. In full guest keyboard mode,
use **Ctrl+F8 / Ctrl+F9** for host quick states. **Ctrl+Alt+K** switches keyboard
modes. [Complete controls and saves](../docs/PLAYING.md#x68000-enhanced).

## Included enhancements

- Expanded 16:9 scenery with square pixels, centered camera and live zoom;
  new installations use 1.25x. The zoomed HUD stays at the bottom.
- Original 4:3 view (Alt+W, in-game Settings or Companion's Picture setting):
  only the game's own picture, with no widened scenery or zoom.
- The original X68000 sword contact, art and damage/death behavior. Hold the
  weapon and move to attack.
- Three-pixel walking steps, eight extra jump-peak updates and sixteen extra
  ordinary-hit protection updates; stronger damaging magic and 2x EXP/gold.
  A step that would stop short of a doorway shortens to 2 or 1 pixel, so
  doors such as Samson's chamber exit never stall.
- Optional **Minimum damage** (Companion, off by default): a sword hit always
  does at least 1 damage. Magic and enemies meant to be beaten another way are
  unchanged. Optional **Cheat: EXP and gold** raises the 2x rate up to 8x.
- 18 starting HP and eight base defense; faster menus, dialogue and door waits.
- Hold Jump while a page of dialogue prints to print it at fast-forward speed
  (sound pauses meanwhile). Nothing is skipped: release Jump and press it again
  to continue. Companion's Text speed setting can turn this off or choose
  Instant, where each page appears at once.
- Four unclear lines of the English 0.9b patch are corrected in memory: the
  mayor's letter and 350 gold (buy a sword, armor and shield), Voloh's three
  castles, Atland's name in the gnome village and the Tempest Staff line.
- Potion-free Giles rescue, automatic disk changes and a ready-to-save User Disk.
- A 49-map scenery Atlas with notes for every area, boss hints (suggested sword and level), regional journal, item help, eight offline awards,
  controller navigation, live audio/zoom settings and a confirmed Quit action.

Gameplay changes are built in. Giles returns to town through the original event;
there is no escort or SNES-style Thor tablet hunt here. Select the Fur Cloak in
Items to wear it in cold regions. Carrying it alone does not protect Nassel.

The X68000 edition retains its compatibility/runtime support. The SNES edition's
native main-CPU claim does not describe this version. Saves and achievements
are separate; use Companion's ordinary-slot copy tool for older X68000 saves.
Never replace the new bootable User Disk with a whole old disk, since it contains
game files as well as progress. Recreate incompatible quick states.

## Opening and updates — Windows 0.6.1

The title/prologue play at normal speed;
**Start / Enter** skips them. Windowed and Borderless fit enlarge the original
picture proportionally, while Borderless pixel perfect keeps integer scaling.
Opening artwork retains square pixels and natural sidebars, including in Stretch
mode. Gameplay widescreen and world zoom do not squeeze or zoom the opening.
New windows use up to 1280×720; existing window preferences are kept.

**Updates → Update Companion + installed games** updates Companion, restarts it,
and finishes any required X68000 game build using cached inputs/tools. The
sidebar shows both versions and **UPDATE NEEDED** if the game is still older.
An unchanged runtime needs no rebuild. If a build fails or you cancel, your
previous verified game stays available; retry through **Updates → Finish X68000
game update** or **Update X68000 game**. Select your game ZIP again if requested.
RecompLauncher keeps control of managed package updates; Companion still finishes
the required local game build on startup. Saves and settings stay in place.
Close the game before applying updates. Ordinary saves remain the preferred way
to carry progress between incompatible runtime/quick-state versions.

**Upgrading from 0.6.0:** close both games and Companion, extract the entire
current ZIP over the existing release folder and replace packaged files. Keep
**local/** and **local-x68000/**; the ZIP contains neither. Reopen Companion,
let the automatic game update finish, selecting your disk ZIP again if asked.
Future package updates use **Updates**.
For locally modified application files, use a fresh folder and the
[manual save-transfer instructions](../docs/PLAYING.md#manual-updates).
