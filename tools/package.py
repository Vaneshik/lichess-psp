"""Create public install/source archives from explicit allowlists."""
import hashlib
from pathlib import Path
import re
import struct
import zipfile

ROOT = Path(__file__).resolve().parent.parent
PUBLIC_ROOT = ("Makefile", "README.md", "NOTICE.md", "LICENSE", "JSMN-LICENSE",
               "config.example.ini", "cacert.pem", ".gitignore", ".gitattributes", ".clang-format")
PUBLIC_DIRS = ("src", "assets", "tests", "tools", "docs", ".github", "third-party-licenses")


def public_files():
    files = [ROOT / name for name in PUBLIC_ROOT]
    for name in PUBLIC_DIRS:
        for path in (ROOT / name).rglob("*"):
            if path.is_file() and not any(part == "__pycache__" for part in path.parts) and path.suffix not in (".o", ".d", ".pyc", ".log", ".key", ".PBP", ".elf", ".prx"):
                files.append(path)
    return sorted(set(files))


def public_check(files):
    token_pattern = re.compile(rb"\bli[po]_[A-Za-z0-9_]{8,}\b")
    for path in files:
        if path.name in ("config.ini", "preferences.ini", "login.token", "login.tmp"):
            raise SystemExit("Personal settings cannot be packaged")
        data = path.read_bytes()
        if token_pattern.search(data):
            raise SystemExit(f"Possible personal token in {path.relative_to(ROOT)}")
    example = (ROOT / "config.example.ini").read_text(encoding="utf-8")
    if not re.search(r"^token\s*=\s*$", example, re.MULTILINE):
        raise SystemExit("Example token must be empty")


def main():
    version = re.search(r'^#define APP_VERSION "([0-9.]+)"', (ROOT / "src/version.h").read_text(), re.MULTILINE).group(1)
    binary = (ROOT / "EBOOT.PBP").read_bytes()
    if (not binary.startswith(b"\0PBP") or b"PSP-LICHESS-TEST-BUILD" in binary
            or f"PSP-Lichess/{version} ".encode() not in binary):
        raise SystemExit("Not a production PSP EBOOT; refusing release")
    offsets = struct.unpack_from("<8I", binary, 8)
    for index, name in ((1, "icon.png"), (4, "cover.png")):
        if binary[offsets[index]:offsets[index + 1]] != (ROOT / "assets" / name).read_bytes():
            raise SystemExit(f"Missing or outdated XMB artwork: {name}")
    files = public_files()
    public_check(files)
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    install = dist / f"lichess-psp-{version}.zip"
    source = dist / f"lichess-psp-{version}-source.zip"
    with zipfile.ZipFile(install, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("PSP/GAME/LICHESS/EBOOT.PBP", binary)
        archive.writestr("PSP/GAME/LICHESS/cacert.pem", (ROOT / "cacert.pem").read_bytes())
        # Extracting an upgrade must never replace a player's config.ini.
        archive.writestr("PSP/GAME/LICHESS/config.example.ini", (ROOT / "config.example.ini").read_bytes())
        for name in ("README.md", "NOTICE.md", "LICENSE", "JSMN-LICENSE"):
            archive.writestr(name, (ROOT / name).read_bytes())
        for path in files:
            relative = path.relative_to(ROOT)
            if relative.parts[0] in ("docs", "third-party-licenses"):
                archive.writestr(relative.as_posix(), path.read_bytes())
    with zipfile.ZipFile(source, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in files:
            archive.writestr("lichess-psp/" + path.relative_to(ROOT).as_posix(), path.read_bytes())
    for path in (install, source):
        with zipfile.ZipFile(path) as archive:
            if archive.testzip() is not None:
                raise SystemExit("Archive CRC failure")
        print(path.name, hashlib.sha256(path.read_bytes()).hexdigest())
    print("Public release verified: template only, no personal tokens, production EBOOT with XMB art.")


if __name__ == "__main__":
    main()
