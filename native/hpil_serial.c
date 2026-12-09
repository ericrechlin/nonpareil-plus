/* SPDX-License-Identifier: GPL-3.0-only
 * PIL-Box controller transport. Byte protocol verified against Jean-Francois
 * Garnier / Christoph Giesselink ILCtrl 1.20, Pilbox.cpp (CON command and
 * 7-/8-bit packing). This implementation uses bounded owner-thread polling,
 * not the reference application's blocking transaction loop.
 */
#include "hpil_serial.h"
#include "trace.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#endif
#define QUEUE_FRAMES 2048
#define HANDSHAKE_MS 1000
#define FRAME_MS 10000
static unsigned frame_timeout(uint16_t frame) {
  return frame >= 0x600 ? 1000 : (frame >= 0x400 && frame < 0x500) ? 3000 : FRAME_MS;
}
struct np_hpil_serial {
  sim_t *sim;
  chip_t *chip;
  bool ready, attached, failed, handshake, waiting, eight_bit;
  uint16_t frames[QUEUE_FRAMES];
  size_t head, count;
  unsigned char tx[2], high;
  unsigned tx_at, tx_size;
  uint64_t deadline, sent, received, traffic;
  char status[192];
#ifdef _WIN32
  HANDLE port;
  DCB previous_dcb;
  COMMTIMEOUTS previous_timeouts;
  bool saved;
#else
  int port;
  struct termios previous;
  bool saved;
  int previous_modem;
  bool saved_modem;
#endif
};
static uint64_t now_ms(void) {
#ifdef _WIN32
  return GetTickCount64();
#else
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t))return 0;
  return (uint64_t)t.tv_sec * 1000 + (unsigned)t.tv_nsec / 1000000;
