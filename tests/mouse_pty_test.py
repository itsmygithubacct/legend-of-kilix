#!/usr/bin/env python3
"""Headless mouse check: a fake Kitty pty, SGR pixel reports, both transports.

The test answers the game's terminal probes and sends clicks in terminal
pixels, including the placement origin. Set GAMES_LAUNCH_SMOKE to test
against the launcher's terminal emulator instead.
"""
from __future__ import annotations

import base64
import fcntl
import importlib.util
import os
import pty
import re
import select
import signal
import struct
import sys
import tempfile
import termios
import time
import zlib
from pathlib import Path

CELL_W, CELL_H = 10, 20
TITLE_ITEMS = 8
COPPER = (0xE7, 0x7C, 0x29)
RED = (0xFF, 0x6F, 0x61)
QUIT_ROW = 7
NEW_GAME_ROW = 1


class ProbeTerminal:
    """Only the terminal protocol used by this game's mouse test."""

    csi = re.compile(rb"\x1b\[([<=>?]?)([0-9;:]*)([ -/]*)([@-~])")

    def __init__(self, master):
        self.master = master
        self.pending = b""

    def reply(self, data):
        os.write(self.master, data)

    def flush(self):
        # Replies are immediate. The launcher can also queue delayed ones.
        pass

    def feed(self, data):
        buf = self.pending + data
        self.pending = b""
        offset = 0
        while (start := buf.find(b"\x1b", offset)) >= 0:
            if buf.startswith(b"\x1b_G", start):
                end = buf.find(b"\x1b\\", start + 3)
                if end < 0:
                    break
                control, _, payload = buf[start + 3:end].partition(b";")
                self._graphics(control, payload)
                offset = end + 2
            elif buf.startswith(b"\x1b[", start):
                match = self.csi.match(buf, start)
                if not match:
                    if len(buf) - start < 64:
                        break
                    offset = start + 2
                    continue
                self._csi(*match.groups())
                offset = match.end()
            elif len(buf) - start < 3:
                break
            else:
                offset = start + 1
        else:
            return
        self.pending = buf[start:]

    def _csi(self, private, params, intermediate, final):
        if final == b"c" and not private:
            self.reply(b"\x1b[?62;c")
        elif final == b"u" and private == b"?":
            self.reply(b"\x1b[?0u")

    def _graphics(self, control, payload):
        params = dict(field.split(b"=", 1) for field in control.split(b",")
                      if b"=" in field)
        if params.get(b"a") == b"q" and b"i" in params:
            self.reply(b"\x1b_Gi=" + params[b"i"] + b";OK\x1b\\")
        if params.get(b"t") == b"s" and payload:
            # Kitty consumes each shared-memory frame after reading it.
            name = base64.b64decode(payload).decode().lstrip("/")
            if re.fullmatch(r"kilix-fb-\d+-\d+-\d+", name):
                (Path("/dev/shm") / name).unlink(missing_ok=True)


