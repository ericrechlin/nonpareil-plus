/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "infrared_udp.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "helios.h"
#include "printer.h"
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET test_socket;
#define BAD_SOCKET INVALID_SOCKET
#define CLOSE_SOCKET closesocket
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <unistd.h>
typedef int test_socket;
#define BAD_SOCKET (-1)
#define CLOSE_SOCKET close
#endif
#define CHECK(x) do { if (!(x)) { \
  fprintf(stderr,"thermal UDP line %d: %s\n",__LINE__,#x); goto failed; \
} } while (0)
static void print_byte(sim_t *sim, uint8_t value) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  n->c[0] = value & 15;
  n->c[1] = value >> 4;
  n->selpf_fcn[HELIOS_NPIC_PERTCT_ADDR](sim, 0x007);
}
static int readable(test_socket receiver, unsigned ms) {
  fd_set ready; FD_ZERO(&ready); FD_SET(receiver,&ready);
  struct timeval timeout = {(long)(ms / 1000), (long)(ms % 1000) * 1000};
  return select((int)receiver + 1,&ready,NULL,NULL,&timeout);
}
static int receive_byte(test_socket receiver, uint8_t *byte) {
  uint8_t buffer[2];
  if (readable(receiver, 1000) != 1) return -1;
  int n = recv(receiver,(void *)buffer,sizeof buffer,0);
  if (n == 1) *byte = buffer[0];
  return n;
}
static void physical(np_app *a, int key) {
  sim_key(a->sim,key,true); sim_advance(a->sim,1000);
  sim_key(a->sim,key,false); sim_advance(a->sim,5000);
}
static void key(np_app *a, int keycode) {
  np_key(a,keycode,true); sim_advance(a->sim,1000);
  np_key(a,keycode,false); sim_advance(a->sim,5000);
}
int main(int argc,char **argv) {
  if (argc != 3) return 2;
  np_app *a = NULL;
  np_infrared_udp *link = NULL;
  test_socket receiver = BAD_SOCKET;
  bool sockets = false;
#ifdef _WIN32
  WSADATA wsa;
  CHECK(!WSAStartup(MAKEWORD(2,2),&wsa)); sockets = true;
#endif
  a = np_open(argv[1]); CHECK(a);
  CHECK(np_printer_mode(a,-1)==-1);
  CHECK(np_module_load(a,argv[2]));
  nut_reg_t *n = get_chip_data(a->sim->first_chip);
  CHECK(n->helios_chip && a->printer_chip == n->helios_chip);
  receiver = socket(AF_INET,SOCK_DGRAM,0); CHECK(receiver != BAD_SOCKET);
  struct sockaddr_in address = {0};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(!bind(receiver,(struct sockaddr *)&address,sizeof address));
#ifdef _WIN32
  int size = sizeof address;
#else
  socklen_t size = sizeof address;
#endif
  CHECK(!getsockname(receiver,(struct sockaddr *)&address,&size));
  unsigned port = ntohs(address.sin_port);
  CHECK(!np_thermal_udp_open(NULL,"127.0.0.1",port));
  CHECK(!np_thermal_udp_open(a->sim->first_chip,"127.0.0.1",port));
  CHECK(!np_thermal_udp_open(n->helios_chip,"invalid",port));
  CHECK(!np_thermal_udp_open(n->helios_chip,NULL,port));
  CHECK(!np_thermal_udp_open(n->helios_chip,"127.0.0.1",0));
  CHECK(!np_thermal_udp_open(n->helios_chip,"127.0.0.1",65536));
  link = np_thermal_udp_open(n->helios_chip,"127.0.0.1",port); CHECK(link);
  CHECK(!np_thermal_udp_open(n->helios_chip,"127.0.0.1",port));
  CHECK(!np_infrared_udp_open(n->helios_chip,"127.0.0.1",port));
  const uint8_t raw[] = {0xd0,'A',0x00,0xe8,0xfe,0xff};
  for (unsigned i=0;i<sizeof raw;i++) print_byte(a->sim,raw[i]);
  for (unsigned i=0;i<sizeof raw;i++) {
    uint8_t byte;
    CHECK(receive_byte(receiver,&byte) == 1 && byte == raw[i]);
  }
  CHECK(strstr(np_infrared_udp_status(link),"sent 6 bytes, 0 send failures"));
  CHECK(a->paper_lines > 0);
  bool dots = false;
  for (unsigned i=0;i<a->paper_lines*NP_PAPER_WIDTH;i++) dots |= a->paper[i] != 0;
  CHECK(dots); /* External delivery does not suppress internal paper. */
  np_infrared_udp_close(link); link = NULL;
  unsigned lines = a->paper_lines;
  print_byte(a->sim,'Z'); print_byte(a->sim,0xe0);
  CHECK(readable(receiver,100) == 0);
  CHECK(a->paper_lines > lines);
  CHECK(!strcmp(np_infrared_udp_status(NULL),"Disconnected"));

  /* Invalid debugger/snapshot counts reject; even direct core writes must
     not let malformed buffer state read or move beyond the printer RAM. */
  int count_reg=sim_find_register(a->sim,n->helios_chip,"count");
  CHECK(count_reg>=0);
  CHECK(np_register_value_valid(a->sim,n->helios_chip,"count",43));
  for(unsigned bad=44;bad<=255;bad+=211){
    uint64_t invalid=bad,actual=255;
    CHECK(!np_register_value_valid(a->sim,n->helios_chip,"count",invalid));
    CHECK(sim_write_register(a->sim,n->helios_chip,count_reg,0,&invalid));
    print_byte(a->sim,0xe0);
    CHECK(sim_read_register(a->sim,n->helios_chip,count_reg,0,&actual));
    CHECK(actual==0);
  }

  /* A buffered width command must survive automatic multi-line draining. */
  print_byte(a->sim,0xd4);
  for(unsigned i=0;i<42;i++)print_byte(a->sim,'A');
  uint64_t remaining=0;
  CHECK(sim_read_register(a->sim,n->helios_chip,count_reg,0,&remaining));
  CHECK(remaining==30);
  print_byte(a->sim,0xe0);
  CHECK(sim_read_register(a->sim,n->helios_chip,count_reg,0,&remaining));
  CHECK(remaining==18);
  print_byte(a->sim,0xe0);print_byte(a->sim,0xe0);
  print_byte(a->sim,0xd0);print_byte(a->sim,0xe0);

  /* The transport does not replace Helios's physical mode switch with
   * V41's user-flag-derived printer mode. */
  CHECK(np_printer_mode(a,PRINTER_MODE_TRACE)==PRINTER_MODE_TRACE);
  CHECK(np_printer_mode(a,3)==-1);
  CHECK(np_printer_mode(a,-2)==-1);
  CHECK(np_printer_mode(a,-1)==PRINTER_MODE_TRACE);
  n->selpf_fcn[HELIOS_NPIC_PERTCT_ADDR](a->sim,0x03a);
  CHECK((n->c[13] & 0xc) == 0x8);
  CHECK(np_printer_mode(a,PRINTER_MODE_NORM)==PRINTER_MODE_NORM);
  n->selpf_fcn[HELIOS_NPIC_PERTCT_ADDR](a->sim,0x03a);
  CHECK((n->c[13] & 0xc) == 0x4);
  sim_reset(a->sim);
  np_paper_clear(a);
  sim_advance(a->sim,100000);
  if (!n->awake && !n->display_enable) physical(a,1);
  key(a,8); key(a,'2'); key(a,13); key(a,'3'); key(a,'+');
  char memory[65536]; np_memory_debug(a,memory,sizeof memory);
  CHECK(strstr(memory,"X  5.000000000e+00"));
  link = np_thermal_udp_open(n->helios_chip,"127.0.0.1",port); CHECK(link);
  physical(a,32); physical(a,4);
  for (const char *p="prx";*p;p++) key(a,*p);
  physical(a,4); sim_advance(a->sim,500000);
  uint8_t output[256]; unsigned count = 0;
  while (readable(receiver,100) == 1) {
    CHECK(count < sizeof output);
    CHECK(receive_byte(receiver,&output[count]) == 1); count++;
  }
  fprintf(stderr,"ROM PRX bytes (%u):",count);
  for (unsigned i=0;i<count;i++) fprintf(stderr," %02X",output[i]);
  fputc('\n',stderr);
  const uint8_t expected[] = {0xe0,0x20,'5','.', '0','0','0','0',
                              0xa4,'*','*','*',0xe8};
  CHECK(count == sizeof expected && !memcmp(output,expected,sizeof expected));
  CHECK(a->paper_lines > 0);
  np_infrared_udp_close(link); link = NULL;
  print_byte(a->sim,'X'); print_byte(a->sim,0xe0);
  CHECK(readable(receiver,100) == 0);
  /* Application state replacement must detach before destroying Helios;
   * transport callbacks are deliberately not serialized. */
  a->thermal_link = np_thermal_udp_open(n->helios_chip,"127.0.0.1",port);
  CHECK(a->thermal_link);
  CHECK(np_printer_mode(a,PRINTER_MODE_TRACE)==PRINTER_MODE_TRACE);
  CHECK(np_state_save(a,"thermal-udp-test.nst"));
  CHECK(np_state_restore(a,"thermal-udp-test.nst"));
  remove("thermal-udp-test.nst");
  CHECK(np_printer_mode(a,-1)==PRINTER_MODE_TRACE);
  CHECK(!a->thermal_link);
  n = get_chip_data(a->sim->first_chip);
  CHECK(n->helios_chip);
  print_byte(a->sim,'R'); print_byte(a->sim,0xe0);
  CHECK(readable(receiver,100) == 0);
  /* np_close owns a newly reattached link too. ASAN checks callback lifetime. */
  a->thermal_link = np_thermal_udp_open(n->helios_chip,"127.0.0.1",port);
  CHECK(a->thermal_link);
  CLOSE_SOCKET(receiver); receiver = BAD_SOCKET;
  np_close(a);
#ifdef _WIN32
  if (sockets) WSACleanup();
#else
  (void)sockets;
#endif
  puts("PASS thermal UDP raw NPIC bytes, ROM PRX, internal paper and detach");
  return 0;
failed:
  np_infrared_udp_close(link);
  if (receiver != BAD_SOCKET) CLOSE_SOCKET(receiver);
  np_close(a);
#ifdef _WIN32
  if (sockets) WSACleanup();
#endif
  return 1;
}
