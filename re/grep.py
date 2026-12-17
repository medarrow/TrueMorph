import pickle, sys, re
out = pickle.load(open('text.pkl','rb'))
pat = re.compile(sys.argv[1])
lo = int(sys.argv[2],16) if len(sys.argv)>2 else 0; hi = int(sys.argv[3],16) if len(sys.argv)>3 else 1<<32
for a,m,o in out:
    if lo<=a<hi and pat.search(m+' '+o): print(f"{a:08X}  {m} {o}")
