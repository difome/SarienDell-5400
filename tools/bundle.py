"""Assemble release archives from an explicit list of files."""
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build/dist"
OUT.mkdir(parents=True, exist_ok=True)
launch = ["Install.cmd", "install.ps1", "README.md"]
common = ["tools/install-driver.ps1", "tools/sign.ps1", "tools/packages.json", "tools/cleanup.ps1"]


def standalone_readme(project):
    guide = (ROOT / "README.md").read_text(encoding="utf-8")
    title, details = (ROOT / project / "README.md").read_text(encoding="utf-8").split("\n", 1)
    repo = "https://github.com/difome/SarienDell-5400/tree/main/"
    intro = guide[guide.index("![Windows 10]"):guide.index("## [Download")]
    steps = guide[guide.index("### First installation"):guide.index("**Offline**")]
    steps = steps.replace("### First installation", "## First installation")
    steps = steps[:steps.index("4. Extract")] + (
        "4. Extract the entire driver ZIP and run **Install.cmd** as administrator.\n\n"
    ) + steps[steps.index("To leave Test Mode"):]
    shots = guide[guide.index("## Windows 10 screenshots"):guide.index("## If setup fails")]
    shots = shots.replace("## Windows 10 screenshots", "## Windows 10 screenshots\n\n"
                          "These examples show the full setup. This ZIP installs only " + title[2:] + ".")
    issues = guide[guide.index("## If setup fails"):]
    specific = {"| Intel download": "intel", "| Only touchpad": "touchpad",
                "| Brightness slider": "brightness", "| Keyboard setup": "keyboard"}
    issues = "\n".join(line for line in issues.splitlines()
                       if not any(line.startswith(prefix) and project != owner
                                  for prefix, owner in specific.items()))
    issues = issues.replace(r"brightness\Install.cmd", "Install.cmd")
    details = details.replace("See [SarienKeys](../keys/) for F5 and F6.",
                              "SarienI8042 22.0.0.2 handles F5 and F6 directly. "
                              "Use [SarienKeys](../keys/) only for the legacy keyboard.")
    details = details.replace("`./build.ps1` here", "`./build.ps1`")
    source = f"Build commands apply to the [source folder]({repo}{project}/)."
    doc = "\n\n".join(part.strip() for part in
                      (title, intro, steps, "## Driver notes", source, details, issues, shots))
    for folder in ("brightness", "keyboard", "keys"):
        for prefix in ("", "../"):
            doc = doc.replace(f"]({prefix}{folder}/)", f"]({repo}{folder}/)")
    return (doc + "\n").encode("utf-8")


def archive(name, paths, project=None):
    if project:
        paths = {**paths, **screens}
    with ZipFile(OUT / (name + ".zip"), "w") as z:
        for dest, src in sorted(paths.items()):
            data = (standalone_readme(project) if project and dest == "README.md"
                    else (ROOT / src).read_bytes())
            if src.endswith((".cmd", ".ps1")):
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
    extra = {"brightness": ["configure.ps1", "check.ps1"]}
    single = {p: p for p in common}
    for p in launch + extra.get(project, []):
        single[p] = f"{project}/{p}"
    for ext in ("inf", "cat", "sys"):
        filename = (name.lower() if ext == "cat" else name) + "." + ext
        path = f"{project}/release/{version}-x64/{filename}"
        if hashlib.sha256((ROOT / path).read_bytes()).hexdigest() != item[ext].lower():
            raise ValueError(path)
        single[filename] = path
    archive(f"{name}-{version}-x64", single, project)
    all_files.update({p: p for p in single.values()})
for p in launch + ["packages.json", "CommandCenter.ps1", "CommandCenter.cmd"]:
    all_files["intel/" + p] = "intel/" + p
keyboard = {p: p for p in ("tools/sign.ps1", "tools/cleanup.ps1")}
for p in launch + ["Actions.cmd", "Functions.cmd", "mode.ps1", "RootDevice.cs"]:
    keyboard[p] = "keyboard/" + p
for p in ["SarienI8042.inf", "SarienI8042.sys", "sarieni8042.cat"]:
    path = "release/22.0.0.2-x64/" + p
    keyboard[path] = "keyboard/" + path
    if hashlib.sha256((ROOT / keyboard[path]).read_bytes()).hexdigest().upper() not in (
            ROOT / "keyboard/install.ps1").read_text():
        raise ValueError(path)
all_files.update({p: p for p in keyboard.values()})
archive("SarienI8042-22.0.0.2-x64", keyboard, "keyboard")
archive("SarienDell-5400-Setup-x64", all_files)
archive("Intel-Command-Center-1.100.5688.0-Setup-x64",
        {p: "intel/" + p for p in ("CommandCenter.cmd", "CommandCenter.ps1")})
