"""Exercise an ARM64 release with the BananaOS Store CLI in a temporary root."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile


def test(device, work, cli, catalog, package):
    app = next(a for a in json.loads(catalog.read_text())["apps"] if a["id"] == "rgdsssh")
    assert app["release"]["github"] == "cobanov/rgdsssh"
    assert device in app["devices"]
    with zipfile.ZipFile(package) as z:
        version = z.read("rgdsssh/VERSION").decode().strip()
        icon = z.read("rgdsssh/assets/icon.png")
        assert icon == (Path(__file__).resolve().parents[1] / "assets/icon.png").read_bytes()
        assert z.testzip() is None
        assert not any(n.startswith("rgdsssh/data/") for n in z.namelist())
        for name in ("rgdsssh", "dbclient"):
            header = z.read("rgdsssh/bin/" + name)[:20]
            assert header[:5] == b"\x7fELF\x02" and header[18:20] == b"\xb7\x00"
    assert package.name == app["release"]["asset"].format(version=version)
    root = work / "root"
    (root / "etc/banana").mkdir(parents=True)
    (root / "etc/banana/version").write_text("0.8.0\n")
    store = root / "data/store"
    tiles = store / "tiles"
    tiles.mkdir(parents=True)
    (work / "catalog.json").write_text(json.dumps({"schema": 1, "apps": [app]}))
    shutil.copytree(catalog.parent / "apps/rgdsssh", work / "apps/rgdsssh")
    env = {k: v for k, v in os.environ.items() if not k.startswith("RNDS_STORE_")}
    env.update(RNDS_STORE_ROOT=str(root), RNDS_STORE_PLATFORM="banana", RNDS_STORE_DEVICE=device,
               RNDS_STORE_CATALOG=str(work / "catalog.json"),
               RNDS_STORE_DOWNLOAD=work.as_uri() + "/{tag}/{asset}",
               RNDS_STORE_API=work.as_uri() + "/{repo}.json")
    release = work / ("v" + version)
    release.mkdir()
    (work / "cobanov").mkdir()
    archive = release / package.name
    shutil.copyfile(package, archive)
    asset = {"name": package.name, "size": archive.stat().st_size,
             "digest": "sha256:" + hashlib.sha256(archive.read_bytes()).hexdigest()}
    (work / "cobanov/rgdsssh.json").write_text(json.dumps([{"tag_name": release.name, "assets": [asset]}]))

    def run(*args, success=True):
        result = subprocess.run([sys.executable, str(cli), *args], env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if success and (result.returncode or "FAIL " in result.stdout):
            raise RuntimeError(result.stdout)
        return result.stdout

    assert "OK" in run("refresh")
    for name in ("icon.raw", "shot.raw"):
        assert (store / "data/media/rgdsssh" / name).stat().st_size > 12
    assert "DONE " + version in run("install", "rgdsssh")
    appdir = store / "apps/rgdsssh"
    entry = tiles / "RG DS SSH.sh"
    assert str(appdir / "launch.sh") in entry.read_text()

    def check_icon():
        assert (tiles / "images/rgdsssh-icon.png").read_bytes() == icon
        assert "./images/rgdsssh-icon.png" in (tiles / "gamelist.xml").read_text()

    check_icon()
    for name in ("launch.sh", "bin/rgdsssh", "bin/dbclient"):
        assert os.access(appdir / name, os.X_OK)
    recent = appdir / "data/ssh-recent"
    recent.parent.mkdir(exist_ok=True)
    recent.write_text("example@lab\n")
    (appdir / "VERSION").write_text("0.0.0\n")
    archive.write_bytes(b"damaged download")
    assert "Download damaged" in run("install", "rgdsssh", success=False)
    assert (appdir / "VERSION").read_text().strip() == "0.0.0"
    shutil.copyfile(package, archive)
    assert "DONE " + version in run("install", "rgdsssh")
    check_icon()
    assert recent.read_text() == "example@lab\n"
    assert (appdir / "VERSION").read_text().strip() == version
    assert "DONE" in run("remove", "rgdsssh")
    assert not entry.exists() and not (appdir / "bin").exists()
    assert recent.read_text() == "example@lab\n"
    print(device, "passed install, media, checksum rejection, upgrade, removal and history retention")


if __name__ == "__main__":
    if len(sys.argv) != 4 or not __debug__:
        sys.exit("python3 scripts/test-store.py <rocknixds-store> <catalog.json> <release.zip>")
    for model in ("rgds", "rgds-plus"):
        with tempfile.TemporaryDirectory() as tmp:
            test(model, Path(tmp).resolve(), *(Path(arg).resolve() for arg in sys.argv[1:]))
