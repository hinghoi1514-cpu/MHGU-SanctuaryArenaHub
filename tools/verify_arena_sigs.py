import re, struct

src = open(r'D:\Games\mhgu_mod_dev\src\backend\arena_backend.c', encoding='utf-8').read()
img = open(r'D:\Games\mhgu_mod_dev\ref\main_image.bin', 'rb').read()

enums = {m.group(1): int(m.group(2), 16) for m in re.finditer(r'(FN_\w+)\s*=\s*0x([0-9a-fA-F]+)', src)}
sigs = re.findall(r'signature\((FN_\w+)\s*,\s*0x([0-9a-fA-F]+)u?\s*,\s*0x([0-9a-fA-F]+)u?\)', src)

all_ok = True
for name, a, b in sigs:
    va = enums[name]
    exp = (int(a, 16), int(b, 16))
    got = struct.unpack_from('<II', img, va - 0x200000)
    ok = (got == exp)
    if not ok:
        all_ok = False
    print(f"  {name:24s} @ 0x{va:06x}: {'OK' if ok else f'MISMATCH exp={exp} got={got}'}")

print(f"Verified {len(sigs)} signatures -> {'ALL PASS' if all_ok else 'FAILED'}")
assert all_ok
