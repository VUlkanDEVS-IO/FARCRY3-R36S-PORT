#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <time.h>
#include <unistd.h>
using SDL_Window=struct SDL_Window; using SDL_GLContext=void*; using Uint32=unsigned int;
static void* sdl;
template<class T> static T S(const char*n){return reinterpret_cast<T>(dlsym(sdl,n));}
template<class T> static T G(void*(*p)(const char*),const char*n){return reinterpret_cast<T>(p(n));}
static double now(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return double(t.tv_sec)+double(t.tv_nsec)/1e9;}
int main(){
 sdl=dlopen("libSDL3.so.0",RTLD_NOW|RTLD_LOCAL);if(!sdl){fprintf(stderr,"SDL_LOAD_FAIL=%s\n",dlerror());return 2;}
 auto init=S<int(*)(Uint32)>("SDL_Init");auto win=S<SDL_Window*(*)(const char*,int,int,Uint32)>("SDL_CreateWindow");
 auto ctx=S<SDL_GLContext(*)(SDL_Window*)>("SDL_GL_CreateContext");auto swap=S<void(*)(SDL_Window*)>("SDL_GL_SwapWindow");
 auto gp=S<void*(*)(const char*)>("SDL_GL_GetProcAddress");auto error=S<const char*(*)()>("SDL_GetError");auto quit=S<void(*)()>("SDL_Quit");
 if(!init||!win||!ctx||!swap||!gp||!error||!quit)return 3;
 if(!init(0x20u)){fprintf(stderr,"SDL_INIT_FAIL=%s\n",error());return 4;}
 SDL_Window*w=win("R36S GLES triangle FPS",640,480,0x2u);if(!w){fprintf(stderr,"WINDOW_FAIL=%s\n",error());quit();return 5;}
 if(!ctx(w)){fprintf(stderr,"CONTEXT_FAIL=%s\n",error());quit();return 6;}
 using GS=const unsigned char*(*)(unsigned int);using VP=void(*)(int,int,int,int);using CC=void(*)(float,float,float,float);using Clear=void(*)(unsigned int);
 using CS=unsigned int(*)(unsigned int);using SS=void(*)(unsigned int,int,const char*const*,const int*);using Compile=void(*)(unsigned int);
 using GetI=void(*)(unsigned int,unsigned int,int*);using Log=void(*)(unsigned int,int,int*,char*);
 using CP=unsigned int(*)();using Attach=void(*)(unsigned int,unsigned int);using Bind=void(*)(unsigned int,unsigned int,const char*);
 using Link=void(*)(unsigned int);using Use=void(*)(unsigned int);using At= int(*)(unsigned int,const char*);
 using Enable=void(*)(unsigned int);using Ptr=void(*)(unsigned int,int,unsigned int,unsigned char,int,const void*);
 using Draw=void(*)(unsigned int,int,int);using Err=unsigned int(*)();
 auto gs=G<GS>(gp,"glGetString");auto vp=G<VP>(gp,"glViewport");auto cc=G<CC>(gp,"glClearColor");auto cl=G<Clear>(gp,"glClear");
 auto cs=G<CS>(gp,"glCreateShader");auto ss=G<SS>(gp,"glShaderSource");auto comp=G<Compile>(gp,"glCompileShader");
 auto gi=G<GetI>(gp,"glGetShaderiv");auto slog=G<Log>(gp,"glGetShaderInfoLog");auto cp=G<CP>(gp,"glCreateProgram");
 auto attach=G<Attach>(gp,"glAttachShader");auto bind=G<Bind>(gp,"glBindAttribLocation");auto link=G<Link>(gp,"glLinkProgram");
 auto gpi=G<GetI>(gp,"glGetProgramiv");auto plog=G<Log>(gp,"glGetProgramInfoLog");auto use=G<Use>(gp,"glUseProgram");
 auto at=G<At>(gp,"glGetAttribLocation");auto en=G<Enable>(gp,"glEnableVertexAttribArray");auto ptr=G<Ptr>(gp,"glVertexAttribPointer");
 auto draw=G<Draw>(gp,"glDrawArrays");auto ge=G<Err>(gp,"glGetError");
 if(!gs||!vp||!cc||!cl||!cs||!ss||!comp||!gi||!slog||!cp||!attach||!bind||!link||!gpi||!plog||!use||!at||!en||!ptr||!draw||!ge){fprintf(stderr,"GLES_SYMBOL_MISSING\n");quit();return 7;}
 printf("GL_VERSION=%s\nGL_RENDERER=%s\n",gs(0x1F02u),gs(0x1F01u));
 const char*vs="attribute vec2 p;attribute vec3 c;varying vec3 v;void main(){gl_Position=vec4(p,0.0,1.0);v=c;}";
 const char*fs="precision mediump float;varying vec3 v;void main(){gl_FragColor=vec4(v,1.0);}";
 unsigned int a=cs(0x8B31u),b=cs(0x8B30u);ss(a,1,&vs,nullptr);comp(a);ss(b,1,&fs,nullptr);comp(b);
 int ok=0;gi(a,0x8B81u,&ok);if(!ok){char log[1024]{};slog(a,1023,nullptr,log);fprintf(stderr,"VERTEX_SHADER_FAIL=%s\n",log);quit();return 8;}
 gi(b,0x8B81u,&ok);if(!ok){char log[1024]{};slog(b,1023,nullptr,log);fprintf(stderr,"FRAGMENT_SHADER_FAIL=%s\n",log);quit();return 9;}
 unsigned int pr=cp();attach(pr,a);attach(pr,b);bind(pr,0,"p");bind(pr,1,"c");link(pr);gpi(pr,0x8B82u,&ok);
 if(!ok){char log[1024]{};plog(pr,1023,nullptr,log);fprintf(stderr,"PROGRAM_LINK_FAIL=%s\n",log);quit();return 10;}
 use(pr);const float v[]={0,.72f,1,.12f,.1f,-.72f,-.62f,.1f,1,.2f,.72f,-.62f,.1f,.3f,1};
 int p=at(pr,"p"),c=at(pr,"c");if(p<0||c<0){fprintf(stderr,"ATTRIBUTE_FAIL\n");quit();return 11;}
 vp(0,0,640,480);cc(.025f,.035f,.065f,1);en(p);en(c);ptr(p,2,0x1406u,0,5*sizeof(float),v);ptr(c,3,0x1406u,0,5*sizeof(float),v+2);
 unsigned int e=ge();if(e){fprintf(stderr,"SETUP_GL_ERROR=0x%x\n",e);quit();return 12;}
 puts("TRIANGLE_RENDER=START");puts("TARGET=640x480");double start=now(),report=start;unsigned long frames=0;
 while(now()-start<12.0){cl(0x4000u);draw(4u,0,3);swap(w);++frames;double t=now();if(t-report>=2.0){printf("FPS_AVG_%.0f_SECONDS=%.2f\n",t-start,double(frames)/(t-start));fflush(stdout);report=t;}}
 double elapsed=now()-start;printf("FRAMES=%lu\nELAPSED_SECONDS=%.3f\nAVERAGE_FPS=%.2f\n",frames,elapsed,double(frames)/elapsed);
 e=ge();printf("GLES_FINAL_ERROR=0x%04x\n",e);puts(e==0?"GLES_TRIANGLE_TEST=PASS":"GLES_TRIANGLE_TEST=FAIL");quit();return e?13:0;
}