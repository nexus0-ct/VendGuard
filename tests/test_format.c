#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
int vg_printf(const char *,...);
static char output[4096];static unsigned used;
int board_console_putchar(int c) { assert(used+1<sizeof(output));output[used++]=(char)c;output[used]=0;return c; }
int main(void)
{
  vg_printf("VG EVENT seq=%lu ms=%lu category=%s source=%s event=%s value=%ld\r\n",4294967295UL,3600000UL,"INFO","PIR","CUSTOMER_DETECTED",-2147483647L-1);
  assert(!strcmp(output,"VG EVENT seq=4294967295 ms=3600000 category=INFO source=PIR event=CUSTOMER_DETECTED value=-2147483648\r\n"));
  used=0;vg_printf("%02x %02x %u %ld %s %%",0U,255U,65535U,2147483647L,"");
  assert(!strcmp(output,"00 ff 65535 2147483647  %"));
  puts("PASS: UART format boundaries, signed minimum, 32-bit wrap, hex width and exact CRLF; host only");
}
