// The FM model against Nuked-OPN2, sample by sample.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/md.h"
#include "../src/fm_tables.h"
#include "ym3438.h"
static ym3438_t chip; static int rnd_i; static char desc[64][200]; static u32 seed=1; static u32 rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static int nl[200000],nr[200000],nn; static s16 mine[400000]; static int nm;
static void clk(int samples){while(samples--){int l=0,r=0;for(int i=0;i<24;i++){Bit16s b[2];OPN2_Clock(&chip,b);l+=b[0];r+=b[1];}nl[nn]=l;nr[nn++]=r;}}
static int alg[64],beg[64]; static u32 t; // samples in frame
static void adv(int s){ clk(s); t+=s; while(t>=889){ int n=snd_frame_end(); snd_expand(n); fmref_run(mine+2*nm,n); nm+=n; snd_frame_next(n); t-=n; } }
static void w(int port,int r,int v){ if(!port&&(r&3)==0&&getenv("ONLY")&&(r>=0xa0||(r>=0x30&&(r>>2&3)==atoi(getenv("ONLY"))))) sprintf(desc[rnd_i]+strlen(desc[rnd_i]),"%02x:%02x ",r,v); OPN2_Write(&chip,port*2,r); clk(1); OPN2_Write(&chip,port*2+1,v); clk(1); t+=2; u32 m=t*1008>896039?896039:t*1008; fm_write(m,port*2,r); fm_write(m,port*2+1,v); adv(0);}
int main(int c,char**v){ int feat=atoi(v[1]); seed=atoi(v[2])*7919+1; OPN2_SetChipType(ym3438_mode_ym2612); OPN2_Reset(&chip); {Bit16s b[2]; for(int i=atoi(getenv("OFF")?getenv("OFF"):"0");i--;)OPN2_Clock(&chip,b);} md.lines=262; snd_reset(); fmref_reset();
  for(int i=0;i<6;i++) w(i/3,0xb4+i%3,0xc0);
  for(int round=0;round<30;round++){ rnd_i=round;
    if(feat&4) w(0,0x22,8|(rnd()&7));
    if(feat&8) w(0,0x27,0x40);
    for(int ch=0;ch<6;ch++){ if(!(feat&1)&&ch) break; int p=ch/3,k=ch%3;
      w(0,0x28,(ch/3*4+k));
      for(int o=0;o<4;o++){ int r=k+o*4; w(p,0x30+r,rnd()&0x7f); {int tl=rnd()&0x3f; if(getenv("ONLY")&&atoi(getenv("ONLY"))!=o)tl=127; w(p,0x40+r,tl);} w(p,0x50+r,(rnd()&0xc0)|(rnd()%3?31:8+rnd()%24)); w(p,0x60+r,(feat&16&&rnd()%2?12+rnd()%20:rnd()&31)|(feat&4?rnd()&0x80:0)); w(p,0x70+r,rnd()&15); w(p,0x80+r,rnd()&0xff); if(feat&16){int m=rnd()%4?8|(rnd()&7):0; if(getenv("ONLY")&&atoi(getenv("ONLY"))==o) sprintf(desc[round]+strlen(desc[round]),"MODE %x ",m); w(p,0x90+r,m);} }
      int ab=rnd()&0x3f; if(getenv("FB0"))ab&=7; if(getenv("AL"))ab=(ab&0x38)|atoi(getenv("AL")); w(p,0xb0+k,ab); alg[round]=ab;  w(p,0xb4+k,0xc0|(feat&4?rnd()&0x37:0)); w(p,0xa4+k,rnd()&0x3f); w(p,0xa0+k,rnd()&0xff);
    }
    if(feat&8) for(int k=0;k<3;k++){ w(0,0xac+k,rnd()&0x3f); w(0,0xa8+k,rnd()&0xff);} 
    for(int ch=0;ch<6;ch++) w(0,0x28,(rnd()%4?0xf0:rnd()&0xf0)|(ch/3*4+ch%3));
    beg[round]=nn; adv(1000+rnd()%1500);
    if(feat&2) for(int i=0;i<400;i++){ if(!i) w(0,0x2b,0x80); w(0,0x2a,rnd()&0xff); if(i==399) w(0,0x2b,0);} }
  // find the lag, then compare
  int best=0; double be=1e30; for(int lag=-6;lag<=6;lag++){ double e=0; for(int i=2000;i<nm-20;i++){ double d=nl[i+lag]/3.0-mine[2*i]/(double)FM_GAIN; e+=d*d; } if(e<be) be=e,best=lag; }
  if(getenv("V"))for(int r=2;r<29;r++){int sm=0,n=0,first=-1;double ee=0,ss=0;for(int i=beg[r]-best+4;i<beg[r+1]-best-200;i++,n++){int e=nl[i+best]/3==mine[2*i]/FM_GAIN;sm+=e;{double d=nl[i+best]/3-mine[2*i]/FM_GAIN;ee+=d*d;ss+=(double)nl[i+best]*nl[i+best]/9;}if(!e&&first<0)first=i-beg[r]+best;}printf("alg %d fb %d equal %.1f%% first diff at %d err %.5f regs %s\n",alg[r]&7,alg[r]>>3,100.*sm/n,first,ee/ss,desc[r]);}
  int same=0,tot=0,mx=0; double s2=0; for(int i=2000;i<nm-20;i++){ int a=nl[i+best]/3,b=mine[2*i]/FM_GAIN; tot++; same+=a==b; if(abs(a-b)>mx)mx=abs(a-b); s2+=a*(double)a; }
  printf("features %d seed %s: %d samples, lag %d, equal %.3f%%, largest difference %d, error/signal %.6f\n",feat,v[2],tot,best,100.0*same/tot,mx,be/s2);
}
