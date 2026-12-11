#include <initializer_list>
#include "ott_filter/firmware_runtime.hpp"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
using namespace ott;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); bad=1;} }while(0)
int bad=0;
static void eq(void*,i32*,i32*){}
static double rnd(){return (rand()/(double)RAND_MAX)*2-1;}
struct Out{double in,out,peak,mono;};
// bus-scale noisy stereo; level = dBFS-ish of Q31 peak
static Out run(AudioInsert& a,double amp,int blocks,int measure){
  i32 knobs[3]={1<<30,1<<30,1<<30};double e=0,o=0,pk=0;
  static double lp=0;
  for(int b=0;b<blocks;b++){ i32 l[64],r[64];
    double gate = ((b/172)%4)<3?1.0:0.35;
    for(int i=0;i<64;i++){ double c=rnd(),s=rnd(); lp+=0.1*(c-lp); double m=gate*(lp*2+0.3*c)*amp, sd=0.3*s*gate*amp; l[i]=(m+sd);r[i]=(m-sd);
      if(b>=measure) e+=(double)l[i]*l[i]+(double)r[i]*r[i]; }
    a.process_mix(l,r,knobs,eq);
    if(b>=measure) for(int i=0;i<64;i++){ o+=(double)l[i]*l[i]+(double)r[i]*r[i]; pk=fmax(pk,fmax(fabs(l[i]),fabs(r[i]))); } }
  return {10*log10(e),10*log10(o),20*log10(pk/2147483648.0),0}; }
