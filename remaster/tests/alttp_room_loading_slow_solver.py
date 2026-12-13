#!/usr/bin/env python3
"""Standalone probe wrapper; copy as an executable next to native-solver.

Delay read-only room 0x061 calculates, inject a room 0x063 error, and pass
other solves (including authoring validation) through to the real adapter.
"""
import os
from pathlib import Path
import signal
import struct
import sys
import time

folder = Path(__file__).resolve().parent
if Path(sys.argv[0]).name == 'c++':
    # Cold-build mode; leave deliberately invalid partial output behind so the
    # probe can verify the workspace does not publish or retain it.
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
    Path(sys.argv[sys.argv.index('-o')+1]).write_text('partial compiler output')
    (folder / 'compiler.pid').write_text(str(os.getpid()))
    time.sleep(30)
    sys.exit('probe compiler was not cancelled')
with open(sys.argv[1], 'rb') as source:
    room = struct.unpack_from('<H', source.read(10), 8)[0]
is_calculation = Path(sys.argv[4]).parent.name.startswith('calculate-')
if room == 97 and is_calculation and not (folder / 'release').exists():
    # Force cancellation to exercise the SIGKILL fallback as well as reaping.
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
    (folder / 'slow.pid').write_text(str(os.getpid()))
    for _ in range(450):
        if (folder / 'release').exists():
            break
        time.sleep(.1)
elif not is_calculation and (folder / 'hold-save').is_file():
    (folder / 'save.pid').write_text(str(os.getpid()))
    for _ in range(200):
        if not (folder / 'hold-save').exists():
            break
        time.sleep(.05)
elif room == 99:
    sys.exit('injected room height adapter failure')
native = str(folder / 'native-solver')
os.execv(native, [native, *sys.argv[1:]])
