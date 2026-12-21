#include "../engine/native/bundle_unpack.h"
#include <iostream>
int main(int argc,char**argv){if(argc!=2){std::cerr<<"usage: bundle_roundtrip <base-prefix>\n";return 2;}try{return bundle_unpack::unpack(argv[1])?0:1;}catch(...){return 1;}}
