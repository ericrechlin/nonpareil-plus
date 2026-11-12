/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "infrared.h"
#include "infrared_udp.h"
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "state_io.h"
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock;
#define BAD INVALID_SOCKET
#define CLOSE closesocket
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <unistd.h>
typedef int sock;
#define BAD (-1)
#define CLOSE close
#endif
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "IR line %d: %s\n", __LINE__, #x);                       \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static unsigned count;
static uint8_t sent[4096];
static void output(void *ref, uint8_t value) {
  if (count < sizeof sent)
    sent[count] = value;
  count++;
}
static void command(sim_t *sim, unsigned reg, unsigned cmd, unsigned value) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  memset(n->c, 0, sizeof n->c);
  n->c[0] = value & 15;
  n->c[1] = (value >> 4) & 15;
  n->op_fcn[0x264](sim, 0x264);
  n->selpf_fcn[9](sim, (reg << 6) | 0x38 | (cmd << 1) | 1);
  n->inst_state = inst_normal;
}
static void physical(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 5000);
}
static void press(np_app *a, int k) {
  np_key(a, k, true);
  sim_advance(a->sim, 1000);
  np_key(a, k, false);

}
int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  CHECK(np_module_load(a, argv[2]));
  nut_reg_t *n = get_chip_data(a->sim->first_chip);
  CHECK(n->blinky_chip);
  CHECK(!np_module_load(a, argv[2]));
  np_infrared_transport(n->blinky_chip, output, NULL);
  command(a->sim, 2, 2, 0);
  command(a->sim, 4, 2, 0);
  command(a->sim, 11, 0, 'A');
  for (unsigned i = 0; i < 80; i++)
    sim_event(a->sim, n->blinky_chip, event_cycle, 0, 0, NULL);
  CHECK(count == 1 && sent[0] == 'A');
  command(a->sim, 10, 0, 1);
  for (unsigned i = 0; i < 75; i++)
    sim_event(a->sim, n->blinky_chip, event_cycle, 0, 0, NULL);
  CHECK(n->ext_flag[12]);
  n->op_fcn[0x24](a->sim, 0x24);
  CHECK(!n->ext_flag[12]);
  n->op_fcn[0x264](a->sim, 0x264);
  CHECK(n->ext_flag[12]);
  n->inst_state = inst_normal;
  command(a->sim, 8, 2, 0);
  CHECK(!n->ext_flag[12]);
  command(a->sim, 4, 2, 0);
  memset(n->c, 3, sizeof n->c);
  n->ram_write_fn[0x21](n, 0x21, &n->c);
  CHECK(n->ram[0x21][0] == 3);
  command(a->sim, 5, 2, 0);
  memset(n->c, 4, sizeof n->c);
  n->ram_write_fn[0x21](n, 0x21, &n->c);
  CHECK(n->ram[0x21][0] == 3);
  CHECK(np_state_save(a, "infrared-test.nst"));
  CHECK(np_state_restore(a, "infrared-test.nst"));
  remove("infrared-test.nst");
  n = get_chip_data(a->sim->first_chip);
  CHECK(n->blinky_chip && n->ram[0x21][0] == 3);
  sim_reset(a->sim);
  np_infrared_transport(n->blinky_chip, output, NULL);
  sim_advance(a->sim, 100000);
  if (!n->awake && !n->display_enable)
    physical(a, 1);
  press(a, 8);
  physical(a, 32);
  physical(a, 4);
  for (const char *p = "testp"; *p; p++)
    press(a, *p);
  physical(a, 4);
  sim_advance(a->sim, 1000000);
  CHECK((a->display[0] & 0x3fff) == 0x3f);
  CHECK((a->display[1] & 0x3fff) == 0x1470);
  press(a, 8);
  press(a, '2');
  press(a, 13);
  press(a, '3');
  press(a, '+');
  count = 0;
  physical(a, 32);
  physical(a, 4);
  for (const char *p = "prx"; *p; p++)
    press(a, *p);
  physical(a, 4);
  sim_advance(a->sim, 1000000);
  CHECK(count == 25);
  CHECK(!memcmp(sent, "           5.0000    ***\n", 25));

#ifdef _WIN32
  WSADATA wsa;
  CHECK(!WSAStartup(MAKEWORD(2, 2), &wsa));
#endif
  sock receiver = socket(AF_INET, SOCK_DGRAM, 0);
  CHECK(receiver != BAD);
  struct sockaddr_in address = {0};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(!bind(receiver, (struct sockaddr *)&address, sizeof address));
#ifdef _WIN32
  int length = sizeof address;
#else
  socklen_t length = sizeof address;
#endif
  CHECK(!getsockname(receiver, (struct sockaddr *)&address, &length));
  CHECK(!np_infrared_udp_open(n->blinky_chip, "invalid", 5025));
  CHECK(!np_infrared_udp_open(n->blinky_chip, "127.0.0.1", 65536));
  a->infrared_link = np_infrared_udp_open(n->blinky_chip, "127.0.0.1",
                                          ntohs(address.sin_port));
  CHECK(a->infrared_link);
  command(a->sim, 2, 2, 0);
  command(a->sim, 11, 0, 0x55);
  for (unsigned i = 0; i < 80; i++)
    sim_event(a->sim, n->blinky_chip, event_cycle, 0, 0, NULL);
  fd_set ready;
  FD_ZERO(&ready);
  FD_SET(receiver, &ready);
  struct timeval timeout = {2, 0};
  CHECK(select((int)receiver + 1, &ready, NULL, NULL, &timeout) > 0);
  uint8_t received[2];
  CHECK(recv(receiver, (void *)received, sizeof received, 0) == 1);
  CHECK(received[0] == 0x55);
  CHECK(strstr(np_infrared_udp_status(a->infrared_link),
               "sent 1 bytes, 0 send failures"));
  CLOSE(receiver);
  np_close(a);
#ifdef _WIN32
  WSACleanup();
#endif
  return 0;
}