static void send(AudioInsert& a,ProjectSettings& p,u32 seq){ publish(p,settings_count,false,seq,[&](u32 id,i32 v){ a.receive(id,v);}); }
int main(){
  // 1 Wide: mono sum exact, zero skips
  { Wide w; for(int k=0;k<4;k++){ i32 f[128],g[128]; for(int i=0;i<128;i++) g[i]=f[i]=(i32)(rnd()*3e7); w.process(f,q31::maximum/4*(k)+1000);
      int worst=0; for(int i=0;i<64;i++){ int d=abs((f[2*i]+f[2*i+1])-(g[2*i]+g[2*i+1])); if(d>worst)worst=d;} CHECK(worst<=2);} }
  for(double sides:{.1,.5,1.5}) { Wide w; double s0=0,s1=0,ms=0; srand(4); for(int k=0;k<3000;k++){ i32 f[128]; for(int i=0;i<64;i++){ double m=2e5*rnd(),z=2e5*sides*rnd(); f[2*i]=m+z;f[2*i+1]=m-z; if(k>2000)s0+=z*z; } w.process(f,q31::maximum); if(k>2000)for(int i=0;i<64;i++){double z=(f[2*i]-(double)f[2*i+1])/2,m=(f[2*i]+(double)f[2*i+1])/2; s1+=z*z;ms+=m*m;} } printf("wide, sides at %.0f%%: %+.2f dB, side/mid %.2f\n",sides*100,10*log10(s1/s0),s1/ms); }
  // wide measured response
  for(double fr: {50.,100.,1000.,2000.,10000.}){ Wide w; double a=0,b=0; for(int blk=0;blk<400;blk++){ i32 f[128]; for(int i=0;i<64;i++){ double x=1e7*sin(2*M_PI*fr*(blk*64+i)/44100); f[2*i]=x;f[2*i+1]=-x; if(blk>200)a+=x*x;} w.process(f,q31::maximum); if(blk>200)for(int i=0;i<64;i++)b+=(double)f[2*i]*f[2*i]; } printf("wide sides %.0f Hz %+.2f dB\n",fr,10*log10(b/a)); }
  // 2 save/load roundtrip and old version
  { ProjectSettings p; p.mix.controls.character=Classic;p.mix.controls.auto_match=0;p.mix.controls.wide=300<<22;p.mix.controls.trim=1<<29; p.track[2].controls.character=Drum; p.mix.enabled=true;
    Byte d[project_bytes]; u32 n=encode_project(p,d); CHECK(n==project_bytes); ProjectSettings q; CHECK(decode_project(d,n,q));
    CHECK(q.mix.controls.character==Classic && !q.mix.controls.auto_match && q.mix.controls.wide==(300<<22) && q.mix.controls.trim==(1<<29)&&q.track[2].controls.character==Drum&&q.mix.enabled);
    // a version 9 save: plain character words
    ProjectSettings old; Byte e[project_bytes]; u32 m=encode_project(old,e); e[0]=9; ProjectSettings z; CHECK(decode_project(e,m,z)); CHECK(z.mix.controls.auto_match==1&&z.mix.controls.wide==0&&z.mix.controls.character==Mix);
    e[0]=12; CHECK(!decode_project(e,m,z)); }
  // 3 match and output through the audio side, every mode
  for(i32 mode: {Mix,Classic,Drum,Pad}) { double res[5]; Out o;
    for(int v=0;v<4;v++){ srand(1); AudioInsert a; ProjectSettings p; p.mix.enabled=true; p.mix.controls.character=mode; p.mix.controls.auto_match=v!=1; p.mix.controls.trim = v==2? q31::maximum : v==3? 0 : trim_center; p.mix.controls.wide= 0;
      send(a,p,v+1); o=run(a,v==2?120000:300000,24000,20000); printf("mode %d %s: out-in %+.2f dB, peak %.2f dBQ31\n",mode,v==0?"match on, out 0":v==1?"match off":v==2?"match, out +12":"match, out -12",o.out-o.in,o.peak); CHECK(o.peak< -60.8); res[v]=o.out-o.in; } 
    (void)res; }

  { DeviceControls c; c.select_mix(true); c.module(2,false); Panel p{}; c.panel(p);
    auto lab=[&](const char*a,const char*b,const char*d,const char*e){ for(int i=0;i<4;i++){ const char*w[]={a,b,d,e}; if(strcmp(p.encoders[i].label,w[i])){printf("label %d got %s want %s\n",i,p.encoders[i].label,w[i]);bad=1;} } };
    lab("Squash","Speed","Sizzle","Loudness"); const char*bot[]={"Wide","Pump","Low Protect","Calm"}; for(int i=0;i<4;i++)CHECK(!strcmp(p.secondary[i].label,bot[i]));
    CHECK(!p.enabled); for(int i=0;i<4;i++){c.click(i,false);} c.panel(p); lab("Wide","Pump","Low Protect","Calm"); CHECK(!p.enabled&&p.alternate[3]);
    CHECK(c.click(3,true)==InputResult::settings_changed); c.panel(p); CHECK(p.enabled); CHECK(c.click(3,true)==InputResult::settings_changed); CHECK(c.turn(3,false,5,0)==InputResult::settings_changed); CHECK(c.project().mix.controls.calm>0&&c.project().mix.controls.downward==0);
    c.module(2,false); c.panel(p); lab("Press","Output","Clean","Tape"); CHECK(p.list==0&&p.list_at==0&&!strcmp(p.list_names[2],"OTT Drum")&&p.centred[1]&&!p.centred[0]&&!p.centred[2]); CHECK(c.click(3,false)==InputResult::handled);
    c.module(2,false); c.panel(p); lab("","","","Stereo"); c.turn(3,false,1,0); c.panel(p); lab("Side Level","Tone","Bass Cut","Mid"); CHECK(p.list==3&&p.list_at==1&&!strcmp(p.list_names[3],"Mono")&&p.centred[0]&&p.centred[1]&&!p.centred[2]); c.turn(3,false,1,0); c.panel(p); lab("Side Gain","Tone","Bass Cut","Side"); c.module(2,false); CHECK(c.page()!=Page::ott);
    c.module(2,false);c.module(2,false); const char*w[]={"OTT","OTT Drum","OTT Pad"}; for(auto x:w){const char*was=p.mode; CHECK(c.turn(0,false,1,0)==InputResult::handled);c.panel(p);CHECK(p.mode==was||!was);CHECK(c.turn(0,true,1,0)==InputResult::settings_changed);c.panel(p);CHECK(!strcmp(p.mode,x)&&!strcmp(p.list_hint,"Shift + Enc 1"));}
    c.module(2,false);c.panel(p); lab("Crossover","Low Protect","Upward","Downward"); c.module(2,false);c.panel(p); lab("","","","Side"); c.module(2,false);c.module(2,false);c.panel(p); lab("Wide","Time","Low","Calm"); CHECK(c.click(1,false)==InputResult::handled);
    CHECK(c.click(0,true)==InputResult::settings_changed); c.panel(p); CHECK(!p.match);
    DeviceControls t; t.select(0,Page::envelope); t.module(2,false); t.panel(p); lab("Time","Low","High","Depth"); CHECK(!p.mode&&!p.help); CHECK(t.click(3,false)==InputResult::settings_changed); t.panel(p); CHECK(p.enabled); CHECK(t.click(3,true)==InputResult::handled&&t.click(0,true)==InputResult::handled); t.module(2,false); t.panel(p); lab("Crossover","Low Protect","Upward","Downward"); t.module(2,false); CHECK(t.page()==Page::envelope); }
  // tone saves
  { ProjectSettings p; p.mix.controls.clean=tone_value(63);p.mix.controls.calm=tone_value(20);p.mix.controls.tape=tone_value(1);p.mix.controls.wide=511<<22;p.mix.controls.auto_match=0; Byte d[project_bytes];u32 n=encode_project(p,d);ProjectSettings q;CHECK(decode_project(d,n,q)); CHECK(q.mix.controls.clean==q31::maximum&&q.mix.controls.calm==(20<<25)&&q.mix.controls.tape==(1<<25)&&q.mix.controls.wide==(511<<22)&&!q.mix.controls.auto_match&&q.mix.controls.character==Mix);
    d[0]=10; CHECK(decode_project(d,n,q)); }
  // curves
  for(double fr:{50.,100.,200.,400.,1000.,5000.,8000.,16000.}){ double o[3]; for(int v=0;v<2;v++){ Tone t; double a=0,b=0; for(int k=0;k<500;k++){ i32 f[128]; for(int i=0;i<64;i++){double x=3e5*sin(2*M_PI*fr*(k*64+i)/44100); f[2*i]=f[2*i+1]=x; if(k>250)a+=x*x;} t.low(f,v?0:q31::maximum,v?q31::maximum:0); if(k>250)for(int i=0;i<64;i++)b+=(double)f[2*i]*f[2*i];} o[v]=10*log10(b/a);} printf("%5.0f Hz clean %+.2f tape %+.2f\n",fr,o[0],o[1]); }
  // calm: steady tone vs bursts at 5 kHz, quarter and full
  for(double kn:{.25,.5,1.}) for(int burst:{0,1}) { Tone t; double a=0,b=0; for(int k=0;k<6000;k++){ i32 f[128]; double g=burst?((k%60)<5?1:.15):1; for(int i=0;i<64;i++){double x=3e5*g*sin(2*M_PI*5000*(k*64+i)/44100); f[2*i]=f[2*i+1]=x; if(k>4000&&(g==1))a+=x*x;} t.calm(f,(i32)(q31::maximum*kn)); if(k>4000&&g==1)for(int i=0;i<64;i++)b+=(double)f[2*i]*f[2*i];} printf("calm %.2f %s %+.2f dB\n",kn,burst?"burst":"steady",10*log10(b/a)); }
  // tape saturation: third harmonic, and it never raises a peak
  { Tone t; double re=0,im=0,f1r=0,f1i=0; for(int k=0;k<4000;k++){ i32 f[128],g[128]; for(int i=0;i<64;i++){ f[2*i]=f[2*i+1]=g[2*i]=g[2*i+1]=1e6*sin(2*M_PI*689.0625*(k*64+i)/44100);} t.saturate(f,q31::maximum); for(int i=0;i<128;i++)CHECK(llabs(f[i])<=llabs((long long)g[i])+1); if(k>3000) for(int i=0;i<64;i++){double w=2*M_PI*689.0625*(k*64+i)/44100; f1r+=f[2*i]*sin(w);f1i+=f[2*i]*cos(w);re+=f[2*i]*sin(3*w);im+=f[2*i]*cos(3*w);} } printf("tape H3 %.1f dB\n",20*log10(hypot(re,im)/hypot(f1r,f1i))); }
  // extremes: every tone control full, hot and full-scale noise, all modes, overflow checked by UBSan; cap held
  for(double amp:{2e5,2e6,5e7}) for(i32 mode:{Mix,Classic,Drum,Pad}) { srand(2); AudioInsert a; ProjectSettings p; auto&c=p.mix.controls; p.mix.enabled=true; c.character=mode;c.wide=c.clean=c.calm=c.tape=c.trim=c.downward=q31::maximum; send(a,p,1); Out o=run(a,amp,9000,6000); CHECK(o.peak<-60.8); printf("extreme amp %.0e mode %d peak %.2f\n",amp,mode,o.peak); }
  // squash 0 press still runs; match holds with everything up
  for(int v:{0,1}){ srand(3); AudioInsert a; ProjectSettings p; auto&c=p.mix.controls; p.mix.enabled=true; if(v){c.wide=c.clean=c.calm=c.tape=q31::maximum;} else c.depth=0; send(a,p,1); Out o=run(a,200000,20000,16000); printf("%s out-in %+.2f\n",v?"all tone, match":"squash 0",o.out-o.in);} 
  puts(bad?"FAILED":"ALL OK"); return bad; }
