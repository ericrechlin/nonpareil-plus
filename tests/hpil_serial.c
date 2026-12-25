/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef _WIN32
#define _XOPEN_SOURCE 600
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#endif
#include "app.h"
#include "hpil_serial.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"PIL-Box line %d: %s\n",__LINE__,#x);return 1;}}while(0)
#ifdef _WIN32
int main(int argc,char **argv){
  (void)argc;(void)argv;
  CHECK(!np_hpil_serial_open(NULL,NULL,"COM1",115200));
  CHECK(!np_hpil_serial_ready(NULL));
  CHECK(strstr(np_hpil_serial_status(NULL),"Disconnected"));
  np_hpil_serial_poll(NULL);np_hpil_serial_close(NULL);
  puts("PASS serial API validation; Windows hardware I/O requires an explicit test device");return 0;
}
#else
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#ifdef NP_SERIAL_TEST_IO
/* GNU ld wrapping affects this test executable only. The PTY master's writes
 * remain real; serial slave writes alternate EAGAIN with one-byte completion. */
/* Move the serial deadlines without delaying the PTY or the test process. */
static uint64_t clock_ms = 1000;
extern int __real_clock_gettime(clockid_t, struct timespec *);
int __wrap_clock_gettime(clockid_t id, struct timespec *t) {
  if (id != CLOCK_MONOTONIC) return __real_clock_gettime(id, t);
  t->tv_sec = clock_ms / 1000;
  t->tv_nsec = (clock_ms % 1000) * 1000000;
  return 0;
}
static int serial_peer_fd = -1;
static unsigned serial_write_mode, write_attempts, short_writes, blocked_writes;
extern ssize_t __real_write(int fd, const void *data, size_t size);
ssize_t __wrap_write(int fd, const void *data, size_t size) {
  if (serial_write_mode && fd != serial_peer_fd && fd > STDERR_FILENO) {
    if (serial_write_mode == 2 || (++write_attempts & 1)) {
      blocked_writes++;
      errno = EAGAIN;
      return -1;
    }
    if (size > 1) {
      size = 1;
      short_writes++;
    }
  }
  return __real_write(fd, data, size);
}
#endif
static void elapse(unsigned ms) {
#ifdef NP_SERIAL_TEST_IO
  clock_ms += ms;
#else
  struct timespec t = {ms / 1000, (ms % 1000) * 1000000};
  while (nanosleep(&t, &t) && errno == EINTR) {}
#endif
}
static bool readable(int fd, int timeout) {
  struct pollfd p = {fd, POLLIN, 0};
  return poll(&p, 1, timeout) == 1 && (p.revents & POLLIN);
}
static unsigned captured;
static bool capture(void *ref,uint16_t frame){(void)ref;(void)frame;captured++;return true;}
static int peer(char *path,size_t size){
  int fd=posix_openpt(O_RDWR|O_NOCTTY|O_NONBLOCK);if(fd<0)return -1;
  if(grantpt(fd)||unlockpt(fd)){close(fd);return -1;}
  char *name=ptsname(fd);if(!name||strlen(name)>=size){close(fd);return -1;}
  strcpy(path,name);
#ifdef NP_SERIAL_TEST_IO
  serial_peer_fd = fd;
#endif
  return fd;
}
static bool read_bytes(np_hpil_serial *l,int fd,unsigned char *bytes,size_t size){
  size_t at=0;
  for(unsigned i=0;i<2000&&at<size;i++){
    np_hpil_serial_poll(l);ssize_t n=read(fd,bytes+at,size-at);
    if(n>0)at+=(size_t)n;
    else if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)return false;
    if(at<size)readable(fd,1);
  }
  return at==size;
}
/* A write on the master can return before the line discipline has handed
   the bytes to the slave. Observe readiness without consuming the reply. */
static bool reply(int fd, const unsigned char *bytes, size_t count) {
  const char *path = ptsname(fd);
  if (!path) return false;
  int slave = open(path, O_RDONLY | O_NOCTTY | O_NONBLOCK);
  if (slave < 0) return false;
  bool ready = write(fd, bytes, count) == (ssize_t)count && readable(slave, 2000);
  close(slave);
  return ready;
}
static bool inject(np_hpil_serial *l,int fd,unsigned char byte){
  if(!reply(fd,&byte,1))return false;
  np_hpil_serial_poll(l);return true;
}
static bool handshake(np_hpil_serial *l,int fd){
  unsigned char data[2];
  if(!read_bytes(l,fd,data,2)||data[0]!=0x32||data[1]!=0x96)return false;
  if(!inject(l,fd,0x16))return false;
  return np_hpil_serial_ready(l);
}
static void send_frame(np_app *a,unsigned frame){
  np_hpil_write(a->sim,a->hpil_chip,1,(uint8_t)((frame>>3)&0xe0));
  np_hpil_write(a->sim,a->hpil_chip,2,(uint8_t)frame);
}
int main(int argc,char **argv){
  CHECK(argc==3);np_app *a=np_open(argv[1]);CHECK(a);
  CHECK(np_module_load(a,argv[2]));CHECK(a->hpil_chip);sim_stop(a->sim);
  char path[128];int fd=peer(path,sizeof path);CHECK(fd>=0);
  CHECK(!np_hpil_serial_open(a->sim,a->hpil_chip,path,9600));
  CHECK(!np_hpil_serial_open(a->sim,a->hpil_chip,"/dev/null",115200));
  CHECK(!np_hpil_serial_open(a->sim,sim_get_next_chip(a->sim,NULL),path,115200));
  np_hpil_transport(a->hpil_chip,capture,NULL);
  np_hpil_serial *l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);
  CHECK(!np_hpil_serial_ready(l));send_frame(a,0x623);CHECK(captured==1);
