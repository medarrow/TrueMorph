import sys, pefile, capstone
pe = pefile.PE(r'F:/Games/RavenCraft/WoW.exe', fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
img = pe.get_memory_mapped_image()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
def dis(addr, n=200, stop_ret=True):
    off = addr - base
    for i, ins in enumerate(md.disasm(img[off:off+n*8], addr)):
        print(f"{ins.address:08X}  {ins.mnemonic:6} {ins.op_str}")
        if i >= n or (stop_ret and ins.mnemonic in ('ret',) and i > 3): break
if __name__ == '__main__':
    dis(int(sys.argv[1], 16), int(sys.argv[2]) if len(sys.argv) > 2 else 200)