def terminal_base():
    override = os.environ.get("GAMES_LAUNCH_SMOKE")
    if not override:
        return ProbeTerminal
    path = Path(override)
    if not path.is_file():
        raise SystemExit(f"cannot find games-launch-smoke.py at {path}")
    spec = importlib.util.spec_from_file_location("games_launch_smoke", path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module.FakeKittyTerminal


class FrameTerminal(terminal_base()):
    """Keep the latest placed frame and its cursor origin."""

    def __init__(self, master: int, pixel_w: int, pixel_h: int):
        super().__init__(master)
        self.pixel_w = pixel_w
        self.pixel_h = pixel_h
        self.cell_w = CELL_W
        self.cell_h = CELL_H
        self.cols = pixel_w // CELL_W
        self.rows = pixel_h // CELL_H
        self.cursor = (1, 1)
        self.frame = None
        self.frame_count = 0
        self._inline = None

    def _csi(self, private, params, intermediate, final):
        if final == b"H" and private == b"" and intermediate == b"":
            parts = params.split(b";") if params else []
            row = int(parts[0]) if parts and parts[0] else 1
            col = int(parts[1]) if len(parts) > 1 and parts[1] else 1
            self.cursor = (row, col)
        if final == b"t" and private == b"" and intermediate == b"":
            if params == b"14":
                self.reply(b"\x1b[4;%d;%dt" % (self.pixel_h, self.pixel_w))
                return
            if params == b"16":
                self.reply(b"\x1b[6;%d;%dt" % (self.cell_h, self.cell_w))
                return
            if params == b"18":
                self.reply(b"\x1b[8;%d;%dt" % (self.rows, self.cols))
                return
        super()._csi(private, params, intermediate, final)

    def origin(self):
        row, col = self.cursor
        return (col - 1) * self.cell_w, (row - 1) * self.cell_h

    def _graphics(self, control, payload):
        params = {}
        for item in control.split(b","):
            key, _, value = item.partition(b"=")
            params[key] = value
        action = params.get(b"a", b"t")
        medium = params.get(b"t", b"d")
        try:
            if medium == b"s" and action == b"T" and payload:
                self._take_shm(params, payload)
            elif action == b"T" and params.get(b"o") == b"z":
                self._inline = bytearray(payload)
                self._inline_w = int(params.get(b"s", b"0"))
                self._inline_h = int(params.get(b"v", b"0"))
                if params.get(b"m", b"0") == b"0":
                    self._finish_inline()
            elif self._inline is not None and b"a" not in params:
                self._inline += payload
                if params.get(b"m", b"0") == b"0":
                    self._finish_inline()
        except (ValueError, OSError, zlib.error) as exc:
            self._inline = None
            self.capture_error = str(exc)
        super()._graphics(control, payload)

    def _take_shm(self, params, payload):
        name = base64.b64decode(payload).decode().lstrip("/")
        width = int(params[b"s"])
        height = int(params[b"v"])
        path = os.path.join("/dev/shm", name)
        with open(path, "rb") as handle:
            data = handle.read(width * height * 4)
        self._store(width, height, data, 4)

    def _finish_inline(self):
        raw = zlib.decompress(base64.b64decode(bytes(self._inline)))
        width, height = self._inline_w, self._inline_h
        self._inline = None
        if len(raw) != width * height * 3:
            raise ValueError(f"inline frame {len(raw)} bytes, "
                             f"expected {width * height * 3}")
        self._store(width, height, raw, 3)

    def _store(self, width, height, data, bpp):
        self.frame = {
            "w": width,
            "h": height,
            "data": data,
            "bpp": bpp,
            "origin": self.origin(),
        }
        self.frame_count += 1


def set_size(fd, rows, cols, width, height):
    fcntl.ioctl(fd, termios.TIOCSWINSZ,
                struct.pack("HHHH", rows, cols, width, height))


def pixel(frame, x, y):
    if x < 0 or y < 0 or x >= frame["w"] or y >= frame["h"]:
        return (0, 0, 0)
    index = (y * frame["w"] + x) * frame["bpp"]
    data = frame["data"]
    return data[index], data[index + 1], data[index + 2]


def count_color(frame, x, y, width, height, color):
    total = 0
    x0 = max(0, x)
    y0 = max(0, y)
    x1 = min(frame["w"], x + width)
    y1 = min(frame["h"], y + height)
    for py in range(y0, y1):
        for px in range(x0, x1):
            if pixel(frame, px, py) == color:
                total += 1
    return total


def title_layout(width, height):
    scale = 2 if width >= 1000 and height >= 650 else 1
    icon = 32 if scale >= 2 else 16
    row_height = icon + 8 * scale
    panel_x = width // 12
    panel_width = 300 * scale
    if panel_width > width - 2 * panel_x:
        panel_width = width - 2 * panel_x
    panel_height = TITLE_ITEMS * row_height + 46 * scale
    panel_y = height - panel_height - height // 40
    if panel_y < height * 2 // 5:
        panel_y = height * 2 // 5
    if panel_y + panel_height > height - 2:
        fit = (height - 2 - panel_y - 46 * scale) // TITLE_ITEMS
        least = icon + 2 * scale
        row_height = fit if fit > least else least
        panel_height = TITLE_ITEMS * row_height + 46 * scale
        if panel_y + panel_height > height - 2:
            panel_y = height - 2 - panel_height
        if panel_y < 0:
            panel_y = 0
    rows = []
    y = panel_y + 10 * scale
    for _ in range(TITLE_ITEMS):
        rows.append((panel_x + 6 * scale, y,
                     panel_width - 12 * scale, row_height - 2 * scale))
        y += row_height
    box_w = 420 * scale
    box_h = 104 * scale
    if box_w > width - 16:
        box_w = width - 16
    box_x = (width - box_w) // 2
    box_y = (height - box_h) // 2
    button_w = 110 * scale
    button_h = 26 * scale
    yes = (box_x + box_w // 2 - button_w - 10 * scale,
           box_y + box_h - button_h - 14 * scale,
           button_w, button_h)
    return scale, rows, (box_x, box_y, box_w, 3 * scale), yes


def copper_in_row(frame, row):
    x, y, _width, height = row
    # The selected marker is a full-alpha copper bar, 3 * text scale wide.
    bar = 6 if frame["w"] >= 1000 and frame["h"] >= 650 else 3
    return count_color(frame, x, y + 1, bar, max(1, height - 2), COPPER)


def sgr(code, x, y, release=False):
    # 1-based terminal pixels. code 32 is a motion report, 0 is the left button.
    final = b"m" if release else b"M"
    return b"\x1b[<%d;%d;%d%c" % (code, x + 1, y + 1, final[0])


def terminal_point(frame, frame_x, frame_y):
    origin_x, origin_y = frame["origin"]
    return frame_x + origin_x, frame_y + origin_y


class Session:
    def __init__(self, binary, pixel_w, pixel_h, transport, home):
        self.pixel_w = pixel_w
        self.pixel_h = pixel_h
        env = os.environ.copy()
        env.pop("KITTY_LISTEN_ON", None)
        env.update({
            "HOME": home,
            "XDG_DATA_HOME": home,
            "XDG_CONFIG_HOME": os.path.join(home, "config"),
            "XDG_CACHE_HOME": os.path.join(home, "cache"),
            "XDG_STATE_HOME": os.path.join(home, "state"),
            "KITTYFB_TRANSPORT": transport,
            "LOK_NO_GAMEPAD": "1",
            "TERM": "xterm-kitty",
        })
        rows, cols = pixel_h // CELL_H, pixel_w // CELL_W
        pid, master = pty.fork()
        if pid == 0:
            try:
                set_size(0, rows, cols, pixel_w, pixel_h)
                os.execvpe(binary, [binary], env)
            except BaseException as exc:  # noqa: BLE001
                os.write(2, f"mouse pty: cannot start: {exc}\n".encode())
            os._exit(127)
        set_size(master, rows, cols, pixel_w, pixel_h)
        self.pid = pid
        self.master = master
        self.terminal = FrameTerminal(master, pixel_w, pixel_h)
        self.status = None

    def pump(self, seconds):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            done, status = os.waitpid(self.pid, os.WNOHANG)
            self.terminal.flush()
            if done:
                self.status = os.waitstatus_to_exitcode(status)
                self._drain()
                return
            remaining = deadline - time.monotonic()
            ready, _, _ = select.select([self.master], [], [],
                                        min(0.05, max(0.0, remaining)))
            if not ready:
                continue
            try:
                data = os.read(self.master, 1 << 16)
            except OSError:
                data = b""
            if data:
                self.terminal.feed(data)
            else:
                time.sleep(0.01)

    def _drain(self):
        while True:
            ready, _, _ = select.select([self.master], [], [], 0.02)
            if not ready:
                return
            try:
                data = os.read(self.master, 1 << 16)
            except OSError:
                return
            if not data:
                return
            self.terminal.feed(data)

    def send(self, data):
        self.terminal.reply(data)

    def close(self):
        if self.status is None:
            try:
                os.kill(self.pid, signal.SIGKILL)
            except OSError:
                pass
            os.waitpid(self.pid, 0)
        try:
            os.close(self.master)
        except OSError:
            pass


def wait_frame(session, previous, seconds):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        session.pump(0.1)
        frame = session.terminal.frame
        if frame is not None and session.terminal.frame_count > previous:
            return frame
        if session.status is not None:
            break
    return session.terminal.frame


def run_case(binary, pixel_w, pixel_h, transport):
    label = f"{transport} {pixel_w}x{pixel_h}"
    with tempfile.TemporaryDirectory(prefix="lok-mouse-") as home:
        session = Session(binary, pixel_w, pixel_h, transport, home)
        try:
            frame = wait_frame(session, 0, 8.0)
            if frame is None:
                raise AssertionError(f"{label}: no frame "
                                     f"(exit {session.status})")
            # Leave the prompt row free. In a small window a frame larger
            # than the grid used to scroll above its mouse targets.
            usable_w = (pixel_w // CELL_W) * CELL_W
            usable_h = (pixel_h // CELL_H - 1) * CELL_H
            if (frame["origin"][0] + frame["w"] > usable_w or
                    frame["origin"][1] + frame["h"] > usable_h):
                raise AssertionError(
                    f"{label}: frame {frame['w']}x{frame['h']} at "
                    f"{frame['origin']} exceeds {usable_w}x{usable_h}")
            scale, rows, red_bar, yes = title_layout(frame["w"], frame["h"])
            before = [copper_in_row(frame, row) for row in rows]
            if before[NEW_GAME_ROW] <= before[QUIT_ROW]:
                raise AssertionError(
                    f"{label}: title cursor did not start on New Game "
                    f"(copper {before}, frame {frame['w']}x{frame['h']}, "
                    f"origin {frame['origin']})")
            qx, qy, qw, qh = rows[QUIT_ROW]
            tx, ty = terminal_point(frame, qx + qw // 2, qy + qh // 2)
            seen = session.terminal.frame_count
            session.send(sgr(32, tx, ty))
            moved = None
            deadline = time.monotonic() + 5.0
            while time.monotonic() < deadline:
                session.pump(0.1)
                current = session.terminal.frame
                if current is None or session.terminal.frame_count == seen:
                    continue
                counts = [copper_in_row(current, row) for row in rows]
                if counts[QUIT_ROW] > counts[NEW_GAME_ROW] and counts[QUIT_ROW] > 8:
                    moved = counts
                    frame = current
                    break
            if moved is None:
                raise AssertionError(
                    f"{label}: hover did not move the title cursor "
                    f"(origin {frame['origin']}, sent {tx},{ty})")
            session.send(sgr(0, tx, ty) + sgr(0, tx, ty, release=True))
            confirmed = None
            deadline = time.monotonic() + 5.0
            while time.monotonic() < deadline:
                session.pump(0.1)
                current = session.terminal.frame
                if current is None:
                    continue
                rx, ry, rw, rh = red_bar
                if count_color(current, rx + 1, ry, max(1, rw - 2), rh, RED) > rw // 2:
                    confirmed = current
                    break
                if session.status is not None:
                    break
            if confirmed is None:
                raise AssertionError(
                    f"{label}: Quit click did not open the confirm dialog "
                    f"(exit {session.status})")
            yx, yy, yw, yh = yes
            cx, cy = terminal_point(confirmed, yx + yw // 2, yy + yh // 2)
            session.send(sgr(32, cx, cy))
            session.pump(0.15)
            session.send(sgr(0, cx, cy) + sgr(0, cx, cy, release=True))
            session.pump(5.0)
            if session.status != 0:
                raise AssertionError(
                    f"{label}: Yes did not exit 0 (status {session.status}, "
                    f"origin {confirmed['origin']}, scale {scale})")
            print(f"PASS {label}: frame {frame['w']}x{frame['h']} "
                  f"origin {frame['origin']} hover {moved[QUIT_ROW]} copper")
        finally:
            session.close()


def check_interrupt(binary, key):
    with tempfile.TemporaryDirectory(prefix="lok-interrupt-") as home:
        session = Session(binary, 640, 400, "inline", home)
        try:
            if wait_frame(session, 0, 8.0) is None:
                raise AssertionError("no frame before interrupt")
            session.send(b"\x1b[99;5:3u")
            session.pump(0.25)
            if session.status is not None:
                raise AssertionError("quit on key release")
            session.send(key)
            session.pump(0.5)
            if session.status is not None:
                raise AssertionError(f"Ctrl+C {key!r} closed the game")
            session.send(b"q")
            session.pump(5.0)
            if session.status != 0:
                raise AssertionError(f"Q after {key!r} failed with {session.status}")
        finally:
            session.close()


def main():
    if len(sys.argv) != 2:
        raise SystemExit(f"usage: {sys.argv[0]} LEGEND-BINARY")
    binary = sys.argv[1]
    if not os.path.isfile(binary) or not os.access(binary, os.X_OK):
        raise SystemExit(f"not an executable: {binary}")
    for transport in ("shm", "inline"):
        for width, height in ((640, 400), (1600, 1000)):
            run_case(binary, width, height, transport)
    for key in (b"\x03", b"\x1b[99;5:1u\x1b[99;5:2u\x1b[99;5:3u", b"\x1b[1089::99;5:1u"):
        check_interrupt(binary, key)
    print("PASS: headless mouse at 640x400 and 1600x1000, shm and inline")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except AssertionError as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        raise SystemExit(1)
