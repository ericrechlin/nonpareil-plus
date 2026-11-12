/* SPDX-License-Identifier: GPL-3.0-only
 * Raw 82143A serial output. The byte protocol and 9600/8N1 default follow
 * V41 R9O Udp.cpp::SendByteRS232 / HP41Printer.cpp::PrinterInst.
 * No V41 application code is included: this bounded transport retains a
 * configured port and drains a byte queue from the simulator owner thread.
 */
#include "thermal_serial.h"
#include "helios.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#endif
#define QUEUE_BYTES 4096
#define WRITE_BYTES 512
#define STALL_MS 10000
struct np_thermal_serial {
  chip_t *chip;
  bool attached, failed, saved;
  unsigned char bytes[QUEUE_BYTES];
  size_t head, count;
  uint64_t sent, deadline;
  char status[192];
#ifdef _WIN32
  HANDLE port;
  DCB previous_dcb;
  COMMTIMEOUTS previous_timeouts;
#else
  int port;
  struct termios previous;
  int previous_modem;
  bool saved_modem;
#endif
};
static uint64_t now_ms(void) {
#ifdef _WIN32
  return GetTickCount64();
#else
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
  return (uint64_t)t.tv_sec * 1000 + (unsigned)t.tv_nsec / 1000000;
#endif
}
static void describe(np_thermal_serial *l, const char *message) {
  snprintf(l->status, sizeof l->status, "%s; sent %llu bytes; queued %u",
           message, (unsigned long long)l->sent, (unsigned)l->count);
}
static bool valid_port(np_thermal_serial *l) {
#ifdef _WIN32
  return l->port != INVALID_HANDLE_VALUE;
#else
  return l->port >= 0;
#endif
}
static void port_close(np_thermal_serial *l, bool restore) {
  if (!valid_port(l)) return;
#ifdef _WIN32
  if (restore && l->saved) {
    SetCommState(l->port, &l->previous_dcb);
    SetCommTimeouts(l->port, &l->previous_timeouts);
  }
  CloseHandle(l->port); l->port = INVALID_HANDLE_VALUE;
#else
  if (restore && l->saved) tcsetattr(l->port, TCSANOW, &l->previous);
#ifdef TIOCMSET
  if (restore && l->saved_modem) ioctl(l->port,TIOCMSET,&l->previous_modem);
#endif
  close(l->port); l->port = -1;
#endif
}
static bool valid_baud(unsigned baud) {
  switch (baud) {
  case 1200: case 2400: case 4800: case 9600: case 19200: case 38400:
  case 57600: case 115200: return true;
  default: return false;
  }
}
static bool port_open(np_thermal_serial *l, const char *path, unsigned baud) {
#ifdef _WIN32
  const char *name = path;
  if (!strncmp(name, "\\\\.\\", 4)) name += 4;
  if (_strnicmp(name, "COM", 3) || name[3] < '1' || name[3] > '9') return false;
  for (const char *p = name + 3; *p; p++) if (*p < '0' || *p > '9') return false;
  char device[64];
  if (strlen(name) > sizeof device - 5) return false;
  snprintf(device, sizeof device, "\\\\.\\%s", name);
  l->port = CreateFileA(device, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (!valid_port(l)) return false;
  l->previous_dcb.DCBlength = sizeof l->previous_dcb;
  if (!GetCommState(l->port, &l->previous_dcb) ||
      !GetCommTimeouts(l->port, &l->previous_timeouts)) return false;
  l->saved = true;
  DCB dcb = {0}; dcb.DCBlength = sizeof dcb; dcb.BaudRate = baud;
  dcb.fBinary = TRUE; dcb.ByteSize = 8; dcb.Parity = NOPARITY;
  dcb.StopBits = ONESTOPBIT; dcb.fDtrControl = DTR_CONTROL_DISABLE;
  dcb.fRtsControl = RTS_CONTROL_DISABLE;
  /* Reads are immediate; one poll performs at most one write with a fixed
     1ms timeout, regardless of the queue length. */
  COMMTIMEOUTS timeout = {MAXDWORD, 0, 0, 0, 1};
  return SetCommState(l->port, &dcb) && SetCommTimeouts(l->port, &timeout);
#else
  l->port = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
  if (l->port < 0 || tcgetattr(l->port, &l->previous)) return false;
  l->saved = true;
  struct termios t = l->previous;
  t.c_iflag = 0; t.c_oflag = 0; t.c_lflag = 0;
  t.c_cflag = CS8 | CREAD | CLOCAL;
  t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
  speed_t speed;
  switch (baud) {
  case 1200: speed = B1200; break; case 2400: speed = B2400; break;
  case 4800: speed = B4800; break; case 9600: speed = B9600; break;
  case 19200: speed = B19200; break; case 38400: speed = B38400; break;
  case 57600: speed = B57600; break; default: speed = B115200; break;
  }
  if (cfsetispeed(&t,speed) || cfsetospeed(&t,speed) || tcsetattr(l->port,TCSANOW,&t))
    return false;
#if defined(TIOCMGET) && defined(TIOCMBIC)
  if (!ioctl(l->port,TIOCMGET,&l->previous_modem)) {
    l->saved_modem=true;
    int off=TIOCM_DTR|TIOCM_RTS;
    if (ioctl(l->port,TIOCMBIC,&off)) return false;
  } else if (errno!=ENOTTY && errno!=EINVAL) return false;
#endif
  return true;
#endif
}
/* The protocol is output-only. Drain a bounded amount of unsolicited input
 * so a device that echoes bytes cannot block, and detect unplug/error events. */
static bool check_port(np_thermal_serial *l) {
  unsigned char ignored[128];
#ifdef _WIN32
  DWORD errors = 0, read_count = 0; COMSTAT state;
  return ClearCommError(l->port, &errors, &state) && !errors &&
         ReadFile(l->port, ignored, sizeof ignored, &read_count, NULL);
#else
  struct pollfd event = {l->port, POLLIN, 0};
  int ready = poll(&event, 1, 0);
  if (ready < 0) return errno == EINTR;
  if (event.revents & (POLLERR | POLLHUP | POLLNVAL)) return false;
  if (ready && (event.revents & POLLIN)) {
    ssize_t n = read(l->port, ignored, sizeof ignored);
    if (n == 0) return false;
    if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
      return false;
  }
  return true;
#endif
}
static int port_write(np_thermal_serial *l, const unsigned char *data, unsigned size) {
#ifdef _WIN32
  DWORD written = 0;
  if (!WriteFile(l->port, data, size, &written, NULL)) return -1;
  return (int)written;
#else
  ssize_t n = write(l->port, data, size);
  if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
  return (int)n;
#endif
}
static void enqueue(void *ref, uint8_t byte);
static void fail(np_thermal_serial *l, const char *message) {
  bool owned = l->attached && helios_transport_owned(l->chip, enqueue, l);
  if (owned) helios_transport(l->chip, NULL, NULL);
  l->attached = false; l->failed = true; l->count = 0;
  port_close(l, owned); describe(l, message);
}
static void enqueue(void *ref, uint8_t byte) {
  np_thermal_serial *l = ref;
  if (l->failed) return;
  if (l->count == QUEUE_BYTES) { fail(l, "Output queue full; disconnected"); return; }
  if (!l->count) l->deadline = now_ms() + STALL_MS;
  l->bytes[(l->head + l->count) % QUEUE_BYTES] = byte;
  l->count++;
  describe(l, "Connected to thermal printer");
}
np_thermal_serial *np_thermal_serial_open(chip_t *chip, const char *device,
                                         unsigned baud) {
  if (!chip || !device || !*device || sim_get_chip_info(NULL, chip)->type != CHIP_HELIOS)
    return NULL;
  if (!baud) baud = 9600;
  if (!valid_baud(baud) || !helios_transport_owned(chip, NULL, NULL)) return NULL;
  np_thermal_serial *l = calloc(1, sizeof *l); if (!l) return NULL;
  l->chip = chip;
#ifdef _WIN32
  l->port = INVALID_HANDLE_VALUE;
#else
  l->port = -1;
#endif
  if (!port_open(l, device, baud) || !helios_transport(chip, enqueue, l)) {
    port_close(l, true); free(l); return NULL;
  }
  l->attached = true; describe(l, "Connected to thermal printer"); return l;
}
void np_thermal_serial_poll(np_thermal_serial *l) {
  if (!l || l->failed) return;
  if (!helios_transport_owned(l->chip, enqueue, l)) {
    fail(l, "Transport replaced; disconnected"); return;
  }
  if (!check_port(l)) { fail(l, "Serial device error; disconnected"); return; }
  if (!l->count) return;
  uint64_t now = now_ms();
  if (now >= l->deadline) { fail(l, "Serial write timed out; disconnected"); return; }
  size_t chunk = QUEUE_BYTES - l->head;
  if (chunk > l->count) chunk = l->count;
  if (chunk > WRITE_BYTES) chunk = WRITE_BYTES;
  int written = port_write(l, l->bytes + l->head, (unsigned)chunk);
  if (written < 0) { fail(l, "Serial write failed; disconnected"); return; }
  if (written) {
    l->head = (l->head + (unsigned)written) % QUEUE_BYTES;
    l->count -= (unsigned)written; l->sent += (unsigned)written;
    l->deadline = now + STALL_MS;
  }
  describe(l, "Connected to thermal printer");
}
void np_thermal_serial_close(np_thermal_serial *l) {
  if (!l) return;
  bool owned = l->attached && helios_transport_owned(l->chip, enqueue, l);
  if (owned) helios_transport(l->chip, NULL, NULL);
  /* No tcdrain/FlushFileBuffers: closing never waits for the printer. */
  port_close(l, owned); free(l);
}
const char *np_thermal_serial_status(const np_thermal_serial *l) {
  return l ? l->status : "Disconnected";
}
