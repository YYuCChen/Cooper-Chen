"""Read a fixed allowlist from an already authorized OpenSSH alias."""
import argparse, os, re, subprocess, sys, tarfile, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "toolchain"))
from jcw_arm import OEM

paths = [*OEM.values(), "usr/local/lib/libvmost.so.1.6.0", "usr/local/lib/libvmostclient.so.1.6.0"]
parser = argparse.ArgumentParser()
parser.add_argument("--from-ssh", metavar="ALIAS")
args = parser.parse_args()
if not args.from_ssh:
    print("No connection. Required files:", *paths, sep="\n")
    sys.exit()
if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_.-]*", args.from_ssh):
    parser.error("Use a verified SSH configuration alias.")
os.umask(0o077)
folder = Path(__file__).resolve().parents[1] / "private"
folder.mkdir(exist_ok=True)
dest = folder / "runtime.tar"
if dest.exists():
    sys.exit("private/runtime.tar already exists")
cmd = "set -e; test $(uname -m) = armv7l; test $(id -u) = 0; cd /; tar cf - " + " ".join(paths)
with tempfile.NamedTemporaryFile(dir=folder) as f:
    subprocess.run(["ssh","-T","-o","StrictHostKeyChecking=yes","-o","ClearAllForwardings=yes",
                    args.from_ssh,cmd],check=True,stdout=f)
    with tarfile.open(f.name) as archive:
        if sorted(archive.getnames()) != sorted(paths):
            sys.exit("Unexpected runtime members")
        for member in archive:
            if not member.isfile() or archive.extractfile(member).read(7) != b"\x7fELF\x01\x01\x01":
                sys.exit("Expected regular ELF32 LE files")
    os.link(f.name, dest)
print("Saved private/runtime.tar locally")
