"""Per-driver flash/RAM from each env's linker map (only sections that survived --gc-sections).

    ~/.platformio/penv/Scripts/python.exe size_report.py
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
DRIVER_OBJS = {
    "mine": ["fdcan_driver.o"],
    "opt": ["fdcan_driver_opt.o"],
    "hal": ["stm32g4xx_hal_fdcan.o"],
}
ENVS = ["mine_os", "opt_os", "optisr_os", "hal_os", "halisr_os",
        "mine_o0", "opt_o0", "optisr_o0", "hal_o0", "halisr_o0"]

SEC_RE = re.compile(r"^ (\.\S+|COMMON)\s*(?:\n\s+|\s+)(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(\S+)", re.M)


def kind(sec):
    if sec.startswith(".text"):
        return "text"
    if sec.startswith(".rodata"):
        return "rodata"
    if sec.startswith(".data"):
        return "data"
    if sec.startswith(".bss") or sec == "COMMON":
        return "bss"
    return None


def driver_of(env):
    return "hal" if env.startswith("hal") else ("opt" if env.startswith("opt") else "mine")


def sizes(env):
    path = os.path.join(HERE, ".pio", "build", env, "firmware.map")
    text = open(path, encoding="utf-8", errors="replace").read()
    text = text[text.index("Linker script and memory map"):]
    objs = DRIVER_OBJS[driver_of(env)]
    tot = {"text": 0, "rodata": 0, "data": 0, "bss": 0}
    syms = []
    for m in SEC_RE.finditer(text):
        sec, addr, size, obj = m.group(1), int(m.group(2), 16), int(m.group(3), 16), m.group(4)
        k = kind(sec)
        if k and size and addr and any(obj.endswith(o) or obj.endswith("(" + o + ")") for o in objs):
            tot[k] += size
            syms.append((sec, size))
    return tot, syms


if __name__ == "__main__":
    print("env,text,rodata,data,bss,flash_total,ram_total")
    for env in ENVS:
        try:
            t, syms = sizes(env)
        except FileNotFoundError:
            continue
        flash = t["text"] + t["rodata"] + t["data"]
        ram = t["data"] + t["bss"]
        print(f"{env},{t['text']},{t['rodata']},{t['data']},{t['bss']},{flash},{ram}")
    print()
    for env in ["mine_os", "opt_os", "optisr_os", "hal_os", "halisr_os"]:
        _, syms = sizes(env)
        print(f"--- {env}")
        for s, n in sorted(syms, key=lambda x: -x[1]):
            print(f"  {n:5d}  {s}")
