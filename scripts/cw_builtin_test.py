"""CW DECODE panel in isolated QEMU. Virtual audio, keys and transmit only.

Instruction-paced QEMU: unpaced, the model drops about a fifth of the audio.
Run from a build directory that holds sdk/ and qemu-machine/:
    python cw_builtin_test.py FLASH SHOTS_DIR [RECORDING.wav]
IDLE=9999 (default) reports no finger as tag 0 with X and Y at 9999, the signal
that locked the first build on the radio. IDLE=ff uses the emulator's usual tag.
PACE=wall runs unpaced and only checks that the screen reports the lost audio.
"""
import os
from pathlib import Path
import subprocess
import sys
import time
import wave

from PIL import Image, ImageChops
from panel_capture import panel as p
from test_cw_live import morse

TX = 0x203902d4
SET_SCREEN, SD_CARD = 0x13, 0x2f
MENU_PAGE = 0x203de193                          # 0 = page 1, 1 = page 2
PAGE_1, PAGE_2, TILE = (181, 246), (275, 246), (52, 78)
TOP, WIDTH = 150, 28
TEXT = "CQ CQ CQ DE K9KJ K9KJ"
HOLD, CLR, SPD, TONE, CLOSE = ((48 + 96 * i, TOP + 107) for i in range(5))
IDLE = {"9999": "00270f270f", "ff": "ff"}[os.environ.get("IDLE", "9999")]
UNPACED = os.environ.get("PACE") == "wall"
flash, shots = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
shots.mkdir(parents=True)
p.QMP, p.FPS = f"/tmp/cwb-{os.getpid()}.qmp", f"/tmp/cwb-{os.getpid()}.fp"
api = p.nm(p.HERE / "build/loader.elf")["g_api"]
app = p.nm(p.HERE / "build/cw/app.elf")


def raw_touch(self, x, y, settle=2.0, hold=0.5):
    self.fp.raw(f"w 13 00{x:04x}{y:04x}")
    time.sleep(hold)
    self.fp.raw(f"w 13 {IDLE}")
    time.sleep(settle)


def slow_press(self, key, settle=2.0):
    self.fp.press(key, 0.5)
    time.sleep(settle)


p.Emu.touch, p.Emu.press = raw_touch, slow_press


def play(path, gain=1.0):
    with p.qmp_open(p.QMP) as sock:
        reply = p.qmp_cmd(sock, "qom-set", path="/machine/ssif", property="af-file",
                          value=f"{path},gain={gain}")
    p.check("error" not in reply, f"virtual audio: {path.name}")


def rows(e):
    at = app["panel"] + LINES
    return [e.read(at + (WIDTH + 1) * r, WIDTH + 1).split(b"\0")[0].decode() for r in range(4)]


def lost(e):
    return e.word(app["loss"] + BLOCKS)


def field(e, offset):
    return e.word(app["panel"] + offset)


def screen(e):
    return e.read(p.CURRENT_SCREEN, 1)[0]


def picture(e, name, box=(0, 0, 480, 272)):
    e.shot(name)
    return Image.open(e.shots / f"{name}.png").convert("RGB").crop(box)


def change(a, b):
    diff = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 24 else 0)
    return 100 * diff.histogram()[255] / (a.width * a.height)


def shown(e):
    return e.word(app["visible"]) == 1 and e.word(p.GR3 + 4) & 1 == 1


def open_set(e):
    e.press("MENU")
    if e.read(MENU_PAGE, 1)[0]:                 # the radio remembers the page
        e.touch(*PAGE_1)
    e.touch(430, 180); e.touch(448, 170)


def open_page_2(e):
    e.press("MENU")
    if not e.read(MENU_PAGE, 1)[0]:
        e.touch(*PAGE_2)
    p.check(e.read(MENU_PAGE, 1)[0] == 1, "MENU page 2 is up")


def stock_menu(e):
    """Only the first tile on page 2 may differ from stock."""
    open_page_2(e)
    page = picture(e, "menu-page-2")
    dark = (15, 45, 88, 90)
    p.check(max(max(c) for _, c in page.crop(dark).getcolors(99999)) > 90, "tile 1 shows an icon")
    p.check(all(max(max(c) for _, c in page.crop((x, y, x + 60, y + 45)).getcolors(99999)) < 90
                for x, y in [(110, 45), (204, 45), (298, 45), (392, 45), (16, 145), (110, 145), (204, 145)]),
            "tiles 2 to 8 are still empty")
    e.touch(145, 78)
    p.check(e.read(MENU_PAGE, 1)[0] == 1 and e.word(api + 8) == 0, "tile 2 still does nothing")
    e.touch(430, 180, 3)
    p.check(screen(e) == SET_SCREEN, "SET on page 2 still opens")
    e.touch(448, 170, 3)
    p.check(max(max(c) for _, c in picture(e, "set-page-2").crop((10, 215, 400, 265)).getcolors(99999)) < 90,
            "SET has its seven stock rows")
    e.press("EXIT", 3)
    e.press("MENU"); e.touch(*PAGE_1)
    e.touch(52, 78, 3)
    p.check(screen(e) == 8 and e.word(api + 8) == 0, "tile 1 on page 1 still opens SCOPE")
    e.press("EXIT", 3)
    p.check(screen(e) == 0, "back on the main screen")


