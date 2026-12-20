"""Windows sampler shared in origin with the local R3 3-D preview (pc_monitor.py)."""

import ctypes as C
from ctypes import wintypes as W
from collections import defaultdict
from datetime import datetime
import re
import math


class Memory(C.Structure):
    _fields_ = [("length", W.DWORD), ("load", W.DWORD)] + [
        (n, C.c_uint64) for n in ("total", "available", "page", "freepage", "virtual", "freevirtual", "ext")
    ]


class CounterValue(C.Structure):
    _fields_ = [("status", W.DWORD), ("value", C.c_double)]


class CounterItem(C.Structure):
    _fields_ = [("name", W.LPWSTR), ("v", CounterValue)]


class WindowsMetrics:
    def __init__(self):
        self.kernel = C.WinDLL("kernel32")
        self.kernel.GetSystemTimes.argtypes = [C.POINTER(W.FILETIME)] * 3
        self.kernel.GlobalMemoryStatusEx.argtypes = [C.POINTER(Memory)]
        self.previous = None
        self.q, self.counter = W.HANDLE(), W.HANDLE()
        self.pdh = C.WinDLL("pdh")
        self.pdh.PdhOpenQueryW.argtypes = [W.LPCWSTR, C.c_size_t, C.POINTER(W.HANDLE)]
        self.pdh.PdhAddEnglishCounterW.argtypes = [W.HANDLE, W.LPCWSTR, C.c_size_t, C.POINTER(W.HANDLE)]
        self.pdh.PdhCollectQueryData.argtypes = [W.HANDLE]
        self.pdh.PdhGetFormattedCounterArrayW.argtypes = [
            W.HANDLE,
            W.DWORD,
            C.POINTER(W.DWORD),
            C.POINTER(W.DWORD),
            C.c_void_p,
        ]
        self.pdh.PdhCloseQuery.argtypes = [W.HANDLE]
        if self.pdh.PdhOpenQueryW(None, 0, C.byref(self.q)) == 0:
            if (
                self.pdh.PdhAddEnglishCounterW(
                    self.q, r"\GPU Engine(*)\Utilization Percentage", 0, C.byref(self.counter)
                )
                != 0
            ):
                self.counter = W.HANDLE()

    def cpu(self):
        ft = [W.FILETIME() for _ in range(3)]
        if not self.kernel.GetSystemTimes(*(C.byref(x) for x in ft)):
            self.previous = None
            return None
        idle, kernel, user = [(x.dwHighDateTime << 32) | x.dwLowDateTime for x in ft]
        prev, self.previous = self.previous, (idle, kernel + user)
        if prev is None or kernel + user <= prev[1]:
            return None
        return round(max(0, min(100, 100 * (1 - (idle - prev[0]) / (kernel + user - prev[1])))), 1)

    def gpu(self):
        if not self.counter or self.pdh.PdhCollectQueryData(self.q) != 0:
            return None
        # Sum process contributions to each physical engine; show the busiest engine, not their sum.
        read = self.pdh.PdhGetFormattedCounterArrayW
        for _ in range(2):
            size, count = W.DWORD(), W.DWORD()
            rc = read(self.counter, 0x200, C.byref(size), C.byref(count), None) & 0xFFFFFFFF
            if rc != 0x800007D2 or not 0 < size.value <= 32 * 1024 * 1024:
                return None
            buf = C.create_string_buffer(size.value)
            rc = read(self.counter, 0x200, C.byref(size), C.byref(count), buf) & 0xFFFFFFFF
            if rc == 0x800007D2:
                continue
            if rc or count.value * C.sizeof(CounterItem) > len(buf):
                return None
            totals = defaultdict(float)
            for item in (CounterItem * count.value).from_buffer(buf):
                match = re.search(r"(luid_\w+?_phys_\d+_eng_\d+)", item.name or "", re.I)
                if match and item.v.status in (0, 1) and math.isfinite(item.v.value) and item.v.value >= 0:
                    totals[match[1].lower()] += item.v.value
            return round(min(100, max(totals.values())), 1) if totals else None
        return None

    def sample(self):
        mem = Memory()
        mem.length = C.sizeof(mem)
        has_ram = self.kernel.GlobalMemoryStatusEx(C.byref(mem)) and mem.total > 0
        cpu, gpu = self.cpu(), self.gpu()
        return dict(
            version=1,
            host_time=datetime.now().astimezone().isoformat(timespec="seconds"),
            cpu_pct=cpu,
            gpu_pct=gpu,
            ram_pct=round(100 * (1 - mem.available / mem.total), 1) if has_ram else None,
            ram_used_gib=round((mem.total - mem.available) / 2**30, 1) if has_ram else None,
            ram_total_gib=round(mem.total / 2**30, 1) if has_ram else None,
        )

    def close(self):
        if self.q:
            self.pdh.PdhCloseQuery(self.q)
