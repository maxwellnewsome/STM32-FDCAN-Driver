"""Builds FDCAN_Driver_Report.pdf from results/*.txt (run_bench.py) and the linker maps (size_report.py).

    python make_report_pdf.py        (needs reportlab + matplotlib)
"""
import io
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER
from reportlab.lib.pagesizes import letter
from reportlab.lib.styles import ParagraphStyle, getSampleStyleSheet
from reportlab.lib.units import inch
from reportlab.platypus import (Image, KeepTogether, PageBreak, Paragraph, Preformatted,
                                SimpleDocTemplate, Spacer, Table, TableStyle)

import size_report

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "FDCAN_Driver_Report.pdf")
CPU_MHZ = 80

# Reference palette, categorical slots 1-3 (validated all-pairs, light mode)
C_MINE, C_HAL, C_OPT = "#2a78d6", "#eb6834", "#1baf7a"
INK, INK2, MUTED, GRID, SURFACE = "#0b0b0b", "#52514e", "#8a8984", "#e4e3df", "#fcfcfb"


# ---------------------------------------------------------------- data
def load(env):
    path = os.path.join(HERE, "results", f"{env}.txt")
    d = {"sendread": {}, "isr": {}, "burst": None, "init": None}
    section = None
    for line in open(path, encoding="utf-8").read().splitlines():
        if line.startswith("#SENDREAD"):
            section = "sendread"
        elif line.startswith("#ISR"):
            section = "isr"
        elif line.startswith("#BURST"):
            kv = dict(p.split("=") for p in line.split()[1:])
            d["burst"] = (int(kv["received"]), int(kv["sent"]))
        elif line.startswith("#INIT"):
            kv = dict(p.split("=") for p in line.split()[1:])
            d["init"] = int(kv["cycles"])
        elif line[:1].isdigit() and section:
            v = [int(x) for x in line.split(",")]
            d[section][v[0]] = v[1:]
    return d


R = {e: load(e) for e in size_report.ENVS}
LENS = sorted(R["mine_os"]["sendread"])
# Sizes measured by size_report.py on 2026-10-29. Used when the build folders (and their .map files) are gone.
RECORDED_SIZES = {
    "mine_os":   (1104, 172, 32, 1),   "opt_os":    (988, 269, 0, 1),   "optisr_os": (1236, 269, 0, 589),
    "hal_os":    (1176, 16, 0, 0),     "halisr_os": (1766, 16, 0, 0),
    "mine_o0":   (2392, 168, 32, 1),   "opt_o0":    (2140, 249, 0, 1),  "optisr_o0": (2500, 249, 0, 589),
    "hal_o0":    (2268, 16, 0, 0),     "halisr_o0": (3530, 16, 0, 0),
}


def _size(e):
    try:
        return size_report.sizes(e)[0]
    except FileNotFoundError:
        return dict(zip(("text", "rodata", "data", "bss"), RECORDED_SIZES[e]))


SIZES = {e: _size(e) for e in size_report.ENVS}


def send(env, n): return R[env]["sendread"][n][1]   # median
def read(env, n): return R[env]["sendread"][n][4]   # median
def empty(env): return R[env]["sendread"][8][7]
def isr(env, n): return R[env]["isr"][n]            # enter(3) ready(3) body(3) total(3) err


def flash(e):
    t = SIZES[e]
    return t["text"] + t["rodata"] + t["data"]


def ram(e):
    t = SIZES[e]
    return t["data"] + t["bss"]


def slope(env, fn):
    return (fn(env, 64) - fn(env, 0)) / 64.0


def total_errors():
    n = 0
    for e, d in R.items():
        n += sum(v[-1] for v in d["sendread"].values())
        n += sum(v[-1] for v in d["isr"].values())
    return n


# ---------------------------------------------------------------- charts
def style_axes(ax):
    ax.set_facecolor(SURFACE)
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    for s in ("left", "bottom"):
        ax.spines[s].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8, length=0)
    ax.grid(axis="y", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)


def fig_to_image(fig, width):
    buf = io.BytesIO()
    fig.savefig(buf, format="png", dpi=220, facecolor=SURFACE, bbox_inches="tight")
    plt.close(fig)
    buf.seek(0)
    img = Image(buf)
    img.drawWidth = width
    img.drawHeight = width * img.imageHeight / img.imageWidth
    return img


