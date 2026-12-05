"""Read the English X68000 event scripts from the player's own disks.

Translation and guidance work tool. Nothing is written into the inputs and
no game text is stored in the repository: output goes to stdout or a path the
caller chooses (keep it outside the repository; it is derived game data).

  dump         every area in order, its event file, dialogue lines and the
               items/gold the script hands over
  find TEXT    lines containing TEXT (case-insensitive), with area and offset
  check-fixes  verify x68000/runtime/lagoon_guest_fixes.inc against the real
               game: each text original occurs exactly once in its named
               file, replacements keep length, NUL terminators and line
               width, the opening-route comparison runs with the fixes off
               (ATLAND00 is resident there), and the sword hook the runtime
               undoes is exactly what lagoon_qol.py writes

Inputs: --system <English System DIM>, or --inputs <folder or disk ZIP> to
build it the same way setup does (applying the English patch if needed).
"""

import argparse
from pathlib import Path
import re
import struct
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))

PROJECT = Path(__file__).resolve().parents[2]
FIXES = PROJECT / "x68000/runtime/lagoon_guest_fixes.inc"
NO_FIXES_FLAG = "--lagoon-no-guest-fixes"
SWORD_SITE, SWORD_ORIGINAL, SWORD_FOLLOWING = 0xF33A, bytes.fromhex("4a406600fca2"), bytes.fromhex("51ceffe4")
BUILD = PROJECT / "x68000/tools/build_atlas_player.py"
DIM_HEADER, SECTOR = 256, 1024
TEXT_OPCODE, GIVE_OPCODE, GOLD_OPCODE = 0x70, 0x13, 0x27
# Resident in guest RAM when setup compares the opening route with the
# unmodified player; a runtime text change there fails every installation.
OPENING_RESIDENT = {"ATLAND00"}
SEPARATOR = bytes((0, 0x1C, 0x70))  # string-table records: NUL, $1C, then the text opcode


def disk_files(image):
    """Yield (path, bytes) for every file on a FAT12 Lagoon DIM image."""
    body = image[DIM_HEADER:]

    def chain(cluster, size):
        sectors, seen = [], set()
        while 2 <= cluster < 1223 and cluster not in seen:
            seen.add(cluster)
            sectors.append((cluster + 9) * SECTOR)
            at = SECTOR + cluster * 3 // 2
            pair = int.from_bytes(body[at:at + 2], "little")
            cluster = pair >> 4 if cluster & 1 else pair & 0xFFF
        data = b"".join(body[at:at + SECTOR] for at in sectors)
        return data if size is None else data[:size]

    def walk(directory, prefix):
        for at in range(0, len(directory), 32):
            entry = directory[at:at + 32]
            if entry[0] == 0:
                break
            if entry[0] in (0xE5, 0x2E) or entry[11] & 8:
                continue
            stem, ext = entry[:8].rstrip().decode("ascii", "replace"), entry[8:11].rstrip().decode("ascii", "replace")
            name = stem + ("." + ext if ext else "")
            cluster, size = struct.unpack_from("<HI", entry, 26)
            if entry[11] & 0x10:
                yield from walk(chain(cluster, None), prefix + name + "/")
            else:
                yield prefix + name, chain(cluster, size)

    return dict(walk(body[5 * SECTOR:11 * SECTOR], ""))


def english_system(args, scratch):
    if args.system:
        return Path(args.system).read_bytes()
    import setup_preview
    files = setup_preview.input_files(Path(args.inputs), scratch)
    return setup_preview.prepare_disks(files, scratch).read_bytes()


class Script:
    def __init__(self, image):
        self.files = disk_files(image)
        program = self.files["LAGOON.X"]
        names = program.find(b"pAtland\x00")
        self.areas = [s.decode("ascii") for s in program[names + 1:names + 1200].split(SEPARATOR)[:50]]
        start = program.find(b"pRye bread\x00")
        # Event "give" operands index this table from 1.
        self.items = [None] + [s.decode("latin-1") for s in program[start + 1:start + 1200].split(SEPARATOR)]
        table = program.find(b"ATLAND00.BIN") - 16
        self.event_files = re.findall(rb"ivent.([A-Z0-9]+)[.]BIN", program[table:table + 1200])[:50]
        self.event_files = [name.decode("ascii") for name in self.event_files]
        if len(self.areas) != 50 or self.areas[0] != "Atland" or len(self.event_files) != 50 \
                or self.items[2] != "Mayor's letter":
            raise ValueError("This is not the supported English 0.9b System disk.")

    def event(self, name):
        return self.files[f"IVENT/{name}.BIN"]

    def records(self, name):
        """(offset, kind, value): dialogue lines, item gives and gold grants."""
        data, at, out = self.event(name), 0, []
        while at < len(data):
            if data[at] == TEXT_OPCODE and 0 in data[at:at + 96]:
                end = data.index(0, at)
                text = data[at + 1:end]
                if len(text) > 1 and all(32 <= c < 127 for c in text):
                    out.append((at, "text", text.decode("ascii")))
                    at = end + 1
                    continue
            # Opcode $13 nn gives item nn (verified: the dwarf's Upheaval Staff
            # is $13 $18, the mayor's letter $13 $02). $27 hhll follows the
            # mayor's letter with 350, the money he hands over.
            if at and data[at - 1] == 0 and data[at] == GIVE_OPCODE and at + 1 < len(data) \
                    and 0 < data[at + 1] < len(self.items) and self.items[data[at + 1]]:
                out.append((at, "give", self.items[data[at + 1]]))
                at += 2
                continue
            if out and out[-1][1] == "give" and data[at] == GOLD_OPCODE and at + 2 < len(data):
                out.append((at, "gold", int.from_bytes(data[at + 1:at + 3], "big")))
                at += 3
                continue
            at += 1
        return out


