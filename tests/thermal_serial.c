/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef _WIN32
#define _XOPEN_SOURCE 600
#endif
#include "app.h"
#include "thermal_serial.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "helios.h"
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"thermal serial line %d: %s\n",__LINE__,#x); goto failed; } } while (0)
static void print_byte(np_app *a, uint8_t value) {
  nut_reg_t *n = get_chip_data(sim_get_next_chip(a->sim, NULL));
  n->c[0] = value & 15; n->c[1] = value >> 4;
  n->selpf_fcn[HELIOS_NPIC_PERTCT_ADDR](a->sim, 0x007);
}
static void observer(void *ref, uint8_t byte) { *(unsigned *)ref += (unsigned)byte + 1; }
#ifndef _WIN32
static int pty(char device[128]) {
  int fd = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
  if (fd < 0) return -1;
  if (grantpt(fd) || unlockpt(fd)) { close(fd); return -1; }
  char *name = ptsname(fd);
  if (!name || strlen(name) >= 128) { close(fd); return -1; }
  strcpy(device, name); return fd;
}
static void sleep_ms(void) { struct timespec t = {0,1000000}; nanosleep(&t,NULL); }
static int receive(np_thermal_serial *link, int master, uint8_t *bytes, unsigned count) {
  unsigned got = 0;
  for (unsigned i = 0; i < 1000 && got < count; i++) {
    np_thermal_serial_poll(link);
    ssize_t n = read(master, bytes + got, count - got);
    if (n > 0) got += (unsigned)n;
    else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return -1;
    else sleep_ms();
  }
  return (int)got;
}
static uint64_t sent(np_thermal_serial *link) {
  const char *p = strstr(np_thermal_serial_status(link),"; sent ");
  return p ? strtoull(p + 7, NULL, 10) : 0;
}
#endif
int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = NULL; np_thermal_serial *link = NULL;
#ifndef _WIN32
  int master = -1; char device[128];
#endif
  a = np_open(argv[1]); CHECK(a);
  CHECK(np_module_load(a,argv[2]));
  chip_t *chip = a->printer_chip; CHECK(chip);
  CHECK(!np_thermal_serial_open(NULL,"invalid",9600));
  CHECK(!np_thermal_serial_open(sim_get_next_chip(a->sim,NULL),"invalid",9600));
  CHECK(!np_thermal_serial_open(chip,NULL,9600));
  CHECK(!np_thermal_serial_open(chip,"",9600));
  CHECK(!np_thermal_serial_open(chip,"invalid",12345));
  CHECK(!np_thermal_serial_open(chip,"invalid",9600));
  CHECK(!strcmp(np_thermal_serial_status(NULL),"Disconnected"));
  np_thermal_serial_poll(NULL); np_thermal_serial_close(NULL);
  unsigned observed=0;
  CHECK(helios_transport(chip,observer,&observed));
  CHECK(!np_thermal_serial_open(chip,"invalid",9600));
  CHECK(helios_transport_owned(chip,observer,&observed));
  print_byte(a,0x41); CHECK(observed==0x42);
  CHECK(helios_transport(chip,NULL,NULL));
#ifdef _WIN32
  puts("PASS thermal serial argument guards; physical/virtual COM transport test not available");
