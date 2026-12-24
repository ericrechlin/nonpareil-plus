/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Loopback cable for the HP-41 ROM tests. Each peer implements peer_frame.
   Only the SCOPE test injects unsolicited frames and polls independently. */
#ifndef NP_TEST_HPIL_LOOP_H
#define NP_TEST_HPIL_LOOP_H
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock;
#define BAD INVALID_SOCKET
#define CLOSE closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock;
#define BAD (-1)
#define CLOSE close
#endif

static np_app *a;
static np_hpil_tcp *link_;
static sock to_peer = BAD, from_peer = BAD;   /* calculator -> peer, peer -> calculator */
static uint8_t half[2];
static int half_count;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL line %d: %s; display=[%s]\n", __LINE__, #c,        \
              a ? np_display_text(a) : "(no app)");                             \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

static uint16_t peer_frame(uint16_t frame);
static bool serve_peer(void) {
  uint8_t bytes[512], out[sizeof bytes];
  int n = (int)recv(to_peer, (void *)bytes, sizeof bytes, 0), m = 0;
#ifdef TCP_QUICKACK
  /* Replies use the other socket, so the calculator's send cannot
     piggyback its acknowledgement on the return frame. */
  if (n > 0) {
    int on = 1;
    setsockopt(to_peer, IPPROTO_TCP, TCP_QUICKACK, &on, sizeof on);
  }
#endif
  for (int i = 0; i < n; i++) {
    half[half_count++] = bytes[i];
    if (half_count < 2) continue;
    half_count = 0;
    uint16_t frame = (uint16_t)(half[0] << 8 | half[1]);
    CHECK(frame <= 0x7ff);
    uint16_t next = peer_frame(frame);
    out[m++] = (uint8_t)(next >> 8);
    out[m++] = (uint8_t)next;
  }
  if (m) CHECK(send(from_peer, (const void *)out, m, 0) == m);
  return n > 0;
}

static bool in_flight(void) {
  return half_count || np_hpil_in_transfer(a->hpil_chip) || np_hpil_tcp_busy(link_);
}

/* The peer only replies to calculator traffic. Avoid two recv calls per
   four idle instructions. Once a frame leaves the calculator, keep its
   simulated clock stopped until the TCP loop returns it. */
static void pump(void) {
  if (!link_ || !in_flight()) return;
  uint64_t start = get_elapsed_time_us();
  for (;;) {
    np_hpil_tcp_poll(link_);
    if (serve_peer()) continue;
    if (!in_flight()) break;
    if (get_elapsed_time_us() - start > 2000000) break;  /* let the ROM time out */
    fd_set r;
    FD_ZERO(&r);
    FD_SET(to_peer, &r);
    struct timeval t = {0, 500};
    select((int)to_peer + 1, &r, NULL, NULL, &t);
    np_hpil_tcp_wait(link_, 500);
  }
}
static void open_loop(void) {
#ifdef _WIN32
  WSADATA w; CHECK(!WSAStartup(MAKEWORD(2, 2), &w));
#endif
  sock listener = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(listener != BAD);
  struct sockaddr_in address = {0};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(!bind(listener, (struct sockaddr *)&address, sizeof address));
  CHECK(!listen(listener, 1));
  socklen_t length = sizeof address;
  CHECK(!getsockname(listener, (struct sockaddr *)&address, &length));
  link_ = np_hpil_tcp_open(a->sim, a->hpil_chip, "127.0.0.1", ntohs(address.sin_port), 0);
  CHECK(link_);
  a->hpil_link = link_;
  to_peer = accept(listener, NULL, NULL);
  CHECK(to_peer != BAD);
  from_peer = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(from_peer != BAD);
  int on_tcp = 1; /* each two-byte reply is a complete frame */
  CHECK(!setsockopt(from_peer, IPPROTO_TCP, TCP_NODELAY, (const void *)&on_tcp, sizeof on_tcp));
  address.sin_port = htons(np_hpil_tcp_port(link_));
  CHECK(!connect(from_peer, (struct sockaddr *)&address, sizeof address));
#ifdef _WIN32
  u_long on = 1; ioctlsocket(to_peer, FIONBIO, &on);
#else
  fcntl(to_peer, F_SETFL, fcntl(to_peer, F_GETFL) | O_NONBLOCK);
#endif
  CLOSE(listener);
  for (int i = 0; i < 2000 && !strstr(np_hpil_tcp_status(link_), "Connected"); i++) {
    np_hpil_tcp_poll(link_);
    if (strstr(np_hpil_tcp_status(link_), "Connected")) break;
#ifdef _WIN32
    Sleep(1);
#else
    usleep(1000);
#endif
  }
  fprintf(stderr, "  link: %s\n", np_hpil_tcp_status(link_));
  CHECK(strstr(np_hpil_tcp_status(link_), "Connected"));
}
static void run_cycles(uint64_t cycles);
static double rate;
/* Light sleep: the ROM waits for a key (keys typed earlier can be lost). */
static bool asleep(void) { nut_reg_t *n = get_chip_data(a->sim->first_chip); return !n->awake; }
static void run(double seconds) { run_cycles((uint64_t)(seconds * rate)); }
static void idle(void) { for (int i = 0; i < 1000 && !asleep(); i++) run(0.02); }
static void key(int k) { sim_key(a->sim, k, true); run_cycles(1000); sim_key(a->sim, k, false); run_cycles(5000); }
static void shift_key(int k) { key(31); key(k); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); run_cycles(1000); np_key(a, *s, false); run_cycles(5000); }
}
static void atext(const char *s) {
  static const int digit[10] = {82, 72, 73, 74, 62, 63, 64, 52, 53, 54};
  for (; *s; s++) {
    if (*s >= 'A' && *s <= 'Z') { char c[2] = {(char)(*s - 'A' + 'a'), 0}; text(c); }
    else if (*s >= '0' && *s <= '9') shift_key(digit[*s - '0']);
    else if (*s == ' ') key(82);
    else { fprintf(stderr, "no ALPHA key for '%c'\n", *s); exit(2); }
  }
}
static void alpha(const char *s) { key(4); atext(s); key(4); }
static bool alpha_mode(void) { bool on = false; CHECK(np_mem_flag_read(a, 48, &on) == NP_MEM_OK); return on; }
/* ALPHA argument of a prompting function: the 41CX turns ALPHA on itself. */
static void alpha_arg(const char *s) { if (alpha_mode()) { atext(s); key(4); } else alpha(s); }
static const char *lcd(void) { return np_display_text(a); }
static bool shows(const char *s) { return strstr(lcd(), s) != NULL; }
#endif