def dump(script, output):
    for area, (name, event) in enumerate(zip(script.areas, script.event_files), 1):
        print(f"== Area {area}: {name}  [{event}]", file=output)
        for offset, kind, value in script.records(event):
            if kind == "text":
                print(f"  {offset:5x}  {value}", file=output)
            else:
                print(f"  {offset:5x}  << {kind}: {value} >>", file=output)


def find(script, needle):
    needle = needle.lower()
    for area, (name, event) in enumerate(zip(script.areas, script.event_files), 1):
        for offset, kind, value in script.records(event):
            if kind == "text" and needle in value.lower():
                print(f"Area {area} {name} [{event}] +{offset:x}: {value}")


def c_string(literals):
    out = bytearray()
    for literal in re.findall(r'"((?:[^"\\]|\\.)*)"', literals):
        at = 0
        while at < len(literal):
            if literal[at] == "\\":
                code = literal[at + 1]
                out += {"0": b"\0", "\\": b"\\", '"': b'"', "n": b"\n"}[code]
                at += 2
            else:
                out += literal[at].encode("ascii")
                at += 1
    return bytes(out)


def check_fixes(script):
    source = re.sub(r"/\*.*?\*/", "", FIXES.read_text(encoding="ascii"), flags=re.S)
    calls = re.findall(r'LAGOON_TEXT_FIX\(\s*"(\w+)"\s*,((?:\s*"(?:[^"\\]|\\.)*")+)\s*,((?:\s*"(?:[^"\\]|\\.)*")+)\s*\)', source)
    failures = 0
    for name, before, after in calls:
        before, after = c_string(before), c_string(after)
        data = script.event(name)
        problems = []
        if len(before) != len(after):
            problems.append("length differs")
        if [i for i, c in enumerate(before) if c == 0] != [i for i, c in enumerate(after) if c == 0]:
            problems.append("line terminators moved")
        count = data.count(before)
        if count != 1:
            problems.append(f"original occurs {count} times in {name}")
        widest = max(len(line) for line in before.split(b"\0"))
        if any(len(line) > widest for line in after.split(b"\0")):
            problems.append("a replacement line is wider than the original passage")
        if name in OPENING_RESIDENT and not opening_comparison_disables_fixes():
            problems.append(f"resident during the opening comparison, which must run with {NO_FIXES_FLAG}")
        if after != before and after in data:
            problems.append("replacement text already present")
        status = "OK" if not problems else "FAIL: " + "; ".join(problems)
        failures += bool(problems)
        print(f"{name}: {before.split(b'\0')[1].decode('ascii', 'replace')!r} -> "
              f"{after.split(b'\0')[1].decode('ascii', 'replace')!r}  {status}")
    failures += check_sword(script)
    print(f"{len(calls)} text fixes and the sword restore checked, {failures} failed.")
    return 1 if failures or not calls else 0


def opening_comparison_disables_fixes():
    return NO_FIXES_FLAG in BUILD.read_text(encoding="utf-8")


def check_sword(script):
    """The runtime restores $F33A only when it holds lagoon_qol's sword jump."""
    from lagoon_qol import enhance_program
    original = script.files["LAGOON.X"]
    enhanced = enhance_program(original, adventure=True, expedition=True)
    site = 64 + SWORD_SITE  # Human68k header precedes the text the runtime indexes
    problems = []
    if original[site:site + 6] != SWORD_ORIGINAL or original[site + 6:site + 10] != SWORD_FOLLOWING:
        problems.append("the English program's original sword bytes differ")
    if enhanced[site:site + 2] != bytes.fromhex("4ef9") or enhanced[site + 6:site + 10] != SWORD_FOLLOWING:
        problems.append("lagoon_qol.py no longer writes the jump the runtime expects")
    source = FIXES.read_text(encoding="ascii")
    if "0x4a, 0x40, 0x66, 0x00, 0xfc, 0xa2" not in source or f"0x{SWORD_SITE:X}" not in source.upper().replace("0X", "0x"):
        problems.append("lagoon_guest_fixes.inc no longer restores these bytes at this site")
    if not opening_comparison_disables_fixes():
        problems.append(f"the opening comparison must run with {NO_FIXES_FLAG}")
    print(f"Sword ${SWORD_SITE:X}: restore {SWORD_ORIGINAL.hex(' ')}  " + ("OK" if not problems else "FAIL: " + "; ".join(problems)))
    return bool(problems)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--system", help="English System DIM.")
    source.add_argument("--inputs", help="Folder or ZIP with the Lagoon disks (as setup accepts).")
    commands = parser.add_subparsers(dest="command", required=True)
    dump_command = commands.add_parser("dump")
    dump_command.add_argument("--output", type=Path, help="Write here instead of stdout (keep outside the repository).")
    commands.add_parser("find").add_argument("text")
    commands.add_parser("check-fixes")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="lagoon-script-") as scratch:
        script = Script(english_system(args, Path(scratch)))
    if args.command == "dump":
        if args.output:
            if PROJECT in args.output.resolve().parents:
                parser.error("Keep game-derived dumps outside the repository.")
            with args.output.open("w", encoding="utf-8") as output:
                dump(script, output)
        else:
            dump(script, sys.stdout)
        return 0
    if args.command == "find":
        find(script, args.text)
        return 0
    return check_fixes(script)


if __name__ == "__main__":
    sys.exit(main())
