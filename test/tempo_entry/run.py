"""Check numeric tempo entry (lib/tempo_entry.h)."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as folder:
    exe = str(Path(folder) / "tempo_entry")
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-O1", "-g", "-Wall", "-Wextra",
                    "-Werror", "-fsanitize=address,undefined", "-Ilib",
                    "test/tempo_entry/test_tempo_entry.c", "-o", exe], cwd=root, check=True)
    subprocess.run([exe], check=True, timeout=30)
