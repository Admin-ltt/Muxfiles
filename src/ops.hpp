#pragma once
#include <atomic>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
namespace fs = std::filesystem;
using Paths = std::vector<fs::path>;
inline void need(bool ok,const std::string&m){ if(!ok) throw std::runtime_error(m); }
inline std::string human(uint64_t n){ double v=n; int i=0; while(v>=1024&&i<4){v/=1024;i++;} char b[32]; snprintf(b,32,"%.*f%c",i?1:0,v,"BKMGT"[i]); return b; }
inline Paths mounts(bool all){
  std::ifstream f("/proc/self/mountinfo"); std::string l; Paths out;
  while(std::getline(f,l)){ std::istringstream s(l); std::string a,b,c,d,mp,t,type; s>>a>>b>>c>>d>>mp; while(s>>t&&t!="-"){} s>>type;
    for(size_t p;(p=mp.find("\\040"))!=std::string::npos;) mp.replace(p,4," ");
    if(all? mp!="/" : (type=="vfat"||type=="exfat"||type=="ext4"||type=="fuseblk"||type=="ntfs"||type=="ntfs3")) out.push_back(mp); }
  return out;
}
inline bool inside(const fs::path&p,const fs::path&d){ return p==d || p.string().rfind(d.string()+"/",0)==0; }
inline std::string guard(const fs::path&p){
  if(p.parent_path()=="/") return "Protegido: pasta da raiz";
  for(auto&m:mounts(true)) if(inside(m,p)) return "Protegido: contém ponto de montagem";
  return "";
}
struct Job {
  enum Kind{Copy,Move,Del,Size};
  std::atomic<bool> busy{false},cancel{false}; std::atomic<uint64_t> done{0},total{0};
  std::string msg; std::thread th;
  uint64_t size(const fs::path&p){
    auto st=fs::symlink_status(p); if(fs::is_regular_file(st)) return fs::file_size(p);
    uint64_t n=0; if(fs::is_directory(st)) for(auto&e:fs::recursive_directory_iterator(p)){ if(cancel) break; if(fs::is_regular_file(e.symlink_status())) n+=e.file_size(); }
    return n;
  }
  void file(const fs::path&s,const fs::path&d){
    fs::path part=d; part+=".muxpart";
    int in=open(s.c_str(),O_RDONLY|O_NOFOLLOW); need(in>=0,std::strerror(errno));
    int out=open(part.c_str(),O_WRONLY|O_CREAT|O_EXCL,0644);
    if(out<0){ int e=errno; close(in); need(false,std::strerror(e)); }
    std::vector<char> buf(1<<17); ssize_t n=0; bool ok=true;
    while(ok&&!cancel&&(n=read(in,buf.data(),buf.size()))>0){
      for(ssize_t w=0,k=0;w<n;w+=k){ k=write(out,buf.data()+w,n-w); if(k<=0){ok=false;break;} }
      if(ok) done+=n; }
    ok=ok&&n>=0&&!cancel&&fsync(out)==0; int e=errno; close(in); if(close(out)&&ok){ok=false;e=errno;}
    if(ok&&fs::file_size(part)!=fs::file_size(s)){ok=false;e=EIO;}
    if(!ok){ unlink(part.c_str()); need(false,cancel?"Cancelado; destino pode estar incompleto":std::strerror(e)); }
    fs::rename(part,d);
  }
  void tree(const fs::path&s,const fs::path&d){
    need(!cancel,"Cancelado; destino pode estar incompleto");
    auto st=fs::symlink_status(s);
    if(fs::is_symlink(st)) fs::copy_symlink(s,d);
    else if(fs::is_directory(st)){ fs::create_directory(d); for(auto&e:fs::directory_iterator(s)) tree(e.path(),d/e.path().filename()); }
    else { need(fs::is_regular_file(st),"Arquivo especial não suportado"); file(s,d); }
  }
  void run(Kind k,Paths src,fs::path dir){
    if(th.joinable()) th.join();
    busy=true; cancel=false; done=0; total=0; msg.clear();
    th=std::thread([=]{ try{
      if(k!=Del) for(auto&p:src) total+=size(p);
      if(k==Size) msg="Tamanho: "+human(total);
      else for(auto&p:src){
        if(cancel) break;
        if(k!=Copy){ auto g=guard(p); need(g.empty(),g); }
        if(k==Del){ fs::remove_all(p); continue; }
        auto d=dir/p.filename();
        need(!fs::exists(fs::symlink_status(d)),"Já existe no destino");
        need(!inside(fs::canonical(dir),p),"Destino está dentro da origem");
        if(k==Move){ if(!::rename(p.c_str(),d.c_str())) continue; need(errno==EXDEV,std::strerror(errno)); }
        need(size(p)<=fs::space(dir).available,"Sem espaço no destino");
        tree(p,d);
        if(k==Move) fs::remove_all(p);
      }
      if(msg.empty()) msg=cancel?"Cancelado":"Concluído";
    }catch(const std::exception&e){ msg=e.what(); } busy=false; });
  }
  ~Job(){ cancel=true; if(th.joinable()) th.join(); }
};