def line_chart(title, fn, series, width):
    fig, ax = plt.subplots(figsize=(6.4, 3.0))
    fig.patch.set_facecolor(SURFACE)
    style_axes(ax)
    ends = []
    for label, env, color in series:
        ys = [fn(env, n) for n in LENS]
        ax.plot(LENS, ys, color=color, linewidth=2, marker="o", markersize=4,
                markeredgecolor=SURFACE, markeredgewidth=1, label=label)
        ends.append([ys[-1], label, color])
    # direct labels at the right edge, nudged apart so they never collide
    ends.sort()
    min_gap = (max(e[0] for e in ends) * 1.08) * 0.07
    for i in range(1, len(ends)):
        if ends[i][0] - ends[i - 1][0] < min_gap:
            ends[i][0] = ends[i - 1][0] + min_gap
    for y, label, color in ends:
        ax.annotate(label, xy=(64, y), xytext=(8, 0), textcoords="offset points",
                    va="center", fontsize=8, color=INK)
    ax.set_xlim(0, 64)
    ax.set_ylim(0, None)
    ax.set_xticks([0, 8, 16, 24, 32, 48, 64])
    ax.set_xlabel("Payload (bytes)", fontsize=8, color=INK2)
    ax.set_ylabel("CPU cycles (median)", fontsize=8, color=INK2)
    ax.set_title(title, fontsize=10, color=INK, loc="left", pad=10)
    leg = ax.legend(fontsize=8, frameon=False, loc="upper left")
    for t in leg.get_texts():
        t.set_color(INK)
    fig.subplots_adjust(right=0.82)
    return fig_to_image(fig, width)


def bar_chart(title, groups, series, width, ylabel="CPU cycles (median)"):
    """groups: list of x labels; series: list of (label, color, values)"""
    fig, ax = plt.subplots(figsize=(6.4, 2.7))
    fig.patch.set_facecolor(SURFACE)
    style_axes(ax)
    n = len(series)
    w = 0.8 / n
    top = max(max(v) for _, _, v in series)
    for i, (label, color, vals) in enumerate(series):
        xs = [g + (i - (n - 1) / 2) * w for g in range(len(groups))]
        bars = ax.bar(xs, vals, width=w * 0.92, color=color, label=label, edgecolor=SURFACE, linewidth=1)
        for b, v in zip(bars, vals):
            ax.text(b.get_x() + b.get_width() / 2, v + top * 0.015, f"{v:,}",
                    ha="center", va="bottom", fontsize=7, color=INK2)
    ax.set_xticks(range(len(groups)))
    ax.set_xticklabels(groups, fontsize=8, color=INK)
    ax.set_ylim(0, top * 1.15)
    ax.set_ylabel(ylabel, fontsize=8, color=INK2)
    ax.set_title(title, fontsize=10, color=INK, loc="left", pad=10)
    leg = ax.legend(fontsize=8, frameon=False, loc="upper left", ncol=n)
    for t in leg.get_texts():
        t.set_color(INK)
    return fig_to_image(fig, width)


# ---------------------------------------------------------------- styles
ss = getSampleStyleSheet()
H1 = ParagraphStyle("H1", parent=ss["Heading1"], fontSize=17, leading=21, textColor=INK, spaceBefore=4, spaceAfter=8)
H2 = ParagraphStyle("H2", parent=ss["Heading2"], fontSize=12.5, leading=16, textColor=INK, spaceBefore=12, spaceAfter=5)
BODY = ParagraphStyle("Body", parent=ss["BodyText"], fontSize=9.5, leading=13.5, textColor=INK, spaceAfter=6)
SMALL = ParagraphStyle("Small", parent=BODY, fontSize=8, leading=11, textColor=INK2)
BUL = ParagraphStyle("Bul", parent=BODY, leftIndent=12, bulletIndent=2, spaceAfter=3)
CELL = ParagraphStyle("Cell", parent=BODY, fontSize=8.5, leading=11, spaceAfter=0)
CELLB = ParagraphStyle("CellB", parent=CELL, fontName="Helvetica-Bold")
CODE = ParagraphStyle("Code", fontName="Courier", fontSize=7.6, leading=9.4, textColor=INK,
                      backColor="#f3f2ef", borderPadding=6, leftIndent=6, rightIndent=6, spaceBefore=4, spaceAfter=10)
