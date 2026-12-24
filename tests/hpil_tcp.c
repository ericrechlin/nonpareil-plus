/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "hpil_tcp.h"
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock;
#define BAD INVALID_SOCKET
#define CLOSE closesocket
static void delay(void) { Sleep(1); }
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <time.h>
typedef int sock;
#define BAD (-1)
#define CLOSE close
static void delay(void) {
  struct timespec t = {0, 1000000};
  nanosleep(&t, NULL);
}
#endif
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "HPIL TCP line %d: %s\n", __LINE__, #x);                 \
      return 1;                                                                \
    }                                                                          \
  } while (0)
int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
#ifdef _WIN32
  WSADATA data;
  CHECK(!WSAStartup(MAKEWORD(2, 2), &data));
#endif
  sock listener = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(listener != BAD);
  struct sockaddr_in address = {0};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(!bind(listener, (struct sockaddr *)&address, sizeof address));
  CHECK(!listen(listener, 1));
#ifdef _WIN32
  int length = sizeof address;
#else
  socklen_t length = sizeof address;
#endif
  CHECK(!getsockname(listener, (struct sockaddr *)&address, &length));
  np_app *a = np_open(argv[1]);
  CHECK(a);
  CHECK(np_module_load(a, argv[2]));
  CHECK(a->hpil_chip);
  np_hpil_tcp *l = np_hpil_tcp_open(a->sim, a->hpil_chip, "127.0.0.1",
                                    ntohs(address.sin_port), 0);
  CHECK(l);
  a->hpil_link = l;
  sock outgoing = accept(listener, NULL, NULL);
  CHECK(outgoing != BAD);
  address.sin_port = htons(np_hpil_tcp_port(l));
  /* A connection from an address other than the configured peer is closed. */
  sock stranger = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(stranger != BAD);
  struct sockaddr_in other = {0};
  other.sin_family = AF_INET;
  other.sin_addr.s_addr = htonl(0x7f000002);
  CHECK(!bind(stranger, (struct sockaddr *)&other, sizeof other));
  CHECK(!connect(stranger, (struct sockaddr *)&address, sizeof address));
  for (unsigned i = 0; i < 10; i++) {
    np_hpil_tcp_poll(l);
    delay();
  }
  unsigned char probe;
  fd_set closed;
  FD_ZERO(&closed);
  FD_SET(stranger, &closed);
  struct timeval wait = {2, 0};
  CHECK(select((int)stranger + 1, &closed, NULL, NULL, &wait) > 0);
  CHECK(recv(stranger, (void *)&probe, 1, 0) <= 0);
  CLOSE(stranger);
  sock back = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(back != BAD);
  CHECK(!connect(back, (struct sockaddr *)&address, sizeof address));
  for (unsigned i = 0; i < 10; i++) {
    np_hpil_tcp_poll(l);
    delay();
  }
  np_hpil_write(a->sim, a->hpil_chip, 0, 1);
  np_hpil_write(a->sim, a->hpil_chip, 1, 0xc1);
  np_hpil_write(a->sim, a->hpil_chip, 2, 0x23);
  np_hpil_tcp_poll(l);
  fd_set ready;
  FD_ZERO(&ready);
  FD_SET(outgoing, &ready);
  struct timeval timeout = {2, 0};
  CHECK(select((int)outgoing + 1, &ready, NULL, NULL, &timeout) > 0);
  unsigned char bytes[2] = {0};
  CHECK(recv(outgoing, (void *)bytes, 2, MSG_WAITALL) == 2);
  CHECK(bytes[0] == 6 && bytes[1] == 0x23);
  CHECK(send(back, (const void *)bytes, 1, 0) == 1);
  np_hpil_tcp_poll(l);
  CHECK(send(back, (const void *)(bytes + 1), 1, 0) == 1);
  for (unsigned i = 0; i < 500 && !(np_hpil_read(a->sim, a->hpil_chip, 1) & 1);
       i++) {
    np_hpil_tcp_poll(l);
    delay();
  }
  CHECK(np_hpil_read(a->sim, a->hpil_chip, 1) & 1);
  bytes[0] = bytes[1] = 0xff;
  CHECK(send(back, (const void *)bytes, 2, 0) == 2);
  for (unsigned i = 0; i < 500 && !strstr(np_hpil_tcp_status(l), "Invalid");
       i++) {
    np_hpil_tcp_poll(l);
    delay();
  }
  CHECK(strstr(np_hpil_tcp_status(l), "Invalid"));
  CLOSE(back);
  CLOSE(outgoing);
  CLOSE(listener);
  np_close(a);
#ifdef _WIN32
  WSACleanup();
#endif
  return 0;
}
