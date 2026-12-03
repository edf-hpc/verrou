#pragma once

// Max depth of the backtraces (shared by vr_main.c, vr_exclude_back.c and vr_trace_back.c).
// The random_tab of vr_exclude_back.c has to be regenerated if this value changes.
#define BACKTRACE_SIZE 40
#include <stdint.h>

typedef struct Vr_Exclude_Back_ Vr_Exclude_Back;
struct Vr_Exclude_Back_ {
   uint64_t hash;
   Int nbBack;
   Addr ip[BACKTRACE_SIZE];
   Bool used;
   Vr_Exclude_Back* next;
};

typedef struct Vr_Addr_List_ Vr_Addr_List;
struct Vr_Addr_List_ {
   Addr ip;
   Vr_Addr_List* next;
};

#define HASH_TABLE_SIZE 256
#define HASH_TABLE_MASK 0xff

typedef struct Vr_Back_ Vr_Back;
struct Vr_Back_ {
   Vr_Exclude_Back* exclude[HASH_TABLE_SIZE];
   Vr_Exclude_Back* gen_exclude[HASH_TABLE_SIZE];
   Vr_Addr_List*    addr_list;
   // files written at the end, the whole lists (also by a child of a fork)
   Vr_Output* gen_exclude_out;
   Vr_Output* gen_addr_out;
};


void vr_back_init(Vr_Back* vrBack, Bool genExclude, const HChar* rep);
void vr_back_finalize(Vr_Back* vrBack);


void vr_dumpBack(Vr_Back* vrBack);

void vr_loadBack(Vr_Back* vrBack, const HChar* filename);

void vr_addBackGen(Vr_Back* vrBack, Int nbBack, Addr* ip);


Bool vr_isInstrumentedBack(Vr_Back* vrBack, Int nbBack, Addr* ip);