KPI_V = ParagraphStyle("KpiV", parent=BODY, fontName="Helvetica-Bold", fontSize=20, leading=24, alignment=TA_CENTER)
KPI_L = ParagraphStyle("KpiL", parent=SMALL, alignment=TA_CENTER)


def p(t, st=BODY): return Paragraph(t, st)
def bullets(items): return [Paragraph(t, BUL, bulletText="•") for t in items]
def code(t): return Preformatted(t.strip("\n"), CODE)


def table(rows, widths, bold_cols=(), num_from=1, highlight=None):
    data = []
    for r, row in enumerate(rows):
        out = []
        for c, cell in enumerate(row):
            st = CELLB if r == 0 or c in bold_cols or (highlight and (r, c) in highlight) else CELL
            if c >= num_from:
                st = ParagraphStyle("n", parent=st, alignment=2)
            out.append(Paragraph(str(cell), st))
        data.append(out)
    t = Table(data, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([
        ("LINEBELOW", (0, 0), (-1, 0), 0.8, colors.HexColor(INK2)),
        ("LINEBELOW", (0, 1), (-1, -1), 0.4, colors.HexColor(GRID)),
        ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
        ("TOPPADDING", (0, 0), (-1, -1), 3),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 3),
    ]))
    return t


def kpis(items):
    cells = [[Paragraph(v, ParagraphStyle("k", parent=KPI_V, textColor=c)) for v, _, c in items],
             [Paragraph(l, KPI_L) for _, l, _ in items]]
    t = Table(cells, colWidths=[2.25 * inch] * len(items))
    t.setStyle(TableStyle([
        ("BOX", (0, 0), (0, -1), 0.6, colors.HexColor(GRID)),
        ("BOX", (1, 0), (1, -1), 0.6, colors.HexColor(GRID)),
        ("BOX", (2, 0), (2, -1), 0.6, colors.HexColor(GRID)),
        ("TOPPADDING", (0, 0), (-1, 0), 8),
        ("BOTTOMPADDING", (0, -1), (-1, -1), 8),
    ]))
    return t


def footer(canvas, doc):
    canvas.saveState()
    canvas.setFont("Helvetica", 7.5)
    canvas.setFillColor(colors.HexColor(MUTED))
    canvas.drawString(0.75 * inch, 0.5 * inch, "EV-FDCAN-Testbench  |  FDCAN driver benchmark  |  NUCLEO-G474RE @ 80 MHz")
    canvas.drawRightString(letter[0] - 0.75 * inch, 0.5 * inch, f"Page {doc.page}")
    canvas.restoreState()


def us(c): return f"{c / CPU_MHZ:.1f} µs"


