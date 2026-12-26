#!/usr/bin/env python3
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
JOBS = {
    "learn": ["app/dcs_learn.c", "tests/learn_test.c"],
    "storage": ["app/dcs_learn.c", "app/raw_dcs_storage.c", "settings.c", "tests/storage_test.c"],
    "radio": ["app/dcs_learn.c", "app/raw_dcs.c", "radio.c", "tests/radio_test.c"],
    "driver": ["driver/bk4819_raw.c", "tests/raw_driver_test.c"],
    "audio": ["app/dcs_learn.c", "audio.c", "tests/audio_test.c"],
    "scanner": ["app/dcs_learn.c", "app/raw_dcs.c", "app/raw_dcs_storage.c", "app/scanner.c",
                "settings.c", "external/printf/printf.c", "tests/scanner_test.c"],
    "integration": ["app/dcs_learn.c", "app/raw_dcs.c", "app/raw_dcs_storage.c",
                    "app/scanner.c", "radio.c", "functions.c", "scheduler.c", "misc.c",
                    "settings.c", "tests/app_bridge.c", "tests/integration_test.c"],
}
with tempfile.TemporaryDirectory(prefix="dx133-tests-", dir="/tmp/opencode") as tmp:
    for san in (False, True):
        for name, sources in JOBS.items():
            binary = str(Path(tmp) / name)
            flags = ["gcc", "-std=c2x", "-O1", "-g", "-Wall", "-Wextra", "-funsigned-char",
                     "-DENABLE_RAW_DCS", "-DENABLE_DTMF_CALLING", "-DENABLE_KEEP_MEM_NAME",
                     "-DENABLE_CHINESE_FULL=0", "-DPRINTF_INCLUDE_CONFIG_H",
                     "-ffunction-sections", "-fdata-sections", "-I", str(ROOT)]
            if san:
                flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
            if name in ("radio", "audio", "integration"):
                flags += ["-include", str(ROOT / "tests/gpio.h")]
            if name == "integration":
                flags += ["-I", str(ROOT / "tests/host"), "-DENABLE_VOX",
                          "-DENABLE_CUSTOM_SIDEFUNCTIONS", "-DENABLE_SIDEFUNCTIONS_SEND",
                          "-DENABLE_FMRADIO", "-DENABLE_UART", "-DENABLE_WARNING"]
            subprocess.run(flags + [str(ROOT / p) for p in sources] +
                           ["-Wl,--gc-sections", "-o", binary], check=True)
            print(name, "ASan/UBSan" if san else "host", flush=True)
            subprocess.run([binary], check=True, env={**os.environ,
                "ASAN_OPTIONS": "halt_on_error=1:detect_leaks=1", "UBSAN_OPTIONS": "halt_on_error=1"})
