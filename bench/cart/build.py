# build.py WHAT NAME SERIAL REGION KB [-Dx ...]: one cartridge test, with its header
import subprocess,sys,os,re,struct
what,out,serial,reg,kb=sys.argv[1:6]; kb=int(kb); here=os.path.dirname(os.path.abspath(__file__)); t='/tmp/cartb_'+os.path.basename(out); os.makedirs(t,exist_ok=True)
boot=open(here+'/../boot.s').read(); ram='-Dsram' in sys.argv
if not ram: boot=boot.replace('.ascii "RA"\n    .byte 0xf8, 0x20\n    .long 0x200001, 0x203fff','.ascii "            "')
boot=boot.replace('"GM 00000000-00"','"GM '+serial.ljust(11)[:11]+'"').replace('"J               "','"'+('J4' if '-Dpads' in sys.argv else 'J').ljust(16)+'"').replace('"JUE             "','"'+reg.ljust(16)+'"')
boot=boot[:boot.index('    .incbin') if '    .incbin' in boot else len(boot)]
boot='\n'.join(l for l in boot.split('\n') if 'incbin' not in l)
open(t+'/boot.s','w').write(boot)
P='m68k-linux-gnu-'
subprocess.check_call([P+'gcc','-m68000','-O1','-fomit-frame-pointer','-ffreestanding','-fno-builtin','-fno-tree-loop-distribute-patterns','-fno-pic','-nostdlib','-w','-Wa,--noexecstack','-Wl,-z,noexecstack','-T',here+'/../link.ld','-Wl,--build-id=none','-DWHAT='+what]+[a for a in sys.argv[6:]]+[t+'/boot.s',here+'/main.c','-o',t+'/a.elf'])
subprocess.check_call([P+'objcopy','-O','binary',t+'/a.elf',t+'/a.bin'])
b=bytearray(open(t+'/a.bin','rb').read().ljust(kb<<10,b'\xff'))
for p in range(kb>>9):      # number, and moveq #n,d0 / rts
    b[(p<<19)+0x7ff00:(p<<19)+0x7ff02]=bytes([p*3+1,0x5a]); b[(p<<19)+0x7ff10:(p<<19)+0x7ff14]=bytes([0x70,p+0x20,0x4e,0x75])
b[0x1a4:0x1a8]=struct.pack('>I',len(b)-1); s=sum(b[i]<<8|b[i+1] for i in range(512,len(b),2))&65535; b[0x18e:0x190]=struct.pack('>H',s); open(out,'wb').write(b)
