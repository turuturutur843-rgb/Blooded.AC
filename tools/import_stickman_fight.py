#!/usr/bin/env python3
import hashlib
import json
import re
import shutil
import tempfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TARGET = ROOT / "server" / "events" / "fight"
ORIGIN = "https://astro-online.astro-online.workers.dev/ac/api/event/fight/"
MAX_FILE = 64 * 1024 * 1024
NAME = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,127}\\Z")


def get_bytes(name: str) -> bytes:
    if not NAME.fullmatch(name):
        raise ValueError(f"Invalid event asset name: {name!r}")
    request = urllib.request.Request(
        ORIGIN + name,
        headers={"User-Agent": "Blooded.AC-event-import/1.0"},
    )
    with urllib.request.urlopen(request, timeout=180) as response:
        if response.status != 200:
            raise RuntimeError(f"Event server returned HTTP {response.status} for {name}")
        data = response.read(MAX_FILE + 1)
    if len(data) > MAX_FILE:
        raise RuntimeError(f"Event asset is larger than {MAX_FILE} bytes: {name}")
    return data


def object_descriptor(value):
    if not isinstance(value, dict):
        return None
    body = value.get("data") if isinstance(value.get("data"), dict) else value
    for key in ("song", "sound"):
        if isinstance(body.get(key), dict):
            body = body[key]
            break
    if all(key in body for key in ("file", "size", "sha256")):
        return body
    return None


def download_verified(folder: Path, descriptor: dict, output_name: str | None = None) -> str:
    name = str(descriptor["file"])
    if not NAME.fullmatch(name):
        raise ValueError(f"Invalid asset filename in manifest: {name!r}")
    expected_size = int(descriptor["size"])
    expected_hash = str(descriptor["sha256"]).lower()
    if expected_size <= 0 or expected_size > MAX_FILE:
        raise ValueError(f"Invalid asset size for {name}: {expected_size}")
    if not re.fullmatch(r"[a-f0-9]{64}", expected_hash):
        raise ValueError(f"Invalid SHA-256 for {name}")
    data = get_bytes(name)
    if len(data) != expected_size:
        raise RuntimeError(f"Size mismatch for {name}: expected {expected_size}, received {len(data)}")
    digest = hashlib.sha256(data).hexdigest()
    if digest != expected_hash:
        raise RuntimeError(f"SHA-256 mismatch for {name}")
    destination = output_name or name
    (folder / destination).write_bytes(data)
    print(f"Imported {destination}: {len(data):,} bytes")
    return destination


def main() -> None:
    manifest_bytes = get_bytes("quest.json")
    manifest = json.loads(manifest_bytes.decode("utf-8"))
    if manifest.get("format") != 1:
        raise RuntimeError("Unsupported Stickman Fight event manifest format")
    if not isinstance(manifest.get("words"), str):
        raise RuntimeError("The Stickman Fight manifest has no word-board file")

    with tempfile.TemporaryDirectory(prefix="blooded-fight-", dir=ROOT / "server") as temporary:
        folder = Path(temporary)
        (folder / "quest.json").write_bytes(manifest_bytes)
        print(f"Imported quest.json: {len(manifest_bytes):,} bytes")

        download_verified(folder, manifest)
        word_name = manifest["words"]
        if not NAME.fullmatch(word_name):
            raise ValueError(f"Invalid word-board filename: {word_name!r}")
        words = get_bytes(word_name)
        if len(words) > 2 * 1024 * 1024:
            raise RuntimeError("The event word-board file is too large")
        (folder / word_name).write_bytes(words)
        print(f"Imported {word_name}: {len(words):,} bytes")

        music = object_descriptor(manifest)
        music_from_sound_json = music is None
        if music is None:
            music = object_descriptor(json.loads(get_bytes("sound.json").decode("utf-8")))
        if music is None:
            raise RuntimeError("No verifiable original event music was found in the event manifests")

        if music_from_sound_json:
            original = str(music["file"])
            suffix = Path(original).suffix.lower()
            if suffix not in {".ogg", ".mp3", ".wav", ".m4a"}:
                raise RuntimeError(f"Unsupported event music format: {suffix or '(none)'}")
            music_name = "sound" + suffix
        else:
            music_name = str(music["file"])
        download_verified(folder, music, music_name)

        (folder / "IMPORT.json").write_text(
            json.dumps(
                {
                    "source": "event asset import",
                    "show": "fight",
                    "assets": sorted(path.name for path in folder.iterdir()),
                },
                indent=2,
            ) + "\\n",
            encoding="utf-8",
        )
        if TARGET.exists():
            shutil.rmtree(TARGET)
        folder.rename(TARGET)

    print(f"Stickman Fight assets are now stored locally in {TARGET.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