def open_cw(e, name):
    open_page_2(e)
    e.fp.raw(f"w 13 00{TILE[0]:04x}{TILE[1]:04x}")
    time.sleep(1)
    e.shot(f"{name}-pressed")
    e.fp.raw(f"w 13 {IDLE}")
    time.sleep(4)
    e.shot(name)
    p.check(e.word(api + 8) != 0 and shown(e), "CW panel is up")
    p.check(e.word(api + 12) == 0, "input is not grabbed")
    p.check(screen(e) == 0, "stock main screen is underneath")
    first = e.word(app["received"])
    time.sleep(2)
    p.check(e.word(app["received"]) > first, "receive audio is arriving")


def closed(e, how):
    p.check(all(e.word(api + o) == 0 for o in (8, 12, 16, 20)),
            f"{how}: idle, input, audio and panel hooks released")
    p.check(e.word(p.GR3 + 4) & 1 == 0, "overlay off")


def menu_works(e, how, panel):
    """MENU opens over the panel, and EXIT brings the main screen back."""
    before = picture(e, f"{how}-0")
    e.press("MENU")
    after = picture(e, f"{how}-1")
    p.check(change(before, after) > 20, f"{how}: MENU key opens the menu")
    if panel:
        p.check(not shown(e), f"{how}: panel makes way for the menu")
    e.press("EXIT", 3)
    p.check(change(before, picture(e, f"{how}-2")) < 20, f"{how}: EXIT leaves the menu")
    if panel:
        p.check(shown(e), f"{how}: panel returns")


def until(ready, limit):
    end = time.time() + limit
    while time.time() < end:
        if ready():
            return True
        time.sleep(1)
    return False


def wait_text(e, want, limit):
    return until(lambda: want in " ".join(rows(e)), limit)


