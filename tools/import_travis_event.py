#!/usr/bin/env python3
import hashlib
import json
import re
import shutil
import tempfile
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SERVER = ROOT / "server"
TARGET = SERVER / "events" / "travis"
ORIGIN = "https://astro-online.astro-online.workers.dev/ac/api/event/travis/"
MAX_FILE = 64 * 1024 * 1024
MAX_WORDS = 2 * 1024 * 1024
NAME = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,127}\\Z")


def get_bytes(name: str, optional: bool = False) -> bytes | None:
    if not NAME.fullmatch(name):
        raise ValueError(f"Invalid event asset name: {name!r}")
    request = urllib.request.Request(
        ORIGIN + name,
        headers={"User-Agent": "Blooded.AC-event-import/1.0"},
    )
    try:
        with urllib.request.urlopen(request, timeout=180) as response:
            if response.status != 200:
                raise RuntimeError(f"Event server returned HTTP {response.status} for {name}")
            data = response.read(MAX_FILE + 1)
    except urllib.error.HTTPError as error:
        if optional and error.code == 404:
            return None
        raise
    if len(data) > MAX_FILE:
        raise RuntimeError(f"Event asset is larger than {MAX_FILE} bytes: {name}")
    return data


def sound_descriptor(value):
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


def download_verified(folder: Path, descriptor: dict) -> str:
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
    (folder / name).write_bytes(data)
    print(f"Verified {name}: {len(data):,} bytes, SHA-256 {digest}")
    return name


def main() -> None:
    SERVER.mkdir(parents=True, exist_ok=True)
    manifest_bytes = get_bytes("quest.json")
    manifest = json.loads(manifest_bytes.decode("utf-8"))
    if not isinstance(manifest, dict) or manifest.get("format") != 1:
        raise RuntimeError("Unsupported Travis event manifest format")
    if not all(key in manifest for key in ("file", "size", "sha256")):
        raise RuntimeError("Travis event manifest is missing its scenery descriptor")

    with tempfile.TemporaryDirectory(prefix="blooded-travis-", dir=SERVER) as temporary:
        folder = Path(temporary)
        (folder / "quest.json").write_bytes(manifest_bytes)
        print(f"Imported quest.json: {len(manifest_bytes):,} bytes")

        download_verified(folder, manifest)

        word_name = manifest.get("words")
        if word_name:
            if not isinstance(word_name, str) or not NAME.fullmatch(word_name):
                raise ValueError(f"Invalid word-board filename: {word_name!r}")
            words = get_bytes(word_name)
            if len(words) > MAX_WORDS:
                raise RuntimeError("The event word-board file is too large")
            (folder / word_name).write_bytes(words)
            print(f"Imported {word_name}: {len(words):,} bytes")

        music = sound_descriptor(manifest)
        if music is None:
            sound_json = get_bytes("sound.json", optional=True)
            if sound_json is not None:
                music = sound_descriptor(json.loads(sound_json.decode("utf-8")))
        if music is not None:
            download_verified(folder, music)
        else:
            raise RuntimeError("No verifiable Travis music descriptor was found")

        assets = sorted(path.name for path in folder.iterdir())
        metadata = {
            "source": "event asset import",
            "show": "travis",
            "manifest_sha256": hashlib.sha256(manifest_bytes).hexdigest(),
            "assets": assets,
        }
        (folder / "IMPORT.json").write_text(
            json.dumps(metadata, indent=2) + "\\n",
            encoding="utf-8",
        )

        if TARGET.exists():
            shutil.rmtree(TARGET)
        TARGET.parent.mkdir(parents=True, exist_ok=True)
        folder.rename(TARGET)

    print(f"Travis event assets stored locally in {TARGET.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
