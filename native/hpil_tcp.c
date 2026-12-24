/* SPDX-License-Identifier: GPL-2.0-or-later
 * Virtual HP-IL: two TCP connections carrying big-endian 16-bit frames.
 * All socket operations run nonblocking on the simulation owner's thread.
 */
#include "hpil_tcp.h"
#include "trace.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define BAD INVALID_SOCKET
#define CLOSE closesocket
static bool would_block(void) {
  int e = WSAGetLastError();
  return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY;
}
static bool nonblock(socket_t s) {
  u_long value = 1;
  return ioctlsocket(s, FIONBIO, &value) == 0;
}
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
typedef int socket_t;
#define BAD (-1)
#define CLOSE close
static bool would_block(void) {
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS;
}
static bool nonblock(socket_t s) {
  int f = fcntl(s, F_GETFL);
  return f >= 0 && fcntl(s, F_SETFL, f | O_NONBLOCK) == 0;
}
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
struct np_hpil_tcp {
  sim_t *sim;
  chip_t *chip;
  socket_t listener, out, in;
  bool connecting, ready, half_byte, attached;
  uint8_t first_byte, tx[4096];
  size_t queued;
  unsigned port;
  struct in_addr peer;
  uint64_t sent, received;
  char status[160];
};
static void status(np_hpil_tcp *l, const char *s) {
  snprintf(l->status, sizeof l->status, "%s; sent %llu, received %llu", s,
           (unsigned long long)(l->sent / 2), (unsigned long long)l->received);
}
static void failed(np_hpil_tcp *l, const char *reason) {
  if (l->out != BAD)
    CLOSE(l->out);
  if (l->in != BAD)
    CLOSE(l->in);
  l->out = l->in = BAD;
  l->ready = l->connecting = l->half_byte = false;
  l->queued = 0;
  status(l, reason);
}
static bool enqueue(void *ref, uint16_t frame) {
  np_hpil_tcp *l = ref;
  if (!l->ready)
    return false;
  if (l->queued + 2 > sizeof l->tx) {
    failed(l, "Output queue full; reconnect");
    return false;
  }
  np_trace_frame(l->sim, false, frame);
  l->tx[l->queued++] = frame >> 8;
  l->tx[l->queued++] = frame & 255;
  return true;
}
np_hpil_tcp *np_hpil_tcp_open(sim_t *sim, chip_t *chip, const char *peer,
                              unsigned outgoing, unsigned incoming) {
  if (!sim || !chip || !peer || !outgoing || outgoing > 65535 ||
      incoming > 65535)
    return NULL;
#ifdef _WIN32
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa))
    return NULL;
#endif
  np_hpil_tcp *l = calloc(1, sizeof *l);
  if (!l) {
#ifdef _WIN32
    WSACleanup();
#endif
    return NULL;
  }
  l->sim = sim;
  l->chip = chip;
  l->listener = l->out = l->in = BAD;
  struct sockaddr_in remote = {0}, local = {0};
  remote.sin_family = AF_INET;
  remote.sin_port = htons((uint16_t)outgoing);
  if (inet_pton(AF_INET, peer, &remote.sin_addr) != 1)
    goto error;
  local.sin_family = AF_INET;
  local.sin_port = htons((uint16_t)incoming);
  l->peer = remote.sin_addr;
  /* Listen only where the peer can reach us: on loopback when the loop runs
     on this machine, and accept only the peer's address (see poll). */
  local.sin_addr.s_addr = (ntohl(remote.sin_addr.s_addr) >> 24) == 127
                              ? htonl(INADDR_LOOPBACK)
                              : htonl(INADDR_ANY);
  l->listener = socket(AF_INET, SOCK_STREAM, 0);
  if (l->listener == BAD || !nonblock(l->listener))
    goto error;
  if (bind(l->listener, (struct sockaddr *)&local, sizeof local) ||
      listen(l->listener, 1))
    goto error;
#ifdef _WIN32
  int length = sizeof local;
#else
  socklen_t length = sizeof local;
#endif
  if (getsockname(l->listener, (struct sockaddr *)&local, &length))
    goto error;
  l->port = ntohs(local.sin_port);
  l->out = socket(AF_INET, SOCK_STREAM, 0);
  if (l->out == BAD || !nonblock(l->out))
    goto error;
  if (connect(l->out, (struct sockaddr *)&remote, sizeof remote) == 0)
    l->ready = true;
  else if (would_block())
    l->connecting = true;
  else
    goto error;
  np_hpil_transport(chip, enqueue, l);
  l->attached = true;
  status(l, l->ready ? "Waiting for incoming loop connection" : "Connecting");
  return l;
