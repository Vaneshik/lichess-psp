"""Create public install/source archives from explicit allowlists."""
import hashlib
from pathlib import Path
import re
import zipfile

ROOT = Path(__file__).resolve().parent.parent
PUBLIC_ROOT = ("Makefile", "README.md", "NOTICE.md", "LICENSE", "JSMN-LICENSE",
               "config.example.ini", "cacert.pem", ".gitignore", ".gitattributes", ".clang-format")
PUBLIC_DIRS = ("src", "tests", "tools", "docs", ".github", "third-party-licenses")


def public_files():
    files = [ROOT / name for name in PUBLIC_ROOT]
    for name in PUBLIC_DIRS:
        for path in (ROOT / name).rglob("*"):
            if path.is_file() and not any(part == "__pycache__" for part in path.parts) and path.suffix not in (".o", ".d", ".pyc", ".log", ".key", ".PBP", ".elf", ".prx"):
                files.append(path)
    return sorted(set(files))


def public_check(files):
    token_pattern = re.compile(rb"\blip_[A-Za-z0-9_]{8,}\b")
    for path in files:
        data = path.read_bytes()
        if token_pattern.search(data):
            raise SystemExit(f"Possible personal token in {path.relative_to(ROOT)}")
        if path.name == "config.ini":
            raise SystemExit("Personal config cannot be packaged")
    example = (ROOT / "config.example.ini").read_text(encoding="utf-8")
    if not re.search(r"^token\s*=\s*$", example, re.MULTILINE):
        raise SystemExit("Example token must be empty")


def main():
    version = re.search(r'^#define APP_VERSION "([0-9.]+)"', (ROOT / "src/version.h").read_text(), re.MULTILINE).group(1)
    binary = (ROOT / "EBOOT.PBP").read_bytes()
    if not binary.startswith(b"\0PBP") or b"PSP-LICHESS-TEST-BUILD" in binary:
        raise SystemExit("Not a production PSP EBOOT; refusing release")
    files = public_files()
    public_check(files)
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    install = dist / f"lichess-psp-{version}.zip"
    source = dist / f"lichess-psp-{version}-source.zip"
    with zipfile.ZipFile(install, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("PSP/GAME/LICHESS/EBOOT.PBP", binary)
        archive.writestr("PSP/GAME/LICHESS/cacert.pem", (ROOT / "cacert.pem").read_bytes())
        archive.writestr("PSP/GAME/LICHESS/config.ini", (ROOT / "config.example.ini").read_bytes())
        for name in ("README.md", "NOTICE.md", "LICENSE", "JSMN-LICENSE"):
            archive.writestr(name, (ROOT / name).read_bytes())
        for directory in ("docs", "third-party-licenses"):
            for path in (ROOT / directory).rglob("*"):
                if path.is_file():
                    archive.writestr(path.relative_to(ROOT).as_posix(), path.read_bytes())
    with zipfile.ZipFile(source, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in files:
            archive.writestr("lichess-psp/" + path.relative_to(ROOT).as_posix(), path.read_bytes())
    for path in (install, source):
        with zipfile.ZipFile(path) as archive:
            if archive.testzip() is not None:
                raise SystemExit("Archive CRC failure")
        print(path.name, hashlib.sha256(path.read_bytes()).hexdigest())
    print("Public release verified: empty config, no personal tokens, no test-build binary.")


if __name__ == "__main__":
    main()
