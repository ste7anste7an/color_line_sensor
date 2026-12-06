#pragma once
#include <Arduino.h>
#include <vector>
#define UREMOTE_TYPE_BOOL 'B'
#define UREMOTE_TYPE_NUM 'N'
#define UREMOTE_TYPE_BYTES 'A'
struct uRemoteArg{uint8_t type='N',length=0,data[64]={0};};
struct uRemoteResponse{std::string text;long number=-1;bool error=false;std::vector<uint8_t> bytes;void addBytes(const uint8_t*p,uint8_t n){bytes.assign(p,p+n);}void addInt(long n){number=n;}void addString(const String&s){text=s;}void setError(const String&s){error=true;text=s;}void addBool(bool b){number=b;}};
using Handler=void(*)(const String&,const uRemoteArg*,uint8_t,uRemoteResponse&);
struct uRemote{uRemote(Stream&,Handler){}void process(){}};
