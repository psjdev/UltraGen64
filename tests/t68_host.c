#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/m68k.h"
static u8 *mem;
u32 bus_r8(u32 a){return mem[a&0xffffff];} u32 bus_r16(u32 a){a&=0xffffff;return mem[a]<<8|mem[a+1];}
void bus_w8(u32 a,u32 v){mem[a&0xffffff]=v;} void bus_w16(u32 a,u32 v){a&=0xffffff;mem[a]=v>>8;mem[a+1]=v;}
void bus_irq_ack(int l){}
static u8*p; static u32 g32(void){u32 v=p[0]<<24|p[1]<<16|p[2]<<8|p[3];p+=4;return v;} static u32 g16(void){u32 v=p[0]<<8|p[1];p+=2;return v;}
int main(int c,char**v){
  mem=calloc(1,0x1000002); FILE*f=fopen(v[1],"rb"); fseek(f,0,2); long n=ftell(f); rewind(f); u8*b=malloc(n); fread(b,1,n,f); p=b;
  int files=g32(), tot=0, totbad=0, tottime=0;
  while(files--){ char nm[17]={0}; memcpy(nm,p,16); p+=16; int cnt=g32(); g32(); int bad=0,badt=0,shown=0;
    for(int i=0;i<cnt;i++){ u32 a[19],e[19]; u8*st=p; for(int k=0;k<19;k++)a[k]=g32(); for(int k=0;k<19;k++)e[k]=g32();
      int len=g16(),ni=g16(),nf=g16(); static u32 mi[4096],mf[4096]; for(int k=0;k<ni;k++)mi[k]=g32(); for(int k=0;k<nf;k++)mf[k]=g32(); while((p-st)&3)p++;
      for(int k=0;k<nf;k++)mem[mf[k]>>8]=0; for(int k=0;k<ni;k++)mem[mi[k]>>8]=mi[k];
      m68k_t*C=&cpu68k; memset(C,0,sizeof*C); C->super=a[17]>>13&1; m68k_set_sr(a[17]); memcpy(C->r,a,64); C->othersp=a[16]; C->pc=a[18];
      int cy=m68k_step(); if(C->trace&&0)cy=0;
      int x=0; for(int k=0;k<16;k++) if(C->r[k]!=e[k])x|=1; if(C->othersp!=e[16])x|=2; if(m68k_get_sr()!=e[17])x|=4; if(C->pc!=e[18])x|=8;
      for(int k=0;k<nf;k++) if(mem[mf[k]>>8]!=(mf[k]&255)) x|=16;
      if(x){bad++; if(shown++<2) printf("  %s #%d op %02x%02x x=%d sr %x->%x want %x pc %x want %x cyc %d/%d\n",nm,i,mem[a[18]&0xffffff],mem[(a[18]+1)&0xffffff],x,a[17],m68k_get_sr(),e[17],C->pc,e[18],cy,len);}
      else if(cy!=len){ if(badt++<2) printf("  time %s op %04x %d want %d\n",nm,mi[0]&0?0:(bus_r16(a[18])),cy,len);}
    }
    tot+=cnt;totbad+=bad;tottime+=badt; if(bad||badt)printf("%-12s %5d cases, %d wrong, %d time wrong\n",nm,cnt,bad,badt);
  }
  printf("TOTAL %d cases, %d wrong, %d time wrong\n",tot,totbad,tottime); return totbad!=0; }
