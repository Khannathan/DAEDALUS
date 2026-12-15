// Meridian / Vulkan 1.0. All positions are in metres, Y up.
struct Camera {
 float3 eye; float aspect;
 float3 forward; float lens;
 float3 right; float time;
 float3 up; float light;
 float3 sun; float exposure;
 float3 u; float grid;
 float3 v; float mode;
};
[[vk::push_constant]] ConstantBuffer<Camera> cam;
[[vk::binding(0,0)]] Texture2D<float> shadowDepth;
[[vk::binding(1,0)]] SamplerState depthSampler;
struct Vertex {
 [[vk::location(0)]] float3 pos : POSITION;
 [[vk::location(1)]] float3 n : NORMAL;
 [[vk::location(2)]] float4 col : COLOR;
 [[vk::location(3)]] float mat : TEXCOORD0;
 [[vk::location(4)]] float4 ax : TEXCOORD1;
 [[vk::location(5)]] float4 ay : TEXCOORD2;
 [[vk::location(6)]] float4 az : TEXCOORD3;
 [[vk::location(7)]] float4 finishSpin : TEXCOORD4;
};
struct Pixel{
 float4 clip:SV_POSITION;
 [[vk::location(0)]] float3 p:TEXCOORD0;
 [[vk::location(1)]] float3 n:TEXCOORD1;
 [[vk::location(2)]] float4 base:TEXCOORD2;
 [[vk::location(3)]] nointerpolation float3 tint:TEXCOORD3;
 [[vk::location(4)]] float3 local:TEXCOORD4;
};
float2 rotate(float2 p,float a){float s,c;sincos(a,s,c);return float2(c*p.x-s*p.y,s*p.x+c*p.y);}
void move(inout Vertex a){
 if(a.mat==5||a.mat==6){
  a.pos.xy=float2(0,4.75)+rotate(a.pos.xy-float2(0,4.75),(cam.time*a.finishSpin.w)*.19);
  a.n.xy=rotate(a.n.xy,(cam.time*a.finishSpin.w)*.19);
 }
 if(a.mat>=7&&a.mat<=9){
  a.pos.xz=rotate(a.pos.xz,(cam.time*a.finishSpin.w)*-.36);
  a.n.xz=rotate(a.n.xz,(cam.time*a.finishSpin.w)*-.36);
 }
}
float3 worldPoint(Vertex a){
 return a.ax.xyz*a.pos.x+a.ay.xyz*a.pos.y+a.az.xyz*a.pos.z+float3(a.ax.w,a.ay.w,a.az.w);
}
float3 lightCoord(float3 p){p.y-=3;return float3(dot(p,cam.u)/19,dot(p,cam.v)/19,.5-dot(p,cam.sun)/70);}
float4 shadowVS(Vertex a):SV_POSITION{move(a);return float4(lightCoord(worldPoint(a)),1);}
Pixel sceneVS(Vertex a){
 move(a);
 Pixel b;
 b.local=a.pos;
 b.tint=a.finishSpin.xyz;
 a.pos=worldPoint(a);
 // Cofactors give the inverse transpose up to a positive scalar.
 a.n=cross(a.ay.xyz,a.az.xyz)*a.n.x+cross(a.az.xyz,a.ax.xyz)*a.n.y+cross(a.ax.xyz,a.ay.xyz)*a.n.z;
 float3 d=a.pos-cam.eye;
 float z=dot(d,cam.forward);
 b.clip=float4(dot(d,cam.right)/(cam.aspect*cam.lens),-dot(d,cam.up)/cam.lens,1.0003*z-.075,z);
 b.p=a.pos;
 if(a.mat==4){
    b.clip=float4(a.pos.xy,.999999,1);
    b.p=cam.eye+cam.forward+(cam.right*a.pos.x*cam.aspect-cam.up*a.pos.y)*cam.lens;
 }
 b.base=float4(a.col.rgb,a.mat);
 b.n=a.n;
 return b;
}
float shade(float3 p,float nl){
 float3 t=lightCoord(p);
 float2 st=t.xy*.5+.5;
 if(max(abs(t.x),abs(t.y))>.993||t.z>1)return 1;
 float s=0;
 [unroll]for(int i=-1;i<=1;i++)[unroll]for(int j=-1;j<=1;j++)
    s+=shadowDepth.SampleLevel(depthSampler,st+float2(i,j)/2048,0).r>=t.z-(.00021+.00063*(1-nl))?1.:0.;
 return s/9;
}
float hash(float2 p){
 float3 v=frac(float3(p.xyx)*float3(.1031,.11369,.13787));v+=dot(v,v.yzx+19.19);return frac((v.x+v.y)*v.z);
}
float noise(float2 p){
 float2 f=frac(p);f=f*f*(3-2*f);
 float2 q=floor(p);
 return lerp(lerp(hash(q),hash(q+float2(1,0)),f.x),lerp(hash(q+float2(0,1)),hash(q+1),f.x),f.y);
}
float fbm(float2 p){return noise(p)*.53+noise(p*2.18+14)*.275+noise(p*4.72)*.13+noise(p*9.23)*.065;}
float3 key(float3 dawn,float3 day,float3 night){return cam.light==0?dawn:cam.light==1?day:night;}
float3 horizon(){return key(float3(.97,.47,.195),float3(.7,.86,.99),float3(.21,.18,.34));}
float3 sunlight(){return key(float3(2.46,1.35,.62),float3(1.68,1.56,1.32),float3(.41,.59,1.35));}
float3 sky(float3 v){
 float h=max(v.y,0);
 float3 c=lerp(horizon(),key(float3(.053,.22,.43),float3(.042,.25,.63),float3(.012,.025,.112)),1-exp(-h*7.9));
 float f=saturate(dot(v,cam.sun));
 float2 uv=v.xz/(h+.045)*1.05+float2(cam.time*.005,0);
 float cloud=smoothstep(.49,.75,fbm(uv*float2(.78,1.6)+2.91))*smoothstep(0,.12,h);
 c=lerp(c,key(float3(1.28,.74,.53),float3(1.23,1.24,1.3),float3(.17,.15,.31))*(.65+.45*f),cloud*.82);
 c+=sunlight()*(.39*pow(f,12)+.67*pow(f,110)+.82*pow(f,880)+6*smoothstep(.99945,.99962,f));
 if(cam.light==2)c+=2*pow(hash(floor(v.xz/(h+.2)*420)),850.)*smoothstep(.05,.45,h);
 return c;
}
float3 finish(float3 c,float3 ray){
 c=max(0,c*cam.exposure);
 c=saturate((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14));
 return pow(c,1/2.2)*(.72+.28*saturate(dot(ray,cam.forward)));
}
float4 scenePS(Pixel input):SV_TARGET{
 float3 p=input.p;
 float3 ray=normalize(p-cam.eye);
 int k=int(input.base.w+.5);
 float3 col=pow(abs(input.base.xyz),2.2);
 float3 n=normalize(input.n);
 if(dot(n,ray)>0)n=-n;
 float3 c;
 if(k==4){
   c=sky(ray);
   if(ray.y<-.0001&&cam.eye.y>-7.5){
    p=cam.eye+ray*((-7.5-cam.eye.y)/ray.y);
    float2 wave=p.xz*float2(.32,2.9)+cam.time*float2(.17,.3);
    float r=fbm(wave),b=noise(wave*2.3+1);
    n=normalize(float3((r-.5)*.31,1.,(b-.5)*.29));
    float3 refl=reflect(ray,n);
    float glint=pow(saturate(dot(refl,cam.sun)),255)*(1-smoothstep(35,95,length(p-cam.eye)));
    float3 sea=key(float3(.007,.084,.119),float3(.008,.19,.23),float3(.005,.02,.059));
    c=lerp(sea*(.6+r*.5),sky(refl),.13+.65*pow(1-abs(ray.y),4))+sunlight()*glint*.86;
    c=lerp(c,horizon(),smoothstep(30,105,length(p-cam.eye)));
   }
 }else{
   if(cam.eye.y>-7.5 && p.y< -7.5)discard;
   float3 v=-ray;
   float3 sun=cam.sun;
   float diff=saturate(dot(n,sun));
   float shadow=k==3?1:shade(p,diff);
   float d=length(p-cam.eye);
   if(k==3){
    float ridge=fbm(p.xz*float2(.48,.32)+p.y*.014);
    float snow=smoothstep(17,32,p.y+ridge*9)*smoothstep(.11,.62,n.y+ridge*.18);
    col=lerp(float3(.032,.063,.098)*(.52+ridge),float3(.89,.91,1),snow);
   }
   if(k==11){
    float2 uv=p.xz*float2(48,12);
    col*=.8+.29*noise(uv);
   }
   float3 halfVec=normalize(sun+v);
   float3 reflection=reflect(ray,n);
   float fres=pow(1-saturate(dot(n,v)),4);
   float3 ambient=key(float3(.26,.37,.53),float3(.36,.49,.61),float3(.062,.117,.24))*(.65+.35*n.y);
   c=col*(ambient+sunlight()*(diff*shadow));
   if(k!=3){
    bool smoothMetal=k==8||k==5;
    float spec=pow(saturate(dot(n,halfVec)),smoothMetal?104:42);
    c+=sunlight()*(spec*shadow*(smoothMetal?1.7:.38));
    c+=(.023+.23*fres)*lerp(float3(.05,.075,.109),horizon(),saturate(reflection.y*.7+.33));
    float3 q=input.local-float3(0,4.75,0);
    float l=length(q);
    c+=float3(.11,.81,.88)*(.11+.49*saturate(dot(-q,n)/max(l,.1)))*saturate(1-abs(length(q.xy)-3.59)*1.4)*exp(-abs(q.z)*.95);
    c+=float3(.08,.84,.94)*saturate(dot(-q,n)/max(l,.1))*.98/(l*l+.01);
    if(k==2||k==6||k==7||k==9)c=col*2.58+.09;
    if(k==8)c+=float3(.5,.158,.015)*(.46+.25*sin(cam.time*1.4));
    if(k==7)c=float3(.19,2.82,3.15);
    if(input.tint.x>=0 && (k==2||k==6||k==7||k==9))
        c=input.tint*2.3+.009;
    if(input.local.y<.2){
       float occ=smoothstep(0,.9,length(float2(max(0.,abs(abs(input.local.x)-3.68)-.74),max(0.,abs(input.local.z)-1.08))));
       c*=.45+.55*occ;
    }
   }
   if(k==3){
     float haze=1-exp(-d*.0103);
     float3 fog=lerp(key(float3(.17,.31,.44),float3(.39,.61,.84),float3(.03,.066,.16)),horizon(),saturate(d*.004+.32*pow(saturate(dot(ray,sun)),6)));
     c=lerp(c,fog,saturate(haze*.82+.24*exp(-abs(p.y+4)*.14)));
   }else c=lerp(c,horizon(),saturate((d-12)*.0024));
   if(cam.mode==1)c=(n*.5+.5)*.79;
   if(cam.mode==2)c=(ambient+sunlight()*diff*shadow)*.39;
 }
 if(cam.grid>.5&&ray.y<-.001){
   float t=(.18-cam.eye.y)/ray.y;
   float2 uv=cam.eye.xz+ray.xz*t;
   float2 f=abs(frac(uv-.5)-.5)/max(fwidth(uv),.0001);
   if(t>0&&t<length(p-cam.eye)&&t<66)c=lerp(c,float3(.13,.92,.76),.32*(1-saturate(min(f.x,f.y)))*(1-smoothstep(35,66,t)));
 }
 return float4(finish(c,ray),1);
}

// Editor lines and handles are tessellated in viewport pixels before this pass.
struct HandlePixel {
 float4 clip:SV_POSITION;
 [[vk::location(0)]] float4 color:COLOR;
};
HandlePixel handleVS([[vk::location(0)]] float3 p:POSITION, [[vk::location(2)]] float4 c:COLOR) {
 HandlePixel h;
 h.clip=float4(p,1);
 h.color=c;
 return h;
}
float4 handlePS(HandlePixel input):SV_TARGET { return input.color; }