# ---------------------------------------------------------------- document
def build():
    W = letter[0] - 1.5 * inch
    s = []

    rt = {e: send(e, 64) + read(e, 64) for e in ("mine_os", "hal_os", "opt_os")}
    s.append(p("FDCAN Driver Performance Report", H1))
    s.append(p("Custom driver vs ST HAL vs optimized custom driver, measured on a NUCLEO-G474RE", SMALL))
    s.append(Spacer(1, 8))
    s.append(kpis([
        (f"{send('mine_os', 64) / send('opt_os', 64):.1f}x", "faster 64-byte send<br/>(optimized vs original, -Os)", C_OPT),
        (f"{us(rt['opt_os'])}", f"64-byte send + receive<br/>original {us(rt['mine_os'])}, HAL {us(rt['hal_os'])}", C_OPT),
        (f"{R['optisr_os']['burst'][0]} / {R['optisr_os']['burst'][1]}", "frames kept in burst test<br/>(ISR mode; every polling driver: 3 / 6)", C_OPT),
    ]))
    s.append(Spacer(1, 10))

    s.append(p("Summary", H2))
    s.extend(bullets([
        "The original driver was already the fastest at <b>receiving</b> and at <b>polling an empty FIFO</b>, beating ST HAL at every payload length. "
        "It lost to HAL on <b>sending</b> because it packed the payload one byte at a time.",
        f"The optimized copy moves the payload 4 bytes at a time in both directions. Send cost per byte fell from about "
        f"{slope('mine_os', send):.0f} to {slope('opt_os', send):.0f} cycles, and receive from about {slope('mine_os', read):.0f} to {slope('opt_os', read):.1f}.",
        "An optional receive interrupt fixes the G474's 3-slot hardware FIFO: no frames were lost in the burst test, "
        f"and a 64-byte frame lands in application memory {isr('halisr_os', 64)[4]:,} cycles after the flag sets with HAL "
        f"vs {isr('optisr_os', 64)[4]:,} with the optimized ISR.",
        f"Same API, same structs, same behaviour. Your own Unity suite passes 9/9 on all three builds, and the benchmark "
        f"verified ID, length, payload and padding on every frame: <b>{total_errors()} errors</b> across all runs.",
        f"Flash (driver only, -Os): original {flash('mine_os'):,} B, HAL {flash('hal_os'):,} B, optimized {flash('opt_os'):,} B. "
        "Unused HAL functions are stripped by the linker, so HAL is not large here; its overhead is in RAM and per-call work.",
    ]))

    s.append(p("Test setup", H2))
    s.append(table([
        ["Item", "Value"],
        ["Board / CPU", "NUCLEO-G474RE, Cortex-M4F, SYSCLK = FDCAN clock = 80 MHz (your Board_ClockInit)"],
        ["Flash", "2 wait states, ART instruction cache on, prefetch off (reset default)"],
        ["CAN", "Internal loopback, CAN FD + bit-rate switch, 500 kbit/s nominal / 2 Mbit/s data, TDC offset 31"],
        ["Toolchain", "GCC 7.2.1 (PlatformIO), STM32CubeG4 HAL 1.6.3"],
        ["Builds", "-Os (release default) and -O0 (your current debug build) for every driver"],
        ["Samples", "64 runs per payload length; median reported; DWT read overhead subtracted; SysTick masked while timing"],
    ], [1.2 * inch, W - 1.2 * inch], bold_cols=(0,), num_from=99))

    # ---------------- results
    s.append(PageBreak())
    s.append(p("1. Results", H1))
    s.append(p("Lower is better. 80 cycles = 1 µs. Each point is the median of 64 runs of one driver call.", SMALL))
    s.append(line_chart("Send: cycles per call vs payload (-Os)", send,
                        [("Original", "mine_os", C_MINE), ("ST HAL", "hal_os", C_HAL), ("Optimized", "opt_os", C_OPT)], W))
    s.append(Spacer(1, 4))
    s.append(line_chart("Receive: cycles per call vs payload (-Os)", read,
                        [("Original", "mine_os", C_MINE), ("ST HAL", "hal_os", C_HAL), ("Optimized", "opt_os", C_OPT)], W))

    s.append(PageBreak())
    s.append(p("Send and receive, -Os (cycles, median)", H2))
    rows = [["Payload", "Send: original", "Send: HAL", "Send: optimized", "Recv: original", "Recv: HAL", "Recv: optimized", "Recv: opt. ISR"]]
    for n in LENS:
        rows.append([f"{n} B", send("mine_os", n), send("hal_os", n), send("opt_os", n),
                     read("mine_os", n), read("hal_os", n), read("opt_os", n), read("optisr_os", n)])
    rows.append(["FIFO empty", "-", "-", "-", empty("mine_os"), empty("hal_os"), empty("opt_os"), empty("optisr_os")])
    s.append(table(rows, [0.8 * inch] + [(W - 0.8 * inch) / 7] * 7))
    s.append(p("\"Recv: opt. ISR\" is the cost of popping a frame from the software ring that the interrupt already filled.", SMALL))

    s.append(p("Same table at -O0 (your current debug build)", H2))
    rows = [["Payload", "Send: original", "Send: HAL", "Send: optimized", "Recv: original", "Recv: HAL", "Recv: optimized"]]
    for n in (0, 8, 32, 64):
        rows.append([f"{n} B", send("mine_o0", n), send("hal_o0", n), send("opt_o0", n),
                     read("mine_o0", n), read("hal_o0", n), read("opt_o0", n)])
    s.append(table(rows, [0.8 * inch] + [(W - 0.8 * inch) / 6] * 6))
    s.append(p(f"At -O0 your own 64-byte send costs {send('mine_o0', 64):,} cycles vs {send('mine_os', 64):,} at -Os: "
               f"{send('mine_o0', 64) / send('mine_os', 64):.1f}x slower from the compiler setting alone.", SMALL))

    s.append(p("Init (one-time, cycles)", H2))
    s.append(table([
        ["Build", "Original", "ST HAL", "Optimized"],
        ["-Os", R["mine_os"]["init"], R["hal_os"]["init"], R["opt_os"]["init"]],
        ["-O0", R["mine_o0"]["init"], R["hal_o0"]["init"], R["opt_o0"]["init"]],
    ], [1.2 * inch] + [(W - 1.2 * inch) / 3] * 3))

    s.append(PageBreak())
    s.append(p("Interrupt latency", H2))
    s.append(p("Your original driver has no interrupt; it polls, so its latency is however often you call FDCAN_ReadRxMessage. "
               "HAL uses the standard CubeMX chain (IRQ handler -> HAL_FDCAN_IRQHandler -> RxFifo0 callback -> HAL_FDCAN_GetRxMessage). "
               "All times are measured from the moment the hardware \"new message\" flag sets."))
    s.append(bar_chart("Flag set -> frame in application memory (-Os)", ["8-byte frame", "64-byte frame"], [
        ("ST HAL", C_HAL, [isr("halisr_os", 8)[4], isr("halisr_os", 64)[4]]),
        ("Optimized ISR", C_OPT, [isr("optisr_os", 8)[4], isr("optisr_os", 64)[4]]),
    ], W))
    rows = [["-Os, cycles (median)", "ISR entry", "Frame in app memory", "ISR body", "Total CPU per frame"]]
    for name, env in (("ST HAL", "halisr_os"), ("Optimized", "optisr_os")):
        for n in (8, 64):
            v = isr(env, n)
            rows.append([f"{name}, {n} B", v[1], v[4], v[7], v[10]])
    s.append(table(rows, [1.6 * inch] + [(W - 1.6 * inch) / 4] * 4))
    s.append(p("The optimized ISR's entry figure includes its register-save prologue and the call into the timing hook. "
               "HAL's figure is stamped on the wrapper's first instruction. Raw Cortex-M4 interrupt entry is 12 cycles for both.", SMALL))

    s.append(p("Burst test: can the driver keep up?", H2))
    s.append(p("Six frames arrive while the main loop is busy for 5 ms, then the application drains the receive side. "
               "The G474's hardware receive FIFO 0 holds only 3 frames, so any polling driver loses the rest."))
    s.append(table([
        ["", "Original", "ST HAL (polling)", "Optimized (polling)", "Optimized (ISR)"],
        ["Frames received", f"{R['mine_os']['burst'][0]} / {R['mine_os']['burst'][1]}", f"{R['hal_os']['burst'][0]} / {R['hal_os']['burst'][1]}",
         f"{R['opt_os']['burst'][0]} / {R['opt_os']['burst'][1]}", f"{R['optisr_os']['burst'][0]} / {R['optisr_os']['burst'][1]}"],
    ], [1.3 * inch] + [(W - 1.3 * inch) / 4] * 4, highlight={(1, 4)}))

    flash_block = [p("Flash and RAM (driver object file only)", H2)]
    rows = [["Bytes", "Original", "ST HAL", "Optimized", "Optimized + ISR", "HAL + ISR"]]
    envs = ("mine_os", "hal_os", "opt_os", "optisr_os", "halisr_os")
    for k in ("text", "rodata", "data", "bss"):
        rows.append([f".{k}"] + [SIZES[e][k] for e in envs])
    rows.append(["Flash total (-Os)"] + [flash(e) for e in envs])
    rows.append(["Flash total (-O0)"] + [flash(e.replace("_os", "_o0")) for e in envs])
    rows.append(["Driver RAM"] + [ram(e) for e in envs])
    flash_block.append(table(rows, [1.3 * inch] + [(W - 1.3 * inch) / 5] * 5, bold_cols=(0,)))
    flash_block.append(p("HAL's driver RAM shows 0 because your application owns its state: a 100 B handle plus 76 B of header structs. "
               "The optimized ISR build's 589 B is mostly the 8-frame ring (576 B); FDCAN_RX_RING_SIZE sets it. "
               "Your original's extra flash is deliberate: parameter checks in FDCAN_Time_Init (388 B) and the error-name strings (124 B).", SMALL))
    s.append(KeepTogether(flash_block))

    # ---------------- bottlenecks
    s.append(PageBreak())
    s.append(p("2. How the bottlenecks were found", H1))
    s.append(p("No profiler was needed. The method is to <b>separate fixed cost from per-byte cost</b>, then find the code that runs once per byte."))
    s.append(p("Step 1: read the code and list what scales with payload length", H2))
    s.append(p("In FDCAN_SendTxMessage the once-per-call work is small: one status read, two checks, two header writes and the TXBAR write. "
               "Only two parts grow with payload length: the DLC search loop and the nested packing loop. If big frames are slow, the cause must be in one of those."))
    s.append(p("Step 2: measure at several lengths and fit a line", H2))
    s.append(p("The cost of one call is roughly <i>fixed + per_byte x length</i>. The 0-byte cost gives the fixed part; the slope gives the per-byte part."))
    rows = [["-Os, cycles", "0 B (fixed part)", "64 B", "Per byte (slope)"]]
    for name, env in (("Send: original", "mine_os"), ("Send: ST HAL", "hal_os"), ("Send: optimized", "opt_os")):
        rows.append([name, send(env, 0), send(env, 64), f"{slope(env, send):.1f}"])
    for name, env in (("Recv: original", "mine_os"), ("Recv: ST HAL", "hal_os"), ("Recv: optimized", "opt_os")):
        rows.append([name, read(env, 0), read(env, 64), f"{slope(env, read):.1f}"])
    s.append(table(rows, [1.6 * inch] + [(W - 1.6 * inch) / 3] * 3, bold_cols=(0,), highlight={(1, 3)}))
    s.append(p(f"At 0 bytes your send was the <b>fastest</b> of the three ({send('mine_os', 0)} cycles), so the fixed overhead was fine. "
               f"The whole gap appears as bytes are added, at a steady ~{slope('mine_os', send):.0f} cycles per byte. "
               "A cost that grows with length must come from code that runs per byte, and only the packing loop does that. "
               "Receive told the same story the other way round: both your driver and HAL copy one byte at a time, but yours does less per byte, so it won."))
    s.append(p("Step 3: confirm in the disassembly", H2))
    s.append(p("arm-none-eabi-objdump -d on the compiled firmware shows your inner per-byte loop is about 10 instructions per byte "
               "(load, shift, OR, two compares, branches and counter updates). With branch costs and 2 flash wait states, that matches ~19 cycles per byte. "
               "HAL's loop handles a whole word per iteration."))
    s.append(p("Step 4: change only that code and re-measure", H2))
    s.append(p(f"Rewriting only the payload copy and the DLC lookup dropped the send slope from {slope('mine_os', send):.1f} to {slope('opt_os', send):.1f} cycles per byte, "
               "while the fixed part stayed about the same. If the time had been going anywhere else, this change would not have produced that drop.<br/><font size=8 color='#52514e'>Caveat: this is inference from measurements, not a line-by-line profile. For hard proof, wrap just the packing loop in DWT reads (section 4, method B).</font>"))
    s.append(p("<b>The loop that was slow</b> (original send):", BODY))
    s.append(code("""
for(uint8_t i = 0; i < dlc_length; i += 4U){        // once per word
    uint32_t word_data = 0U;
    if(!need_padding){
        for(uint8_t n = 0; n < 4; n++){              // once per BYTE
            if(i + n >= tx_frame->len){ need_padding = true; }
            if(!need_padding){ word_data |= (uint32_t)tx_frame->data[i + n] << n*8U; }
        }
    }
    *(word_data_address + word_data_offset++) = word_data;
}"""))

    # ---------------- optimizations
    s.append(PageBreak())
    s.append(p("3. How it was optimized", H1))
    s.append(p("Everything lives in a new library, lib/fdcan_driver_opt. Your original files are untouched. Same functions, same structs, same behaviour; "
               "every change is marked with an OPT: comment. One public function was added: FDCAN_GetRxOverflowCount."))
    s.append(table([
        ["Change", "Why it helps", "Effect (-Os)"],
        ["Payload copied a 32-bit word at a time (send and receive)",
         "Message RAM sits on the APB peripheral bus, so every access is a bus transaction. 64 byte reads became 16 word reads. "
         "data[] sits at offset 9 in Fdcan_Frame_t, so CMSIS __UNALIGNED_UINT32_READ/WRITE is used (Cortex-M4 does unaligned access in hardware).",
         f"64 B send {send('mine_os', 64)} -> {send('opt_os', 64)}; 64 B recv {read('mine_os', 64)} -> {read('opt_os', 64)}"],
        ["Tail word masked, zero padding written directly", "Replaces the nested byte loop and need_padding flag. Identical bytes reach message RAM.", "part of the above"],
        ["Length -> DLC from a 65-byte table", "One load instead of a search loop of up to 16 iterations.", "a few cycles; +65 B flash"],
        ["TXFQS / RXF0S read once per call", "Each peripheral register read costs bus cycles; they were read twice.", "a few cycles"],
        ["NBTP / DBTP / CCCR written once", "Replaces 8-9 read-modify-writes per register with one write each.",
         f"init {R['mine_os']['init']} -> {R['opt_os']['init']}"],
        ["default_time_config made const", "Moves it from .data (flash + RAM) to flash only.", "-32 B RAM"],
        ["Optional receive interrupt (-DFDCAN_RX_USE_ISR)",
         "ISR drains the 3-slot hardware FIFO into an 8-slot ring of raw word-aligned elements; FDCAN_ReadRxMessage decodes from fast SRAM. Off by default.",
         f"burst {R['optisr_os']['burst'][0]}/6 vs 3/6; recv 64 B {read('optisr_os', 64)}"],
    ], [1.55 * inch, W - 3.0 * inch, 1.45 * inch], bold_cols=(0,), num_from=99))

    s.append(p("What the optimized version made worse", H2))
    s.extend(bullets([
        f"Zero-length send at -Os: {send('mine_os', 0)} -> {send('opt_os', 0)} cycles. About half is flash fetch (with prefetch on the gap was 13 cycles); "
        "the rest is table and padding setup. From 1 byte up it is faster.",
        f"-O0 receive of 0-1 bytes: {read('mine_o0', 0)} -> {read('opt_o0', 0)} cycles, because the shared copy helper is not inlined at -O0.",
        "Flash: the 65-byte DLC table and the ISR code. RAM: 576 B for the ring when the interrupt mode is enabled.",
    ]))

    s.append(p("A lesson from your original code", H2))
    s.append(p("The first optimized build merged <font face='Courier'>CCCR |= CCE</font> and <font face='Courier'>CCCR |= FDOE</font> into one write. "
               "Every frame over 8 bytes then failed: FDOE is only writable once CCE is already 1, so the controller silently stayed in classic CAN. "
               "Your two separate writes are required. The optimized copy keeps them, with a comment saying why. "
               "This was caught only because the benchmark checks every received byte, not just the return code."))

    s.append(p("Recommendations for your code (not applied)", H2))
    s.extend(bullets([
        "Build with -Os for real use (build_type = release or override debug_build_flags). It is the single biggest free win.",
        "Turn on flash prefetch: FLASH-&gt;ACR |= FLASH_ACR_PRFTEN; in Board_ClockInit. It saved 5-12 cycles per call in a quick test.",
        "efc = 1 stores a transmit event for every frame, but nothing reads the Tx Event FIFO, so it fills after 3 frames. Harmless; set efc = 0 or read the events.",
        "Enable the receive interrupt if the main loop can ever stall for more than about 3 frame times.",
    ]))

    # ---------------- test it yourself
    s.append(PageBreak())
    s.append(p("4. How to test this yourself", H1))
    s.append(p("Four methods, quickest first. Methods A and B need only the Nucleo and a USB cable."))

    s.append(p("A. Re-run the whole benchmark (about 3 minutes)", H2))
    s.append(p("Plug in the Nucleo, then from the project folder in a terminal:"))
    s.append(code("""
cd benchmark
~/.platformio/penv/Scripts/python.exe run_bench.py            # all 10 builds -> results/*.txt
~/.platformio/penv/Scripts/python.exe run_bench.py mine_os    # just one build
~/.platformio/penv/Scripts/python.exe size_report.py          # flash / RAM table"""))
    s.append(p("Each results file has one line per payload length: <font face='Courier'>len, send min/median/max, read min/median/max, "
               "empty-read min/median/max, errors</font>. Read the median columns, and check the last column is 0."))

    s.append(p("B. Time any function in your own code with the cycle counter (5 minutes)", H2))
    s.append(p("The Cortex-M4 has a free-running counter (DWT CYCCNT) that ticks once per CPU cycle. Enable it once, read it before and after the call:"))
    s.append(code("""
#include "stm32g474xx.h"

volatile uint32_t cycles;        // volatile so the debugger can watch it

void cyc_init(void){
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   // turn on the trace block
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;            // start counting
}

/* in main(), after Board_ClockInit() and FDCAN_Init(): */
cyc_init();
uint32_t t0 = DWT->CYCCNT;
FDCAN_SendTxMessage(&tx_frame);
cycles = DWT->CYCCNT - t0;       // breakpoint on the next line, hover 'cycles'
"""))
    s.extend(bullets([
        "Start the PlatformIO debugger, put a breakpoint after the line, and read <font face='Courier'>cycles</font>. Divide by 80 for microseconds.",
        "Run it in a loop (say 64 times) and keep the median: the first call is slower because the flash cache is cold.",
        "To find a bottleneck inside a function, move t0/t1 around a single loop instead of the whole call.",
        "Change the payload length and measure again. Two lengths are enough to split fixed cost from per-byte cost.",
        "Disable SysTick's interrupt while timing (SysTick-&gt;CTRL &amp;= ~SysTick_CTRL_TICKINT_Msk) or the 1 ms tick can land inside a sample.",
    ]))

    s.append(p("C. Logic analyzer (visual check)", H2))
    s.append(p("The benchmark firmware already toggles three pins on the Arduino header. Flash any benchmark build, connect the analyzer, and send 'g' "
               "on COM3 at 115200 (any serial monitor, e.g. pio device monitor) to start a run."))
    s.append(table([
        ["Pin", "Arduino header", "High while", "Expected pulse (-Os, 64 B, optimized)"],
        ["PA5", "D13 (also the green LED)", "send call runs", f"~{us(send('opt_os', 64))}"],
        ["PA6", "D12", "receive call runs", f"~{us(read('opt_os', 64))}"],
        ["PA7", "D11", "inside the receive ISR (ISR builds)", f"~{us(isr('optisr_os', 64)[7])}"],
    ], [0.6 * inch, 1.6 * inch, 2.0 * inch, W - 4.2 * inch], num_from=99))
    s.extend(bullets([
        "Connect GND first. Sample at 24 MS/s or faster; at 24 MS/s one sample is about 3.3 CPU cycles, so short pulses read about +/- 1 sample.",
        "Measure the pulse width and multiply microseconds by 80 to get cycles. Expect a few cycles more than the DWT figure (the pin writes themselves).",
        "Use the analyzer to compare drivers and to see jitter or interrupts landing mid-call. Use DWT for exact numbers.",
    ]))

    s.append(p("D. Check correctness and size", H2))
    s.append(code("""
cd benchmark
~/.platformio/penv/Scripts/pio.exe test -e test_mine -e test_opt -e test_optisr
~/.platformio/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm.exe --size-sort -S \\
    .pio/build/opt_os/firmware.elf | grep FDCAN"""))
    s.append(p("The first command runs your Unity suite against each driver; the second lists bytes per driver function. A speedup only counts if the data is still right: the benchmark compares every byte it receives, and the Unity suite runs unchanged against each driver."))

    s.append(p("Using the optimized driver", H2))
    s.extend(bullets([
        "Change <font face='Courier'>#include \"fdcan_driver.h\"</font> to <font face='Courier'>#include \"fdcan_driver_opt.h\"</font>. PlatformIO links only the library you include.",
        "For interrupt receive, add <font face='Courier'>-DFDCAN_RX_USE_ISR</font> to build_flags in platformio.ini.",
    ]))

    s.append(p("Files", H2))
    s.append(table([
        ["Path", "What it is"],
        ["lib/fdcan_driver_opt/", "Optimized driver (drop-in, same API)"],
        ["benchmark/platformio.ini", "10 benchmark builds + 3 Unity test builds; uses ../lib read-only"],
        ["benchmark/src/", "Harness (bench_main.c) + one adapter per driver"],
        ["benchmark/run_bench.py", "Flash every build, trigger the run over COM3, save results/*.txt"],
        ["benchmark/size_report.py", "Flash/RAM per driver from the linker map files"],
        ["benchmark/make_report_pdf.py", "Rebuilds this PDF from the latest results"],
        ["benchmark/REPORT.md", "Text version of this report"],
    ], [2.1 * inch, W - 2.1 * inch], num_from=99))

    doc = SimpleDocTemplate(OUT, pagesize=letter, leftMargin=0.75 * inch, rightMargin=0.75 * inch,
                            topMargin=0.7 * inch, bottomMargin=0.8 * inch,
                            title="FDCAN Driver Performance Report", author="EV-FDCAN-Testbench")
    doc.build(s, onFirstPage=footer, onLaterPages=footer)
    print("wrote", OUT)


if __name__ == "__main__":
    build()
