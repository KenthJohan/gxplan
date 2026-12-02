#!/usr/bin/env python3
"""Verify baseline presentation pixels on an isolated Xvfb display."""

import os
import select
import struct
import subprocess
import sys
import time


CASES = {
    "green-clear": ((0, 255, 0),) * 4,
    "white-clear": ((255, 255, 255),) * 4,
    "encoded-clear": ((64, 128, 191),) * 4,
    "red-then-blue": ((0, 0, 255), (0, 255, 0), (0, 0, 255), (0, 255, 0)),
    "blue-then-red": ((255, 0, 0), (0, 255, 0), (255, 0, 0), (0, 255, 0)),
    "transient-red-then-blue": ((0, 0, 255), (0, 255, 0), (0, 0, 255), (0, 255, 0)),
    "transient-blue-then-red": ((255, 0, 0), (0, 255, 0), (255, 0, 0), (0, 255, 0)),
}


def line_with_timeout(stream, timeout, description):
    if not select.select([stream], [], [], timeout)[0]:
        raise RuntimeError(f"timed out waiting for {description}")
    line = stream.readline()
    if not line:
        raise RuntimeError(f"{description} exited before completing capture")
    return line.decode("utf-8").strip()


def screenshot(env, xid):
    data = subprocess.run(
        ["xwd", "-silent", "-id", xid], env=env, check=True,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=5,
    ).stdout
    if len(data) < 100:
        raise RuntimeError("truncated XWD header")
    header = struct.unpack(">25I", data[:100])
    header_size, version, pixmap_format, _, width, height, _, order, _, _, _, bpp, stride = header[:13]
    masks = header[14:17]
    if version != 7 or pixmap_format != 2 or order not in (0, 1) or bpp not in (16, 24, 32):
        raise RuntimeError("unsupported XWD pixel format")
    if width != 64 or height != 64 or not all(masks):
        raise RuntimeError(f"unexpected captured drawable: {width}x{height}, masks={masks}")
    start = header_size + header[19] * 12
    size = bpp // 8
    if header_size < 100 or stride < width * size or len(data) < start + stride * height:
        raise RuntimeError("truncated XWD image")

    def pixel(x, y):
        offset = start + y * stride + x * size
        value = int.from_bytes(data[offset:offset + size], "little" if order == 0 else "big")
        channels = []
        for mask in masks:
            shift = (mask & -mask).bit_length() - 1
            maximum = mask >> shift
            if maximum < 255:
                raise RuntimeError("XWD capture has less than eight bits per color channel")
            channels.append(round(((value & mask) >> shift) * 255 / maximum))
        return tuple(channels)

    return pixel(32, 32), pixel(4, 4), pixel(14, 48), pixel(14, 16)


def matches(actual, expected):
    return all(abs(a - e) <= 2 for a, e in zip(actual, expected))


def main():
    if len(sys.argv) != 2:
        raise RuntimeError("usage: python3 capture_baseline_x11.py /absolute/path/to/gfx_tests")
    server = subprocess.Popen(
        ["Xvfb", "-displayfd", "1", "-screen", "0", "800x600x24", "-nolisten", "tcp"],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    )
    test = None
    try:
        display = line_with_timeout(server.stdout, 10, "Xvfb")
        if not display.isdigit():
            raise RuntimeError(f"invalid Xvfb display number: {display}")
        env = os.environ.copy()
        env.update(DISPLAY=f":{display}", SDL_VIDEODRIVER="x11", GFX_BASELINE_CAPTURE="1")
        test = subprocess.Popen(
            [sys.argv[1], "GfxGpu.test_baseline_image"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, bufsize=0,
        )
        for expected_name, expected in CASES.items():
            deadline = time.monotonic() + 30
            while True:
                line = line_with_timeout(test.stdout, max(0, deadline - time.monotonic()), "presentation test")
                if line.startswith("GFX_BASELINE_CAPTURE "):
                    break
                print(line)
            _, name, xid = line.split()
            if name != expected_name or not xid.isdigit():
                raise RuntimeError(f"unexpected capture request: {line}")
            deadline = time.monotonic() + 5
            while True:
                actual = screenshot(env, xid)
                if all(matches(a, e) for a, e in zip(actual, expected)):
                    break
                if time.monotonic() >= deadline:
                    raise RuntimeError(f"{name}: expected {expected}, captured {actual}")
                time.sleep(0.05)
            print(f"PASS {name}: center, corner, lower-left, upper-left = {actual}")
            test.stdin.write(b"\n")
            test.stdin.flush()
        stdout, stderr = test.communicate(timeout=30)
        if test.returncode:
            raise RuntimeError(f"presentation test failed: {stdout.decode()}\n{stderr.decode()}")
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        if test is not None:
            if test.poll() is None:
                test.terminate()
            _, stderr = test.communicate(timeout=10)
            detail = stderr.decode("utf-8", errors="replace").strip()
            if detail:
                raise RuntimeError(f"{error}\n{detail}") from error
        raise
    finally:
        if test is not None and test.poll() is None:
            test.terminate()
            test.wait(timeout=10)
        server.terminate()
        server.wait(timeout=10)


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        print(f"baseline presentation capture failed: {error}", file=sys.stderr)
        sys.exit(1)
