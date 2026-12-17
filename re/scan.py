import pefile, capstone, re, pickle
pe = pefile.PE(r'F:/Games/RavenCraft/WoW.exe', fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
img = pe.get_memory_mapped_image()
text = [s for s in pe.sections if s.Name.startswith(b'.text')][0]
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.skipdata = True
start = text.VirtualAddress; end = start + text.Misc_VirtualSize
out = []
for ins in md.disasm(img[start:end], base+start):
    out.append((ins.address, ins.mnemonic, ins.op_str))
pickle.dump(out, open('text.pkl','wb'))
print(len(out))
