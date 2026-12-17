"""Generate an optional, local-only historical 0x583D service baseline."""
import datetime as dt
import os
from pathlib import Path

def encode(date, km, minutes):
    if not dt.date(2026, 1, 1) <= date <= min(dt.date.today(), dt.date(2099, 12, 31)):
        raise ValueError("日期超出范围")
    if not 0 <= km <= 999999 or not 0 < minutes < 65535 * 6 or minutes % 6:
        raise ValueError("检查里程和 0x583D 分钟值（每格 6 分钟，勿自行取整）")
    text = f"V1 1 {date:%Y%m%d} {km} {minutes * 600} {0x583d} "
    h = 2166136261
    for byte in text.encode():
        h = ((h ^ byte) * 16777619) & 0xffffffff
    return f"{text}{h:08x}\n"

def validate(record):
    # Rebuild the exact canonical record, including its FNV-1a checksum.
    try:
        fields = record.split()
        day = dt.datetime.strptime(fields[2], "%Y%m%d").date()
        ticks = int(fields[4])
        if ticks % 600 == 0 and encode(day, int(fields[3]), ticks // 600) == record:
            return
    except (ValueError, IndexError):
        pass
    raise ValueError("保养记录格式、日期或校验和不符，请重新核对")

if __name__ == "__main__":
    os.umask(0o077)
    record = encode(dt.date.fromisoformat(input("实际保养日 YYYY-MM-DD > ")),
                    int(input("当时总里程 km > ")), int(input("当时 0x583D 累计分钟 > ")))
    path = Path(__file__).resolve().parents[1] / "private/service.seed"
    path.parent.mkdir(exist_ok=True)
    with path.open("x") as f:
        f.write(record)
    print("已生成 private/service.seed，仅限本车。")
