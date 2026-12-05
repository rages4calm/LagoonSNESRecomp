"""Focused text regression using a privately built Atlas Preview executable.

No game data is bundled. Use a fresh output folder outside a shared installation.
Each replay has its own private data directory; the immutable player is hard-linked.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tas_route import Snapshot


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("player", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    player = args.player.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    routes = {
        "church": ("11101 11651 joy 4 1\n11681 11709 joy 6 1\n11719 11749 joy 4 1\n"
                   "12190 12342 joy 4 1\n12360 12371 joy 8 1\n", 12550),
        "mayors-wife": ("11101 11157 joy 4 1\n11164 11292 joy 6 1\n11300 11345 joy 4 1\n", 11800),
    }
    rows = {}
    pictures = {}
    for name, (events, frames) in routes.items():
        for mode in ("normal", "instant", "hold") if name == "church" else ("normal", "instant"):
            work = output / (name + "-" + mode)
            work.mkdir()
            local = work / player.name
            os.link(player, local)
            (work / "input.tsv").write_text(events, encoding="ascii")
            command = [str(local), "--headless", "--mute", "--auto-disk", "--frames", str(frames),
                       "--input-events", "input.tsv", "--lagoon-guest-fixes", "--lagoon-text-check",
                       "--state-slot", "end.rrstate", "--state-save-at", str(frames - 1),
                       "--capture", "end.ppm"]
            if mode == "instant":
                command += ["--lagoon-instant-text"]
            if mode == "hold":
                command += ["--lagoon-text-hold", "12360-12550"]
            result = subprocess.run(command, cwd=work, capture_output=True, text=True, timeout=180, check=True)
            (work / "run.log").write_text(result.stdout + result.stderr, encoding="utf-8")
            match = re.search(r"Text printing (\d+) frames in (\d+) runs, hold fast (\d+) frames, Jump hidden (\d+) frames",
                              result.stdout + result.stderr)
            assert match, "Missing text instrumentation"
            printing, runs, fast, hidden = map(int, match.groups())
            state = Snapshot(work / "end.rrstate")
            assert state.word(0xa868) == (0x4e75 if mode == "instant" else 0x4a39)
            assert state.byte(0x4d2f) == 1, "Page advanced automatically"
            assert printing == 0 if mode == "instant" else printing > 0
            if mode == "hold":
                assert fast > 0 and hidden > 0, "Hold acceleration/input suppression failed"
            pictures[name, mode] = hashlib.sha256((work / "end.ppm").read_bytes()).hexdigest()
            rows[name + "-" + mode] = dict(printing_frames=printing, runs=runs, fast_frames=fast,
                                          jump_hidden_frames=hidden, waits_for_confirmation=True)
            # Raw RAM and captured game art are disposable, not public fixtures.
            (work / "end.rrstate").unlink()
            (work / "end.ppm").unlink()
            local.unlink()
    assert pictures["mayors-wife", "normal"] == pictures["mayors-wife", "instant"], "Finished page differs"
    receipt = dict(passed=True, player_sha256=hashlib.sha256(player.read_bytes()).hexdigest(), cases=rows,
                   mayors_wife_finished_page_identical=True,
                   scope="Two real dialogue routes, no complete campaign or every-NPC claim")
    (output / "receipt.json").write_text(json.dumps(receipt, indent=2), encoding="utf-8")
    print(json.dumps(receipt))


if __name__ == "__main__":
    main()
