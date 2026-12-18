#include <algorithm>
#include <vector>
#include <string>
#include <iostream>
#include <fstream>
#include <cmath>
#include <cstdint>
using namespace std;
// BFS indices: children of i are [node[i].base,node[i+1].base).
struct Node {uint32_t base,offset; int16_t best; unsigned char letter,terms;};
struct Row {string key,word; int weight;};
struct Range {int lo,hi,depth; char letter;};
int main(){
 vector<Row> rows; Row r;
 while(cin>>r.key>>r.word>>r.weight){reverse(r.key.begin(),r.key.end()); rows.push_back(r);}
 sort(rows.begin(),rows.end(),[](auto&a,auto&b){if(a.key!=b.key)return a.key<b.key;return a.weight!=b.weight?a.weight>b.weight:a.word<b.word;});
 vector<Range> q{{0,(int)rows.size(),0,0}};
 vector<Node> nodes; string blob;
 for(size_t i=0;i<q.size();i++){
  auto [l,h,d,ch]=q[i];Node n{(uint32_t)q.size(),(uint32_t)blob.size(),-32000,(unsigned char)ch,0};
  for(int j=l;j<h;j++) n.best=max(n.best,(int16_t)rows[j].weight);
  while(l<h && rows[l].key.size()==d){
   auto &a=rows[l++];
   if(n.terms<5){int16_t val=a.weight;blob.append((char*)&val,2);blob+=a.word;blob+='\0';n.terms++;}
  }
  while(l<h){int j=l++;while(l<h && rows[l].key[d]==rows[j].key[d])l++;q.push_back({j,l,d+1,rows[j].key[d]});}
  nodes.push_back(n);
 }
 nodes.push_back({(uint32_t)q.size()});
 ofstream f("pack/cjtw.bin",ios::binary);f.write((char*)nodes.data(),nodes.size()*sizeof(Node));f.write(blob.data(),blob.size());
 cerr<<rows.size()<<" entries "<<nodes.size()<<" nodes "<<blob.size()<<" bytes text\n";
}
