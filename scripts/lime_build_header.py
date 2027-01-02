# Purpose: write include/lime_build.h of lime-core and print its version and commit. Do this before a rustc compile.
# Use: from lime_build_header import write_header, then write_header(<folder of lime-core>).
# A version of lime-core without scripts/build_number.rs needs no header. The function then does nothing.
# For a copy without .git, give the commit number in build.
import os
from pathlib import Path
import subprocess
import tempfile


def write_header(core, build=None):
    source = Path(core) / 'scripts/build_number.rs'
    if not source.exists():
        return
    environment = {**os.environ, 'LIME_CORE_BUILD': str(build)} if build else None
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        program = Path(folder) / 'lime_build_number.exe'
        subprocess.run(['rustc', '--edition', '2024', str(source), '-o', str(program)], check=True)
        subprocess.run([str(program), str(Path(core).resolve())], check=True, env=environment)