#ifdef NP_SERIAL_TEST_IO
  serial_write_mode = 1;
#endif
  CHECK(handshake(l,fd));np_hpil_write(a->sim,a->hpil_chip,0,0x30); /* scope mode, no automatic RFC */
  /* First reply is fragmented; high byte alone cannot deliver a frame. */
  send_frame(a,0x623);unsigned char data[2];CHECK(read_bytes(l,fd,data,2));CHECK(data[0]==0x38&&data[1]==0xa3);
  unsigned before=np_hpil_read(a->sim,a->hpil_chip,2);
  CHECK(inject(l,fd,0x3a));CHECK(np_hpil_read(a->sim,a->hpil_chip,2)==before);
  CHECK(inject(l,fd,0xff));CHECK(np_hpil_read(a->sim,a->hpil_chip,2)==0xff);
  CHECK((np_hpil_read(a->sim,a->hpil_chip,1)&0xe0)==0xc0); /* 0x6ff */
#ifdef NP_SERIAL_TEST_IO
  CHECK(short_writes >= 2 && blocked_writes >= 4);
  serial_write_mode = 0;
#endif
  /* Exhaustive 11-bit values in both documented packing formats. Replies
     echo the sent high byte then low byte; subsequent low-only replies verify
     the shared high-byte state retained from the transmitted frame. */
  for(unsigned eight=0;eight<2;eight++){
    CHECK(inject(l,fd,0x20));CHECK(inject(l,fd,eight?0x80:0x40));
    for(unsigned frame=0;frame<0x800;frame++){
      unsigned char high=(unsigned char)(0x20|((frame>>6)&(eight?0x1e:0x1f)));
      unsigned char low=(unsigned char)((eight?0x80:0x40)|(frame&(eight?0x7f:0x3f)));
      if((frame&0x7f4)==0x494){
        /* Reserved commands cannot be emitted by the calculator, but the
           receiver still decodes all 2048 possible HP-IL frame values. */
        CHECK(inject(l,fd,high));CHECK(inject(l,fd,low));
      }else{
        send_frame(a,frame);CHECK(read_bytes(l,fd,data,2));
        CHECK(data[0]==high&&data[1]==low);CHECK(inject(l,fd,data[1]));
      }
      CHECK(np_hpil_read(a->sim,a->hpil_chip,2)==(frame&0xff));
      CHECK((np_hpil_read(a->sim,a->hpil_chip,1)&0xe0)==((frame>>3)&0xe0));
    }
  }
  CHECK(np_hpil_serial_ready(l));
  CHECK(inject(l,fd,0x0d));CHECK(np_hpil_serial_ready(l)); /* benign ACK */
  CHECK(inject(l,fd,0x01));CHECK(!np_hpil_serial_ready(l));CHECK(strstr(np_hpil_serial_status(l),"Invalid"));
  np_hpil_serial_close(l);close(fd);
  /* A stale close cannot unbind a newer transport. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,230400);CHECK(l);CHECK(handshake(l,fd));
  np_hpil_transport(a->hpil_chip,capture,NULL);unsigned saved=captured;
  np_hpil_serial_close(l);send_frame(a,0x623);CHECK(captured==saved+1);close(fd);
  /* Closing or polling an obsolete serial link must not send TDIS to a
     successor using the same POSIX tty, or restore its previous baud. */
  for(unsigned poll_first=0;poll_first<2;poll_first++){
    fd=peer(path,sizeof path);CHECK(fd>=0);
    l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);CHECK(handshake(l,fd));
    np_hpil_serial *next=np_hpil_serial_open(a->sim,a->hpil_chip,path,230400);CHECK(next);CHECK(handshake(next,fd));
    if(poll_first){np_hpil_serial_poll(l);CHECK(strstr(np_hpil_serial_status(l),"Transport replaced"));}
    np_hpil_serial_close(l);l=next;
    CHECK(!readable(fd, 10));
    CHECK(read(fd,data,sizeof data)<0&&(errno==EAGAIN||errno==EWOULDBLOCK));
    int settings=open(path,O_RDWR|O_NOCTTY);CHECK(settings>=0);
    struct termios current;CHECK(!tcgetattr(settings,&current));close(settings);
    CHECK(cfgetospeed(&current)==B230400);
    send_frame(a,0x623);CHECK(read_bytes(l,fd,data,2));CHECK(data[0]==0x38&&data[1]==0xa3);
    CHECK(inject(l,fd,data[1]));CHECK(np_hpil_serial_ready(l));
    np_hpil_serial_close(l);close(fd);
  }
  /* A prompt device reply already in the driver must survive a delayed
     owner-thread poll, for both CON acknowledgement and an IDY reply. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);
  CHECK(read_bytes(l,fd,data,2));
  unsigned char ack=0x16;CHECK(reply(fd,&ack,1));
  elapse(1200);
  np_hpil_serial_poll(l);CHECK(np_hpil_serial_ready(l));
  np_hpil_write(a->sim,a->hpil_chip,0,0x30);
  send_frame(a,0x623);CHECK(read_bytes(l,fd,data,2));
  CHECK(reply(fd,data,sizeof data));
  elapse(1200);np_hpil_serial_poll(l);
  CHECK(np_hpil_serial_ready(l));CHECK(np_hpil_read(a->sim,a->hpil_chip,2)==0x23);
  np_hpil_serial_close(l);close(fd);
  np_hpil_transport(a->hpil_chip,capture,NULL);
  /* Pending handshake timeout keeps the previous callback unchanged. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);
  CHECK(read_bytes(l,fd,data,2));
  elapse(1000);np_hpil_serial_poll(l);
  CHECK(strstr(np_hpil_serial_status(l),"timed out"));saved=captured;send_frame(a,0x623);CHECK(captured==saved+1);
  np_hpil_serial_close(l);close(fd);
  /* A mismatched CON acknowledgement never acquires the chip callback. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);
  CHECK(read_bytes(l,fd,data,2));CHECK(inject(l,fd,0x17));CHECK(!np_hpil_serial_ready(l));
  CHECK(strstr(np_hpil_serial_status(l),"Invalid PIL-Box handshake"));saved=captured;send_frame(a,0x623);CHECK(captured==saved+1);
  np_hpil_serial_close(l);close(fd);
  /* An unanswered IDY expires on the documented one-second deadline. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);CHECK(handshake(l,fd));
  send_frame(a,0x623);CHECK(read_bytes(l,fd,data,2));
#ifdef NP_SERIAL_TEST_IO
  elapse(999);np_hpil_serial_poll(l);CHECK(np_hpil_serial_ready(l));
  elapse(1);
#else
  elapse(1000);
#endif
  np_hpil_serial_poll(l);
  CHECK(!np_hpil_serial_ready(l));CHECK(strstr(np_hpil_serial_status(l),"frame timed out"));np_hpil_serial_close(l);close(fd);
#ifdef NP_SERIAL_TEST_IO
  /* A permanently blocked serial write also expires, without busy-waiting
     or accepting the half-transmitted frame as a completed transaction. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);CHECK(handshake(l,fd));
  unsigned blocked_before = blocked_writes;
  serial_write_mode = 2;send_frame(a,0x623);
  np_hpil_serial_poll(l);elapse(1000);np_hpil_serial_poll(l);
  serial_write_mode = 0;
  CHECK(blocked_writes > blocked_before);
  CHECK(!np_hpil_serial_ready(l));CHECK(strstr(np_hpil_serial_status(l),"frame timed out"));np_hpil_serial_close(l);close(fd);
#endif
  /* The calculator runs at 1x while frames pass to real
     devices: queued, in flight, or answered within the last half second. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);
  CHECK(!np_hpil_serial_active(l));CHECK(handshake(l,fd));CHECK(!np_hpil_serial_active(l));
  np_hpil_write(a->sim,a->hpil_chip,0,0x30);
  send_frame(a,0x623);CHECK(np_hpil_serial_active(l));CHECK(read_bytes(l,fd,data,2));CHECK(np_hpil_serial_active(l));
  CHECK(inject(l,fd,data[1]));CHECK(np_hpil_serial_active(l));
  elapse(500);np_hpil_serial_poll(l);
  CHECK(np_hpil_serial_ready(l));CHECK(!np_hpil_serial_active(l));
  np_hpil_serial_close(l);close(fd);CHECK(!np_hpil_serial_active(NULL));
  /* A peer closing its end disconnects promptly. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);CHECK(handshake(l,fd));
  close(fd);np_hpil_serial_poll(l);CHECK(!np_hpil_serial_ready(l));np_hpil_serial_close(l);
  /* Queue overflow is bounded and detaches the failing transport. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);CHECK(handshake(l,fd));
  for(unsigned i=0;i<2050;i++)send_frame(a,0x623);
  CHECK(!np_hpil_serial_ready(l));CHECK(strstr(np_hpil_serial_status(l),"queue full"));np_hpil_serial_close(l);close(fd);
  /* Calculator traffic cannot send a reserved interface mode command. */
  fd=peer(path,sizeof path);CHECK(fd>=0);l=np_hpil_serial_open(a->sim,a->hpil_chip,path,115200);CHECK(l);CHECK(handshake(l,fd));
  send_frame(a,0x494);CHECK(!np_hpil_serial_ready(l));CHECK(strstr(np_hpil_serial_status(l),"Reserved"));np_hpil_serial_close(l);close(fd);
  np_close(a);puts("PASS PIL-Box PTY handshake, all 11-bit values in both formats, fragmentation, deadlines, disconnect and bounded queues");return 0;
}
#endif
