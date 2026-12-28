"""Build the 2018 PC subtitle WADs from a user-owned copy of each language."""
import argparse
import json
import re
import struct
from pathlib import Path

DATA = Path(__file__).resolve().parent / "translations"
SPEAKERS = ["SERPENT"] * 2 + ["SNAKE"] * 5 + ["OGRE", "OGRE", "TROLL", "DARKELFKING", "SNAKE"]
CUSTOM = re.compile(r"^\*(\d+)\*\n\[\[S:(?:SERPENT|SNAKE|OGRE|TROLL|DARKELFKING):", re.M)
ID = re.compile(r"^\*(\d+)\*", re.M)


def load_cues(path):
    rows = json.loads(path.read_text(encoding="utf8"))
    if len(rows) != len(SPEAKERS):
        raise ValueError(f"{path}: expected 12 subtitles")
    previous = 0
    for i, row in enumerate(rows):
        speaker, event, times = row["tag"].split(":")
        start, end = map(int, times.split("-"))
        if speaker != SPEAKERS[i] or not 0 <= start < end:
            raise ValueError(f"{path}: invalid speaker or timing at {i}")
        if event:
            if not re.fullmatch(r"(?:vo_|CINE_)[A-Za-z0-9_]+", event) or len(event) > 63:
                raise ValueError(f"{path}: invalid event at {i}")
        elif not i or start < previous or speaker != SPEAKERS[i - 1]:
            raise ValueError(f"{path}: invalid continuation at {i}")
        previous = end
        text = row["text"]
        if not text.strip() or any(x in text for x in ("\0", "\r", "[[")) or ID.search(text):
            raise ValueError(f"{path}: invalid text at {i}")
    return rows


def update_text(source, rows):
    header, body = source.split("\n", 1)
    entries, capacity, dialogs, lines = map(int, header.split())
    old = list(CUSTOM.finditer(body))
    ids = [int(i) for i in ID.findall(body)]
    next_id = max(ids) + 1
    if old:
        tail = body[old[0].start():].rstrip("\n")
        if len(old) not in (7, 12) or len(ID.findall(tail)) != len(old):
            raise ValueError("Unrecognized custom subtitle layout")
        lines -= len(tail.splitlines()) - 2 * len(old)
        body = body[:old[0].start()]
    numbers = [int(m[1]) for m in old] + list(range(next_id, next_id + len(rows) - len(old)))
    if len(set(numbers)) != len(numbers) or any(ids.count(i) != 1 for i in numbers[:len(old)]):
        raise ValueError("Duplicate subtitle ID")
    entries += len(rows) - len(old)
    capacity = max(capacity, max(numbers) - 99999)
    result = [body.rstrip("\n")]
    for number, row in zip(numbers, rows):
        result.append(f"*{number}*\n[[S:{row['tag']}]]\n{row['text']}")
        lines += len(row["text"].splitlines())
    return f"{entries} {capacity} {dialogs} {lines}\n" + "\n".join(result)


def rebuild(data, rows):
    def size(pos):
        return struct.unpack_from("<I", data, pos + 4)[0]

    header = data.index(b"MSGS_TXT\0") - 24
    start = header + 96
    end = start + size(header)
    pad = (end + 15) & ~15
    after = pad + 96 + size(pad)
    if (header != 65536 or end <= start or after > len(data) or data[end - 1] or
            data[pad + 24:pad + 32] != b"autopad\0" or any(data[pad + 96:after])):
        raise ValueError("Unsupported WAD layout")
    payload = update_text(data[start:end - 1].decode("utf8"), rows).encode("utf8") + b"\0"
    new_pad = (start + len(payload) + 15) & ~15
    if new_pad + 96 > after:
        raise ValueError("Insufficient WAD padding")
    out = bytearray(data)
    out[start:after] = payload.ljust(new_pad - start, b"\0") + data[pad:pad + 96].ljust(after - new_pad, b"\0")
    struct.pack_into("<I", out, header + 4, len(payload))
    struct.pack_into("<I", out, new_pad + 4, after - new_pad - 96)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, help="Directory containing r_lang_*.wad files")
    parser.add_argument("--output", type=Path, default=Path("dist/exec/wad/pc_le"))
    args = parser.parse_args()
    tables = {p.stem: load_cues(p) for p in sorted(DATA.glob("*.json"))}
    if len(tables) != 20:
        parser.error("Expected 20 translation files")
    print("Validated 20 translation files")
    if args.input is None:
        return
    files = sorted(args.input.glob("r_lang_*.wad"))
    if not files or args.input.resolve() == args.output.resolve():
        parser.error("Provide an input containing WADs and a separate output directory")
    args.output.mkdir(parents=True, exist_ok=True)
    for path in files:
        dest = args.output / path.name
        if dest.exists() and dest.samefile(path):
            parser.error("Refusing to overwrite input")
        dest.write_bytes(rebuild(path.read_bytes(), tables[path.stem[7:]]))
        print(dest)


if __name__ == "__main__":
    main()
