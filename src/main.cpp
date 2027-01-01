#include "ops.hpp"
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <ctime>
#include <sys/stat.h>
struct Entry{ std::string name; bool dir; uint64_t size; time_t time; bool sel; };
static bool hidden=false; static int order=0;
struct Pane{
  fs::path path; std::vector<Entry> v; fs::directory_iterator it; int cur=0; std::string err;
  void open(const fs::path&p){ path=p; v.clear(); v.shrink_to_fit(); cur=0; std::error_code ec; it=fs::directory_iterator(p,ec); err=ec?ec.message():""; }
  void sort(){ std::sort(v.begin(),v.end(),[](const Entry&a,const Entry&b){
    if(a.dir!=b.dir) return a.dir; if(order==1&&a.size!=b.size) return a.size>b.size; if(order==2&&a.time!=b.time) return a.time>b.time; return a.name<b.name; }); }
  void load(){
    const fs::directory_iterator end; if(it==end) return; std::error_code ec;
    for(int n=0;n<200&&it!=end;n++){ auto name=it->path().filename().string(); struct stat s;
      if((hidden||name[0]!='.')&&!lstat(it->path().c_str(),&s)) v.push_back({name,S_ISDIR(s.st_mode),(uint64_t)s.st_size,s.st_mtime,false});
      it.increment(ec); if(ec){ err=ec.message(); it=end; } }
    if(it==end) sort();
  }
};
static SDL_Renderer*R; static TTF_Font*F;
const SDL_Color BG{22,38,62,255},PANEL{31,52,84,255},INK{232,238,245,255},DIM{140,162,190,255},AMBER{232,172,60,255},TEAL{90,204,190,255},DARK{16,26,44,255};
void box(int x,int y,int w,int h,SDL_Color c){ SDL_SetRenderDrawColor(R,c.r,c.g,c.b,255); SDL_Rect r{x,y,w,h}; SDL_RenderFillRect(R,&r); }
void text(int x,int y,const std::string&s,SDL_Color c,int w){
  if(s.empty()) return; auto*f=TTF_RenderUTF8_Blended(F,s.c_str(),c); if(!f) return; auto*t=SDL_CreateTextureFromSurface(R,f);
  SDL_Rect a{0,0,std::min(f->w,w),f->h},b{x,y,a.w,a.h}; SDL_RenderCopy(R,t,&a,&b); SDL_DestroyTexture(t); SDL_FreeSurface(f);
}
int main(){
  if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER)||TTF_Init()){ SDL_Log("%s",SDL_GetError()); return 1; }
  auto*W=SDL_CreateWindow("MuxFiles",0,0,720,480,SDL_WINDOW_FULLSCREEN_DESKTOP);
  R=SDL_CreateRenderer(W,-1,0); F=TTF_OpenFont("assets/font.ttf",14);
  if(!R||!F){ SDL_Log("%s",SDL_GetError()); return 1; }
  SDL_RenderSetLogicalSize(R,720,480);
  Pane p[2]; auto ms=mounts(false); p[0].open(ms.empty()?fs::path("/"):ms[0]); p[1].open("/");
  Job job; int a=0,mode=0,sel=0,ci=1,action=0; std::vector<std::string> menu; std::string status,input; Paths targets; bool run=true,was=false;
  const std::string chars=" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-()[]";
  const std::vector<std::string> acts{"Copiar para o outro painel","Mover para o outro painel","Excluir","Renomear","Nova pasta","Novo arquivo","Calcular tamanho","Ordenar: nome/tamanho/data","Favoritar esta pasta"};
  auto reload=[&]{ for(auto&x:p) x.open(x.path); };
  while(run){
    for(auto&x:p) x.load();
    SDL_Event e; bool got=SDL_WaitEventTimeout(&e,50);
    for(;got;got=SDL_PollEvent(&e)){
      if(e.type==SDL_QUIT) run=false;
      if(e.type==SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(e.cdevice.which);
      if(e.type!=SDL_CONTROLLERBUTTONDOWN) continue;
      int b=e.cbutton.button; Pane&c=p[a];
      int dy=b==SDL_CONTROLLER_BUTTON_DPAD_UP?-1:b==SDL_CONTROLLER_BUTTON_DPAD_DOWN?1:0;
      bool A=b==SDL_CONTROLLER_BUTTON_A,B=b==SDL_CONTROLLER_BUTTON_B,X=b==SDL_CONTROLLER_BUTTON_X,start=b==SDL_CONTROLLER_BUTTON_START;
      if(job.busy){ if(B) job.cancel=true; continue; }
      if(b==SDL_CONTROLLER_BUTTON_GUIDE){ run=false; continue; }
      try{
      if(mode==0){
        int n=c.v.size(), page=b==SDL_CONTROLLER_BUTTON_DPAD_LEFT?-20:b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT?20:dy;
        if(n) c.cur=std::clamp(c.cur+page,0,n-1);
        if(b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER) a=0;
        if(b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) a=1;
        if(A&&n&&c.v[c.cur].dir) c.open(c.path/c.v[c.cur].name);
        if(B&&c.path!="/") c.open(c.path.parent_path());
        if(b==SDL_CONTROLLER_BUTTON_Y&&n){ c.v[c.cur].sel=!c.v[c.cur].sel; c.cur=std::min(c.cur+1,n-1); }
        if(b==SDL_CONTROLLER_BUTTON_BACK){ hidden=!hidden; reload(); }
        if(X){ menu=acts; sel=0; mode=1; }
        if(start){ menu={"/"}; for(auto&m:mounts(false)){ if(m!="/") menu.push_back(m.string()); for(auto s:{"ROMS","BIOS","MUOS","MUOS/save","ports"}) if(fs::is_directory(m/s)) menu.push_back((m/s).string()); }
          std::ifstream f("data/favorites.txt"); for(std::string l;std::getline(f,l);) menu.push_back(l); sel=0; mode=2; }
      } else if(mode==1||mode==2){
        if(!menu.empty()) sel=(sel+dy+menu.size())%menu.size();
        if(B) mode=0;
        if(A&&mode==2){ c.open(menu[sel]); mode=0; }
        else if(A){
          mode=0; action=sel; targets.clear();
          for(auto&x:c.v) if(x.sel) targets.push_back(c.path/x.name);
          if(targets.empty()&&!c.v.empty()) targets={c.path/c.v[c.cur].name};
          if(sel==4||sel==5){ input.clear(); mode=4; }
          else if(sel==7){ order=(order+1)%3; for(auto&x:p) x.sort(); }
          else if(sel==8){ std::ofstream("data/favorites.txt",std::ios::app)<<c.path.string()<<'\n'; status="Favorito salvo"; }
          else if(targets.empty()) status="Nada selecionado";
          else if(sel==3){ targets.resize(1); input=targets[0].filename().string(); mode=4; }
          else if(sel==6) job.run(Job::Size,targets,{});
          else mode=3;
        }
      } else if(mode==3){
        if(B) mode=0;
        if(A){ job.run(action==0?Job::Copy:action==1?Job::Move:Job::Del,targets,p[1-a].path); mode=0; }
      } else {
        ci=(ci-dy+chars.size())%chars.size();
        if(A) input+=chars[ci];
        if(X){ while(!input.empty()){ unsigned char ch=input.back(); input.pop_back(); if((ch&0xC0)!=0x80) break; } }
        if(B) mode=0;
        if(start&&!input.empty()&&input!="."&&input!=".."){
          mode=0; auto d=c.path/input; need(!fs::exists(fs::symlink_status(d)),"Esse nome já existe");
          if(action==3){ auto g=guard(targets[0]); need(g.empty(),g); fs::rename(targets[0],d); }
          else if(action==4) fs::create_directory(d);
          else { int fd=open(d.c_str(),O_CREAT|O_EXCL|O_WRONLY,0644); need(fd>=0,std::strerror(errno)); close(fd); }
          reload();
        }
      }
      }catch(const std::exception&ex){ status=ex.what(); mode=0; }
    }
    if(was&&!job.busy){ status=job.msg; reload(); }
    was=job.busy;
    box(0,0,720,480,BG);
    for(int i=0;i<2;i++){
      Pane&c=p[i]; int x=i*362, top=std::max(0,c.cur-19);
      box(x,0,358,432,PANEL); box(x,0,358,24,i==a?AMBER:DARK); text(x+6,3,c.path.string(),i==a?DARK:DIM,346);
      for(int r=top;r<(int)c.v.size()&&r<top+20;r++){
        Entry&f=c.v[r]; int y=28+(r-top)*20; if(r==c.cur&&i==a) box(x+2,y,354,20,DARK);
        if(f.dir){ box(x+8,y+5,6,3,AMBER); box(x+8,y+7,14,9,AMBER); } else box(x+10,y+3,10,14,DIM);
        text(x+28,y+1,f.name,f.sel?TEAL:INK,196); if(f.sel) box(x+2,y,3,20,TEAL);
        if(!f.dir) text(x+230,y+1,human(f.size),DIM,56);
        char d[12]; strftime(d,12,"%d/%m/%y",localtime(&f.time)); text(x+292,y+1,d,DIM,64);
      }
      text(x+28,200,!c.err.empty()?c.err:std::string(c.v.empty()?"Pasta vazia":""),DIM,320);
    }
    std::error_code ec; auto s=fs::space(p[a].path,ec);
    std::string info; if(!ec) info="Livre "+human(s.available)+" de "+human(s.capacity)+"   ";
    text(6,436,info+status,INK,708);
    box(0,456,720,24,DARK); text(6,459,"A abrir  B voltar  X ações  Y marcar  L1/R1 painel  Start locais  Select ocultos  Menu sair",DIM,708);
    if(mode||job.busy){
      box(110,70,500,330,AMBER); box(112,72,496,326,DARK);
      if(job.busy){ uint64_t t=job.total,d=job.done; text(130,190,"Trabalhando: "+human(d)+(t?" de "+human(t):std::string()),INK,460); box(130,220,460,14,PANEL); if(t) box(130,220,int(460*std::min(1.0,double(d)/t)),14,TEAL); text(130,250,"B cancelar",DIM,460); }
      else if(mode<3){ int top=std::max(0,sel-13); for(int i=top;i<(int)menu.size()&&i<top+14;i++){ int y=82+(i-top)*22; if(i==sel) box(118,y,484,22,PANEL); text(128,y+2,menu[i],INK,464); } }
      else if(mode==3){ text(130,160,acts[action]+": "+std::to_string(targets.size())+" item(ns)?",INK,460); text(130,190,targets[0].filename().string(),AMBER,460); text(130,220,"Pastas incluem todo o conteúdo.",DIM,460); text(130,260,"A confirmar   B cancelar",INK,460); }
      else { text(130,150,"Nome: "+input+"_",INK,460); text(130,200,"Letra: [ "+std::string(1,chars[ci])+" ]",AMBER,460); text(130,260,"Cima/baixo letra, A inserir, X apagar",DIM,460); text(130,285,"Start confirmar, B cancelar",DIM,460); }
    }
    SDL_RenderPresent(R);
  }
  TTF_CloseFont(F); TTF_Quit(); SDL_Quit();
}
