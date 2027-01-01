# Glues the code and data into a DOS .EXE by hand: a 32-byte header, then the bytes.
import struct,sys
c,d,o=(sys.argv[1:4]); c=open(c,'rb').read(); d=open(d,'rb').read()
c+=b'\0'*(-len(c)%16); d=b'\0'*16+d
size=32+len(c)+len(d); extra=(0xD000-len(d)+15)//16
h=struct.pack('<14H',0x5A4D,size%512,(size+511)//512,0,2,extra,extra,len(c)//16,0xCFFC,0,0,0,28,0)
open(o,'wb').write(h.ljust(32,b'\0')+c+d); print(o,size,'bytes: code',len(c),'data',len(d))
