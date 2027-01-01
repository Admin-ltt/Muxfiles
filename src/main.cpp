#include "ops.hpp"
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <dirent.h>
#include <sys/wait.h>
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

static const std::vector<std::string> text_ext={
  "txt","md","log","conf","cfg","ini","json","xml","yaml","yml","toml","sh","bash",
  "py","c","h","cpp","hpp","cc","cxx","java","js","jsx","ts","tsx","css","html","htm",
  "lua","nfo","readme","license","makefile","env","gitignore"
};
bool text_file(const fs::path&p){
  std::string ext=p.extension().string(); if(!ext.empty()){ ext.erase(ext.begin()); std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return (char)std::tolower(c);}); }
  if(std::find(text_ext.begin(),text_ext.end(),ext)!=text_ext.end()) return true;
  std::string base=p.filename().string(); std::transform(base.begin(),base.end(),base.begin(),[](unsigned char c){return (char)std::tolower(c);});
  if(base=="readme"||base=="license"||base=="makefile") return true;
  FILE*f=fopen(p.c_str(),"rb"); if(!f) return false;
  unsigned char b[4096]; size_t n=fread(b,1,sizeof(b),f); fclose(f);
  if(n==0) return true;
  size_t bad=0; for(size_t i=0;i<n;i++) if(b[i]==0) bad++;
  return bad*100<n;
}
bool image_file(const fs::path&p){
  std::string ext=p.extension().string(); std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return (char)std::tolower(c);});
  return ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".bmp"||ext==".gif"||ext==".webp";
}
void external_open(const fs::path&p){
  pid_t pid=fork();
  if(pid==0){
    const char*argv[]={"xdg-open",p.c_str(),nullptr};
    execv("/usr/bin/xdg-open",(char*const*)argv);
    execvp("xdg-open",(char*const*)argv);
    _exit(127);
  }
  if(pid>0) waitpid(pid,nullptr,WNOHANG);
}
static Paths search_tree(const fs::path&root,const std::string&query){
  Paths out; if(query.empty()) return out;
  std::error_code ec;
  fs::recursive_directory_iterator it(root,fs::directory_options::skip_permission_denied,ec),end;
  std::string needle=query; std::transform(needle.begin(),needle.end(),needle.begin(),[](unsigned char c){return (char)std::tolower(c);});
  for(;it!=end&&!ec&&out.size()<500;it.increment(ec)){
    std::string name=it->path().filename().string(); std::string lower=name;
    std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return (char)std::tolower(c);});
    if(lower.find(needle)!=std::string::npos) out.push_back(it->path());
  }
  return out;
}
int main(){
  if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER)||TTF_Init()||(IMG_Init(IMG_INIT_PNG|IMG_INIT_JPG|IMG_INIT_WEBP)==0)){ SDL_Log("%s",SDL_GetError()); return 1; }
  auto*W=SDL_CreateWindow("MuxFiles",0,0,720,480,SDL_WINDOW_FULLSCREEN_DESKTOP);
  R=SDL_CreateRenderer(W,-1,0); F=TTF_OpenFont("assets/font.ttf",14);
  if(!R||!F){ SDL_Log("%s",SDL_GetError()); return 1; }
  SDL_RenderSetLogicalSize(R,720,480);
  Pane p[2]; auto ms=mounts(false); p[0].open(ms.empty()?fs::path("/"):ms[0]); p[1].open("/");
  Job job; int a=0,mode=0,sel=0,ci=1,action=0; std::vector<std::string> menu; std::string status,input; Paths targets; bool run=true,was=false;
  const std::string chars=" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-()[]";
  const std::vector<std::string> acts{"Abrir","Copiar para o outro painel","Mover para o outro painel","Excluir","Renomear","Nova pasta","Novo arquivo","Calcular tamanho","Ordenar: nome/tamanho/data","Favoritar esta pasta","Buscar nesta pasta","Propriedades"};
  std::vector<std::string> search_results;
  fs::path edit_path, prop_path, image_path;
  std::vector<std::string> edit_lines;
  size_t edit_row=0,edit_col=0,edit_top=0;
  bool edit_dirty=false,edit_readonly=false;
  SDL_Texture*image_texture=nullptr;
  int image_w=0,image_h=0;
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
      bool A=b==SDL_CONTROLLER_BUTTON_A,B=b==SDL_CONTROLLER_BUTTON_B,X=b==SDL_CONTROLLER_BUTTON_X,Y=b==SDL_CONTROLLER_BUTTON_Y,start=b==SDL_CONTROLLER_BUTTON_START;
      if(job.busy){ if(B) job.cancel=true; continue; }
      if(b==SDL_CONTROLLER_BUTTON_GUIDE){ run=false; continue; }
      try{
      if(mode==0){
        int n=c.v.size(), page=b==SDL_CONTROLLER_BUTTON_DPAD_LEFT?-20:b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT?20:dy;
        if(n) c.cur=std::clamp(c.cur+page,0,n-1);
        if(b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER) a=0;
        if(b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) a=1;
        if(A&&n){
          fs::path picked=c.path/c.v[c.cur].name;
          if(c.v[c.cur].dir) c.open(picked);
          else if(text_file(picked)){
            edit_path=picked; edit_lines.clear(); std::ifstream f(picked); for(std::string l;std::getline(f,l);) edit_lines.push_back(l); if(edit_lines.empty()) edit_lines.push_back(""); edit_row=edit_col=edit_top=0; edit_dirty=false; edit_readonly=false; mode=7;
          }else if(image_file(picked)){
            if(image_texture){SDL_DestroyTexture(image_texture);image_texture=nullptr;}
            auto*s=IMG_Load(picked.c_str()); if(s){image_texture=SDL_CreateTextureFromSurface(R,s);image_w=s->w;image_h=s->h;SDL_FreeSurface(s);image_path=picked;mode=9;}else status="Não foi possível abrir a imagem";
          }else{external_open(picked);status="Abrindo pelo sistema";}
        }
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
          if(sel==0){
            if(!targets.empty()){
              fs::path picked=targets[0];
              if(fs::is_directory(fs::symlink_status(picked))) c.open(picked);
              else if(text_file(picked)){edit_path=picked;edit_lines.clear();std::ifstream f(picked);for(std::string l;std::getline(f,l);)edit_lines.push_back(l);if(edit_lines.empty())edit_lines.push_back("");edit_row=edit_col=edit_top=0;edit_dirty=false;edit_readonly=false;mode=7;}
              else if(image_file(picked)){if(image_texture){SDL_DestroyTexture(image_texture);image_texture=nullptr;}auto*s=IMG_Load(picked.c_str());if(s){image_texture=SDL_CreateTextureFromSurface(R,s);image_w=s->w;image_h=s->h;SDL_FreeSurface(s);image_path=picked;mode=9;}else status="Não foi possível abrir a imagem";}
              else{external_open(picked);status="Abrindo pelo sistema";}
            }
          }
          else if(sel>=4&&sel<=6){ input.clear(); mode=4; }
          else if(sel==8){ order=(order+1)%3; for(auto&x:p) x.sort(); }
          else if(sel==9){ std::ofstream("data/favorites.txt",std::ios::app)<<c.path.string()<<'\n'; status="Favorito salvo"; }
          else if(sel==10){ input.clear(); ci=1; mode=5; }
          else if(sel==11){ if(!targets.empty()){prop_path=targets[0];mode=8;}else status="Nada selecionado"; }
          else if(targets.empty()) status="Nada selecionado";
          else if(sel==3) mode=3;
          else if(sel==4){ targets.resize(1); input=targets[0].filename().string(); mode=4; }
          else if(sel==7) job.run(Job::Size,targets,{});
          else mode=3;
        }
      } else if(mode==3){
        if(B) mode=0;
        if(A){ job.run(action==1?Job::Copy:action==2?Job::Move:Job::Del,targets,p[1-a].path); mode=0; }
      } else if(mode==4){
        ci=(ci-dy+chars.size())%chars.size();
        if(A) input+=chars[ci];
        if(X){ while(!input.empty()){ unsigned char ch=input.back(); input.pop_back(); if((ch&0xC0)!=0x80) break; } }
        if(B) mode=0;
        if(start&&!input.empty()&&input!="."&&input!=".."){
          mode=0; auto d=c.path/input; need(!fs::exists(fs::symlink_status(d)),"Esse nome já existe");
          if(action==4){ auto g=guard(targets[0]); need(g.empty(),g); fs::rename(targets[0],d); }
          else if(action==5) fs::create_directory(d);
          else { int fd=open(d.c_str(),O_CREAT|O_EXCL|O_WRONLY,0644); need(fd>=0,std::strerror(errno)); close(fd); }
          reload();
        }
      } else if(mode==5){
        ci=(ci-dy+(int)chars.size())%(int)chars.size();
        if(A) input+=chars[ci];
        if(X){ while(!input.empty()){ unsigned char ch=input.back(); input.pop_back(); if((ch&0xC0)!=0x80) break; } }
        if(B) mode=0;
        if(start&&input.size()>=1){
          search_results.clear(); for(auto&p:search_tree(c.path,input)) search_results.push_back(p.string());
          sel=0; mode=6; status=search_results.empty()? "Nenhum resultado":"Resultados encontrados";
        }
      } else if(mode==6){
        if(!search_results.empty()) sel=(sel+dy+(int)search_results.size())%(int)search_results.size();
        if(B) mode=0;
        if(A&&!search_results.empty()){
          fs::path picked=search_results[sel];
          if(fs::is_directory(fs::symlink_status(picked))) c.open(picked);
          else if(text_file(picked)){edit_path=picked;edit_lines.clear();std::ifstream f(picked);for(std::string l;std::getline(f,l);)edit_lines.push_back(l);if(edit_lines.empty())edit_lines.push_back("");edit_row=edit_col=edit_top=0;edit_dirty=false;edit_readonly=false;mode=7;}
          else{external_open(picked);mode=0;status="Abrindo pelo sistema";}
        }
      } else if(mode==7){
        if(dy){ edit_row=std::clamp((int)edit_row+dy,0,(int)edit_lines.size()-1); edit_col=std::min(edit_col,edit_lines[edit_row].size()); }
        if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT) edit_col=edit_col?edit_col-1:0;
        if(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT) edit_col=std::min(edit_col+1,edit_lines[edit_row].size());
        if(!edit_readonly&&A){ ci=(ci-dy+(int)chars.size())%(int)chars.size(); edit_lines[edit_row].insert(edit_col,1,chars[ci]);edit_col++;edit_dirty=true; }
        if(!edit_readonly&&X){ auto&l=edit_lines[edit_row];if(edit_col>0){l.erase(edit_col-1,1);edit_col--;edit_dirty=true;}else if(edit_row>0){edit_col=edit_lines[edit_row-1].size();edit_lines[edit_row-1]+=l;edit_lines.erase(edit_lines.begin()+edit_row);edit_row--;edit_dirty=true;} }
        if(Y||start){
          if(!edit_readonly){std::ofstream f(edit_path,std::ios::binary|std::ios::trunc);for(size_t i=0;i<edit_lines.size();i++){if(i)f<<'\n';f<<edit_lines[i];}edit_dirty=false;status="Arquivo salvo";}
        }
        if(B){mode=0;if(edit_dirty)status="Fechado sem salvar";}
      } else if(mode==8){
        if(B||A) mode=0;
      } else if(mode==9){
        if(B||A) mode=0;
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
      else if(mode==3){ text(130,160,acts[action]+": "+std::to_string(targets.size())+" item(ns)?",INK,460); if(!targets.empty())text(130,190,targets[0].filename().string(),AMBER,460); text(130,220,"Pastas incluem todo o conteúdo.",DIM,460); text(130,260,"A confirmar   B cancelar",INK,460); }
      else if(mode==4||mode==5){ text(130,150,std::string(mode==4?"Nome: ":"Buscar: ") +input+"_",INK,460); text(130,200,"Letra: [ "+std::string(1,chars[ci])+" ]",AMBER,460); text(130,260,"Cima/baixo letra, A inserir, X apagar",DIM,460); text(130,285,std::string(mode==5?"Start buscar":"Start confirmar")+", B cancelar",DIM,460); }
      else if(mode==6){ int top=std::max(0,sel-10); text(130,82,"Busca: "+input,AMBER,460); for(int i=top;i<(int)search_results.size()&&i<top+11;i++){int y=112+(i-top)*24;if(i==sel)box(118,y,484,22,PANEL);text(128,y+2,search_results[i],INK,464);}if(search_results.empty())text(130,130,"Nenhum resultado",DIM,460); }
      else if(mode==7){ text(130,82,edit_path.filename().string()+ (edit_dirty?" *":""),AMBER,460); int top=(int)edit_top;if(edit_row<top)edit_top=edit_row;if(edit_row>=top+12)edit_top=edit_row-11;top=edit_top;for(int i=top;i<(int)edit_lines.size()&&i<top+12;i++){int y=112+(i-top)*20;if(i==(int)edit_row)box(118,y,484,20,PANEL);text(128,y+1,edit_lines[i],INK,464);}text(130,370,"A inserir  X apagar  Y/Start salvar  B fechar",DIM,460); }
      else if(mode==8){text(130,120,prop_path.string(),AMBER,460);std::error_code ec;auto st=fs::symlink_status(prop_path,ec);text(130,155,fs::is_directory(st)?"Tipo: pasta":fs::is_symlink(st)?"Tipo: atalho":"Tipo: arquivo",INK,460);uint64_t sz=fs::is_regular_file(st)?fs::file_size(prop_path,ec):0;text(130,185,"Tamanho: "+human(sz),INK,460);struct stat s;if(!lstat(prop_path.c_str(),&s)){char d[20];strftime(d,20,"%d/%m/%Y %H:%M",localtime(&s.st_mtime));text(130,215,std::string("Modificado: ")+d,INK,460);text(130,245,"Permissões: "+std::to_string(s.st_mode&0777),INK,460);}text(130,290,"A/B fechar",DIM,460);}
      else if(mode==9){if(image_texture){double sx=480.0/(double)image_w,sy=300.0/(double)image_h,scale=std::min(sx,sy);SDL_Rect r{int(360-image_w*scale/2),int(220-image_h*scale/2),int(image_w*scale),int(image_h*scale)};SDL_RenderCopy(R,image_texture,nullptr,&r);}text(130,82,image_path.filename().string(),AMBER,460);text(130,385,"A/B fechar",DIM,460);}
    }
    SDL_RenderPresent(R);
  }
  if(image_texture) SDL_DestroyTexture(image_texture);
  TTF_CloseFont(F); IMG_Quit(); TTF_Quit(); SDL_Quit();
}
