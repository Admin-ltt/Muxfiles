#include "../src/ops.hpp"
#include <cassert>
#include <cstdio>
int main(){
  fs::path t="/tmp/muxt"; fs::remove_all(t); fs::create_directories(t/"a/pasta ç"); fs::create_directories(t/"b");
  std::ofstream(t/"a/pasta ç/x y.txt")<<"oi";
  Job j; auto go=[&](Job::Kind k,fs::path s,fs::path d){ j.run(k,{s},d); j.th.join(); std::puts(j.msg.c_str()); };
  go(Job::Copy,t/"a/pasta ç",t/"b"); assert(fs::file_size(t/"b/pasta ç/x y.txt")==2);
  go(Job::Copy,t/"a/pasta ç",t/"b"); assert(j.msg=="Já existe no destino");
  go(Job::Copy,t/"a",t/"a/pasta ç"); assert(j.msg=="Destino está dentro da origem");
  go(Job::Del,t/"b/pasta ç",{}); assert(!fs::exists(t/"b/pasta ç"));
  go(Job::Move,t/"a/pasta ç",t/"b"); assert(!fs::exists(t/"a/pasta ç")&&fs::exists(t/"b/pasta ç/x y.txt"));
  assert(!guard("/usr").empty()); std::puts("TODOS OS TESTES PASSARAM");
}
