"""Reads the generated sample bank back from its C sources.

verify.py and listen.py use this so that what they check and play is the committed
data itself, not a fresh build. Standard library only.
"""
from __future__ import annotations

import re
from pathlib import Path

NO_LOOP = 0xFFFFFFFF
KINDS = {"SC_SMP_SUSTAIN": "sustain", "SC_SMP_DECAY": "decay", "SC_SMP_KIT": "kit",
         "SC_SMP_ONESHOT": "oneshot"}

_ARRAY = re.compile(r"const uint8_t (sc_smp_d_([a-z0-9_]+))\[(\d+)\] = \{([^}]*)\};")
_ZONE = re.compile(r"\{ (sc_smp_d_[a-z0-9_]+), (\d+)u, (\d+|SC_SMP_NO_LOOP)u?, (\d+)u, "
                   r"(\d+), (\d+), (\d+), 0, (-?\d+), (-?\d+) \},")
_INSTRUMENT = re.compile(r'\{ "([^"]*)", (\d+), (\d+), (SC_SMP_[A-Z]+), (SC_SMP_CREDIT_[A-Z]+), '
                         r'(\d+|SC_SMP_NO_CREDIT), \{ 0, 0 \} \},')
CREDITS = {"SC_SMP_CREDIT_NONE": "none", "SC_SMP_CREDIT_COURTESY": "courtesy",
           "SC_SMP_CREDIT_REQUIRED": "required"}


class BankError(Exception):
    pass


def _body(text: str, start: str) -> str:
    i = text.find(start)
    if i < 0:
        raise BankError(f"{start!r} not found")
    j = text.find("};", i)
    return text[i:j]


def read_bank(data_dir: Path) -> dict:
    """{"arrays": {zone id: bytes}, "array_file": {zone id: file name},
    "zones": [...], "instruments": [...], "kernel": [...], "defines": {...},
    "credits_text": the text of sc_smp_credits.c}"""
    arrays: dict[str, bytes] = {}
    array_file: dict[str, str] = {}
    for path in sorted(data_dir.glob("sc_smp_*.c")):
        if path.name in ("sc_smp_bank.c", "sc_smp_credits.c"):
            continue
        text = path.read_text(encoding="ascii")
        for m in _ARRAY.finditer(text):
            values = [int(v) for v in m.group(4).replace("\n", "").split(",") if v.strip()]
            if len(values) != int(m.group(3)) or any(v < 0 or v > 255 for v in values):
                raise BankError(f"{path.name}: {m.group(1)} does not hold {m.group(3)} bytes")
            if m.group(2) in arrays:
                raise BankError(f"{m.group(1)} is defined twice")
            arrays[m.group(2)] = bytes(values)
            array_file[m.group(2)] = path.name

    bank = (data_dir / "sc_smp_bank.c").read_text(encoding="ascii")
    zones = []
    for m in _ZONE.finditer(_body(bank, "const sc_smp_zone sc_smp_zones")):
        zones.append({
            "id": m.group(1)[len("sc_smp_d_"):],
            "blocks": int(m.group(2)),
            "loop_block": None if m.group(3) == "SC_SMP_NO_LOOP" else int(m.group(3)),
            "rate_q16": int(m.group(4)),
            "root_key": int(m.group(5)), "key_lo": int(m.group(6)), "key_hi": int(m.group(7)),
            "decay_cb_s": int(m.group(8)), "level_cb": int(m.group(9)),
        })
    instruments = []
    for m in _INSTRUMENT.finditer(_body(bank, "const sc_smp_instrument sc_smp_instruments")):
        instruments.append({"name": m.group(1), "first_zone": int(m.group(2)),
                            "zone_count": int(m.group(3)), "kind": KINDS[m.group(4)],
                            "credit": CREDITS[m.group(5)],
                            "credit_index": None if m.group(6) == "SC_SMP_NO_CREDIT" else int(m.group(6))})
    kernel_text = _body(bank, "const int16_t sc_smp_kernel[513]")
    kernel = [int(v) for v in kernel_text[kernel_text.index("{") + 1:].split(",") if v.strip()]

    header = (data_dir / "sc_smp_bank.h").read_text(encoding="ascii")
    defines = {m.group(1): m.group(2) for m in
               re.finditer(r"#define (SC_SMP_[A-Z_]+) (\S+)", header)}
    enum_zones = re.findall(r"^    SC_SMP_Z_([A-Z0-9_]+),$", header, flags=re.M)
    enum_instruments = re.findall(r"^    SC_SMP_I_([A-Z0-9_]+),$", header, flags=re.M)
    check_path = data_dir / "sc_smp_check.h"
    check = None
    if check_path.exists():
        text = check_path.read_text(encoding="ascii")
        check = {
            "frames": int(re.search(r"#define SC_SMP_CHECK_FRAMES (\d+)", text).group(1)),
            "step_q16": int(re.search(r"#define SC_SMP_CHECK_STEP_Q16 (\d+)", text).group(1)),
            "decoded": re.findall(r"0x([0-9a-f]{16})ull", _body(text, "sc_smp_check_decoded")),
            "render": re.findall(r"0x([0-9a-f]{16})ull", _body(text, "sc_smp_check_render")),
        }
    credits_path = data_dir / "sc_smp_credits.c"
    credits_text = credits_path.read_text(encoding="ascii") if credits_path.exists() else None
    return {"credits_text": credits_text, "check": check, "arrays": arrays, "array_file": array_file, "zones": zones,
            "instruments": instruments, "kernel": kernel, "defines": defines,
            "enum_zones": [n.lower() for n in enum_zones],
            "enum_instruments": [n.lower() for n in enum_instruments]}
