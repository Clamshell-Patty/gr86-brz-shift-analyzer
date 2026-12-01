#pragma once
#include <stdint.h>
#include <string.h>

// LAB ONLY USB diagnostics; never used by vehicle firmware or on the radio.
namespace zd8 { namespace timing {
struct Input {
  char line[96]{}; unsigned used=0; bool overflow=false;
  // 0=incomplete, 1=complete, -1=discarded. Never accept a truncated command.
  int feed(char c) {
    if(c=='\r') return 0;
    if(c=='\n') { line[used]=0; const int result=overflow ? -1 : 1; used=0; overflow=false; return result; }
    if(c=='\0' || used+1>=sizeof(line)) overflow=true;
    else if(!overflow) line[used++]=c;
    return 0;
  }
};
// TRACE toggles logging only. TIME returns one local timestamp for host bounds.
inline int command(const char *line, bool &enabled, uint32_t &id) {
  if(!strcmp(line,"TRACE 0")) { enabled=false; return 1; }
  if(!strcmp(line,"TRACE 1")) { enabled=true; return 1; }
  if(strncmp(line,"TIME ",5)) return 0;
  const char *p=line+5; uint32_t value=0;
  if(*p<'0' || *p>'9') return 0;
  while(*p>='0' && *p<='9') { value=value*10u+uint32_t(*p++-'0'); if(value>10000) return 0; }
  if(*p) return 0;
  id=value; return 2;
}
}} // namespace zd8::timing
