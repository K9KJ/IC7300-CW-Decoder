import sys
from pathlib import Path
from PIL import Image

sys.path.insert(0, str(Path("sdk/loader").resolve()))
import test_emu as panel


def capture(self, name):
    self.shots.mkdir(parents=True, exist_ok=True)
    raw = self.shots / (name + ".ppm")
    with panel.qmp_open(panel.QMP) as sock:
        panel.qmp_cmd(sock, "screendump", filename=str(raw))
    with Image.open(raw) as frame:
        frame.save(raw.with_suffix(".png"))
    raw.unlink()


panel.Emu.shot = capture
