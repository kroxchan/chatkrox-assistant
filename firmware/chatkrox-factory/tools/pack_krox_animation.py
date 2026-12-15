"""Convert the supplied 320x320 basketball AVIs to bounded JPEG frame packs."""
import argparse
from io import BytesIO
from pathlib import Path
from struct import pack, unpack_from

from PIL import Image

CLIPS = {"idle": ("idle_listening.avi", 48), "thinking": ("thinking_working.avi", 60),
         "speaking": ("speaking.avi", 48), "dunk": ("milestone_dunk.avi", 47)}


def avi_frames(data):
    def walk(start, end, in_movi=False):
        while start + 8 <= end:
            tag, size = unpack_from("<4sI", data, start)
            body, next_chunk = start + 8, start + 8 + size + (size & 1)
            if next_chunk > end:
                raise ValueError(f"Truncated AVI chunk at {start}")
            if tag in (b"RIFF", b"LIST") and size >= 4:
                kind = data[body:body + 4]
                if kind in (b"AVI ", b"AVIX", b"movi", b"rec "):
                    yield from walk(body + 4, body + size, in_movi or kind == b"movi")
            elif in_movi and tag in (b"00dc", b"00db"):
                yield data[body:body + size]
            start = next_chunk
    if data[:4] != b"RIFF" or data[8:12] != b"AVI ":
        raise ValueError("Expected an AVI RIFF file")
    yield from walk(0, len(data))


def normalized_frame(data):
    end = data.rfind(b"\xff\xd9")
    if end < 0 or data[:2] != b"\xff\xd8":
        raise ValueError("Expected a complete JPEG")
    data = data[:end + 2]
    with Image.open(BytesIO(data)) as source:
        if source.size != (320, 320) or source.info.get("progressive"):
            raise ValueError("Expected 320x320 baseline JPEGs")
        source.load()
    return data


def write_pack(path, frames, expected):
    if len(frames) != expected:
        raise ValueError(f"{path.name}: expected {expected}, got {len(frames)} frames")
    path.write_bytes(pack("<4sI", b"KRX1", len(frames)) +
                     b"".join(pack("<I", len(frame)) + frame for frame in frames))
    print(f"{path.name}: {len(frames)} frames, {path.stat().st_size} bytes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    write_pack(args.output / "still.krx",
               [normalized_frame((args.source / "krox_320x320.jpg").read_bytes())], 1)
    for name, (file_name, count) in CLIPS.items():
        frames = [normalized_frame(frame)
                  for frame in avi_frames((args.source / file_name).read_bytes())]
        write_pack(args.output / f"{name}.krx", frames, count)


if __name__ == "__main__":
    main()
