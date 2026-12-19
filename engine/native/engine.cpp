#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>
#include <cmath>
#include <cstring>
#include <iostream>
#include <mutex>
#include <unordered_map>
using namespace std;
struct Node{uint32_t base,offset;int16_t best;unsigned char letter,terms;};
constexpr int repeatedSlip=-1;
struct Path{int score,errors;string text;bool restored=false;int slip=0;};
struct State{unsigned id;int cost,edits;int slip=0;};
static const Node* nodes;
static const char* blob;
static int penalty[128][128];
static string last;
static unordered_map<string,string> personal;
static vector<vector<Path>> dp;
static mutex lock_;
#include "context.h"
static vector<Path> baseDecode(const string&);
#include "habits.h"
#include "recall.h"
static bool init(const char* file){
 if(nodes)return true;
 int fd=open(file,O_RDONLY);if(fd<0)return false;
 struct stat st;if(fstat(fd,&st)||st.st_size<24){close(fd);return false;}
 void* mem=mmap(nullptr,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
 if(mem==MAP_FAILED)return false;
 nodes=(const Node*)mem;
 context::load(file);
 habits::load(file);
 // Sentinel is stored after all BFS nodes.
 unsigned h=0;while(nodes[h].base>h)h=nodes[h].base;
 blob=(const char*)(nodes+h+1);
 string rows[]={"qwertyuiop","asdfghjkl","zxcvbnm"};
 double x[128]={},y[128]={};
 for(int r=0;r<3;r++)for(int j=0;j<rows[r].size();j++){int k=rows[r][j];x[k]=j+(r==0?0:r==1?.25:.75);y[k]=r;}
 for(int a='a';a<='z';a++)for(int b='a';b<='z';b++){
 double d=hypot(x[a]-x[b],y[a]-y[b]);
 penalty[a][b]=a==b?0:d<1.35?490:d<2.1?730:980;
 }
 dp={{{0,0,""}}};return true;
}
static void step(const string&s,int end){
 vector<Path> out; int bestScore=-100000000;
 vector<vector<State>> q(end+1);
 q[end].push_back({0,0,0});
 auto cmp=[](const State&a,const State&b){return nodes[a.id].best-a.cost>nodes[b.id].best-b.cost;};
 for(int i=end;i>=max(0,end-33);i--){
  auto&v=q[i];
  if(v.empty())continue;
  // Keep one path per trie node: repeated letters and adjacent swaps otherwise
  // consume the beam several times for the same suffix.
  int beam=140;
  if(v.size()>beam){nth_element(v.begin(),v.begin()+beam,v.end(),cmp);v.resize(beam);}
  sort(v.begin(),v.end(),[](State a,State b){return a.id!=b.id?a.id<b.id:a.cost<b.cost;});
  v.erase(unique(v.begin(),v.end(),[](State a,State b){return a.id==b.id;}),v.end());
  int len=end-i;
  int budget=len>=9?4:len>=3?3:2;
  auto visit=[&](State t,bool missing){
   const Node&n=nodes[t.id];
   if(n.terms && len>0 && (!t.edits||len>=2) && (t.edits<=1||len>=2*t.edits)){
    const char*p=blob+n.offset;
    for(int m=0;m<n.terms;m++){
     int16_t w;memcpy(&w,p,2);p+=2;
     int size=strlen(p);
     int extra=(t.edits && size<=4?200:0)+(missing?40:0);
     // A repeated adjacent-key substitution in independent segments is
     // evidence of a consistent offset. Carry it across exact characters only.
     int slip=t.edits==1?t.slip:0;
     for(const auto&prev:dp[i]){
      int e=prev.errors+t.edits;
      if(e>1+end/4)continue;
      int score=prev.score-(t.edits>=3?145:0)-(prev.errors==0&&t.edits?270:0)+w-t.cost-extra+min(480,max(0,size/3-2)*134);
      bool repeat=slip && prev.slip==slip && prev.errors==1 && len>=3 && i>=5;
      // A lone low-frequency character otherwise pays both the single-character
      // surcharge and the full typo cost. Multi-character phrases already have
      // a frequency advantage, so give them a smaller adjustment.
      if(repeat)score+=t.cost+extra+(size<=4?380:120);
      if(score<bestScore-1650){if(slip)continue;break;}
      bestScore=max(score,bestScore);
      out.push_back({score,e,prev.text+p,prev.restored,repeat?repeatedSlip:(t.edits?slip:prev.slip)});
     }
     p+=size+1;
    }
   }
   if(!i)return;
   if(!missing&&t.edits<budget){
    // Double roots are common in Cangjie. Discount repeats only inside a
    // longer match, never across an assumed word boundary.
    bool repeat=i<end&&s[i]==s[i-1]&&i>1&&s[i-2]!=s[i];
    q[i-1].push_back({t.id,t.cost+(repeat?440:620),t.edits+1});
   }
   for(unsigned j=n.base;j<nodes[t.id+1].base;j++){
    int a=nodes[j].letter,c=penalty[(int)s[i-1]][a];
    if(!c||(t.edits<budget&&(!missing||c<=500)))q[i-1].push_back({j,t.cost+c,t.edits+(c!=0),!c?t.slip:(c==490?(s[i-1]<<8)|a:0)});
    if(!missing&&i>=2&&t.edits<budget&&s[i-2]==a&&c){
     for(unsigned k=nodes[j].base;k<nodes[j+1].base;k++)if(nodes[k].letter==s[i-1])q[i-2].push_back({k,t.cost+515,t.edits+1});
    }
   }
  };
  for(auto t:v){
   visit(t,false);
   if(t.edits<budget && (len||end>=4)){
    for(unsigned j=nodes[t.id].base;j<nodes[t.id+1].base;j++)
     visit({j,t.cost+575,t.edits+1},true);
   }
  }
 }
 context::recover(s,end,out);
 // Reuse previous Chinese selections inside a longer composition.
 if(!personal.empty()){
  context::learned(s,end,out);
  for(int start=max(0,end-72);start<=end-3;start++){
   auto learned=personal.find(s.substr(start,end-start));
   if(learned==personal.end())continue;
   for(auto &prev:dp[start]){
    Path choice{prev.score-550,prev.errors,prev.text+learned->second,prev.restored};
    // An exact memory hit can still contain a previously corrected key.
    for(const auto &candidate:out){
     if(candidate.slip>0 && candidate.errors==1 && candidate.text==choice.text){
      choice.slip=candidate.slip;choice.errors=1;break;
     }
    }
    out.push_back(std::move(choice));
   }
  }
 }
 auto better=[](const Path&a,const Path&b){return a.score!=b.score?a.score>b.score:a.errors!=b.errors?a.errors<b.errors:a.text<b.text;};
 if(out.size()>120){nth_element(out.begin(),out.begin()+120,out.end(),better);out.resize(120);}
 sort(out.begin(),out.end(),better);
 vector<Path> res;
 for(auto&p:out){bool exists=false;for(auto&x:res)if(x.text==p.text)exists=true;if(!exists)res.push_back(p);if(res.size()==15)break;}
 dp.push_back(std::move(res));
}
static vector<Path> baseDecode(const string&s){
 if(s.empty()||s.size()>100||s.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos)return {};
 size_t i=0;while(i<last.size()&&i<s.size()&&s[i]==last[i])i++;
 dp.resize(i+1);
 while(i<s.size())step(s,++i);
 last=s;
 // Protect a near-tied full literal reading without changing cached prefix scores.
 auto ranked=dp.back();
 if(!ranked.empty()&&ranked.front().restored){
  auto exact=find_if(ranked.begin(),ranked.end(),[](const Path&p){return !p.errors;});
  if(exact!=ranked.end()&&exact->score>=ranked.front().score-210)
   rotate(ranked.begin(),exact,exact+1);
 }
 return ranked;
}
static string decode(const string&s){
 auto ranked=baseDecode(s);
 if(!ranked.empty())habits::adapt(s,ranked);
 recall::rank(s,ranked);
 string out;
 for(auto &p:ranked){
  // Both variants use yrcru. Follow the Taiwan table's first spelling in phrases.
  if(p.text.size()>3)for(size_t pos=0;(pos=p.text.find("説",pos))!=string::npos;pos+=3)
   p.text.replace(pos,3,"說");
  out+=p.text+" "+to_string(p.score)+" "+to_string(p.errors)+"\n";
 }
 return out;
}
#ifdef CLI
int main(){if(!init("pack/cjtw.bin"))return 1;string k;while(cin>>k){cout<<k;string r=decode(k);replace(r.begin(),r.end(),'\n','|');cout<<" "<<r<<endl;}return 0;}
#else
extern "C" {
struct lua_State;
const char* luaL_checklstring(lua_State*,int,size_t*);
const char* lua_pushlstring(lua_State*,const char*,size_t);
int cjtw_remember(lua_State*L){
 string k=luaL_checklstring(L,1,nullptr), w=luaL_checklstring(L,2,nullptr);
 lock_guard<mutex> guard(lock_);
 if(k=="@"){habits::observe(w);return 0;}
 int uses=1;
 auto colon=k.find(':');
 if(colon!=string::npos){
  uses=clamp(atoi(k.c_str()+colon+1),1,255);
  k.resize(colon);
 }
 recall::dirty=true;
 if(k.empty())recall::counts.clear();
 else if(w.empty())recall::counts.erase(k);
 else recall::counts[k]=uses;
 if(!k.empty()&&!w.empty()&&personal.count(k)&&personal.at(k)==w)return 0;
 habits::dirty=true;habits::cacheKey.clear();
 if(k.empty()){personal.clear();habits::recent.clear();}
 else if(w.empty())personal.erase(k);
 else if(k.size()<=72&&w.size()<=72&&personal.size()<1025)personal[k]=w;
 last.clear();return 0;
}
int cjtw_decode(lua_State*L){
 const char*file=luaL_checklstring(L,1,nullptr);
 string key=luaL_checklstring(L,2,nullptr);
 lock_guard<mutex> guard(lock_);
 string out=init(file)?decode(key):"";
 lua_pushlstring(L,out.data(),out.size());return 1;
}
}
#endif
