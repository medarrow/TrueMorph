import pefile, sys, re
pe = pefile.PE(r'F:/Games/RavenCraft/WoW.exe', fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
img = pe.get_memory_mapped_image()
for m in re.finditer(sys.argv[1].encode(), img):
    s = m.start()
    while s>0 and img[s-1]!=0: s-=1
    e = img.find(b'\0', m.end())
    print(hex(base+s), img[s:e][:120])
