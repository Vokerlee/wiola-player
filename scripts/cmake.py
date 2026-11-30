"""Resolve a configured target artifact through CMake's File API."""

import json
from pathlib import Path


def _configured_targets(directory: Path):
    reply = directory.resolve() / ".cmake/api/v1/reply"

    def read(filename):
        if Path(filename).name != filename or not filename.endswith(".json"):
            raise ValueError("CMake reply references must be local JSON filenames")
        try:
            return json.loads((reply / filename).read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            raise ValueError("Invalid CMake reply: " + str(error)) from error

    try:
        indexes = sorted(reply.glob("index-*.json"))
        if not indexes:
            raise ValueError("Configure a CMake File API codemodel-v2 query first")
        index = read(indexes[-1].name)
        model = read(index["reply"]["codemodel-v2"]["jsonFile"])
        if model["version"]["major"] != 2 or len(model["configurations"]) != 1:
            raise ValueError("Select one configured codemodel-v2 build variant")
        return model["configurations"][0]["targets"], read
    except (KeyError, TypeError) as error:
        raise ValueError("Invalid or incomplete CMake codemodel: " + str(error)) from error


def _artifact(directory, target, kind, name):
    try:
        artifacts = [
            directory.resolve() / item["path"]
            for item in target.get("artifacts", [])
            if "nameOnDisk" not in target
            or Path(item["path"]).name == target["nameOnDisk"]
        ]
        if target["type"] != kind or len(artifacts) != 1:
            raise ValueError("No unique configured " + kind + " artifact: " + name)
        return artifacts[0].resolve()
    except (KeyError, TypeError) as error:
        raise ValueError("Invalid CMake target: " + str(error)) from error


def target_artifact(directory: Path, name: str, kind: str) -> Path:
    """Read one artifact; callers decide whether to build, execute or inspect it."""
    targets, read = _configured_targets(directory)
    selected = [entry for entry in targets if entry["name"] == name]
    if len(selected) != 1:
        raise ValueError("No unique configured CMake target: " + name)
    return _artifact(directory, read(selected[0]["jsonFile"]), kind, name)


def shared_library_artifacts(directory: Path, names) -> set[Path]:
    """Follow configured build dependencies; no library names or output paths are guessed."""
    targets, read = _configured_targets(directory)
    by_id = {entry.get("id", entry["name"]): entry for entry in targets}
    pending = []
    for name in names:
        selected = [entry for entry in targets if entry["name"] == name]
        if len(selected) != 1:
            raise ValueError("No unique configured CMake target: " + name)
        pending.extend(selected)
    visited, artifacts = set(), set()
    while pending:
        entry = pending.pop()
        identity = entry.get("id", entry["name"])
        if identity in visited:
            continue
        visited.add(identity)
        target = read(entry["jsonFile"])
        if target["type"] == "SHARED_LIBRARY":
            artifacts.add(_artifact(directory, target, "SHARED_LIBRARY", entry["name"]))
        pending.extend(by_id[item["id"]] for item in target.get("dependencies", [])
                       if item["id"] in by_id)
    return artifacts
