import sys,struct,hashlib
d=open(sys.argv[1],'rb').read()
sh=struct.unpack_from('<I',d,32)[0];n,x=struct.unpack_from('<HH',d,48)
s=[struct.unpack_from('<10I',d,sh+40*i) for i in range(n)];st=s[x][4]
for e in s:
    q=d[st+e[0]:d.index(b'\0',st+e[0])].decode()
    if q in('.text','.rodata','.data','.bss','.sceStub.text'):
        print('SEC',sys.argv[2],q,hex(e[5]),'' if e[1]==8 else hashlib.sha256(d[e[4]:e[4]+e[5]]).hexdigest()[:16])
