"""Offline checks for transport scripts, using only synthetic maintenance data."""
import datetime
import io
import subprocess
import sys
import tarfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import deploy, seed

record = seed.encode(datetime.date(2026, 1, 1), 20000, 48000)
assert record.startswith('V1 1 20260101 20000 28800000 22589 ')
for action in deploy.CHECKS + deploy.WRITES:
    if action == "init-service":
        continue
    s, b = deploy.command(action)
    subprocess.run(['sh', '-n'], input=s.encode(), check=True)
    assert b == deploy.PACKAGE.read_bytes() and 'reboot' not in s
    if action in deploy.CHECKS:
        assert 'F56-PARKED' in s and 'sh hu.sh install' not in s
s, b = deploy.command('install', record)
assert record not in s and deploy.sha(b) in s
with tarfile.open(fileobj=io.BytesIO(b)) as tar:
    assert tar.extractfile('initial').read() == record.encode()
    for row in tar.extractfile('SHA256SUMS').read().decode().splitlines():
        digest, name = row.split()
        assert deploy.sha(tar.extractfile(name).read()) == digest
print('PASS local packages, optional initial record, shell syntax and receipts')

late, payload = deploy.command("init-service", record)
assert payload == b and record not in late
assert late.index("sh hu.sh ready") < late.index("sh seed.sh initial")
assert "sh hu.sh install" not in late and "reboot" not in late
subprocess.run(["sh", "-n"], input=late.encode(), check=True)
for action, bad in [("init-service", None), ("verify", record),
                    ("install", record.replace("20000 ", "20001 ")),
                    ("init-service", record.replace("20260101", "20260230"))]:
    try:
        deploy.command(action, bad)
    except ValueError:
        continue
    raise AssertionError("Invalid baseline accepted")
print("PASS initial service import, delayed import, dates and checksum rejection")
