/* Shims so MSVC-built static libs (lua5.1, libcurl, zlib) link under MinGW-w64. */
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <windows.h>

/* --- MSVC /GS stack-protection helpers (no-op under MinGW) --- */
uintptr_t __security_cookie = 0x00002B992DDFA232ull;
void __fastcall __security_check_cookie(uintptr_t c){ (void)c; }
void __report_rangecheckfailure(void){ __builtin_trap(); }
EXCEPTION_DISPOSITION __GSHandlerCheck(void*a,void*b,void*c,void*d){
  (void)a;(void)b;(void)c;(void)d; return ExceptionContinueSearch; }

/* --- MSVC UCRT inline-config helpers (emitted by MSVC stdio inlines) --- */
__attribute__((weak)) unsigned long long* __local_stdio_printf_options(void){ static unsigned long long o; return &o; }
__attribute__((weak)) unsigned long long* __local_stdio_scanf_options(void){ static unsigned long long o; return &o; }

/* --- legacy stdio: MSVC objects reference bare externs MinGW only inlines.
       Route through MinGW's guaranteed out-of-line __mingw_v* implementations. */
int __mingw_vsprintf(char*,const char*,va_list);
int __mingw_vsnprintf(char*,size_t,const char*,va_list);
int __mingw_vfprintf(FILE*,const char*,va_list);
int __mingw_vprintf(const char*,va_list);
int __mingw_vfscanf(FILE*,const char*,va_list);
int __mingw_vsscanf(const char*,const char*,va_list);

int sprintf(char*s,const char*f,...){va_list a;va_start(a,f);int r=__mingw_vsprintf(s,f,a);va_end(a);return r;}
int snprintf(char*s,size_t n,const char*f,...){va_list a;va_start(a,f);int r=__mingw_vsnprintf(s,n,f,a);va_end(a);return r;}
int fprintf(FILE*p,const char*f,...){va_list a;va_start(a,f);int r=__mingw_vfprintf(p,f,a);va_end(a);return r;}
int printf(const char*f,...){va_list a;va_start(a,f);int r=__mingw_vprintf(f,a);va_end(a);return r;}
int fscanf(FILE*p,const char*f,...){va_list a;va_start(a,f);int r=__mingw_vfscanf(p,f,a);va_end(a);return r;}
int sscanf(const char*s,const char*f,...){va_list a;va_start(a,f);int r=__mingw_vsscanf(s,f,a);va_end(a);return r;}