def steps(e, recording):
    e.fp.raw(f"w 13 {IDLE}")
    time.sleep(1)
    e.shot("main")
    stock_menu(e)
    open_cw(e, "cw-open")
    p.check(rows(e) == [""] * 4, "no text from quiet receive audio")

    if UNPACED:
        time.sleep(5)
        count, gaps = lost(e), e.word(app["gaps"])
        e.shot("cw-lost")
        print("     LOST", count, "SDK gaps", gaps)
        p.check(count >= gaps * 9 // 10 > 0, "lost audio is counted")
        e.touch(*CLR, 0)
        p.check(lost(e) < count, "CLR restarts the count")
        return

    print("-- stock controls with the panel up")
    menu_works(e, "menu", True)
    top = (0, 0, 480, TOP)
    before = picture(e, "dial-0", top)
    e.fp.dial(400); time.sleep(3)
    p.check(change(before, picture(e, "dial-1", top)) > 1 and shown(e), "main dial still tunes")
    e.touch(88, 16)
    e.shot("mode")
    p.check(not shown(e), "touching the mode button opens Icom's MODE window")
    e.press("EXIT", 3)
    p.check(shown(e), "panel returns after MODE")

    e.press("M.SCOPE", 4)
    e.shot("scope")
    p.check(shown(e), "panel stays up under Icom's spectrum scope")

    print("-- decoding")
    clip = shots / "cq.wav"
    with wave.open(str(clip), "wb") as out:
        out.setnchannels(1); out.setsampwidth(2); out.setframerate(12000)
        out.writeframes(morse(TEXT, 20, 700, noise=100).tobytes())
    play(clip)
    ok = wait_text(e, "DE K9KJ K9KJ", 150)
    e.shot("cw-text")
    print("     rows", rows(e), "gaps", e.word(app["gaps"]), "breaks", e.word(app["breaks"]),
          "LOST", lost(e), "WPM", field(e, WPM), "draws", e.word(app["draws"]))
    p.check(ok, "decoded DE K9KJ K9KJ from the receive path")
    p.check(lost(e) == 0, "LOST is 0")

    print("-- panel buttons")
    e.touch(*SPD); wpm = field(e, LOCK_WPM)
    e.touch(*HOLD); held = field(e, HOLDING)
    e.shot("cw-locked")
    p.check(wpm > 0 and held == 1, f"SPD locks at {wpm} WPM and HOLD is on")
    e.touch(*SPD); e.touch(*HOLD)
    p.check(field(e, LOCK_WPM) == 0 and field(e, HOLDING) == 0, "SPD and HOLD go back off")
    e.touch(*CLR)
    p.check(rows(e) == [""] * 4, "CLR empties the text")

    print("-- touch that never lifts")
    e.fp.raw(f"w 13 00{HOLD[0]:04x}{HOLD[1]:04x}")
    p.check(until(lambda: e.word(api + 24) == 1 << 31, 60), "a held touch is given back to the radio after 3 s")
    e.fp.raw(f"w 13 {IDLE}"); time.sleep(2)
    p.check(field(e, HOLDING) == 0, "and does not press the button")
    menu_works(e, "after-held", True)

    print("-- SD Card menu, for Homebrew Apps and Firmware Update")
    open_set(e); e.touch(150, 117, 3); e.shot("sd-menu")
    p.check(screen(e) == SD_CARD, "SD Card menu opens")
    closed(e, "SD Card menu")
    for _ in range(4):
        if screen(e):
            e.press("EXIT")
    open_cw(e, "cw-after-sd-menu")

    print("-- closing")
    e.touch(*CLOSE, 3)
    closed(e, "CLOSE")
    menu_works(e, "after-close", False)
    open_cw(e, "cw-reopen")
    p.check(rows(e) == [""] * 4, "starts clean the second time")
    open_page_2(e)
    e.touch(*TILE, 4)
    p.check(shown(e) and screen(e) == 0, "choosing DECODE while it runs returns to it")

    if recording:
        play(recording)
        begun, state = time.time(), ""
        while time.time() - begun < 200 and state != "done":
            time.sleep(1)
            with p.qmp_open(p.QMP) as sock:
                state = p.qmp_cmd(sock, "qom-get", path="/machine/ssif", property="af-status")["return"]
            if int(time.time() - begun) == 40:
                e.shot("cw-recording-mid")
        time.sleep(3)
        p.check(state == "done", "recording played to the end")
        e.shot("cw-recording")
        print("     recording rows", rows(e), "gaps", e.word(app["gaps"]), "LOST", lost(e))
        p.check(lost(e) == 0, "LOST stays 0 through the recording")
        p.check(field(e, TOTAL) > 20, "recorded CW produced text")

    print("-- virtual transmit")
    before = e.read(TX, 1)[0]
    e.press("TRANSMIT", 3)
    e.shot("tx-on")
    keyed = e.read(TX, 1)[0]
    print(f"     TX byte {before:#x}, after TRANSMIT key {keyed:#x}")
    p.check(before >> 7 == 0, "opening and using the panel did not transmit")
    if keyed >> 7:
        p.check(e.word(app["paused"]) == 1, "decoder paused while transmitting")
        before = lost(e)
        p.check(before == 0, "nothing counted lost while transmitting")
        e.press("TRANSMIT", 3)
        p.check(e.read(TX, 1)[0] >> 7 == 0, "TRANSMIT key ends transmit")
        p.check(until(lambda: e.word(app["paused"]) == 0, 20), "decoder resumed")
        time.sleep(5)
        print("     LOST", lost(e), "SDK gaps", e.word(app["gaps"]), "breaks", e.word(app["breaks"]))
        p.check(lost(e) == 0, "transmit is not counted as lost audio")
    else:
        print("NOT TESTED: the virtual radio did not enter transmit")
    p.check(shown(e), "panel still up")
    e.press("EXIT", 3)
    e.shot("after-exit-key")
    closed(e, "EXIT key")
    menu_works(e, "after-exit", False)


def main():
    recording = Path(sys.argv[3]).resolve() if len(sys.argv) > 3 else None
    for f in (p.QMP, p.FPS):
        Path(f).unlink(missing_ok=True)
    env = dict(os.environ, RZA1H_AF_TONE="none", RZA1H_AF_NOISE="0.001")
    pace = [] if UNPACED else ["-icount", "shift=1,sleep=off"]
    q = subprocess.Popen([str(p.QEMU), *pace, "-M", "rz-a1h", "-display", "none", "-monitor", "none",
                          "-serial", "none", "-kernel", str(flash), "-global",
                          "rza1h-riic.image=qemu-machine/riic2_eeprom.img",
                          "-qmp", f"unix:{p.QMP},server,nowait", "-chardev",
                          f"socket,id=fpctl,path={p.FPS},server=on,wait=off"],
                         stdin=subprocess.DEVNULL, env=env)
    try:
        time.sleep(50)
        steps(p.Emu(shots), recording)
        p.check(q.poll() is None, "emulator still running")
        print("PASS built-in CW, idle signal", os.environ.get("IDLE", "9999"))
    finally:
        q.terminate()
        q.wait()


def offsets():
    """Structure offsets from the headers themselves, for the 32-bit target."""
    names = ("live.lines", "live.total", "live.decoder.wpm", "live.decoder.lock_wpm", "hold")
    code = (f'#define CW_WIDTH {WIDTH}\n#include "cw_panel.h"\n#include <stddef.h>\nconst unsigned o[]={{'
            + "".join(f"offsetof(cw_panel,{n})," for n in names) + "offsetof(cw_loss,blocks)};")
    obj, out = shots / "offsets.o", shots / "offsets.bin"
    subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-a9", "-O2", "-ffreestanding", "-I",
                    str(p.HERE / "cw"), "-x", "c", "-c", "-", "-o", str(obj)],
                   input=code.encode(), check=True)
    subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", "-j", ".rodata", str(obj), str(out)], check=True)
    raw = out.read_bytes()
    return [int.from_bytes(raw[i:i + 4], "little") for i in range(0, 24, 4)]


LINES, TOTAL, WPM, LOCK_WPM, HOLDING, BLOCKS = offsets()
main()
