"""Build + flash every benchmark env, trigger a run over the ST-LINK VCP and save the output.

    ~/.platformio/penv/Scripts/python.exe run_bench.py [env ...] [--port COM3]
"""
import os
import subprocess
import sys
import time

import serial  # ships with PlatformIO's python

HERE = os.path.dirname(os.path.abspath(__file__))
PIO = os.path.join(os.path.expanduser("~"), ".platformio", "penv", "Scripts", "pio.exe")
ENVS = ["mine_os", "opt_os", "optisr_os", "hal_os", "halisr_os",
        "mine_o0", "opt_o0", "optisr_o0", "hal_o0", "halisr_o0"]


def run_env(env, port):
    print(f"=== {env}: build + upload", flush=True)
    r = subprocess.run([PIO, "run", "-e", env, "-t", "upload"], cwd=HERE,
                       capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout[-3000:], r.stderr[-3000:])
        raise SystemExit(f"upload failed for {env}")

    time.sleep(1.0)
    with serial.Serial(port, 115200, timeout=0.5) as s:
        s.reset_input_buffer()
        s.write(b"g")
        out, start = b"", time.time()
        while b"#END" not in out:
            out += s.read(4096)
            if time.time() - start > 30:
                raise SystemExit(f"timeout waiting for {env}:\n{out.decode(errors='replace')}")
    text = out.decode(errors="replace")
    os.makedirs(os.path.join(HERE, "results"), exist_ok=True)
    with open(os.path.join(HERE, "results", f"{env}.txt"), "w") as f:
        f.write(text)
    print(text, flush=True)


if __name__ == "__main__":
    args = sys.argv[1:]
    port = "COM3"
    if "--port" in args:
        i = args.index("--port")
        port = args[i + 1]
        del args[i:i + 2]
    for env in (args or ENVS):
        run_env(env, port)
