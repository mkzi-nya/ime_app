#ifndef CJTW_BUNDLE_UNPACK_H
#define CJTW_BUNDLE_UNPACK_H
#define XZ_USE_CRC64
#define XZ_DEC_ANY_CHECK
#define XZ_DEC_CONCATENATED
#include "xz/xz.h"
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <cerrno>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef BUNDLE_UNPACK_XZ_DICT_MAX
#define BUNDLE_UNPACK_XZ_DICT_MAX (32u << 20)
#endif

namespace bundle_unpack {
static const size_t IO_BUF = 256u << 10;
static const char *const names[] = {
  "cjtw.rows", "cjtw.cost.compact", "cjtw.dialog.compact", "cjtw.window.shuffle",
  "cjtw.ctx", "cjtw.grams", "cjtw.dict.yaml", "cjtw.habits", "cjtw.keys",
  "heom.keys", "cjtw.cloze", "cjtw.roots"
};
static const size_t NAME_COUNT = sizeof(names) / sizeof(names[0]);

static bool write_all(int fd, const void *data, size_t n) {
  const unsigned char *p = static_cast<const unsigned char *>(data);
  while (n) { ssize_t w = write(fd, p, n); if (w <= 0) return false; p += w; n -= size_t(w); }
  return true;
}
static uint32_t crc32(const unsigned char *p, size_t n) {
  static uint32_t tab[256]; static bool ready = false;
  if (!ready) { for (uint32_t i=0;i<256;i++) { uint32_t x=i; for (int j=0;j<8;j++) x=(x&1)?(x>>1)^0xedb88320u:x>>1; tab[i]=x; } ready=true; }
  uint32_t c=~0u; for (size_t i=0;i<n;i++) c=tab[(c^p[i])&255]^(c>>8); return ~c;
}
struct Crc { uint32_t c = ~0u; size_t n = 0; void add(const unsigned char *p,size_t z){ static uint32_t t[256]; static bool r=false; if(!r){for(uint32_t i=0;i<256;i++){uint32_t x=i;for(int j=0;j<8;j++)x=(x&1)?(x>>1)^0xedb88320u:x>>1;t[i]=x;}r=true;} for(size_t i=0;i<z;i++)c=t[(c^p[i])&255]^(c>>8); n+=z;} uint32_t finish() const{return ~c;} };
static bool atomic_rename(const std::string &tmp, const std::string &dst) {
  int fd = open(tmp.c_str(), O_RDONLY); if (fd < 0) return false; bool ok = fsync(fd) == 0; ok = (close(fd) == 0) && ok; if (!ok) { unlink(tmp.c_str()); return false; }
  if (rename(tmp.c_str(), dst.c_str()) != 0) { unlink(tmp.c_str()); return false; } return true;
}
static bool parse_octal(const unsigned char *p, size_t n, size_t &v) { v=0; size_t i=0; while(i<n && (p[i]==' '||p[i]=='\0')) i++; for(;i<n && p[i]>='0'&&p[i]<='7';i++) v=(v<<3)+(p[i]-'0'); return true; }

struct TarStream {
  std::string base; unsigned char hdr[512]; size_t hp=0, remain=0, pad=0; int fd=-1; bool ended=false; bool seen[NAME_COUNT]{}; std::string current;
  bool close_entry() { if(fd>=0){ if(close(fd)!=0){fd=-1;return false;} fd=-1;} return true; }
  bool header_done() {
    bool zero=true; for(unsigned char c:hdr) if(c){zero=false;break;}
    if(zero){ ended=true; return close_entry(); }
    size_t nl=0; while(nl<100 && hdr[nl]) nl++; current.assign((const char*)hdr,nl);
    size_t sz=0; parse_octal(hdr+124,12,sz); remain=sz; pad=(512-(sz&511))&511;
    size_t ix=NAME_COUNT; for(size_t i=0;i<NAME_COUNT;i++) if(current==names[i]){ix=i;break;}
    if(ix==NAME_COUNT || seen[ix]) return false; seen[ix]=true;
    std::string tmp=base+".tmp.v2."+current; fd=open(tmp.c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600); return fd>=0;
  }
  bool feed(const unsigned char *p,size_t n) {
    while(n) {
      if(ended) return true;
      if(fd<0 && remain==0 && pad==0) { size_t take=std::min(n,size_t(512-hp)); memcpy(hdr+hp,p,take); hp+=take;p+=take;n-=take; if(hp==512){hp=0;if(!header_done())return false;} continue; }
      if(remain){size_t take=std::min(n,remain); if(!write_all(fd,p,take))return false; p+=take;n-=take;remain-=take; if(!remain && !pad && !close_entry())return false; continue;}
      if(pad){size_t take=std::min(n,pad);p+=take;n-=take;pad-=take;if(!pad&&!close_entry())return false;continue;}
    }
    return true;
  }
  bool complete() const { if(!ended || hp || remain || pad) return false; for(bool b:seen) if(!b)return false; return true; }
};

static bool decompress_tar(const std::string &src, TarStream &tar) {
  int fd=open(src.c_str(),O_RDONLY); if(fd<0)return false; std::vector<unsigned char> in(IO_BUF), out(IO_BUF); xz_crc32_init(); xz_crc64_init(); xz_dec *s=xz_dec_init(XZ_DYNALLOC,BUNDLE_UNPACK_XZ_DICT_MAX); if(!s){close(fd);return false;}
  xz_buf z{in.data(),0,0,out.data(),0,out.size()}; bool eof=false,ok=true; enum xz_ret r=XZ_OK;
  while(ok && r!=XZ_STREAM_END){
    if(z.in_pos==z.in_size && !eof){ssize_t got=read(fd,in.data(),in.size()); if(got<0){ok=false;break;} if(got==0)eof=true; z.in=in.data();z.in_pos=0;z.in_size=got;}
    z.out=out.data();z.out_pos=0;z.out_size=out.size();
    r=xz_dec_run(s,&z);
    if(z.out_pos && !tar.feed(out.data(),z.out_pos))ok=false;
    if(r==XZ_UNSUPPORTED_CHECK) continue;
    if(r==XZ_OK){if(eof && z.in_pos==z.in_size && z.out_pos==0){ok=false;break;} continue;}
    if(r!=XZ_STREAM_END)ok=false;
  }
  xz_dec_end(s); close(fd); return ok && r==XZ_STREAM_END && tar.complete();
}

struct Reader { int fd; std::vector<unsigned char> buf; size_t pos=0,end=0; Reader(int f):fd(f),buf(IO_BUF){} bool get(unsigned char &c){if(pos==end){ssize_t n=read(fd,buf.data(),buf.size());if(n<=0)return false;pos=0;end=size_t(n);}c=buf[pos++];return true;} bool bytes(unsigned char *p,size_t n){while(n){if(pos==end){ssize_t z=read(fd,buf.data(),buf.size());if(z<=0)return false;pos=0;end=size_t(z);}size_t z=std::min(n,end-pos);memcpy(p,buf.data()+pos,z);pos+=z;p+=z;n-=z;}return true;} };
static bool getv(Reader &r,uint64_t &x){x=0;int s=0;unsigned char c;while(s<=63){if(!r.get(c))return false;x|=uint64_t(c&127)<<s;if(!(c&128))return true;s+=7;}return false;}
static bool getv_fd(int fd,uint64_t &x){x=0;int s=0;unsigned char c;while(s<=63){if(read(fd,&c,1)!=1)return false;x|=uint64_t(c&127)<<s;if(!(c&128))return true;s+=7;}return false;}
struct Rec { uint32_t ro,rl,wo,wl; int32_t weight; };
struct FlatRows { std::vector<unsigned char> arena; std::vector<Rec> rows; };
static int unzz(uint64_t x){return int((x>>1)^uint64_t(-int64_t(x&1)));}
static bool load_rows(const std::string &path, FlatRows &r) {
  int fd=open(path.c_str(),O_RDONLY); if(fd<0)return false; Reader rd(fd); unsigned char h[6]; if(!rd.bytes(h,6)){close(fd);return false;}
  uint64_t n; if(!getv(rd,n)||n>10000000){close(fd);return false;} r.rows.reserve(size_t(n)); r.arena.reserve(40000000); std::vector<unsigned char> prev; prev.reserve(64);
  for(uint64_t i=0;i<n;i++){
    uint64_t common,suffix,wl,wv; if(!getv(rd,common)||!getv(rd,suffix)||common>prev.size()||suffix>1000000){close(fd);return false;}
    Rec rec{uint32_t(r.arena.size()),uint32_t(common+suffix),0,0,0}; r.arena.insert(r.arena.end(),prev.begin(),prev.begin()+size_t(common)); size_t at=r.arena.size(); r.arena.resize(at+size_t(suffix)); if(!rd.bytes(r.arena.data()+at,size_t(suffix))){close(fd);return false;} prev.assign(r.arena.begin()+rec.ro,r.arena.begin()+rec.ro+rec.rl);
    if(!getv(rd,wl)||wl>1000000){close(fd);return false;} rec.wo=uint32_t(r.arena.size());rec.wl=uint32_t(wl); at=r.arena.size();r.arena.resize(at+size_t(wl));if(!rd.bytes(r.arena.data()+at,size_t(wl))){close(fd);return false;} if(!getv(rd,wv)){close(fd);return false;} rec.weight=unzz(wv); r.rows.push_back(rec);
  }
  close(fd); return true;
}
static bool rec_less(const FlatRows &r,const Rec&a,const Rec&b){int c=memcmp(r.arena.data()+a.ro,r.arena.data()+b.ro,std::min(a.rl,b.rl));if(c)return c<0;if(a.rl!=b.rl)return a.rl<b.rl;if(a.weight!=b.weight)return a.weight>b.weight;c=memcmp(r.arena.data()+a.wo,r.arena.data()+b.wo,std::min(a.wl,b.wl));return c?c<0:a.wl<b.wl;}
struct BufferedFile { int fd; std::vector<unsigned char> buf; size_t pos=0; explicit BufferedFile(int f):fd(f),buf(IO_BUF){} bool put(const void *p,size_t n){const unsigned char *q=(const unsigned char*)p;while(n){size_t z=std::min(n,buf.size()-pos);memcpy(buf.data()+pos,q,z);pos+=z;q+=z;n-=z;if(pos==buf.size()&&!flush())return false;}return true;} bool flush(){if(pos&&!write_all(fd,buf.data(),pos))return false;pos=0;return true;} };
struct Node { uint32_t base,offset; int16_t best; unsigned char letter,terms; };
struct Q { int l,h,d; char letter; };
static bool rebuild_rows(const std::string &src,const std::string &dst) {
  FlatRows r; if(!load_rows(src,r))return false; std::sort(r.rows.begin(),r.rows.end(),[&](const Rec&a,const Rec&b){return rec_less(r,a,b);});
  std::string nt=dst+".nodes", bt=dst+".blob"; int nf=open(nt.c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600), bf=open(bt.c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600); BufferedFile nb(nf), bb(bf); if(nf<0||bf<0){if(nf>=0)close(nf);if(bf>=0)close(bf);return false;}
  std::deque<Q> q; q.push_back({0,int(r.rows.size()),0,0}); uint64_t blob_size=0;
  for(size_t qi=0;qi<q.size();qi++){Q x=q[qi]; Node node{uint32_t(q.size()),uint32_t(blob_size),-32000,(unsigned char)x.letter,0};int l=x.l,h=x.h;for(int j=l;j<h;j++)node.best=std::max(node.best,int16_t(r.rows[j].weight));while(l<h&&int(r.rows[l].rl)==x.d){const Rec&a=r.rows[l++];if(node.terms<5){int16_t w=int16_t(a.weight);if(!bb.put(&w,2)||!bb.put(r.arena.data()+a.wo,a.wl)||!bb.put("\0",1)){close(nf);close(bf);return false;}blob_size+=2+a.wl+1;node.terms++;}}
    while(l<h){int j=l++;if(size_t(x.d)>=r.rows[j].rl){close(nf);close(bf);return false;}unsigned char ch=r.arena[r.rows[j].ro+x.d];while(l<h&&size_t(x.d)<r.rows[l].rl&&r.arena[r.rows[l].ro+x.d]==ch)l++;q.push_back({j,l,x.d+1,char(ch)});} if(!nb.put(&node,sizeof(node))){close(nf);close(bf);return false;}}
  Node end{uint32_t(q.size()),0,0,0,0};if(!nb.put(&end,sizeof(end))||!nb.flush()||!bb.flush()){close(nf);close(bf);return false;} fsync(nf);fsync(bf);close(nf);close(bf); r.rows.clear();r.rows.shrink_to_fit();r.arena.clear();r.arena.shrink_to_fit();
  int out=open((dst+".tmp").c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);if(out<0)return false;Crc crc;std::vector<unsigned char> buf(IO_BUF);for(const std::string &p:{nt,bt}){int f=open(p.c_str(),O_RDONLY);if(f<0){close(out);return false;}ssize_t z;while((z=read(f,buf.data(),buf.size()))>0){if(!write_all(out,buf.data(),size_t(z))){close(f);close(out);return false;}crc.add(buf.data(),size_t(z));}close(f);}bool ok=(crc.n==113212005u&&crc.finish()==0x3e5c1466u&&fsync(out)==0&&close(out)==0&&rename((dst+".tmp").c_str(),dst.c_str())==0);unlink(nt.c_str());unlink(bt.c_str());if(!ok)unlink((dst+".tmp").c_str());return ok;
}
static bool rebuild_fixed(const std::string &src,const std::string &dst,bool cost,size_t expected,uint32_t want){
  int in=open(src.c_str(),O_RDONLY);if(in<0)return false; unsigned char h[14]; size_t head=cost?6:5;
  if(pread(in,h,head+8,0)!=(ssize_t)(head+8)){close(in);return false;} uint32_t n,c; memcpy(&n,h+head,4);memcpy(&c,h+head+4,4); size_t sz=cost?18:8;
  std::vector<unsigned char> out(size_t(n)*sz,0); off_t p=head+8; uint32_t slot=0; unsigned char b[18];
  for(uint32_t i=0;i<c;i++){uint64_t d;if(lseek(in,p,SEEK_SET)<0||!getv_fd(in,d)){close(in);return false;}p=lseek(in,0,SEEK_CUR);slot+=uint32_t(d);if(slot>=n||read(in,b,sz)!=(ssize_t)sz){close(in);return false;}memcpy(out.data()+size_t(slot)*sz,b,sz);p+=sz;}
  close(in); int f=open((dst+".tmp").c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);if(f<0)return false; Crc crc;crc.add(out.data(),out.size());bool ok=crc.n==expected&&crc.finish()==want&&write_all(f,out.data(),out.size())&&fsync(f)==0&&close(f)==0;
  if(ok)ok=rename((dst+".tmp").c_str(),dst.c_str())==0;else{close(f);unlink((dst+".tmp").c_str());} return ok;
}
static bool rebuild_window(const std::string &src,const std::string &dst){int in=open(src.c_str(),O_RDONLY);if(in<0)return false;struct stat st;if(fstat(in,&st)){close(in);return false;}uint32_t n; if(pread(in,&n,4,8)!=4){close(in);return false;}size_t p=12+size_t(n)*2;if(p>size_t(st.st_size)||(size_t(st.st_size)-p)%4){close(in);return false;}size_t l=(size_t(st.st_size)-p)/4;int out=open((dst+".tmp").c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);if(out<0){close(in);return false;}std::vector<unsigned char> hdr(std::min(p,IO_BUF));if(pread(in,hdr.data(),hdr.size(),0)!=(ssize_t)hdr.size()||!write_all(out,hdr.data(),hdr.size())){close(in);close(out);return false;}std::vector<unsigned char>a(IO_BUF/4),b(IO_BUF/4),c(IO_BUF/4),d(IO_BUF/4),o(IO_BUF);for(size_t off=0;off<l;off+=a.size()){size_t z=std::min(a.size(),l-off);if(pread(in,a.data(),z,p+off)!=ssize_t(z)||pread(in,b.data(),z,p+l+off)!=ssize_t(z)||pread(in,c.data(),z,p+2*l+off)!=ssize_t(z)||pread(in,d.data(),z,p+3*l+off)!=ssize_t(z)){close(in);close(out);return false;}for(size_t i=0;i<z;i++){o[4*i]=a[i];o[4*i+1]=b[i];o[4*i+2]=c[i];o[4*i+3]=d[i];}if(!write_all(out,o.data(),4*z)){close(in);close(out);return false;}}fsync(out);close(in);close(out);return atomic_rename(dst+".tmp",dst);}
static bool move_direct(const std::string &base,const char *name){return atomic_rename(base+".tmp.v2."+name,base+name);}
static bool mkdirs(const std::string &path) {
  std::string cur = path.size() && path[0] == '/' ? "/" : "";
  size_t p = 0;
  while (p < path.size()) {
    size_t q = path.find('/', p); if (q == std::string::npos) q = path.size();
    if (q > p) { if (!cur.empty() && cur.back() != '/') cur += '/'; cur += path.substr(p, q - p); if (mkdir(cur.c_str(), 0700) && errno != EEXIST) return false; }
    p = q + 1;
  }
  return true;
}
static void log_line(const std::string &base, const std::string &line) { std::ofstream f(base + ".cjtw_bundle.log", std::ios::app); if (f) f << line << '\n'; }
static bool verify_file(const std::string &path, size_t expected, uint32_t want) {
  int fd = open(path.c_str(), O_RDONLY); if (fd < 0) return false; Crc crc; std::vector<unsigned char> buf(IO_BUF); ssize_t n;
  while ((n = read(fd, buf.data(), buf.size())) > 0) crc.add(buf.data(), size_t(n)); close(fd);
  return n == 0 && crc.n == expected && crc.finish() == want;
}
static void cleanup(const std::string &base) { std::string p = base + ".tmp.v2."; for (const char *n : names) unlink((p + n).c_str()); unlink((base + "cjtw.bin.nodes").c_str()); unlink((base + "cjtw.bin.blob").c_str()); unlink((base + "cjtw.bin.tmp").c_str()); unlink((base + "cjtw.cost.tmp").c_str()); unlink((base + "cjtw.dialog.tmp").c_str()); unlink((base + "cjtw.window.tmp").c_str()); }
static bool unpack(const std::string &base) noexcept {
  const std::string marker = base + ".cjtw_bundle.v8", failed = base + ".cjtw_bundle.failed";
  try {
    struct stat st{}; if (!stat(marker.c_str(), &st)) return true; if (!mkdirs(base)) return false;
    if (!stat(failed.c_str(), &st)) return false;
    log_line(base, "start: streaming xz -> tar and flat-arena trie rebuild");
    TarStream t; t.base = base; if (!decompress_tar(base + "cjtw_bundle.tar.xz", t)) throw std::runtime_error("xz/tar stream failed");
    const std::string p = base + ".tmp.v2.";
    if (!rebuild_rows(p + "cjtw.rows", base + "cjtw.bin")) throw std::runtime_error("cjtw.bin rebuild failed");
    if (!verify_file(base + "cjtw.bin", 113212005, 0x3e5c1466u)) throw std::runtime_error("cjtw.bin CRC/size failed");
    if (!rebuild_fixed(p + "cjtw.cost.compact", base + "cjtw.cost", true, 9437184, 0x149a4095u)) throw std::runtime_error("cjtw.cost rebuild failed");
    if (!rebuild_fixed(p + "cjtw.dialog.compact", base + "cjtw.dialog", false, 4194304, 0xcd12167cu)) throw std::runtime_error("cjtw.dialog rebuild failed");
    if (!rebuild_window(p + "cjtw.window.shuffle", base + "cjtw.window")) throw std::runtime_error("cjtw.window rebuild failed");
    if (!verify_file(base + "cjtw.cost", 9437184, 0x149a4095u) || !verify_file(base + "cjtw.dialog", 4194304, 0xcd12167cu) || !verify_file(base + "cjtw.window", 4678442, 0x9e7a43dd)) throw std::runtime_error("compact output CRC/size failed");
    const char *direct[] = {"cjtw.ctx","cjtw.grams","cjtw.dict.yaml","cjtw.habits","cjtw.keys","heom.keys","cjtw.cloze","cjtw.roots"};
    for (const char *n : direct) if (!move_direct(base, n)) throw std::runtime_error(std::string(n) + " rename failed");
    cleanup(base); int m = open((marker + ".tmp").c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600); if (m < 0 || !write_all(m, "v8\n", 3) || fsync(m) || close(m) || rename((marker + ".tmp").c_str(), marker.c_str())) throw std::runtime_error("marker commit failed");
    unlink(failed.c_str()); log_line(base, "success: 12 entries unpacked, outputs CRC/size verified"); return true;
  } catch (const std::exception &e) { cleanup(base); log_line(base, std::string("failure: ") + e.what()); std::ofstream f(failed); if (f) f << e.what() << '\n'; return false; }
  catch (...) { cleanup(base); log_line(base, "failure: unknown exception"); std::ofstream f(failed); if (f) f << "unknown exception\n"; return false; }
}
}
#endif
