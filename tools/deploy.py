"""Stage one local build on an authorized unit. Never reboot or enable SSH."""
import argparse
import hashlib
from pathlib import Path
import re
import io
import subprocess
import tarfile
from seed import validate

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = ROOT / "out/Cooper-Chen-F56-V1.0.tar"
CHECKS = ("preflight", "empty", "ready", "verify")
WRITES = ("install", "init-service", "park", "unpark", "remove", "recover-parts")

def sha(b):
    return hashlib.sha256(b).hexdigest()

def command(action, seed=None):
    if action == "init-service" and not seed:
        raise ValueError("Missing service baseline")
    if seed:
        if action not in ("install", "init-service"):
            raise ValueError("Unexpected service baseline")
        validate(seed)
    payload = PACKAGE.read_bytes()
    if sha(payload) != Path(str(PACKAGE)+".sha256").read_text().split()[0]:
        raise ValueError("Local archive changed")
    with tarfile.open(PACKAGE) as tar:
        for m in tar:
            if not m.isfile() or not re.fullmatch(r"(CooperChen/)?[A-Za-z0-9][A-Za-z0-9._-]*", m.name):
                raise ValueError("Unexpected archive member")
        receipt = sha(tar.extractfile("SHA256SUMS").read())
        if tar.extractfile("hu.sh").read() != (ROOT/"deploy/hu.sh").read_bytes():
            raise ValueError("Run build.sh first")
    if seed:
        buf = io.BytesIO(payload)
        with tarfile.open(fileobj=buf,mode="a") as tar:
            member = tarfile.TarInfo("initial")
            member.mode = 0o600
            member.size = len(seed.encode())
            tar.addfile(member,io.BytesIO(seed.encode()))
        payload = buf.getvalue()
    steps = ["""set -eu
umask 077
test "$(id -u)" = 0
test "$(uname -m)" = armv7l
df -Pk /tmp | awk 'END{exit !($4>4096)}'
d=$(mktemp -d /tmp/cooper.XXXXXX)
case "$d" in /tmp/cooper.??????) ;; *) exit 1;; esac
trap 'cd / && rm -rf "$d"' EXIT
trap 'exit 2' HUP INT TERM
cd "$d"
cat > bundle.tar""",
             f"""test "$(openssl dgst -sha256 bundle.tar | awk '{{print $NF}}')" = {sha(payload)}""",
             "tar -xf bundle.tar"]
    def run(name):
        return f"sh hu.sh {name} {name} F56-PARKED {receipt}"
    if action == "install":
        steps += [run("preflight"), run("prepare"), run("empty")]
        if seed:
            steps.append("sh seed.sh initial")
        steps += [run("install"), run("ready")]
    elif action == "init-service":
        # Only while the matching plugin is unloaded. Never replace existing records.
        steps += [run("ready"), "sh seed.sh initial",
                  "cmp initial /var/local/data/CooperChen/service.seed"]
    else:
        steps.append(run(action))
    return "\n".join(steps), payload

def main():
    p = argparse.ArgumentParser()
    p.add_argument("action", choices=CHECKS + WRITES)
    p.add_argument("--host", help="Verified SSH alias. Without it, stay offline.")
    p.add_argument("--seed", action="store_true", help="Use private/service.seed at first installation")
    args = p.parse_args()
    if args.seed and args.action != "install":
        p.error("Use --seed only with install")
    seed = None
    if args.seed or args.action == "init-service":
        try:
            seed = (ROOT / "private/service.seed").read_text()
            validate(seed)
        except (OSError, ValueError):
            p.error("请用 tools/seed.py 生成并核对本车的首次保养记录")
    script, data = command(args.action, seed)
    if not args.host:
        print("Offline only.", args.action, sha(data))
        return
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_.-]*", args.host):
        p.error("Use an SSH alias")
    if args.action in WRITES:
        print("目标", args.host, "操作", args.action, "请确认驻车、供电、备份、独立恢复和版本适配。")
        phrase = "F56-PARKED " + args.action + (" --seed" if args.seed else "")
        if input("确认本次写入请键入 " + phrase + " > ") != phrase:
            raise SystemExit("Cancelled")
    subprocess.run(["ssh", "-T", "-o", "StrictHostKeyChecking=yes", "-o", "ClearAllForwardings=yes",
                    args.host, script], input=data, check=True)
    print("PASS", args.action)

if __name__ == "__main__":
    main()
