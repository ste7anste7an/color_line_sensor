#include <cassert>
#include <vector>
#include <iostream>
#include "../lib/uRemote/src/uRemote.cpp"
uint32_t fakeMicros=0;
int analogRead(int){return 0;}
struct Port:Stream{std::vector<uint8_t> input,output;size_t cursor=0;int available()override{return input.size()-cursor;}int read()override{return input[cursor++];}size_t write(const uint8_t *p,size_t n)override{output.insert(output.end(),p,p+n);return n;}};
int calls=0;
void handler(const String &cmd,const uRemoteArg *args,uint8_t argc,uRemoteResponse &r){calls++;assert(cmd=="cmd"&&argc==1&&args[0].toInt()==13);r.addString("set_illumination N");}
int main(){Port p;uRemote server(p,handler);const uint8_t request[]={13,60,36,77,85,3,'c','m','d','N',2,'1','3'};
  // Correct length is 12 payload bytes, plus the leading length byte.
  std::vector<uint8_t> frame(std::begin(request),std::end(request));frame[0]=12;
  for(size_t i=0;i<frame.size();i++){p.input.push_back(frame[i]);bool done=server.process();assert(done==(i==frame.size()-1));assert(fakeMicros==0);}
  assert(calls==1 && p.output.size()>0);
  // Use the actual decoder and client to inspect the actual server response.
  Port clientPort;clientPort.input=p.output;uRemote client(clientPort);uRemoteResponse requestArgs,response;requestArgs.addInt(13);
  assert(client.call("cmd",requestArgs,response));assert(response.arg(0).toString()=="set_illumination N");
  // An incomplete frame expires without blocking the next valid request.
  p.input.push_back(12);p.input.push_back(60);server.process();fakeMicros=11000;p.input.insert(p.input.end(),frame.begin(),frame.end());assert(server.process());assert(calls==2);
  std::cout<<"Actual uRemote fragmented-frame, timeout and reply checks passed\n";
}
