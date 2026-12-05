# Lists the non-system DLLs an exe needs (recursively), searching mingw64/bin. Usage: dllclose.py exe
import subprocess, sys, os
BIN = r"C:\msys64\mingw64\bin"
seen, todo, found = set(), [sys.argv[1]], []
while todo:
    f = todo.pop()
    out = subprocess.run([os.path.join(BIN, "objdump.exe"), "-p", f], capture_output=True, text=True).stdout
    for l in out.splitlines():
        if "DLL Name:" in l:
            d = l.split(":", 1)[1].strip()
            if d.lower() in seen:
                continue
            seen.add(d.lower())
            p = os.path.join(BIN, d)
            if os.path.exists(p):
                found.append(p)
                todo.append(p)
for p in found:
    print(p)
