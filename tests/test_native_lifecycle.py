"""Run the production session destructor on the host without an ARM device.

Compile the actual globals and release_session function into a small host
fixture. Only munmap is replaced with host allocation cleanup; no game ARM
code is executed. Windows requires MSVC Build Tools and a Windows SDK; other systems need a C
compiler. Generated sources and executables stay in the ignored build folder.
"""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    production = (ROOT / "app/src/main/cpp/native_game.c").read_text(encoding="utf-8")
    globals_source = production.split("typedef uint32_t u32;", 1)[1].split("static int64_t monotonic_ms", 1)[0]
    globals_source = "typedef uint32_t u32;" + globals_source
    destructor = production.split("static void release_session(void)", 1)[1].split("\nJNIEXPORT", 1)[0]
    destructor = "static void release_session(void)" + destructor
    fixture = (ROOT / "tests/native_lifecycle_fixture.c").read_text(encoding="utf-8")
    fixture = fixture.replace("/* SESSION_GLOBALS */", globals_source).replace("/* RELEASE_SESSION */", destructor)
    output = ROOT / "build/native-lifecycle-tests"
    output.mkdir(parents=True, exist_ok=True)
    source = output / "native_lifecycle_test.c"
    source.write_text(fixture, encoding="utf-8")
    executable = output / ("native_lifecycle_test.exe" if os.name == "nt" else "native_lifecycle_test")
    if os.name == "nt":
        locator = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
        install = subprocess.check_output([str(locator), "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
        if not install:
            raise RuntimeError("Install MSVC C++ Build Tools to run the host regression test")
        setup = Path(install) / "VC/Auxiliary/Build/vcvars64.bat"
        batch = output / "compile.cmd"
        batch.write_text(f'@echo off\ncall "{setup}" >nul\nif errorlevel 1 exit /b 1\ncl /nologo /W3 /TC "{source}" /Fe:"{executable}" /Fo:"{output / "native_lifecycle_test.obj"}"\n', encoding="utf-8")
        subprocess.run(["cmd", "/d", "/c", str(batch)], cwd=ROOT, check=True)
    else:
        compiler = shutil.which("cc") or shutil.which("clang")
        if not compiler:
            raise RuntimeError("A C compiler is required")
        subprocess.run([compiler, "-std=c11", str(source), "-o", str(executable)], check=True)
    with tempfile.TemporaryDirectory(prefix="musicworld-lifecycle-") as temporary:
        subprocess.run([str(executable), str(Path(temporary) / "save.dat")], check=True)


if __name__ == "__main__":
    main()
