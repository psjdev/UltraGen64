#include <stdio.h>
#include <string.h>
#include "../src/z80.h"
u8 flat[0x10000]; static int pin; u8 z80_in_port(u32 p){return pin;} void z80_out_port(u32 p,u32 v){}
static int st[21],fi[21];
static void set(int*s){z80.pc.w=s[0];z80.sp.w=s[1];z80.af.w=s[2]<<8|s[3];z80.bc.w=s[4]<<8|s[5];z80.de.w=s[6]<<8|s[7];z80.hl.w=s[8]<<8|s[9];z80.i=s[10];z80.r=s[11];z80.r7=s[11]&0x80;z80.ix.w=s[12];z80.iy.w=s[13];z80.af2.w=s[14];z80.bc2.w=s[15];z80.de2.w=s[16];z80.hl2.w=s[17];z80.iff1=s[18];z80.iff2=s[19];z80.im=s[20];}
int main(int c,char**v){FILE*f=fopen(v[1],"r");char nm[64];int tot=0,bad=0,badt=0;static int ra[4096][2],fa[4096][2]; z80_reset();
 while(fscanf(f,"%63s",nm)==1){int cy,n,m;for(int i=0;i<21;i++)fscanf(f,"%d",st+i);for(int i=0;i<21;i++)fscanf(f,"%d",fi+i);fscanf(f,"%d%d",&cy,&n);for(int i=0;i<n;i++)fscanf(f,"%d%d",ra[i],ra[i]+1);fscanf(f,"%d",&m);for(int i=0;i<m;i++)fscanf(f,"%d%d",fa[i],fa[i]+1);fscanf(f,"%d",&pin);
  for(int i=0;i<m;i++)flat[fa[i][0]]=0;for(int i=0;i<n;i++)flat[ra[i][0]]=ra[i][1];
  memset(&z80,0,sizeof z80);set(st);z80_run(1);int t=1-z80.cycles; if((nm[0]=='D'||nm[0]=='F')&&nm[2]=='_'&&t==4&&cy>4){z80_run(1);t+=1-z80.cycles;} else if((nm[0]=='D'||nm[0]=='F')&&nm[2]=='_'&&t==4&&z80.pc.w!=fi[0]){z80_run(1);t+=1-z80.cycles;}
  int x=0; if(z80.pc.w!=fi[0])x|=1; if(z80.sp.w!=fi[1])x|=2; if(z80.af.b.h!=fi[2])x|=4; if((z80.af.b.l^fi[3])&0xd7)x|=8; if(z80.bc.w!=(fi[4]<<8|fi[5])||z80.de.w!=(fi[6]<<8|fi[7])||z80.hl.w!=(fi[8]<<8|fi[9]))x|=16; if(z80.ix.w!=fi[12]||z80.iy.w!=fi[13])x|=32;
  if(z80.af2.w!=fi[14]||z80.hl2.w!=fi[17]||z80.iff1!=fi[18]||z80.im!=fi[20]||z80.i!=fi[10])x|=64;
  for(int i=0;i<m;i++)if(flat[fa[i][0]]!=fa[i][1])x|=128;
  tot++; if(x){if(bad++<25||0)printf("%s x=%d f %02x want %02x pc %x/%x\n",nm,x,z80.af.b.l,fi[3],z80.pc.w,fi[0]);} else if(t!=cy&&z80.halted==0){if(badt++<15)printf("time %s %d want %d\n",nm,t,cy);}
 } printf("Z80: %d cases, %d wrong, %d time wrong\n",tot,bad,badt);return bad!=0;}