#endif
}
static void describe(np_hpil_serial *l, const char *message) {
  snprintf(l->status,sizeof l->status,"%s; sent %llu, received %llu; queued %u",
           message,(unsigned long long)l->sent,(unsigned long long)l->received,
           (unsigned)l->count);
}
static bool port_valid(np_hpil_serial *l) {
#ifdef _WIN32
  return l->port!=INVALID_HANDLE_VALUE;
#else
  return l->port>=0;
#endif
}
static void port_close(np_hpil_serial *l,bool restore) {
  if(!port_valid(l))return;
#ifdef _WIN32
  if(restore&&l->saved){SetCommState(l->port,&l->previous_dcb);SetCommTimeouts(l->port,&l->previous_timeouts);}
  CloseHandle(l->port);l->port=INVALID_HANDLE_VALUE;
#else
  if(restore&&l->saved)tcsetattr(l->port,TCSANOW,&l->previous);
#ifdef TIOCMSET
  if(restore&&l->saved_modem)ioctl(l->port,TIOCMSET,&l->previous_modem);
#endif
  close(l->port);l->port=-1;
#endif
}
static int port_write(np_hpil_serial *l,const unsigned char *data,unsigned size) {
#ifdef _WIN32
  DWORD n=0;
  if(!WriteFile(l->port,data,size,&n,NULL))return -1;
  return (int)n;
#else
  ssize_t n=write(l->port,data,size);
  if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return 0;
  return (int)n;
#endif
}
static int port_read(np_hpil_serial *l,unsigned char *data,unsigned size) {
#ifdef _WIN32
  DWORD errors=0,n=0;COMSTAT stat;
  if(!ClearCommError(l->port,&errors,&stat)||errors)return -1;
  if(!ReadFile(l->port,data,size,&n,NULL))return -1;
  return (int)n;
#else
  struct pollfd event={l->port,POLLIN,0};
  int ready=poll(&event,1,0);
  if(ready<0)return errno==EINTR?0:-1;
  if(event.revents&(POLLERR|POLLHUP|POLLNVAL))return -1;
  if(!ready||!(event.revents&POLLIN))return 0;
  ssize_t n=read(l->port,data,size);
  if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return 0;
  return n>0?(int)n:-1;
#endif
}
static bool enqueue(void *ref,uint16_t frame);
static void fail(np_hpil_serial *l,const char *message) {
  bool owned=l->attached&&np_hpil_transport_owned(l->chip,enqueue,l);
  bool replaced=l->attached&&!owned;
  if(owned)np_hpil_transport(l->chip,NULL,NULL);
  l->attached=false;l->ready=false;l->failed=true;l->count=0;
  l->tx_at=l->tx_size=0;l->waiting=false;
  /* A successor may have opened the same POSIX tty with new settings. */
  port_close(l,!replaced);describe(l,message);
}
static bool enqueue(void *ref,uint16_t frame) {
  np_hpil_serial *l=ref;
  if(!l->ready||l->failed)return false;
  if(frame>0x7ff){fail(l,"Invalid HP-IL frame; disconnected");return false;}
  /* Reserved PIL-Box commands control the interface, not the physical loop.
     Calculator traffic must never change the interface's operating mode. */
  if((frame&0x7f4)==0x494){fail(l,"Reserved PIL-Box command; disconnected");return false;}
  if(l->count==QUEUE_FRAMES){fail(l,"Output queue full; disconnected");return false;}
  l->frames[(l->head+l->count)%QUEUE_FRAMES]=frame;l->count++;
  return true;
}
static bool port_open(np_hpil_serial *l,const char *path,unsigned baud) {
#ifdef _WIN32
  const char *name=path;
  if(!strncmp(name,"\\\\.\\",4))name+=4;
  if(_strnicmp(name,"COM",3)||name[3]<'1'||name[3]>'9')return false;
  for(const char *p=name+3;*p;p++)if(*p<'0'||*p>'9')return false;
  char device[64];if(strlen(name)>sizeof device-5)return false;
  snprintf(device,sizeof device,"\\\\.\\%s",name);
  l->port=CreateFileA(device,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
  if(!port_valid(l))return false;
  l->previous_dcb.DCBlength=sizeof l->previous_dcb;
  if(!GetCommState(l->port,&l->previous_dcb)||!GetCommTimeouts(l->port,&l->previous_timeouts))return false;
  l->saved=true;
  DCB dcb={0};dcb.DCBlength=sizeof dcb;dcb.BaudRate=baud;dcb.fBinary=TRUE;
  dcb.fDtrControl=DTR_CONTROL_ENABLE;dcb.fRtsControl=RTS_CONTROL_DISABLE;
  dcb.ByteSize=8;dcb.Parity=NOPARITY;dcb.StopBits=ONESTOPBIT;
  /* Reads return currently available bytes immediately; a partial write may
     wait up to its configured 1 ms timeout. No pending-buffer lifetime. */
  COMMTIMEOUTS timeout={MAXDWORD,0,0,0,1};
  return SetCommState(l->port,&dcb)&&SetCommTimeouts(l->port,&timeout)&&PurgeComm(l->port,PURGE_RXCLEAR|PURGE_TXCLEAR);
#else
  l->port=open(path,O_RDWR|O_NOCTTY|O_NONBLOCK);
  if(l->port<0)return false;
  if(tcgetattr(l->port,&l->previous))return false;
  l->saved=true;
  struct termios t=l->previous;
  t.c_iflag=0;t.c_oflag=0;t.c_lflag=0;
  t.c_cflag=CS8|CREAD|CLOCAL;
  t.c_cc[VMIN]=0;t.c_cc[VTIME]=0;
  speed_t speed=baud==115200?B115200:B230400;
  if(cfsetispeed(&t,speed)||cfsetospeed(&t,speed)||tcsetattr(l->port,TCSANOW,&t)||tcflush(l->port,TCIOFLUSH))return false;
#if defined(TIOCMGET) && defined(TIOCMBIS)
  if(!ioctl(l->port,TIOCMGET,&l->previous_modem)){
    l->saved_modem=true;
    int dtr=TIOCM_DTR;
    if(ioctl(l->port,TIOCMBIS,&dtr))return false;
  }else if(errno!=ENOTTY&&errno!=EINVAL)return false;
#endif
  return true;
#endif
}
np_hpil_serial *np_hpil_serial_open(sim_t *sim,chip_t *chip,const char *device,unsigned baud) {
  if(!sim||!chip||!device||!*device||(baud!=115200&&baud!=230400))return NULL;
  bool found=false;
  for(chip_t *c=sim_get_next_chip(sim,NULL);c;c=sim_get_next_chip(sim,c))
    if(c==chip&&sim_get_chip_info(sim,c)->type==CHIP_GRAPENUTS)found=true;
  if(!found)return NULL;
  np_hpil_serial *l=calloc(1,sizeof *l);if(!l)return NULL;
  l->sim=sim;l->chip=chip;l->eight_bit=true;
#ifdef _WIN32
  l->port=INVALID_HANDLE_VALUE;
#else
  l->port=-1;
#endif
  if(!port_open(l,device,baud)){port_close(l,true);free(l);return NULL;}
  /* CON (0x496), 8-bit format: high=0x32, low=0x96. */
  l->tx[0]=0x32;l->tx[1]=0x96;l->tx_size=2;
  l->handshake=true;l->deadline=now_ms()+HANDSHAKE_MS;
  describe(l,"Waiting for PIL-Box controller acknowledgement");return l;
}
void np_hpil_serial_poll(np_hpil_serial *l) {
  if(!l||l->failed)return;
  if(l->attached&&!np_hpil_transport_owned(l->chip,enqueue,l)){
    fail(l,"Transport replaced; disconnected");return;
  }
  uint64_t now=now_ms();
  /* Unsent bytes retain a strict write deadline. For a completed write,
     inspect buffered replies before deciding the device timed out: the
     owner thread may have been delayed while the device replied on time. */
  if(l->tx_size&&now>=l->deadline){
    fail(l,l->handshake?"PIL-Box handshake timed out; disconnected":"PIL-Box frame timed out; disconnected");return;
  }
  if(l->ready&&!l->waiting&&!l->tx_size&&l->count){
    uint16_t frame=l->frames[l->head];
    l->tx[0]=(unsigned char)(0x20|((frame>>6)&(l->eight_bit?0x1e:0x1f)));
    l->tx[1]=(unsigned char)((l->eight_bit?0x80:0x40)|(frame&(l->eight_bit?0x7f:0x3f)));
    l->tx_at=0;l->tx_size=2;l->deadline=now+frame_timeout(frame);
  }
  if(l->tx_size){
    int n=port_write(l,l->tx+l->tx_at,l->tx_size-l->tx_at);
    if(n<0){fail(l,"Serial write failed; disconnected");return;}
    l->tx_at+=(unsigned)n;
    if(l->tx_at==l->tx_size){
      l->high=l->tx[0];l->tx_at=l->tx_size=0;
      if(!l->handshake){
        np_trace_frame(l->sim,false,l->frames[l->head]);
        l->head=(l->head+1)%QUEUE_FRAMES;l->count--;l->sent++;l->waiting=true;l->traffic=now;
      }
    }
  }
  /* Do not interpret a low-only reply until the whole outgoing frame has
     updated the shared high-byte cache, including after a partial write. */
  if(l->tx_size)return;
  unsigned char bytes[128];int n=port_read(l,bytes,sizeof bytes);
  if(n<0){fail(l,"Serial read failed; disconnected");return;}
  for(int i=0;i<n&&!l->failed;i++){
    unsigned char byte=bytes[i];
    if(l->handshake){
      if(l->tx_size||(byte&0x3f)!=0x16){fail(l,"Invalid PIL-Box handshake; disconnected");return;}
      l->handshake=false;l->ready=true;np_hpil_transport(l->chip,enqueue,l);l->attached=true;continue;
    }
    if((byte&0xc0)==0){
      if(byte&0x20)l->high=byte;
      else if(byte!=0x0d){fail(l,"Invalid PIL-Box control byte; disconnected");return;}
      continue;
    }
    l->eight_bit=(byte&0x80)!=0;
    uint16_t frame=(uint16_t)(((l->high&(l->eight_bit?0x1e:0x1f))<<6)|(byte&(l->eight_bit?0x7f:0x3f)));
    l->waiting=false;l->received++;l->traffic=now;
    np_trace_frame(l->sim,true,frame);np_hpil_receive(l->sim,l->chip,frame);
  }
  if(!l->failed&&(l->handshake||l->waiting)&&now>=l->deadline){
    fail(l,l->handshake?"PIL-Box handshake timed out; disconnected":"PIL-Box frame timed out; disconnected");return;
  }
  if(l->ready)describe(l,"Connected to PIL-Box (controller)");
}
void np_hpil_serial_close(np_hpil_serial *l) {
  if(!l)return;
  bool owned=l->attached&&np_hpil_transport_owned(l->chip,enqueue,l);
  bool replaced=l->attached&&!owned;
  if(owned)np_hpil_transport(l->chip,NULL,NULL);
  if(port_valid(l)&&!replaced){
    /* Best effort TDIS; close never waits for a device acknowledgement.
       A stale link must not disable a successor on the same physical tty. */
    const unsigned char stop[2]={0x32,0x94};(void)port_write(l,stop,2);
  }
  port_close(l,!replaced);free(l);
}
const char *np_hpil_serial_status(const np_hpil_serial *l) {
  return l?l->status:"Disconnected (local closed loop)";
}
bool np_hpil_serial_ready(const np_hpil_serial *l){return l&&l->ready&&!l->failed;}
bool np_hpil_serial_active(const np_hpil_serial *l){
  return np_hpil_serial_ready(l)&&(l->count||l->waiting||l->tx_size||(l->traffic&&now_ms()-l->traffic<500));
}
