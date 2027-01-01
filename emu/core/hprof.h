// -DHPROF (add -g -lwinmm -ldbghelp): samples where the PC itself spends its time; prints the busiest functions of the emulator
#include <windows.h>
#include <dbghelp.h>
__declspec(dllimport) unsigned __stdcall timeBeginPeriod(unsigned);
static HANDLE hp_t; static DWORD64 hp_s[200000]; static int hp_n;
static DWORD WINAPI hp_run(void*a){ timeBeginPeriod(1); static CONTEXT c; (void)a; while(hp_n<200000){ Sleep(1); SuspendThread(hp_t); c.ContextFlags=CONTEXT_CONTROL; GetThreadContext(hp_t,&c); ResumeThread(hp_t); hp_s[hp_n++]=c.Rip; } return 0; }
static void hp_go(void){ DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&hp_t,0,0,2); CreateThread(0,0,hp_run,0,0,0); }
static int hp_c(const void*a,const void*b){ return ((int*)b)[0]-((int*)a)[0]; }
static void hp_end(void){ int N=hp_n; SymSetOptions(SYMOPT_UNDNAME|SYMOPT_LOAD_ANYTHING); if(!SymInitialize(GetCurrentProcess(),"dump\\sim",1)) printf("syminit %lu\n",GetLastError()); static struct{int n;char s[60];}T[5000]; int t=0; static union{SYMBOL_INFO s;char b[600];}u;
  for(int i=0;i<N;i++){ u.s.SizeOfStruct=sizeof(SYMBOL_INFO);u.s.MaxNameLen=500; DWORD64 d; const char*n=SymFromAddr(GetCurrentProcess(),hp_s[i],&d,&u.s)?u.s.Name:(snprintf(u.b+400,100,"err%lu",GetLastError()),u.b+400); int k; for(k=0;k<t&&strncmp(T[k].s,n,59);k++); if(k==t&&t<4999){ strncpy(T[t++].s,n,59); } T[k].n++; }
  qsort(T,t,sizeof*T,hp_c); printf("%d samples, %d functions\n",N,t); for(int k=0;k<t&&k<45;k++) printf("%5.1f%% %s\n",100.0*T[k].n/N,T[k].s); }
