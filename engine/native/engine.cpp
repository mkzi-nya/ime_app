#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <tuple>
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <numeric>
#include <cmath>
#include <cstring>
#include <iostream>
#include <mutex>
#include "bundle_unpack.h"
#include "spatial_fit.h"
#include <unordered_map>
#include <unordered_set>
using namespace std;
struct Node{uint32_t base,offset;int16_t best;unsigned char letter,terms;};
constexpr int repeatedSlip=-1;
struct Span { uint16_t rootStart, rootEnd; uint8_t chars; };
struct Path{int score,errors;string text;bool restored=false;int slip=0;vector<Span> spans;};
struct State{unsigned id;int cost,edits;int slip=0;unsigned char omissions=0;};
static const Node* nodes;
static const char* blob;
static int penalty[128][128];
static string last;
static unordered_map<string,string> personal;
static constexpr size_t maxLearnedCompositionKeys = 12;
// Derived, in-memory entries let a selected phrase teach its contiguous
// multi-character parts as well. They are rebuilt from the existing
// personal map, so the on-device file format stays unchanged.
struct LearnedSpan { string text; int uses; bool shortSource; };
struct FuzzyLearned { string key, text; int uses; };
static unordered_map<string, LearnedSpan> learnedSpans;
static unordered_set<string> learnedPrefixes;
static vector<FuzzyLearned> fuzzyEntries;
static unordered_map<string, vector<size_t>> fuzzyNgrams;
static vector<spatial_fit::Entry> spatialEntries;
struct SpatialCached { int id=-1; float score=9.f; float second=9.f; };
static unordered_map<string, SpatialCached> spatialCache;
struct FuzzyCached { int id, cost, edits; };
static unordered_map<string, FuzzyCached> fuzzyCache;
static int fuzzyLastCost, fuzzyLastEdits;
static bool learnedSpansDirty = true;
static constexpr size_t maxSpatialEntries = 2048;
static size_t learnedSpansPersonalSize = 0;
static size_t utf8CharCount(const string &text) {
 size_t count = 0;
 for (size_t pos = 0; pos < text.size();) {
  unsigned char c = text[pos];
  size_t width = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
  if (width == 1 && c >= 0x80) return 0;
  if (pos + width > text.size()) return 0;
  for (size_t j = 1; j < width; ++j)
   if ((static_cast<unsigned char>(text[pos + j]) & 0xc0) != 0x80) return 0;
  ++count;
  pos += width;
 }
 return count;
}
static int fuzzyDistance(const string &a, const string &b, int budget) {
 int n=a.size(),m=b.size();
 if (abs(n-m)>budget) return 99;
 vector<int> prev(m+1),cur(m+1);
 iota(prev.begin(),prev.end(),0);
 for(int j=1;j<=m;j++) prev[j]=j*2;
 for(int i=1;i<=n;i++) {
  cur[0]=i*2;
  for(int j=1;j<=m;j++) {
   int sub=a[i-1]==b[j-1]?0:(penalty[(unsigned char)a[i-1]][(unsigned char)b[j-1]]==490?1:2);
   cur[j]=min({prev[j]+2,cur[j-1]+2,prev[j-1]+sub});
   if(i>1&&j>1&&a[i-1]==b[j-2]&&a[i-2]==b[j-1]) cur[j]=min(cur[j],prev[j-2]+1);
  }
  if(*min_element(cur.begin(),cur.end())>budget+2)return 99;
  swap(prev,cur);
 }
 return prev[m];
}
static int editDistanceBounded(const string &a, const string &b, int limit) {
 if (abs(static_cast<int>(a.size()) - static_cast<int>(b.size())) > limit) return limit + 1;
 vector<int> prev(b.size() + 1), cur(b.size() + 1);
 iota(prev.begin(), prev.end(), 0);
 for (size_t i = 1; i <= a.size(); ++i) {
  cur[0] = i;
  int rowBest = cur[0];
  for (size_t j = 1; j <= b.size(); ++j) {
   cur[j] = min({prev[j] + 1, cur[j - 1] + 1,
                 prev[j - 1] + (a[i - 1] != b[j - 1])});
   rowBest = min(rowBest, cur[j]);
  }
  if (rowBest > limit) return limit + 1;
  swap(prev, cur);
 }
 return prev.back();
}
static void addFuzzyEntry(const string &key, const string &text, int uses) {
 if (key.size() < 4 || key.size() > 72) return;
 size_t id=fuzzyEntries.size();
 fuzzyEntries.push_back({key,text,uses});
 unordered_set<string> seen;
 for(size_t i=0;i+1<key.size();++i) if(seen.insert(key.substr(i,2)).second)
  fuzzyNgrams[key.substr(i,2)].push_back(id);
}
static const FuzzyLearned *fuzzyLookup(const string &query) {
 fuzzyLastCost=fuzzyLastEdits=99;
 if(query.size()<4)return nullptr;
 auto cached=fuzzyCache.find(query);
 if(cached!=fuzzyCache.end()) {
  fuzzyLastCost=cached->second.cost; fuzzyLastEdits=cached->second.edits;
  return cached->second.id<0?nullptr:&fuzzyEntries[cached->second.id];
 }
 int budget=query.size()>=6?6:query.size()>=4?2:1;
 unordered_map<size_t, int> hitCount;
 for(size_t i=0;i+1<query.size();++i){auto it=fuzzyNgrams.find(query.substr(i,2));if(it!=fuzzyNgrams.end())for(size_t id:it->second)++hitCount[id];}
 vector<pair<int,size_t>> shortlist;
 shortlist.reserve(hitCount.size());
 for(auto [id,hits]:hitCount) shortlist.push_back({hits,id});
 sort(shortlist.begin(),shortlist.end(),[](auto a,auto b){return a.first>b.first;});
 if(shortlist.size()>48)shortlist.resize(48);
 const FuzzyLearned *best=nullptr; int bestCost=99; int bestLengthDiff=99;
 for(auto [hits,id]:shortlist){const auto &candidate=fuzzyEntries[id];
  int lengthBudget = candidate.key.size() >= 6 ? 2 : 1;
  if(abs((int)query.size()-(int)candidate.key.size())>lengthBudget)continue;
  int cost=fuzzyDistance(query,candidate.key,budget);
   int edits=editDistanceBounded(query,candidate.key,4);
  if (edits > 4 || cost > budget) continue;
  const int lengthDiff=abs(static_cast<int>(query.size())-
                           static_cast<int>(candidate.key.size()));
  const int effective=cost + 2*lengthDiff - (candidate.uses>=1000 ? 1 : 0);
  const int bestEffective=best ? bestCost + 2*bestLengthDiff -
                                      (best->uses>=1000 ? 1 : 0) : 99;
  if(!best || effective<bestEffective ||
     (effective==bestEffective && candidate.uses>best->uses)) {
   best=&candidate;bestCost=cost;bestLengthDiff=lengthDiff;
   fuzzyLastCost=cost;fuzzyLastEdits=edits;
  }
 }
 fuzzyCache[query]={best?static_cast<int>(best-fuzzyEntries.data()):-1,fuzzyLastCost,fuzzyLastEdits};
 return best;
}
static SpatialCached spatialLookup(const string &query) {
 auto cached=spatialCache.find(query);
 if(cached!=spatialCache.end()) return cached->second;
 SpatialCached result;
 if(query.size()<4 || spatialEntries.empty()) { spatialCache.emplace(query,result); return result; }
 const auto ids=spatial_fit::prefilter(query,spatialEntries,64);
 const auto points=spatial_fit::points_for(query);
 spatial_fit::Config config;
 vector<pair<float,int>> ranked;
 ranked.reserve(ids.size());
 for(int id:ids) {
  const float value=spatial_fit::score(points,spatialEntries[id],config);
  // Keep the physical key-width score honest. Explicit selections are only
  // slightly preferred over derived spans when their fits are otherwise close.
  const float priority=spatialEntries[id].frequency >= 1000 ? 0.08f : 0.f;
  ranked.push_back({value-priority,id});
 }
 sort(ranked.begin(),ranked.end(),[](const auto &a,const auto &b){
   return a.first != b.first ? a.first < b.first : a.second < b.second;
 });
 if(!ranked.empty()) {
   result.id=ranked.front().second;
   result.score=ranked.front().first;
   auto competitor = find_if(ranked.begin() + 1, ranked.end(), [&](const auto &item) {
    return spatialEntries[item.second].word != spatialEntries[result.id].word;
   });
   if (competitor != ranked.end()) result.second = competitor->first;
 }
 spatialCache.emplace(query,result);
 return result;
}
static vector<vector<Path>> dp;
static mutex lock_;
static bool hasLearnedSpan(const string &, const vector<Path> &);
#include "masked.h"
#include "context.h"
static vector<Path> baseDecode(const string&, bool wide=false);
static bool hasStrongExact(const string &, const vector<Path> &);
#include "habits.h"
#include "recall.h"
static constexpr auto offsets = [] {
  array<array<signed char, 128>, 128> result{};
  for (string_view row : {"qwertyuiop", "asdfghjkl", "zxcvbnm"})
    for (size_t j = 1; j < row.size(); ++j) {
      result[row[j]][row[j - 1]] = 1;
      result[row[j - 1]][row[j]] = -1;
    }
  return result;
}();
#include "bridge.h"
#include "typing.h"
static void rebuildLearnedSpans() {
 if (!learnedSpansDirty && learnedSpansPersonalSize == personal.size()) return;
 learnedSpans.clear();
 learnedPrefixes.clear();
 fuzzyEntries.clear();
 fuzzyNgrams.clear();
 fuzzyCache.clear();
 spatialEntries.clear();
 spatialCache.clear();
 learnedSpansPersonalSize = personal.size();
 learnedSpansDirty = false;
 for (const auto &[typed, word] : personal) {
  vector<string> chars;
  for (size_t pos = 0; pos < word.size();) {
   unsigned char lead = word[pos];
   size_t width = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
   bool malformed = (width == 1 && lead >= 0x80) || pos + width > word.size();
   for (size_t j = 1; !malformed && j < width; ++j)
    malformed = (static_cast<unsigned char>(word[pos + j]) & 0xc0) != 0x80;
   if (malformed) {
    chars.clear();
    break;
   }
   chars.push_back(word.substr(pos, width));
   pos += width;
  }
  if (chars.size() < 2) continue;
  vector<string> roots;
  vector<size_t> codeOffsets{0};
  bool valid = true;
  for (const auto &character : chars) {
   auto it = bridge::roots.find(character);
   if (it == bridge::roots.end() || it->second.code.empty()) {
    valid = false;
    break;
   }
   roots.push_back(it->second.code);
   codeOffsets.push_back(codeOffsets.back() + it->second.code.size());
  }
  if (!valid || roots.size() < 2) continue;
  string canonical;
  for (const auto &root : roots) canonical += root;
  if (canonical != typed && editDistanceBounded(typed, canonical, 2) > 2)
   continue;
  auto count = recall::counts.find(typed);
  int uses = count == recall::counts.end() ? 1 : max(1, count->second);
  const bool shortSource = typed.size() <= maxLearnedCompositionKeys;
  for (size_t first = 0; first + 2 <= roots.size(); ++first)
   for (size_t lastRoot = first + 2; lastRoot <= roots.size(); ++lastRoot) {
    string key = canonical.substr(codeOffsets[first],
                                  codeOffsets[lastRoot] - codeOffsets[first]);
    string text;
    for (size_t i = first; i < lastRoot; ++i) text += chars[i];
    auto found = learnedSpans.find(key);
    if (found == learnedSpans.end() ||
        (shortSource && !found->second.shortSource) ||
        (shortSource == found->second.shortSource && uses > found->second.uses))
     learnedSpans[key] = {std::move(text), uses, shortSource};
   }
 }
 for (const auto &[key, value] : personal)
  if (key.size() >= 3) learnedPrefixes.insert(key.substr(0, 3));
 for (const auto &[key, value] : learnedSpans)
  if (key.size() >= 3) learnedPrefixes.insert(key.substr(0, 3));
 for (const auto &[key, text] : personal) {
  int uses = 1;
  auto count = recall::counts.find(key);
  if (count != recall::counts.end()) uses = max(1, count->second);
  if (key.size() <= maxLearnedCompositionKeys) addFuzzyEntry(key, text, 1000 + uses);
 }
 for (const auto &[key, value] : learnedSpans)
  if (value.shortSource) addFuzzyEntry(key, value.text, value.uses);
 // Spatial entries reuse the same bounded learned set. Explicit selections are
 // inserted first, so a same-key override remains ahead of derived spans.
 for (const auto &[key, text] : personal) {
  if (spatialEntries.size() >= maxSpatialEntries) break;
  int uses = 1;
  auto count = recall::counts.find(key);
  if (count != recall::counts.end()) uses = max(1, count->second);
  if (key.size() >= 4 && key.size() <= maxLearnedCompositionKeys && !text.empty())
   spatialEntries.push_back(spatial_fit::make_entry(text, key, 1000 + uses));
 }
 for (const auto &[key, value] : learnedSpans) {
  if (spatialEntries.size() >= maxSpatialEntries) break;
  if (key.size() >= 4 && value.shortSource && !value.text.empty())
   spatialEntries.push_back(spatial_fit::make_entry(value.text, key, value.uses));
 }
}
static int learnedBonus(int uses) {
 // A learned candidate keeps its real model score and receives a bounded,
 // monotonic confidence bonus. This avoids making long phrases or already
 // strong candidates worse when their use count increases.
 return uses <= 1 ? 50 : uses == 2 ? 140 : uses == 3 ? 230 : 320;
}
static int learnedInjectionScore(int prefix, size_t chars) {
 // OOV or beam-dropped spans need a seed score. Longer phrases receive a
 // larger penalty, while repeated selection still improves the score.
 return prefix - min(1100, 320 + 110 * static_cast<int>(chars));
}
static bool hasLearnedSpan(const string &keys, const vector<Path> &paths) {
 if (personal.empty() || keys.size() > maxLearnedCompositionKeys) return false;
 rebuildLearnedSpans();
 auto protects = [&](const string &text) {
  for (const auto &path : paths)
   if (path.text.find(text) != string::npos) return true;
  return false;
 };
 // Probe only substrings of this input instead of scanning every saved entry.
 // Cangjie codes are ASCII and every useful learned span has at least two
 // Han characters, so three letters is a safe lower bound.
 for (size_t start = 0; start + 3 <= keys.size(); ++start)
  if (learnedPrefixes.count(keys.substr(start, 3)))
  for (size_t end = start + 3; end <= min(keys.size(), start + 72); ++end) {
   string part = keys.substr(start, end - start);
   auto exact = personal.find(part);
   if (exact != personal.end() && protects(exact->second)) return true;
   auto derived = learnedSpans.find(part);
   if (derived != learnedSpans.end() && derived->second.shortSource &&
       protects(derived->second.text))
    return true;
  }
 return false;
}
static void applyLearnedBonuses(const string &keys, vector<Path> &paths) {
 if (personal.empty() || learnedPrefixes.empty() || paths.empty()) return;
 rebuildLearnedSpans();
 vector<pair<string, int>> active;
 for (size_t start = 0; start + 3 <= keys.size(); ++start)
  if (learnedPrefixes.count(keys.substr(start, 3)))
  for (size_t end = start + 3; end <= min(keys.size(), start + 72); ++end) {
   string part = keys.substr(start, end - start);
   auto exact = personal.find(part);
   if (exact != personal.end()) {
    auto count = recall::counts.find(part);
    active.push_back({exact->second, learnedBonus(
        count == recall::counts.end() ? 1 : max(1, count->second))});
    continue;
   }
   auto derived = learnedSpans.find(part);
   if (derived != learnedSpans.end() && derived->second.shortSource)
    active.push_back({derived->second.text, learnedBonus(derived->second.uses)});
  }
 if (active.empty()) return;
 bool changed = false;
 for (auto &path : paths) {
  int bonus = 0;
  for (const auto &[text, value] : active)
   if (path.text.find(text) != string::npos) bonus = max(bonus, value);
  if (bonus) {
   path.score += bonus;
   changed = true;
  }
 }
 if (changed)
  stable_sort(paths.begin(), paths.end(), [](const Path &a, const Path &b) {
   return a.score != b.score ? a.score > b.score : a.errors < b.errors;
  });
}
// Corrections supported by the whole input take precedence over a substring
// match. Compare the honest spatial distance and a distinct-text margin.
static bool validSpatialHit(const SpatialCached &hit) {
 return hit.id >= 0 && hit.score <= 0.95f &&
        (hit.score <= 0.20f || hit.second - hit.score >= 0.16f);
}
static void promoteLearnedCorrection(vector<Path> &paths, const string &word, int bonus) {
 if (paths.front().text == word) return;
 auto known = find_if(paths.begin(), paths.end(),
                      [&](const Path &p) { return p.text == word; });
 const int score = paths.front().score + bonus;
 if (known != paths.end()) {
  known->score = max(known->score, score);
  rotate(paths.begin(), known, known + 1);
 } else {
  paths.insert(paths.begin(), {score, 1, word, false, 0, {}});
 }
}
static void applySpatialLearnedBonuses(const string &keys, vector<Path> &paths) {
 const auto hit = spatialLookup(keys);
 if (!validSpatialHit(hit)) return;
 const auto &entry = spatialEntries[hit.id];
 const int bonus = clamp(int(520.f - hit.score * 120.f) +
                         learnedBonus(entry.frequency), 0, 640);
 promoteLearnedCorrection(paths, entry.word, bonus);
}
static void recoverDoubledEdge(const string &keys, vector<Path> &paths) {
 if (keys.size() < 5 || paths.empty()) return;
 const auto &top = paths.front().text;
 for (size_t edge : {size_t(0), keys.size() - 1}) {
  const size_t neighbor = edge == 0 ? 1 : edge - 1;
  if (keys[edge] != keys[neighbor]) continue;
  string key = keys;
  key.erase(edge, 1);
  auto learned = personal.find(key);
  if (learned == personal.end()) continue;
  const auto &word = learned->second;
  if (utf8CharCount(top) != utf8CharCount(word) + 1 || top.size() < word.size()) continue;
  size_t offset = edge == 0 ? top.size() - word.size() : 0;
  if (top.compare(offset, word.size(), word) != 0) continue;
  promoteLearnedCorrection(paths, word, 320);
  return;
 }
}
static bool init(const char* file){
 if(nodes)return true;
 try {
 std::string requested(file), base=requested.substr(0, requested.find_last_of('/') + 1);
 struct stat bundleStat{}, markerStat{}, oldBin{};
 if(stat((base + "cjtw_bundle.tar.xz").c_str(), &bundleStat) == 0 &&
    stat((base + ".cjtw_bundle.v8").c_str(), &markerStat) != 0 &&
    !bundle_unpack::unpack(base) && stat(file, &oldBin) != 0) return false;
 int fd=open(file,O_RDONLY);if(fd<0)return false;
 struct stat st;if(fstat(fd,&st)||st.st_size<24){close(fd);return false;}
 void* mem=mmap(nullptr,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
 if(mem==MAP_FAILED)return false;
 nodes=(const Node*)mem;
 context::load(file);
 habits::load(file);
 bridge::load(file);
#if (defined(__APPLE__) && defined(CJ_MLM)) || defined(CJ_Q8)
 masked::load(file);
#endif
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
 dp={{{0,0,"",false,0,{}}}};return true;
 } catch (...) { return false; }
}
static void step(const string&s,int end){
 vector<Path> out; int bestScore=-100000000;
 const bool learnComposition = !personal.empty() && s.size() <= maxLearnedCompositionKeys;
 vector<vector<State>> q(end+1);
 q[end].push_back({0,0,0});
 auto cmp=[](const State&a,const State&b){return nodes[a.id].best-a.cost>nodes[b.id].best-b.cost;};
 for(int i=end;i>=max(0,end-33);i--){
  auto&v=q[i];
  if(v.empty())continue;
  // Keep one path per trie node: repeated letters and adjacent swaps otherwise
  // consume the beam several times for the same suffix.
  int beam=end>=10?220:160;
  if(v.size()>beam){nth_element(v.begin(),v.begin()+beam,v.end(),cmp);v.resize(beam);}
  sort(v.begin(),v.end(),[](State a,State b){return a.id!=b.id?a.id<b.id:a.cost<b.cost;});
  v.erase(unique(v.begin(),v.end(),[](State a,State b){return a.id==b.id;}),v.end());
  int len=end-i;
  int budget=len>=9?4:len>=3?3:2;
  auto visit=[&](State t,bool missing){
   const Node&n=nodes[t.id];
   bool partial=len==1 && t.edits==1 && t.omissions && i>=5;
   // Three retained roots can still identify a five-root character when
   // a longer composition supplies additional context. A substitution plus
   // one omission must not be treated as two missing roots.
   bool shortened=len==3 && end>=9 && t.edits==2 && t.omissions==2;
   if(n.terms && len>0 && (!t.edits||len>=2||partial) &&
      (t.edits<=1||len>=2*t.edits||shortened)){
    const char*p=blob+n.offset;
    for(int m=0;m<n.terms;m++){
     int16_t w;memcpy(&w,p,2);p+=2;
     int size=strlen(p);
     int extra=(t.edits && size<=4?200:0)+(missing?40:0);
     // A repeated adjacent-key substitution in independent segments is
     // evidence of a consistent offset. Carry it across exact characters only.
     int slip=t.edits==1?t.slip:0;
     string_view term(p,size);
     for(const auto&prev:dp[i]){
      int e=prev.errors+t.edits;
      if(e>1+end/4)continue;
      int score=prev.score-(t.edits>=3?145:0)-(prev.errors==0&&t.edits?270:0)+w-t.cost-extra+min(480,max(0,size/3-2)*134);
      if(t.omissions && end>=10)score+=e==1?85:125;
      if(end>=8 && t.edits && !t.omissions && len>=3)
        score+=min(300,max(0,t.cost-650*t.edits)*2/3);
      if(len>=3 && t.edits==1 && size==3 && end>=8)score+=70;
      bool repeat=slip && prev.slip==slip && prev.errors==1 && len>=3 && i>=5;
      // A lone low-frequency character otherwise pays both the single-character
      // surcharge and the full typo cost. Multi-character phrases already have
      // a frequency advantage, so give them a smaller adjustment.
      if(repeat)score+=t.cost+extra+(size<=4?380:120);
      if(score<bestScore-1650){if(slip)continue;break;}
      if(e && i>=3){
       int link=bridge::joinScore(prev.text,term);
       if(partial && link<45)continue;
       score+=link;
      }
      bestScore=max(score,bestScore);
      auto spans = prev.spans;
      spans.push_back({uint16_t(i), uint16_t(end), uint8_t(size / 3)});
      out.push_back({score,e,prev.text+p,prev.restored,repeat?repeatedSlip:(t.edits?slip:prev.slip),std::move(spans)});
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
    int a=nodes[j].letter,raw=penalty[(int)s[i-1]][a];
    int c=raw-(learnComposition ? typing::discount[(int)s[i-1]][a] : 0);
    if(!c||(t.edits<budget&&(!missing||c<=500)))q[i-1].push_back({j,t.cost+c,t.edits+(c!=0),!c?t.slip:(raw==490?(s[i-1]<<8)|a:0),t.omissions});
    if(!missing&&i>=2&&t.edits<budget&&s[i-2]==a&&c){
     for(unsigned k=nodes[j].base;k<nodes[j+1].base;k++)if(nodes[k].letter==s[i-1])q[i-2].push_back({k,t.cost+515,t.edits+1});
    }
   }
  };
  for(auto t:v){
   visit(t,false);
   if(!t.edits && (end>=9 || i<=5) && i>=2 && len<=10)
     typing::displaced(s,i,t.id,q,end<9);
   if(t.edits<budget && (len||end>=4)){
    for(unsigned j=nodes[t.id].base;j<nodes[t.id+1].base;j++){
     visit({j,t.cost+575,t.edits+1,0,static_cast<unsigned char>(t.omissions+1)},true);
     // Recover two consecutive omissions only from a clean suffix.
     // Bound the walk and charge both edits to the same term.
     if(t.edits==0 && len>=1 && end>=9 && len<=12){
       for(unsigned k=nodes[j].base;k<nodes[j+1].base;k++)
         visit({k,t.cost+1230,2,0,2},true);
     }
    }
   }
  }
 }
 context::recover(s,end,out);
 // Reuse previous Chinese selections inside a longer composition.
 if(learnComposition){
  rebuildLearnedSpans();
  for(int start=max(0,end-72);start<=end-3;start++){
   string part=s.substr(start,end-start);
   const string *learnedText = nullptr;
   auto exact = personal.find(part);
   if (exact != personal.end()) {
    learnedText = &exact->second;
   } else {
    auto derived = learnedSpans.find(part);
    if (derived != learnedSpans.end() && derived->second.shortSource)
     learnedText = &derived->second.text;
   }
   if (!learnedText || learnedText->empty()) continue;
   for (const auto &prev : dp[start]) {
    Path choice{learnedInjectionScore(prev.score, utf8CharCount(*learnedText)),
                prev.errors, prev.text + *learnedText, prev.restored, 0, prev.spans};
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
 // Preserve decoder insertion order for a true score/error tie. The trie is
 // built from the weighted dictionary and already supplies its prior order.
 // Lexicographic order made unrelated homophones win reproducibly.
 auto better=[](const Path&a,const Path&b){return a.score!=b.score?a.score>b.score:a.errors<b.errors;};
 const size_t width=64;
 if(out.size()>260){nth_element(out.begin(),out.begin()+260,out.end(),better);out.resize(260);}
 stable_sort(out.begin(),out.end(),better);
 vector<Path> res;
 for(auto&p:out){bool exists=false;for(auto&x:res)if(x.text==p.text)exists=true;if(!exists)res.push_back(p);if(res.size()==width)break;}
 // Reserve four states for distinct endings. They only compete after
 // another key arrives, keeping the visible candidate list unchanged.
 if(end>=7 && res.size()==width){
  for(auto &p:out){
   if(p.text.size()<3 || p.score<res.front().score-1150)continue;
   auto suffix=p.text.data()+p.text.size()-3;
   if(any_of(res.begin(),res.end(),[&](const Path&x){
     return x.text.size()>=3 && !memcmp(x.text.data()+x.text.size()-3,suffix,3);
   }))continue;
   res.push_back(std::move(p));
   if(res.size()==width+4)break;
  }
 }
 dp.push_back(std::move(res));
}
static vector<Path> baseDecode(const string&s, bool wide){
 if(s.empty()||s.size()>100||s.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos)return {};
 size_t i=0;while(i<last.size()&&i<s.size()&&s[i]==last[i])i++;
 if (i == 0)
  dp = {{{0, 0, "", false, 0, {}}}};
 else
  dp.resize(i+1);
 while(i<s.size())step(s,++i);
 last=s;
 // Protect a near-tied full literal reading without changing cached prefix scores.
 auto ranked=dp.back();
 if(ranked.size()>(wide?64:48))ranked.resize(wide?64:48);
 if(!ranked.empty()&&ranked.front().restored){
  auto exact=find_if(ranked.begin(),ranked.end(),[](const Path&p){return !p.errors;});
  if(exact!=ranked.end()&&exact->score>=ranked.front().score-210)
   rotate(ranked.begin(),exact,exact+1);
 }
 return ranked;
}
static bool hasStrongExact(const string &keys, const vector<Path> &paths) {
 // Sentence scores accumulate over the input. Use the score per typed
 // key so a long, well-aligned reading gets the same protection as a word.
 const int pointsPerKey = keys.size() <= maxLearnedCompositionKeys ? 215 : 180;
 const int limit = min(-1200, -pointsPerKey * static_cast<int>(keys.size()));
 for (const auto &path:paths)
  if (path.errors==0 && path.text.size()>=6 && path.score>limit) return true;
 return false;
}
static void recoverLearnedWordInContext(const string &keys, vector<Path> &paths) {
 if (keys.size() <= maxLearnedCompositionKeys || keys.size() > 24 ||
     paths.empty() || hasStrongExact(keys, paths) ||
     none_of(personal.begin(), personal.end(), [](const auto &entry) {
      return entry.first.size() >= 4 && entry.first.size() <= maxLearnedCompositionKeys;
     })) return;
 rebuildLearnedSpans();
 auto winner = paths.end();
 int bestScore = paths.front().score;
 // Both flanks must match the canonical roots of an existing beam path.
 // This keeps a learned word from dropping or inventing surrounding text.
 for (auto it = paths.begin(); it != paths.end(); ++it) {
  const auto &text = it->text;
  if (text.size() < 12 || text.size() % 3) continue;
  vector<size_t> left(text.size() / 3 + 1, string::npos);
  vector<size_t> right(left.size(), string::npos);
  left.front() = 0;
  for (size_t i = 0; i + 1 < left.size(); ++i) {
   auto root = bridge::roots.find(text.substr(i * 3, 3));
   if (root == bridge::roots.end() ||
       keys.compare(left[i], root->second.code.size(), root->second.code)) break;
   left[i + 1] = left[i] + root->second.code.size();
  }
  right.back() = keys.size();
  for (size_t i = right.size() - 1; i > 0; --i) {
   auto root = bridge::roots.find(text.substr((i - 1) * 3, 3));
   if (root == bridge::roots.end()) break;
   const auto &code = root->second.code;
   if (right[i] < code.size() || keys.compare(right[i] - code.size(), code.size(), code)) break;
   right[i - 1] = right[i] - code.size();
  }
  for (size_t i = 1; i + 3 < left.size() && left[i] != string::npos; ++i) {
   if (left[i] < 3) continue;
   for (size_t j = i + 2; j + 1 < right.size(); ++j) {
    if (right[j] == string::npos || right[j] < left[i] + 4 ||
        right[j] - left[i] > maxLearnedCompositionKeys) continue;
    const auto part = keys.substr(left[i], right[j] - left[i]);
    const auto word = text.substr(i * 3, (j - i) * 3);
    const auto exact = personal.find(part);
    if (exact != personal.end() && exact->second != word) continue;
    int bonus = 0;
    if (exact != personal.end()) {
     bonus = 320;
    } else if (auto fuzzy = fuzzyLookup(part);
               fuzzy && fuzzy->uses >= 1000 && fuzzy->text == word) {
     bonus = max(0, 360 - fuzzyLastCost * 45);
    }
    if (it->score + bonus > bestScore && bonus > 0) {
     winner = it;
     bestScore = it->score + bonus;
    }
   }
  }
 }
 if (winner != paths.end()) {
  winner->score = bestScore;
  rotate(paths.begin(), winner, winner + 1);
 }
}
static void offerLearnedSentence(const string &keys, vector<Path> &paths) {
 if (keys.size() <= maxLearnedCompositionKeys || keys.size() > 72 ||
     paths.empty() || keys.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != string::npos) return;
 const string *suggestion = nullptr;
 string variant = keys;
 // A full selected sentence can also resolve a single final-key error.
 // Require the recall or habits stage to have found the same reading and
 // leave any clean or one-error dictionary winner in place.
 if (paths.front().errors >= 2) {
  auto confirmed = paths.end();
  for (char letter = 'a'; letter <= 'z'; ++letter) {
   if (letter == keys.back()) continue;
   variant.back() = letter;
   auto hit = personal.find(variant);
   if (hit == personal.end()) continue;
   auto candidate = find_if(paths.begin() + 1, paths.end(), [&](const Path &p) {
    return p.errors <= 1 && p.text == hit->second;
   });
   if (candidate == paths.end()) continue;
   if (confirmed != paths.end() && confirmed != candidate) {
    confirmed = paths.end();
    break;
   }
   confirmed = candidate;
  }
  if (confirmed != paths.end()) {
   rotate(paths.begin(), confirmed, confirmed + 1);
   return;
  }
  variant.back() = keys.back();
 }
 for (size_t i = 0; i < keys.size(); ++i) {
  for (char letter = 'a'; letter <= 'z'; ++letter) {
   if (penalty[static_cast<unsigned char>(keys[i])][static_cast<unsigned char>(letter)] != 490)
    continue;
   variant[i] = letter;
   auto hit = personal.find(variant);
   if (hit == personal.end()) continue;
   if (suggestion && *suggestion != hit->second) return;
   suggestion = &hit->second;
  }
  variant[i] = keys[i];
 }
 if (!suggestion || paths.front().text == *suggestion) return;
 // A single adjacent slip can recover an explicitly selected full sentence.
 // Keep the normal decoder's first choice for an unconfirmed correction.
 auto hit = find_if(paths.begin() + 1, paths.end(),
                    [&](const Path &p) { return p.text == *suggestion; });
 if (hit != paths.end())
  rotate(paths.begin() + 1, hit, hit + 1);
 else
  paths.insert(paths.begin() + 1, {paths.front().score - 120, 1, *suggestion, true, 0, {}});
}
static string decode(const string&s){
 const bool learnComposition = !personal.empty() && s.size() <= maxLearnedCompositionKeys;
 // Learned and neutral beams must never share cached prefixes across modes.
 if (!personal.empty() && (last.size() <= maxLearnedCompositionKeys) !=
                          (s.size() <= maxLearnedCompositionKeys))
  last.clear();
 if (learnComposition) typing::rebuild();
 auto ranked=baseDecode(s,true);
 const bool protectExact=hasStrongExact(s,ranked);
 if (learnComposition && !protectExact) {
  applyLearnedBonuses(s, ranked);
 }
#ifdef TRACE_BASE
 cerr << "BASE " << s;
 for (auto &bp : ranked) cerr << "|" << bp.text;
 cerr << "\n";
#endif
 // Some dictionary phrases use 説 for the Taiwan root yrcru. Normalize
 // before root alignment so an exact sentence is not scored as a typo.
 // Preserve the alternate spelling when its own root was entered.
 if(s.find("yrcru")!=string::npos && s.find("xyrcr")==string::npos){
  bool changed=false;
  for(auto &path:ranked){
   if(path.errors || path.text.size()<=3 || path.text.find("説")==string::npos)continue;
   string normalized=path.text;
   for(size_t pos=0;(pos=normalized.find("説",pos))!=string::npos;pos+=3)
    normalized.replace(pos,3,"說");
   if(bridge::evidence(s,normalized)==1200){
    path.text=std::move(normalized);
    changed=true;
   }
  }
  if(changed){
   set<string> seen;
   ranked.erase(remove_if(ranked.begin(),ranked.end(),[&](const Path &p){
    return !seen.insert(p.text).second;
   }),ranked.end());
  }
 }
 bridge::repair(s,ranked);
 if(s.size()>=10)bridge::reorder(ranked,s);
#if !(defined(__APPLE__) && defined(CJ_MLM)) && !defined(CJ_Q8)
 bridge::phoneContext(s,ranked);
#endif
 bridge::matchVariant(s,ranked);
#if !(defined(__APPLE__) && defined(CJ_MLM)) && !defined(CJ_Q8)
#ifndef CJ_COLLECT_SENTENCES
 size_t oldSize = ranked.size();
 vector<pair<double,string>> reserve;
 bridge::alternatives(s,ranked,reserve);
 bridge::compareSentences(s,ranked,ranked.size()-oldSize);
#ifndef CJ_COLLECT_DETAIL
 bridge::review(s,ranked);
#endif
 bridge::matchVariant(s,ranked);
#endif
#endif
 bridge::retainEnding(s,ranked);
 bridge::protectBoundaries(s,ranked);
 // Keep unused paths for backfilling normalized duplicates, but give
 // the learning stages exactly the original shortlist.
 vector<Path> reservePaths;
 if (ranked.size() > 15) {
   if (any_of(ranked.begin(), ranked.begin() + 15,
              [](const Path &p) { return p.text.find("説") != string::npos; }))
     reservePaths.assign(make_move_iterator(ranked.begin() + 15),
                         make_move_iterator(ranked.end()));
   ranked.resize(15);
 }
 // Habits and full-sentence recall can offer alternatives without displacing
 // the reviewed dictionary reading of a long composition.
 if (!ranked.empty()) {
  const bool keepWinner = !learnComposition || (protectExact && !ranked.front().errors);
  const Path winner = keepWinner ? ranked.front() : Path{};
  habits::adapt(s, ranked);
  recall::rank(s, ranked);
  if (keepWinner && (ranked.empty() || ranked.front().text != winner.text)) {
   auto original = find_if(ranked.begin(), ranked.end(),
                           [&](const Path &p) { return p.text == winner.text; });
   if (original != ranked.end()) ranked.erase(original);
   ranked.insert(ranked.begin(), winner);
  }
 }
#if !(defined(__APPLE__) && defined(CJ_MLM)) && !defined(CJ_Q8) && !defined(CJ_COLLECT_SENTENCES)
 bridge::extend(ranked,reserve);
#endif
 const auto selection = personal.find(s);
 if (learnComposition && selection == personal.end() && s.size() >= 4 && !ranked.empty()) {
  if (protectExact || hasStrongExact(s, ranked)) {
   recoverDoubledEdge(s, ranked);
  } else {
   rebuildLearnedSpans();
   const auto wholeFuzzy = fuzzyLookup(s);
   if (wholeFuzzy && wholeFuzzy->uses >= 1000 && fuzzyLastCost > 0 &&
       fuzzyLastCost <= 4)
    promoteLearnedCorrection(ranked, wholeFuzzy->text, min(640, 520 + learnedBonus(wholeFuzzy->uses)));
   else
    applySpatialLearnedBonuses(s, ranked);
  }
 }
 if (!personal.empty() && selection == personal.end()) {
  if (!protectExact) recoverLearnedWordInContext(s, ranked);
  offerLearnedSentence(s, ranked);
 }
 if (selection != personal.end()) {
  auto hit = find_if(ranked.begin(), ranked.end(), [&](const Path &p) {
   return p.text == selection->second;
  });
  if (hit != ranked.end())
   rotate(ranked.begin(), hit, hit + 1);
  else
   ranked.insert(ranked.begin(),
                 {ranked.empty() ? 0 : ranked.front().score, 0, selection->second, true, 0, {}});
 }
 string out;
 vector<string_view> emitted;
 emitted.reserve(ranked.size());
 const bool normalize = s.find("xyrcr") == string::npos;
 auto emit = [&](vector<Path> &candidates) {
   for (auto &p : candidates) {
     if (emitted.size() == 15)
       break;
     if (p.text.empty() || p.text.size() % 3)
       continue;
     bool valid = true;
     for (size_t pos = 0; pos < p.text.size(); pos += 3) {
       auto c = bridge::id(p.text, pos);
       if (!c || !bridge::codeById[c]) {
         valid = false;
         break;
       }
     }
     if (!valid)
       continue;
     // Both variants use yrcru. Follow the Taiwan table's first spelling in
     // phrases.
     if (p.text.size() > 3 && normalize)
       for (size_t pos = 0; (pos = p.text.find("説", pos)) != string::npos;
            pos += 3)
         p.text.replace(pos, 3, "說");
     // Different dictionary forms may collapse to the same display text.
     if (find(emitted.begin(), emitted.end(), string_view(p.text)) !=
         emitted.end())
       continue;
     emitted.emplace_back(p.text);
     out +=
         p.text + " " + to_string(p.score) + " " + to_string(p.errors) + "\n";
   }
 };
 emit(ranked);
 if (emitted.size() < 15)
   emit(reservePaths);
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
 try {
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
 // A repeated selection changes the confidence even when the text is the
 // same, so invalidate derived spans before the duplicate fast path.
 learnedSpansDirty=true;
 if(!k.empty()&&!w.empty()&&personal.count(k)&&personal.at(k)==w){
  last.clear();
  return 0;
 }
 typing::dirty=true;
 habits::dirty=true;habits::cacheKey.clear();
 if(k.empty()){personal.clear();habits::recent.clear();}
 else if(w.empty())personal.erase(k);
 else if(k.size()<=72&&w.size()<=72&&personal.size()<1025)personal[k]=w;
 last.clear();return 0;
 } catch (...) { return 0; }
}
int cjtw_decode(lua_State*L){
 try {
 const char*file=luaL_checklstring(L,1,nullptr);
 string key=luaL_checklstring(L,2,nullptr);
 lock_guard<mutex> guard(lock_);
 string out=init(file)?decode(key):"";
 lua_pushlstring(L,out.data(),out.size());return 1;
 } catch (...) { lua_pushlstring(L,"",0); return 1; }
}
}
#endif
