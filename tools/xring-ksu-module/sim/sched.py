# SPDX-License-Identifier: GPL-3.0-or-later
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cc_sched import samples, window

a = "1000 1 1 1 1 1 1 1"
b = "21000 1000001 2000001 3 1 1 1 1"
r = samples(a+"\n"+b)
assert window(r, 0, 22000) == [20,20,1,2,2,0,0,0]
assert window(r, 1001, 22000) is None
assert window(samples(a+"\n"+b.replace("21000","61000")), 0, 62000) is None
extra = " 8 768 3200000"
assert window(samples(a+extra+"\n"+b+extra), 0, 22000)[-1]["prime"] == 1
for bad in (b, b+" 10 768 3200000", b+" 1 0 1", b.replace("21000","999")+extra,
            b.replace("1000001","0")+extra):
    try:
        samples(a+extra+"\n"+bad)
    except ValueError:
        continue
    raise AssertionError()
prefix = a+extra+" 10 2 3 1\n"+b+extra
r = samples(prefix+" 13 4 3 2")
assert window(r, 0, 22000)[-1] == dict(minor=3, major=2, io_ticks=0, states=[0, 1, 1, 0])
for bad in (" 9 2 3 1", " 10 1 3 1", " 10 2 2 1", " 10 2 3 4"):
    try:
        samples(prefix+bad)
    except ValueError:
        continue
    raise AssertionError()
vm = prefix.replace("\n"," 200 1 2 3\n")+" 13 4 3 2 100 5 6 "
assert window(samples(vm+"9"), 0, 22000)[-1] == dict(swap_kib=-100, system_in_anon_file=[4,4,6])
for bad in ("2", "9 0"):
    try:
        window(samples(vm+bad), 0, 22000)
    except ValueError:
        continue
    raise AssertionError()
io = vm.replace("\n"," 30 60\n")+"9 40 "
assert window(samples(io+"90"), 0, 22000)[-1] == dict(main_read_bytes=10, group_read_bytes=30)
try:
    window(samples(io+"59"), 0, 22000)
except ValueError:
    pass
else:
    raise AssertionError()
wait = io.replace("\n"," 1\n")+"90 "
assert window(samples(wait+"5"), 0, 22000)[-1]["wait"] == [0,1,0,0,0,1]
try:
    samples(wait+"6")
except ValueError:
    pass
else:
    raise AssertionError()
print("sched-PASS")
