"""Assemble release archives from an explicit list of files."""
import hashlib
import json
import re
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build/dist"
OUT.mkdir(parents=True, exist_ok=True)
launch = ["Install.cmd", "install.ps1", "README.md"]
common = ["tools/install-driver.ps1", "tools/sign.ps1", "tools/packages.json", "tools/cleanup.ps1"]


def archive(name, paths):
    with ZipFile(OUT / (name + ".zip"), "w") as z:
        for dest, src in sorted(paths.items()):
            data = (ROOT / src).read_bytes()
            if src == "SOURCES.md":
                base = b"https://github.com/difome/SarienDell-5400/blob/setup-v1.4.0/"
                data = re.sub(rb"\]\(([\w./-]+\.(?:h|c|py|inf))\)",
                              lambda m: b"](" + base + m[1] + b")", data)
            if src.endswith((".md", ".py", ".json")):
                data = data.replace(b"\r\n", b"\n")
            if src.endswith((".cmd", ".ps1", ".cs", ".tsv")):
                data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
            z.writestr(ZipInfo(dest), data, compress_type=ZIP_DEFLATED)
    print(name)


all_files = {p: p for p in launch + common}
for doc in ("Prepare-Offline.cmd", "SOURCES.md", "LINUX-SOURCES.tsv"):
    all_files[doc] = doc
screens = {}
for shot in ("touchpad", "display", "power"):
    path = f"docs/screenshots/{shot}.jpg"
    screens[path] = path
all_files.update(screens)
for item in json.loads((ROOT / "tools/packages.json").read_text()):
    project, version, name = (item[k] for k in ("project", "version", "name"))
    extra = {"brightness": ["configure.ps1", "setup-startup.ps1", "start-panel.ps1", "check.ps1"]}
    single = {p: p for p in common}
    for p in launch + extra.get(project, []):
        single[p] = f"{project}/{p}"
    for ext in ("inf", "cat", "sys"):
        filename = (name.lower() if ext == "cat" else name) + "." + ext
        path = f"{project}/release/{version}-x64/{filename}"
        if hashlib.sha256((ROOT / path).read_bytes()).hexdigest() != item[ext].lower():
            raise ValueError(path)
        single[filename] = path
    all_files.update({p: p for p in single.values()})
for p in launch + ["packages.json", "CommandCenter.ps1", "CommandCenter.cmd"]:
    all_files["intel/" + p] = "intel/" + p
keyboard = {p: p for p in ("tools/sign.ps1", "tools/cleanup.ps1")}
for p in launch + ["Actions.cmd", "Functions.cmd", "mode.ps1", "RootDevice.cs"]:
    keyboard[p] = "keyboard/" + p
for p in ["SarienI8042.inf", "SarienI8042.sys", "sarieni8042.cat"]:
    path = "release/22.0.0.3-x64/" + p
    keyboard[path] = "keyboard/" + path
    if hashlib.sha256((ROOT / keyboard[path]).read_bytes()).hexdigest().upper() not in (
            ROOT / "keyboard/install.ps1").read_text():
        raise ValueError(path)
all_files.update({p: p for p in keyboard.values()})
for p in launch + ["Stress.cmd", "Stress.ps1", "check.py"]:
    all_files["cpu/" + p] = "cpu/" + p
for file in ("SarienCpu.inf", "SarienCpu.sys", "sariencpu.cat"):
    path = "cpu/release/0.1.0.3-x64/" + file
    digest = hashlib.sha256((ROOT / path).read_bytes()).hexdigest().upper()
    if digest not in (ROOT / "cpu/install.ps1").read_text():
        raise ValueError(path)
    all_files[path] = path
for file in launch + ["RootDevice.cs", "register-task.ps1"]:
    all_files["lid/" + file] = "lid/" + file
for file in ("SarienLid.inf", "SarienLid.sys", "sarienlid.cat", "Display.exe", "LidSystem.dll"):
    path = "lid/release/0.1.0.2-x64/" + file
    digest = hashlib.sha256((ROOT / path).read_bytes()).hexdigest().upper()
    if digest not in (ROOT / "lid/install.ps1").read_text():
        raise ValueError(path)
    all_files[path] = path
archive("SarienDell-5400-Setup-x64", all_files)