error:
  np_hpil_tcp_close(l);
  return NULL;
}
void np_hpil_tcp_poll(np_hpil_tcp *l) {
  if (!l)
    return;
  if (l->connecting) {
    fd_set write_set, error_set;
    FD_ZERO(&write_set);
    FD_ZERO(&error_set);
    FD_SET(l->out, &write_set);
    FD_SET(l->out, &error_set);
    struct timeval wait = {0};
    if (select((int)l->out + 1, NULL, &write_set, &error_set, &wait) > 0) {
      int error = 0;
#ifdef _WIN32
      int length = sizeof error;
#else
      socklen_t length = sizeof error;
#endif
      if (getsockopt(l->out, SOL_SOCKET, SO_ERROR, (void *)&error, &length) ||
          error) {
        failed(l, "Connection failed; reconnect");
        return;
      }
      l->connecting = false;
      l->ready = true;
      status(l, "Waiting for incoming loop connection");
    }
  }
  /* Accept only while the incoming side of the loop is open; once
     connected, further connection attempts wait in the backlog instead of
     costing an accept() on every poll. */
  if (l->listener != BAD && l->in == BAD) {
    struct sockaddr_in from = {0};
#ifdef _WIN32
    int from_length = sizeof from;
#else
    socklen_t from_length = sizeof from;
#endif
    socket_t s = accept(l->listener, (struct sockaddr *)&from, &from_length);
    if (s != BAD) {
      if (from.sin_family == AF_INET &&
          from.sin_addr.s_addr == l->peer.s_addr && nonblock(s))
        l->in = s;
      else
        CLOSE(s);
    }
  }
  if (l->in != BAD && l->ready) {
    uint8_t bytes[128];
    int count = recv(l->in, (void *)bytes, sizeof bytes, 0);
    if (count == 0) {
      failed(l, "Incoming loop disconnected; reconnect");
      return;
    }
    if (count < 0 && !would_block()) {
      failed(l, "Receive failed; reconnect");
      return;
    }
    for (int i = 0; i < count; i++) {
      if (!l->half_byte) {
        l->first_byte = bytes[i];
        l->half_byte = true;
      } else {
        uint16_t frame = ((uint16_t)l->first_byte << 8) | bytes[i];
        l->half_byte = false;
        if (frame > 0x7ff) {
          failed(l, "Invalid HP-IL frame; reconnect");
          return;
        }
        l->received++;
        np_trace_frame(l->sim, true, frame);
        np_hpil_receive(l->sim, l->chip, frame);
      }
    }
  }
  if (l->ready && l->queued) {
    int count = send(l->out, (const void *)l->tx, (int)l->queued, MSG_NOSIGNAL);
    if (count > 0) {
      l->sent += (unsigned)count;
      memmove(l->tx, l->tx + count, l->queued - count);
      l->queued -= count;
    } else if (count == 0 || !would_block()) {
      failed(l, "Send failed; reconnect");
      return;
    }
  }
  if (l->ready && l->in != BAD)
    status(l, "Connected");
}
bool np_hpil_tcp_busy(np_hpil_tcp *l) {
  return l && (l->queued || l->connecting || (l->ready && l->in == BAD));
}
void np_hpil_tcp_wait(np_hpil_tcp *l, unsigned microseconds) {
  if (!l)
    return;
  if (l->ready && l->in != BAD && !l->queued) {
    fd_set read_set;
    FD_ZERO(&read_set);
    FD_SET(l->in, &read_set);
    struct timeval wait = {(long)(microseconds / 1000000), (long)(microseconds % 1000000)};
    select((int)l->in + 1, &read_set, NULL, NULL, &wait);
  }
  np_hpil_tcp_poll(l);
}
void np_hpil_tcp_close(np_hpil_tcp *l) {
  if (!l)
    return;
  if (l->attached)
    np_hpil_transport(l->chip, NULL, NULL);
  if (l->listener != BAD)
    CLOSE(l->listener);
  if (l->out != BAD)
    CLOSE(l->out);
  if (l->in != BAD)
    CLOSE(l->in);
  free(l);
#ifdef _WIN32
  WSACleanup();
#endif
}
const char *np_hpil_tcp_status(np_hpil_tcp *l) {
  return l ? l->status : "Disconnected (local closed loop)";
}
unsigned np_hpil_tcp_port(np_hpil_tcp *l) { return l ? l->port : 0; }
