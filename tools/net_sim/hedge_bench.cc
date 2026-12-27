#include <arc/http.hh>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>
using Clock=std::chrono::steady_clock;
int main(int argc,char**argv){
  int segs=atoi(argv[1]), reps=atoi(argv[2]); int port=atoi(argv[3]);
  const char*h=getenv("ARC_HEDGE"); const char*ck=getenv("ARC_CHUNK_KB");
  arc::HttpClient::Options o; o.max_segments=segs; o.min_segment_bytes=1<<20;
  if(h) o.hedge_stragglers=atoi(h)!=0;
  if(ck) o.chunk_bytes=(uint64_t)atoi(ck)*1024;
  std::string outp = getenv("ARC_OUT") ? getenv("ARC_OUT") : "hedge_bench.out";
  arc::HttpClient c(o); std::vector<double> t;
  for(int r=0;r<reps;++r){
    auto t0=Clock::now();
    auto res=c.download_to_file("http://127.0.0.1:"+std::to_string(port)+"/sim.bin",outp.c_str());
    if(!res.ok()){puts("fail");return 1;}
    t.push_back(std::chrono::duration<double>(Clock::now()-t0).count());
  }
  std::sort(t.begin(),t.end());
  std::printf("segs=%d hedge=%s chunk=%sKB  median %.2f s  p90 %.2f s  worst %.2f s  (n=%d)\n",segs,h?h:"default",ck?ck:"default",t[t.size()/2],t[(size_t)(t.size()*0.9)],t.back(),(int)t.size());
}
