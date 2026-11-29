# PlatformIO extra script for the `native` test environment.
# MSYS2 GCC 14 on Windows fails to link C++ programs that pull in libstdc++
# templates (e.g. ArduinoJson) against the shared libgcc/libstdc++
# ("collect2: ld returned 116 exit status"). Linking them statically works and
# also makes the test binaries independent of the MSYS2 DLLs.
Import("env")  # noqa: F821  (provided by PlatformIO/SCons)

env.Append(LINKFLAGS=["-static-libgcc", "-static-libstdc++"])  # noqa: F821
