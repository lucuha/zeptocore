"""Check the DJ filter sweep modes, the settings/dj_filter file loader and
the filter's type-switch stepping (needs the generated resonantfilter_data.h)."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as folder:
    for name, extra in (("dj_filter", ["-Itest/sample_cv"]), ("filter_switch", ["-Wno-unused-parameter", "-lm"])):
        exe = Path(folder) / ("test-" + name)
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-O1", "-g", "-Wall", "-Wextra",
                        "-Werror", "-fwrapv", "-fsanitize=address,undefined", "-Ilib",
                        f"test/dj_filter/test_{name}.c", *extra, "-o", str(exe)],
                       cwd=root, check=True)
        subprocess.run([str(exe)], cwd=folder, check=True, timeout=30)
