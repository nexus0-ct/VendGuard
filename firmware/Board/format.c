/* Bounded stack integer-only UART formatter. VendGuard's existing formats use
 * s,c,p,u,d,x with optional 0/width and l. No floating-point conversion exists
 * in the command/log contract. All normal output belongs to console_task. */
#include "board.h"
#ifdef VG_QP
int vend_putchar(int);
#define board_console_putchar vend_putchar
#endif
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
int vg_printf(const char *format,...)
{
  va_list args;va_start(args,format);int count=0;
  while(*format) {
    if(*format!='%') {board_console_putchar(*format++);++count;continue;}
    ++format;char pad=' ';unsigned width=0;
    if(*format=='0'){pad='0';++format;}
    while(*format>='0'&&*format<='9')width=width*10+(unsigned)(*format++-'0');
    bool lng=false;if(*format=='l'){lng=true;++format;}
    char code=*format++;const char *text;char buf[16];unsigned n=0;
    if(code=='s')text=va_arg(args,const char *);
    else if(code=='%'){buf[n++]='%';buf[n]=0;text=buf;}
    else {
      uint32_t value;unsigned base=(code=='x'||code=='p')?16:10;
      bool negative=false;
      if(code=='p')value=(uint32_t)(uintptr_t)va_arg(args,void *);
      else if(code=='d') {int32_t v=lng?(int32_t)va_arg(args,long):va_arg(args,int);negative=v<0;value=negative?0U-(uint32_t)v:(uint32_t)v;}
      else value=lng?(uint32_t)va_arg(args,unsigned long):va_arg(args,unsigned);
      char reverse[12];unsigned digits=0;
      do {reverse[digits++]="0123456789abcdef"[value%base];value/=base;}while(value);
      if(negative)buf[n++]='-';
      if(code=='p'){buf[n++]='0';buf[n++]='x';}
      while(digits)buf[n++]=reverse[--digits];
      buf[n]=0;text=buf;
    }
    size_t len=0;while(text[len])++len;
    while(width>len){board_console_putchar(pad);--width;++count;}
    while(*text){board_console_putchar(*text++);++count;}
  }
  va_end(args);return count;
}
