#ifndef SPATIAL_FIT_H
#define SPATIAL_FIT_H
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace spatial_fit {
struct Point { float x=0, y=0; };
struct Features { Point centroid{}, spread{}; std::array<float,12> zone{}; uint16_t mask=0; };
struct Entry { std::string word, code; int frequency=0; std::vector<Point> points; Features feat; };
struct Config {
  float gap=0.86f;          // insertion/deletion in key-widths
  float swap_penalty=0.18f;
  float length_weight=0.16f;
  float cloud_weight=0.18f;
  float vector_weight=0.05f;
  bool allow_swap=true;
  bool correct_global_bias=false;
};
struct Match { int index=-1; float score=1e9f; float dtw=1e9f, cloud=1e9f; };

inline Point key_point(char c) {
  static constexpr std::string_view r0="qwertyuiop", r1="asdfghjkl", r2="zxcvbnm";
  auto p=r0.find(c); if(p!=std::string_view::npos) return {float(p),0};
  p=r1.find(c); if(p!=std::string_view::npos) return {float(p)+.25f,1};
  p=r2.find(c); if(p!=std::string_view::npos) return {float(p)+.75f,2};
  return {-1000,-1000};
}
inline std::vector<Point> points_for(std::string_view s) {
  std::vector<Point> out; out.reserve(s.size());
  for(char c:s) { Point p=key_point(c); if(p.x>-100) out.push_back(p); }
  return out;
}
inline Features features_for(const std::vector<Point>& p) {
  Features f; if(p.empty()) return f;
  for(auto a:p){ f.centroid.x+=a.x; f.centroid.y+=a.y; }
  f.centroid.x/=p.size(); f.centroid.y/=p.size();
  for(auto a:p){ f.spread.x+=(a.x-f.centroid.x)*(a.x-f.centroid.x); f.spread.y+=(a.y-f.centroid.y)*(a.y-f.centroid.y); }
  f.spread.x=std::sqrt(f.spread.x/p.size()); f.spread.y=std::sqrt(f.spread.y/p.size());
  for(auto a:p){ int bx=std::min(3,std::max(0,int(a.x/2.5f))); int by=std::min(2,std::max(0,int(a.y))); f.zone[by*4+bx]+=1.f/p.size(); f.mask|=uint16_t(1u<<(by*4+bx)); }
  return f;
}
inline Entry make_entry(std::string word,std::string code,int frequency=0) {
  Entry e; e.word=std::move(word); e.code=std::move(code); e.frequency=frequency; e.points=points_for(e.code); e.feat=features_for(e.points); return e;
}
inline float dist(Point a,Point b) { return std::hypot(a.x-b.x,a.y-b.y); }
inline float cloud_score(const Features& a,const Features& b) {
  float z=0; for(size_t i=0;i<a.zone.size();++i){float d=a.zone[i]-b.zone[i];z+=d*d;} z=std::sqrt(z);
  float c=dist(a.centroid,b.centroid), s=dist(a.spread,b.spread);
  return .58f*z + .27f*std::min(3.f,c) + .15f*std::min(3.f,s);
}
inline float vector_score(const std::vector<Point>& q,const std::vector<Point>& t) {
  if(q.size()<2 || t.size()<2) return 0;
  size_t n=std::min(q.size()-1,t.size()-1); float s=0;
  for(size_t i=0;i<n;++i){ Point a{q[i+1].x-q[i].x,q[i+1].y-q[i].y}, b{t[i+1].x-t[i].x,t[i+1].y-t[i].y}; s+=dist(a,b); }
  return s/n;
}
inline float dtw_score(const std::vector<Point>& q,const Entry& e,const Config& c) {
  const auto &t=e.points; const size_t n=q.size(), m=t.size(); if(!n || !m) return 9;
  const Features fq=features_for(q);
  Point drift{};
  if(c.correct_global_bias) {
    drift={std::max(-.35f,std::min(.35f,e.feat.centroid.x-fq.centroid.x)),
           std::max(-.35f,std::min(.35f,e.feat.centroid.y-fq.centroid.y))};
  }
  const float inf=1e9f;
  std::vector<float> d((n+1)*(m+1),inf);
  auto at=[&](size_t i,size_t j)->float& { return d[i*(m+1)+j]; };
  at(0,0)=0;
  for(size_t i=1;i<=n;++i) at(i,0)=float(i)*c.gap;
  for(size_t j=1;j<=m;++j) at(0,j)=float(j)*c.gap;
  for(size_t i=1;i<=n;++i) for(size_t j=1;j<=m;++j) {
    Point qq{q[i-1].x+drift.x,q[i-1].y+drift.y};
    const float sub=dist(qq,t[j-1]);
    at(i,j)=std::min({at(i-1,j-1)+sub, at(i-1,j)+c.gap, at(i,j-1)+c.gap});
    if(c.allow_swap && i>=2 && j>=2) {
      const float sw=dist(Point{q[i-2].x+drift.x,q[i-2].y+drift.y},t[j-1])+
                     dist(Point{q[i-1].x+drift.x,q[i-1].y+drift.y},t[j-2])+c.swap_penalty;
      at(i,j)=std::min(at(i,j),at(i-2,j-2)+sw);
    }
    if(i>=2 && q[i-1].x==q[i-2].x && q[i-1].y==q[i-2].y)
      at(i,j)=std::min(at(i,j),at(i-1,j)+c.gap*.68f);
  }
  const float mean=at(n,m)/std::max(n,m);
  const float lr=c.length_weight*std::abs(float(n)-float(m))/std::max(n,m);
  return mean+lr;
}
inline float score(const std::vector<Point>& q,const Entry& e,const Config& c) {
  if(q.empty()||e.points.empty()) return 9;
  Features fq=features_for(q); float d=dtw_score(q,e,c), cl=cloud_score(fq,e.feat), v=vector_score(q,e.points);
  return d+c.cloud_weight*cl+c.vector_weight*std::min(3.f,v);
}
inline std::vector<Match> rank(const std::string& code,const std::vector<Entry>& entries,const Config& c,size_t top=5) {
  auto q=points_for(code); std::vector<Match> r; r.reserve(entries.size());
  const Features fq=features_for(q); for(int i=0;i<(int)entries.size();++i){ float d=dtw_score(q,entries[i],c),cl=cloud_score(fq,entries[i].feat); r.push_back({i,d+c.cloud_weight*cl+c.vector_weight*std::min(3.f,vector_score(q,entries[i].points)),d,cl}); }
  if(top<r.size()) std::nth_element(r.begin(),r.begin()+top,r.end(),[](auto&a,auto&b){return a.score<b.score;}); if(top<r.size()) r.resize(top); std::sort(r.begin(),r.end(),[](auto&a,auto&b){return a.score<b.score;}); return r;
}
inline std::vector<int> prefilter(const std::string& code,const std::vector<Entry>& entries,size_t k=64) {
  auto q=points_for(code); Features fq=features_for(q); std::vector<std::pair<float,int>> v; v.reserve(entries.size());
  for(int i=0;i<(int)entries.size();++i) v.push_back({cloud_score(fq,entries[i].feat),i});
  if(k<v.size()) std::nth_element(v.begin(),v.begin()+k,v.end()); if(k<v.size())v.resize(k); std::sort(v.begin(),v.end()); std::vector<int> out; for(auto [s,i]:v)out.push_back(i); return out;
}
}
#endif
