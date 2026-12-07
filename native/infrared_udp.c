/* SPDX-License-Identifier: GPL-3.0-only
 * V41-compatible printer transport: one output byte per UDP datagram.
 */
#include "infrared_udp.h"
#include "helios.h"
#include <stdlib.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define BAD INVALID_SOCKET
#define CLOSE closesocket
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
typedef int socket_t;
#define BAD (-1)
#define CLOSE close
#endif
struct np_infrared_udp {
  socket_t socket;
  chip_t *chip;
  bool thermal;
  struct sockaddr_in peer;
  unsigned sent, failed;
  char status[120];
};
static void send_byte(void *ref, uint8_t value) {
  np_infrared_udp *l = ref;
  if (sendto(l->socket, (const void *)&value, 1, 0, (struct sockaddr *)&l->peer,
             sizeof l->peer) == 1)
    l->sent++;
  else
    l->failed++;
}
static np_infrared_udp *open_link(chip_t *chip, const char *peer,
                                   unsigned port, bool thermal) {
  if (!chip || !peer || !port || port > 65535) return NULL;
  chip_type_t type=sim_get_chip_info(NULL,chip)->type;
  if (thermal ? type!=CHIP_HELIOS : type!=CHIP_BLINKY && type!=CHIP_PANAMATIK)
    return NULL;
#ifdef _WIN32
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa))
    return NULL;
#endif
  np_infrared_udp *l = calloc(1, sizeof *l);
  if (!l) {
#ifdef _WIN32
    WSACleanup();
#endif
    return NULL;
  }
  l->socket = BAD;
  l->peer.sin_family = AF_INET;
  l->peer.sin_port = htons((uint16_t)port);
  if (inet_pton(AF_INET, peer, &l->peer.sin_addr) != 1)
    goto error;
  l->socket = socket(AF_INET, SOCK_DGRAM, 0);
  if (l->socket == BAD)
    goto error;
#ifdef _WIN32
  u_long nonblock = 1;
  if (ioctlsocket(l->socket, FIONBIO, &nonblock))
    goto error;
#else
  int flags = fcntl(l->socket, F_GETFL);
  if (flags < 0 || fcntl(l->socket, F_SETFL, flags | O_NONBLOCK) < 0)
    goto error;
#endif
  l->thermal = thermal;
  if (thermal) {
    if (!helios_transport(chip, send_byte, l))
      goto error;
  } else {
    np_infrared_transport(chip, send_byte, l);
  }
  l->chip = chip;
  return l;
error:
  np_infrared_udp_close(l);
  return NULL;
}
np_infrared_udp *np_infrared_udp_open(chip_t *chip, const char *peer,
                                      unsigned port) {
  return open_link(chip, peer, port, false);
}
np_infrared_udp *np_thermal_udp_open(chip_t *chip, const char *peer,
                                    unsigned port) {
  return open_link(chip, peer, port, true);
}
void np_infrared_udp_close(np_infrared_udp *l) {
  if (!l)
    return;
  if (l->chip) {
    if (l->thermal) {
      if (helios_transport_owned(l->chip, send_byte, l))
        helios_transport(l->chip, NULL, NULL);
    }
    else
      np_infrared_transport(l->chip, NULL, NULL);
  }
  if (l->socket != BAD)
    CLOSE(l->socket);
  free(l);
#ifdef _WIN32
  WSACleanup();
#endif
}
const char *np_infrared_udp_status(np_infrared_udp *l) {
  if (!l)
    return "Disconnected";
  snprintf(l->status, sizeof l->status,
           "UDP active; sent %u bytes, %u send failures", l->sent, l->failed);
  return l->status;
}
