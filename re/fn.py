import pickle, sys
out = pickle.load(open('text.pkl','rb'))
lo=int(sys.argv[1],16); hi=int(sys.argv[2],16)
for a,m,o in out:
    if lo<=a<hi: print(f"{a:08X}  {m:6} {o}")