#else
  master = pty(device); CHECK(master >= 0);
  int probe = open(device,O_RDWR|O_NOCTTY); CHECK(probe >= 0);
  struct termios original; CHECK(!tcgetattr(probe,&original)); close(probe);
  link = np_thermal_serial_open(chip,device,0); CHECK(link);
  CHECK(!np_thermal_serial_open(chip,device,9600));
  probe = open(device,O_RDWR|O_NOCTTY); CHECK(probe >= 0);
  struct termios configured; CHECK(!tcgetattr(probe,&configured)); close(probe);
  CHECK(cfgetospeed(&configured) == B9600);
  CHECK((configured.c_cflag & (CSIZE|PARENB|CSTOPB)) == CS8);
  CHECK(!(configured.c_iflag & (IXON|IXOFF)) && !configured.c_lflag && !configured.c_oflag);
  const uint8_t raw[] = {0xd0,'A',0x00,0xe8,0xfe,0xff};
  for (unsigned i=0;i<sizeof raw;i++) print_byte(a,raw[i]);
  uint8_t bytes[8192];
  CHECK(receive(link,master,bytes,sizeof raw) == sizeof raw);
  CHECK(!memcmp(raw,bytes,sizeof raw));
  CHECK(a->paper_lines > 0);
  bool dots=false;
  for (unsigned i=0;i<a->paper_lines*NP_PAPER_WIDTH;i++) dots |= a->paper[i] != 0;
  CHECK(dots);
  /* Multiple polls and ring wrap preserve every command byte in order. */
  for (unsigned batch=0;batch<3;batch++) {
    for (unsigned i=0;i<3000;i++) print_byte(a,(uint8_t)i);
    np_thermal_serial_poll(link);
    CHECK(strstr(np_thermal_serial_status(link),"queued 2488"));
    CHECK(receive(link,master,bytes,3000) == 3000);
    for (unsigned i=0;i<3000;i++) CHECK(bytes[i] == (uint8_t)i);
  }
  np_thermal_serial_close(link); link=NULL;
  probe=open(device,O_RDWR|O_NOCTTY); CHECK(probe>=0);
  CHECK(!tcgetattr(probe,&configured)); close(probe);
  CHECK(configured.c_iflag==original.c_iflag && configured.c_oflag==original.c_oflag &&
        configured.c_cflag==original.c_cflag && configured.c_lflag==original.c_lflag);
  unsigned lines=a->paper_lines;
  print_byte(a,'Z'); print_byte(a,0xe0); CHECK(a->paper_lines>=lines);
  /* Close only detaches the callback it owns. */
  link=np_thermal_serial_open(chip,device,19200); CHECK(link);
  CHECK(helios_transport(chip,NULL,NULL));
  observed=0; CHECK(helios_transport(chip,observer,&observed));
  np_thermal_serial_close(link); link=NULL;
  print_byte(a,0x42); CHECK(observed==0x43);
  CHECK(helios_transport(chip,NULL,NULL));
  /* Poll also notices replacement without detaching its successor. */
  link=np_thermal_serial_open(chip,device,9600); CHECK(link);
  CHECK(helios_transport(chip,NULL,NULL));
  CHECK(helios_transport(chip,observer,&observed));
  np_thermal_serial_poll(link);
  CHECK(strstr(np_thermal_serial_status(link),"Transport replaced"));
  np_thermal_serial_close(link); link=NULL;
  print_byte(a,1); CHECK(observed==0x45);
  CHECK(helios_transport(chip,NULL,NULL));
  /* Unserviced output fails within the fixed queue bound. */
  link=np_thermal_serial_open(chip,device,9600); CHECK(link);
  for (unsigned i=0;i<4097;i++) print_byte(a,0xd0);
  CHECK(strstr(np_thermal_serial_status(link),"Output queue full"));
  CHECK(helios_transport_owned(chip,NULL,NULL));
  np_thermal_serial_close(link); link=NULL;
  /* Fill the PTY driver's output buffer: no poll may block waiting for
     the reader, and the queued suffix must survive until it is drained. */
  link=np_thermal_serial_open(chip,device,9600); CHECK(link);
  bool backpressure=false; unsigned produced=0;
  for (unsigned batch=0;batch<256;batch++) {
    for (unsigned i=0;i<512;i++) print_byte(a,(uint8_t)(produced++));
    uint64_t before=sent(link); np_thermal_serial_poll(link);
    if (sent(link)-before<512) { backpressure=true; break; }
  }
  CHECK(backpressure && !strstr(np_thermal_serial_status(link),"disconnected"));
  unsigned consumed=0;
  for (unsigned attempt=0;attempt<2000 && consumed<produced;attempt++) {
    np_thermal_serial_poll(link);
    ssize_t n=read(master,bytes,sizeof bytes);
    if(n>0) {
      for(ssize_t i=0;i<n;i++) CHECK(bytes[i]==(uint8_t)(consumed++));
    } else sleep_ms();
  }
  CHECK(consumed==produced && sent(link)==produced);
  /* Unplug/error detection and detach are deterministic on a PTY. */
  close(master); master=-1;
  print_byte(a,'Q'); np_thermal_serial_poll(link);
  CHECK(strstr(np_thermal_serial_status(link),"disconnected"));
  CHECK(helios_transport_owned(chip,NULL,NULL));
  np_thermal_serial_close(link); link=NULL;
  puts("PASS thermal serial PTY raw bytes, paper, ring/partial writes, backpressure, queue bound, ownership and unplug");
#endif
  np_close(a); return 0;
failed:
  np_thermal_serial_close(link);
#ifndef _WIN32
  if(master>=0)close(master);
#endif
  np_close(a); return 1;
}
