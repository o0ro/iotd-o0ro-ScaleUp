#!/bin/sh
# Builds scaleup.dll without the Windows SDK (clang + lld-link, import libs from .def)
# Call: MSYS_NO_PATHCONV=1 PATH="$PATH:/c/Program Files/LLVM/bin" sh build.sh
set -e
cd "$(dirname "$0")"
mkdir -p out
printf 'LIBRARY kernel32.dll\nEXPORTS\nGetModuleHandleA@4\nGetProcAddress@8\nGetModuleFileNameA@12\nVirtualProtect@16\nVirtualQuery@12\nGetPrivateProfileIntA@16\nWritePrivateProfileStringA@16\nGetPrivateProfileStringA@24\nCreateFileA@28\nWriteFile@20\nReadFile@20\nCloseHandle@4\nGetFileAttributesA@4\nlstrcmpiA@8\nGetCurrentProcessId@0\nGetTickCount@0\nCreateDirectoryA@8\n' > out/kernel32.def
printf 'LIBRARY user32.dll\nEXPORTS\nGetAsyncKeyState@4\nGetKeyNameTextA@12\nMapVirtualKeyA@8\nGetForegroundWindow@0\nGetWindowThreadProcessId@8\nwsprintfA\n' > out/user32.def
llvm-dlltool -m i386 -k -d out/kernel32.def -l out/kernel32.lib
llvm-dlltool -m i386 -k -d out/user32.def -l out/user32.lib
# Export: ordinal 6 (the EXE imports OLEAUT32.dll by ordinal 6 = SysFreeString) forwarded to the real oleaut32.dll
printf 'LIBRARY scaleup.dll\nEXPORTS\nSysFreeString=oleaut32.SysFreeString @6\n' > out/scaleup.def
clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -mno-stack-arg-probe -msse2 \
      -Wall -Wno-unused-parameter -c scaleup.c -o out/scaleup.obj
lld-link /dll /entry:DllMain /nodefaultlib /subsystem:windows /machine:x86 /safeseh:no /dynamicbase /nxcompat \
      /def:out/scaleup.def out/scaleup.obj out/kernel32.lib out/user32.lib /out:out/scaleup.dll
echo OK
