"""Emit a build matrix for module changes, shared tooling or a full audit."""
import json
import os
import subprocess

modules = {
    "javascript": ("javascript-typescript", "ubuntu-24.04"),
    "kotlin": ("java-kotlin", "ubuntu-24.04"),
    "qt": ("c-cpp", "macos-15"),
    "swift": ("swift", "macos-15"),
}


def select(base, head):
    if not base or not head or not base.strip("0"):
        return set(modules)
    comparison = "..." if os.environ["GITHUB_EVENT_NAME"] == "pull_request" else ".."
    diff = subprocess.run(
        ["git", "diff", "--name-only", "--no-renames", "-z", base + comparison + head],
        capture_output=True,
    )
    if diff.returncode:
        return set(modules)  # A force push can remove the base.
    changed = set()
    for path in os.fsdecode(diff.stdout).split("\0"):
        if not path or path.endswith(".md") or path == "LICENSE":
            continue
        if path in {".github/npm-release.mjs", ".github/workflows/publish-npm.yml"}:
            changed.add("javascript")
            continue
        module = path.split("/", 1)[0]
        if module not in modules:
            return set(modules)
        changed.add(module)
    return changed


if __name__ == "__main__":
    selected = select(os.getenv("BASE"), os.getenv("HEAD"))
    matrix = [
        {"module": name, "language": language, "runner": runner}
        for name, (language, runner) in modules.items() if name in selected
    ]
    print("modules=" + json.dumps(matrix, separators=(",", ":")))
