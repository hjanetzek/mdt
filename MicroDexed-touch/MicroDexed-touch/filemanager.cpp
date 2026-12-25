#include <Audio.h>
#include "filemanager.h"
#include "drums.h"

#ifdef COMPILE_FOR_PSRAM
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];
extern CustomSample customSamples[NUM_CUSTOM_SAMPLES];
#endif
extern config_t configuration;

// ---------------------------------------------------------------------------
//  transport: USB serial, or MIDI SysEx (browsers without Web Serial, e.g. Firefox before 151)
// ---------------------------------------------------------------------------
//
// Over MIDI the bytes of the protocol (requests, frames, chunks, acknowledgements:
// exactly what goes over the serial line) travel inside SysEx messages:
//   F0 7D 4D 46 seq <data> F7      7D: non-commercial ID, "MF": MDT file manager,
//                                  seq: 0..127, counts up per message (gaps: data lost)
//   F0 7D 4D 4E F7                 "MN": no data, ends each flush (see nudge)
// data: 8 bit bytes in groups of up to 7, each group led by a byte with their top bits
// (bit i = top bit of byte i), then the 7 bytes with the top bit cleared.
// The remote sends messages of at most 290 bytes (USB_MIDI_SYSEX_MAX of a standard
// Teensy core); MDT sends up to FM_MIDI_RAW_MAX data bytes per message.

#define FM_MIDI_RAW_MAX 256
#define FM_MIDI_RX_SIZE 8192

class FmMidiStream : public Stream
{
public:
  // a SysEx message from USB MIDI: ours? then its data goes into the receive buffer
  bool sysex(const uint8_t* d, unsigned len)
  {
    if (len && d[0] == 0xF0) { d++; len--; }
    if (len && d[len - 1] == 0xF7) len--;
    if (len < 4 || d[0] != 0x7D || d[1] != 0x4D || d[2] != 0x46)
      return false;
    d += 4; len -= 4;                          // header and seq
    while (len) {
      const uint8_t top = *d++; len--;
      for (uint8_t i = 0; i < 7 && len; i++, len--) {
        const uint8_t b = (uint8_t)(*d++ | (((top >> i) & 1) << 7));
        if (rxCount < FM_MIDI_RX_SIZE) {
          rx[(rxHead + rxCount) % FM_MIDI_RX_SIZE] = b;
          rxCount++;
        }
      }
    }
    return true;
  }

  int available() override { if (!rxCount) pump(); return (int)rxCount; }
  int read() override
  {
    if (!rxCount) pump();
    if (!rxCount) return -1;
    const uint8_t b = rx[rxHead];
    rxHead = (rxHead + 1) % FM_MIDI_RX_SIZE;
    rxCount--;
    return b;
  }
  int peek() override { if (!rxCount) pump(); return rxCount ? rx[rxHead] : -1; }
  // without receiving new MIDI (for the main loop, which reads MIDI itself)
  bool hasData() const { return rxCount > 0; }

  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* p, size_t n) override
  {
    for (size_t i = 0; i < n; i++) {
      tx[txLen++] = p[i];
      if (txLen >= FM_MIDI_RAW_MAX) sendPending();
    }
    return n;
  }
  int availableForWrite() override { return FM_MIDI_RAW_MAX - txLen; }
  // every flush ends with an empty message (see nudge): what was sent arrives completely
  void flush() override { if (txLen) nudge(); else usbMIDI.send_now(); }

private:
  uint8_t rx[FM_MIDI_RX_SIZE];
  uint16_t rxHead = 0, rxCount = 0;
  uint8_t tx[FM_MIDI_RAW_MAX];
  uint16_t txLen = 0;
  uint8_t seq = 0;

  // the acknowledgements and chunks from the remote arrive through usbMIDI's
  // SysEx handler (handleSystemExclusive_MIDI_DEVICE_USB -> fm_midi_sysex)
  // usbMIDI.read() takes one USB MIDI event (3 bytes of a SysEx) per call and is
  // only true when a message is complete: read on until data arrives (at most
  // 100 events: one message of the remote)
  void pump()
  {
    for (uint8_t i = 0; i < 100 && !rxCount; i++) usbMIDI.read();
  }

public:
  // a tiny message without data and without a sequence number (F0 7D 4D 4E F7, "MN"):
  // pushes the previous one through drivers that hold back the end of a message
  // until more MIDI data comes; the remote ignores it, and losing it loses nothing
  void nudge()
  {
    sendPending();
    static const uint8_t m[5] = { 0xF0, 0x7D, 0x4D, 0x4E, 0xF7 };
    usbMIDI.sendSysEx(5, m, true);
    usbMIDI.send_now();
  }
private:

  void sendPending()
  {
    if (!txLen) return;
    static uint8_t m[6 + (FM_MIDI_RAW_MAX + 6) / 7 * 8];
    size_t k = 0;
    m[k++] = 0xF0; m[k++] = 0x7D; m[k++] = 0x4D; m[k++] = 0x46; m[k++] = seq;
    seq = (seq + 1) & 0x7F;
    for (uint16_t i = 0; i < txLen; i += 7) {
      const uint16_t n = txLen - i < 7 ? txLen - i : 7;
      uint8_t top = 0;
      for (uint16_t j = 0; j < n; j++) top |= ((tx[i + j] >> 7) & 1) << j;
      m[k++] = top;
      for (uint16_t j = 0; j < n; j++) m[k++] = tx[i + j] & 0x7F;
    }
    m[k++] = 0xF7;
    usbMIDI.sendSysEx(k, m, true);
    txLen = 0;
  }
};

#ifdef COMPILE_FOR_PSRAM
EXTMEM   // (RAM1 is short; PSRAM is not cleared at the start: rx / tx are only read after being written)
#endif
static FmMidiStream fm_midi;
static Stream* fm_io = &Serial;          // the transport of the request being answered

// called by the USB MIDI SysEx handler: true if the message was for the file manager
FLASHMEM bool fm_midi_sysex(const uint8_t* data, unsigned len)
{
  return fm_midi.sysex(data, len);
}

// called by the main loop: answer a request that came over MIDI
FLASHMEM void fm_midi_loop()
{
  while (fm_midi.hasData()) {
    const int b = fm_midi.read();
    if (b != '%') continue;                    // late acknowledgements, a cancel, noise
    fm_io = &fm_midi;
    sd_filemanager();
    fm_midi.nudge();                           // the answer's last message goes out completely
    fm_io = &Serial;
  }
}

// SD card file manager for the web remote: protocol in filemanager.h.

// The drum players can read the SD card from the audio interrupt: every SD
// access is done with the audio held off, but only for that access, so the
// audio keeps running during transfers.
#define FM_LOCK() AudioNoInterrupts()
#define FM_UNLOCK() AudioInterrupts()

#define FM_FRAME_START 99
#define FM_FRAME_END 88
#define FM_CHUNK_MARK 0x55            // a chunk from the remote (put)
#define FM_ARGS_LEN 520               // two paths of up to 255 characters + numbers

DMAMEM static uint8_t fm_buf[FM_CHUNK_SIZE];

// ---------------------------------------------------------------------------
//  helpers
// ---------------------------------------------------------------------------

// CRC32 (IEEE 802.3, as zlib and the remote), with a 16 entry table
FLASHMEM static uint32_t fm_crc32(const uint8_t* data, size_t n, uint32_t crc = 0)
{
  static const uint32_t t[16] = {
    0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
    0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C
  };
  crc = ~crc;
  for (size_t i = 0; i < n; i++) {
    crc ^= data[i];
    crc = (crc >> 4) ^ t[crc & 15];
    crc = (crc >> 4) ^ t[crc & 15];
  }
  return ~crc;
}

FLASHMEM static void fm_u32(uint8_t* p, uint32_t v)
{
  p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

// Write without losing data. Two things go wrong on a Teensy with a busy browser:
// - the USB serial throws data away when the computer has not taken the previous
//   data within 120 ms (and keeps doing so for a while);
// - big single writes do not arrive completely on some computers.
// So, like the first file manager that worked everywhere: at most FM_WRITE_PIECE
// bytes per write, then flush and a short gap, and only as much as fits into the
// free USB buffers. We wait up to FM_WRITE_TIMEOUT ms for the computer to read.
// During a get, acknowledgements and a cancel from the remote are counted here too.
static bool fm_write_failed = false;
static bool fm_in_get = false;           // fm_send is running: input bytes are acks / cancel
static uint16_t fm_acks = 0;             // acknowledgements received (fm_send counts them down)
static bool fm_cancel = false;           // the remote asked to stop

FLASHMEM static void fm_poll_get_input()
{
  while (fm_io->available()) {
    const int b = fm_io->read();
    if (b == FM_GET_ACK) fm_acks++;
    else if (b == FM_GET_CANCEL) fm_cancel = true;
  }
}

FLASHMEM static bool fm_write(const uint8_t* p, size_t n)
{
  if (fm_write_failed)
    return false;
  uint32_t t0 = millis();
  while (n > 0) {
    if (fm_in_get) {
      fm_poll_get_input();
      if (fm_cancel) return false;
    }
    int free = fm_io->availableForWrite();
    if (free > 0) {
      size_t w = (size_t)free < n ? (size_t)free : n;
      if (w > FM_WRITE_PIECE) w = FM_WRITE_PIECE;
      const size_t done = fm_io->write(p, w);
      fm_io->flush();
      p += done;
      n -= done;
      if (done) {
        t0 = millis();
        delayMicroseconds(FM_WRITE_GAP_US);
      }
    }
    else {
      fm_io->flush();
      if (millis() - t0 > FM_WRITE_TIMEOUT) {
        fm_write_failed = true;              // the computer does not read: give up this request
        return false;
      }
      yield();
    }
  }
  return true;
}

FLASHMEM static void fm_frame(uint8_t type, const uint8_t* payload = nullptr, size_t n = 0)
{
  uint8_t h[2] = { FM_FRAME_START, type };
  fm_write(h, 2);
  if (n)
    fm_write(payload, n);
  const uint8_t e = FM_FRAME_END;
  fm_write(&e, 1);
}

// a data chunk frame: header, the data (straight from the caller's buffer, no
// copy into a frame buffer: that took 8 KB of RAM1) and CRC + end. Several
// writes, like fm_frame(); the bytes on the wire are the same as before.
// at: FM_SEND_CHUNK_AT with the file offset (length low byte first),
// else FM_SEND_CHUNK (length high byte first)
FLASHMEM static bool fm_write_chunk(bool at, uint32_t pos, const uint8_t* data, size_t n)
{
  uint8_t h[8];
  size_t k = 0;
  h[k++] = FM_FRAME_START;
  if (at) {
    h[k++] = FM_SEND_CHUNK_AT;
    fm_u32(h + k, pos); k += 4;
    h[k++] = (uint8_t)(n & 0xFF);
    h[k++] = (uint8_t)(n >> 8);
  }
  else {
    h[k++] = FM_SEND_CHUNK;
    h[k++] = (uint8_t)(n >> 8);
    h[k++] = (uint8_t)(n & 0xFF);
  }
  uint8_t t[5];
  fm_u32(t, fm_crc32(data, n));
  t[4] = FM_FRAME_END;
  return fm_write(h, k) && fm_write(data, n) && fm_write(t, 5);
}

FLASHMEM static void fm_end(uint8_t status)
{
  fm_frame(FM_END, &status, 1);
  fm_io->flush();
}

FLASHMEM static void fm_ack(uint8_t status, uint32_t offset)
{
  uint8_t p[5];
  p[0] = status;
  fm_u32(p + 1, offset);
  fm_frame(FM_ACK, p, 5);
  fm_io->flush();
}

FLASHMEM static bool fm_exists(const char* path)
{
  FM_LOCK();
  bool e = SD.exists(path);
  FM_UNLOCK();
  return e;
}

// split "a|b|c" in place; returns the number of fields (empty trailing fields
// are dropped: "from|to|" has two)
FLASHMEM static uint8_t fm_split(char* s, char* field[], uint8_t max)
{
  uint8_t n = 0;
  char* p = s;
  while (n < max) {
    field[n++] = p;
    char* bar = strchr(p, '|');
    if (!bar)
      break;
    *bar = '\0';
    p = bar + 1;
    if (*p == '\0')
      break;
  }
  return n;
}

// ---------------------------------------------------------------------------
//  dispatcher: called by the main loop after a '%'
// ---------------------------------------------------------------------------

static void fm_info();
static void fm_space();
static void fm_mkdir(const char* path);
static void fm_rmdir(const char* path);
static void fm_copy(const char* from, const char* to);
static void fm_receive(const char* path, uint32_t size, uint32_t offset);
static void fm_send(const char* path, uint32_t offset, uint32_t piece = FM_GET_PIECE, uint32_t windowBytes = FM_GET_WINDOW_BYTES, bool at = false);
static void fm_wave(const char* path, uint8_t points);
static void fm_slots();
static void fm_menu();

FLASHMEM void sd_filemanager()
{
  char command[10];
  static char args[FM_ARGS_LEN];

  size_t read = fm_io->readBytesUntil('!', command, sizeof(command) - 1);
  command[read] = '\0';

  read = fm_io->readBytesUntil('!', args, sizeof(args) - 1);
  args[read] = '\0';
  for (size_t i = 0; i < read; i++) // a '!' in a path comes as 0x01
    if (args[i] == 0x01)
      args[i] = '!';

  if (fm_io->read() != '%') // not a complete request
    return;
  fm_write_failed = false;

  char* f[4];
  const uint8_t n = fm_split(args, f, 4);

  if (!strcmp("dir", command))
    sd_sendDirectory(args[0] ? args : "/");
  else if (!strcmp("get", command))
    fm_send(f[0], n > 1 ? strtoul(f[1], nullptr, 10) : 0, n > 2 ? strtoul(f[2], nullptr, 10) : FM_GET_PIECE,
            n > 3 ? strtoul(f[3], nullptr, 10) : FM_GET_WINDOW_BYTES, n > 3);   // a protocol 4 remote sends all four
  else if (!strcmp("put", command)) {
    if (n >= 2)
      fm_receive(f[0], strtoul(f[1], nullptr, 10), n > 2 ? strtoul(f[2], nullptr, 10) : 0);
    else
      sd_receiveFile(f[0]); // the old form: put!path, then the size and raw data
  }
  else if (!strcmp("delete", command))
    sd_deleteFile(f[0]);
  else if (!strcmp("rename", command)) {
    fm_frame(FM_START);
    if (n < 2)
      fm_end(FM_ERR_BAD_REQUEST);
    else if (!fm_exists(f[0]))
      fm_end(FM_ERR_NOT_FOUND);
    else if (fm_exists(f[1]))
      fm_end(FM_ERR_EXISTS);
    else {
      FM_LOCK();
      bool ok = SD.rename(f[0], f[1]);
      FM_UNLOCK();
      fm_end(ok ? FM_OK : FM_ERR_IO);
    }
  }
  else if (!strcmp("copy", command)) {
    if (n < 2) {
      fm_frame(FM_START);
      fm_end(FM_ERR_BAD_REQUEST);
    }
    else
      fm_copy(f[0], f[1]);
  }
  else if (!strcmp("mkdir", command))
    fm_mkdir(f[0]);
  else if (!strcmp("rmdir", command))
    fm_rmdir(f[0]);
  else if (!strcmp("free", command))
    fm_space();
  else if (!strcmp("ver", command))
    fm_info();
  else if (!strcmp("sync", command)) {
    // resynchronisation after an error: the remote ignores everything until it
    // sees its own number again
    uint8_t p[4];
    fm_u32(p, strtoul(f[0], nullptr, 10));
    fm_frame(FM_START);
    fm_frame(FM_SYNC, p, 4);
    fm_end(FM_OK);
  }
  else if (!strcmp("probe", command)) {
    // diagnostics: one data frame with the bytes 0, 1, 2 ... 255, 0, 1 ... (len bytes),
    // sent like a file chunk; the remote checks what arrives
    uint32_t len = n > 0 ? strtoul(f[0], nullptr, 10) : 256;
    if (len < 1) len = 1;
    if (len > FM_CHUNK_SIZE) len = FM_CHUNK_SIZE;
    for (uint32_t i = 0; i < len; i++) fm_buf[i] = (uint8_t)i;
    fm_frame(FM_START);
    const bool sent = fm_write_chunk(false, 0, fm_buf, len);
    fm_io->flush();
    fm_end(sent ? FM_OK : FM_ERR_IO);
  }
  else if (!strcmp("slots", command))
    fm_slots();
  else if (!strcmp("menu", command))
    fm_menu();
  else if (!strcmp("wave", command))
    fm_wave(f[0], n > 1 ? (uint8_t)constrain(atoi(f[1]), 8, 200) : 100);
  else {
    fm_frame(FM_START);
    fm_end(FM_ERR_BAD_REQUEST);
  }
}

// ---------------------------------------------------------------------------
//  commands
// ---------------------------------------------------------------------------

FLASHMEM static void fm_info()
{
  uint8_t p[3] = { FM_PROTOCOL_VERSION, (uint8_t)(FM_CHUNK_SIZE & 0xFF), (uint8_t)(FM_CHUNK_SIZE >> 8) };
  fm_frame(FM_START);
  fm_frame(FM_INFO, p, 3);
  fm_end(FM_OK);
}

// the custom sample slots as they are in memory now (loaded with the performance,
// or put there with MDT's own file manager)
FLASHMEM static void fm_slots()
{
  fm_frame(FM_START);
#ifdef COMPILE_FOR_PSRAM
  uint8_t h[2] = { configuration.sys.performance_number, (uint8_t)NUM_CUSTOM_SAMPLES };
  fm_frame(FM_SLOTS, h, 2);
  for (uint8_t i = 0; i < NUM_CUSTOM_SAMPLES; i++) {
    const drum_config_t& d = drum_config[i + NUM_STATIC_PITCHED_SAMPLES];
    const CustomSample& c = customSamples[i];
    const bool loaded = d.drum_data != nullptr && d.len > 0 && d.len <= 10000000;
    char path[FULLPATH_MAX_LEN + FILENAME_MAX_LEN + 2] = "";
    uint8_t nl = 0;
    if (loaded) {
      snprintf(path, sizeof(path), "%.*s/%.*s", FULLPATH_MAX_LEN - 1, c.filepath, FILENAME_MAX_LEN - 1, d.filename);
      nl = (uint8_t)strnlen(d.name, FILENAME_MAX_LEN - 1);
    }
    const uint8_t pl = (uint8_t)strlen(path);
    uint8_t p[15 + FILENAME_MAX_LEN + sizeof(path)];
    p[0] = i;
    p[1] = loaded ? 1 : 0;
    p[2] = d.drum_class;
    p[3] = c.loopType;
    p[4] = (uint8_t)(c.start & 0xFF); p[5] = (uint8_t)((uint16_t)c.start >> 8);
    p[6] = (uint8_t)(c.end & 0xFF);   p[7] = (uint8_t)((uint16_t)c.end >> 8);
    fm_u32(p + 8, loaded ? d.len : 0);
    p[12] = loaded ? d.numChannels : 0;
    p[13] = nl;
    p[14] = pl;
    memcpy(p + 15, d.name, nl);
    memcpy(p + 15 + nl, path, pl);
    fm_frame(FM_SLOT, p, 15 + nl + pl);
  }
  fm_end(FM_OK);
#else
  fm_end(FM_ERR_BAD_REQUEST);
#endif
}

// the menu of this build (UI.cpp: remote_menu_walk), one frame per entry
extern void remote_menu_walk(void (*emit)(uint8_t id, uint8_t parent, uint8_t flags, const char* name));
FLASHMEM static void fm_menu_entry(uint8_t id, uint8_t parent, uint8_t flags, const char* name)
{
  uint8_t p[4 + 32];
  const uint8_t n = (uint8_t)strnlen(name, 31);
  p[0] = id; p[1] = parent; p[2] = flags; p[3] = n;
  memcpy(p + 4, name, n);
  fm_frame(FM_MENU, p, 4 + n);
}
FLASHMEM static void fm_menu()
{
  fm_frame(FM_START);
  remote_menu_walk(fm_menu_entry);
  fm_end(FM_OK);
}

FLASHMEM static void fm_space()
{
  fm_frame(FM_START);
  FM_LOCK();
  uint64_t total = SD.totalSize();
  uint64_t used = SD.usedSize();
  FM_UNLOCK();
  uint8_t p[16];
  for (uint8_t i = 0; i < 8; i++) {
    p[i] = (uint8_t)(total >> (8 * i));
    p[8 + i] = (uint8_t)(used >> (8 * i));
  }
  fm_frame(FM_SPACE, p, 16);
  fm_end(FM_OK);
}

FLASHMEM void sd_sendDirectory(const char* path)
{
#if defined(DEBUG) && DEBUG == 2   // only with the log on its own serial port: on Serial it would break the protocol
  LOG.printf("SENDDIR [%s]\n", path);
#endif
  char filename[260];

  fm_frame(FM_START);
  FM_LOCK();
  File dir = SD.open(path);
  FM_UNLOCK();
  if (!dir || !dir.isDirectory()) {
    if (dir) {
      FM_LOCK();
      dir.close();
      FM_UNLOCK();
    }
    fm_end(FM_ERR_NOT_FOUND);
    return;
  }

  while (true) {
    FM_LOCK();
    File entry = dir.openNextFile();
    FM_UNLOCK();
    if (!entry)
      break;

    const char* name = entry.name();
    const bool isDir = entry.isDirectory();
    const uint32_t size = isDir ? 0 : (uint32_t)entry.size();
    // skip the system folder and macOS' resource files
    const bool skip = !strcmp("System Volume Information", name) || !strncmp(name, "._", 2);
    if (!skip) {
      strncpy(filename, name, 250);
      filename[250] = '\0';
      if (isDir)
        strcat(filename, "§§");
      const uint8_t len = (uint8_t)strlen(filename);

      uint8_t p[5 + 255];
      fm_u32(p, size);
      p[4] = len;
      memcpy(p + 5, filename, len);
      fm_frame(FM_DIR, p, 5 + len);
    }
    FM_LOCK();
    entry.close();
    FM_UNLOCK();
  }
  FM_LOCK();
  dir.close();
  FM_UNLOCK();
  fm_end(FM_OK);
#if defined(DEBUG) && DEBUG == 2   // only with the log on its own serial port: on Serial it would break the protocol
  LOG.println("SENDDIR done.");
#endif
}

// send a file on the card to the remote, from offset (resume)
FLASHMEM static void fm_send(const char* path, uint32_t offset, uint32_t piece, uint32_t windowBytes, bool at)
{
  if (piece < 64) piece = 64;
  if (piece > FM_CHUNK_SIZE) piece = FM_CHUNK_SIZE;
  if (windowBytes > 16384) windowBytes = 16384;
  // chunks on the way without acknowledgement: at most windowBytes (the remote chooses)
  const uint8_t window = windowBytes / piece > 32 ? 32 : (windowBytes / piece < 1 ? 1 : windowBytes / piece);
#if defined(DEBUG) && DEBUG == 2   // only with the log on its own serial port: on Serial it would break the protocol
  LOG.printf("SENDFILE [%s] from %lu\n", path, (unsigned long)offset);
#endif
  fm_frame(FM_START);
  FM_LOCK();
  File f = SD.open(path, FILE_READ);
  FM_UNLOCK();
  if (!f) {
    fm_end(FM_ERR_NOT_FOUND);
    return;
  }
  if (f.isDirectory()) {
    FM_LOCK();
    f.close();
    FM_UNLOCK();
    fm_end(FM_ERR_BAD_REQUEST);
    return;
  }

  const uint32_t size = (uint32_t)f.size();
  uint8_t s[4];
  fm_u32(s, size);
  fm_frame(FM_SEND, s, 4);

  uint8_t status = FM_OK;
  if (offset > 0 && offset <= size) {
    FM_LOCK();
    f.seek(offset);
    FM_UNLOCK();
  }
  // Flow control: the remote answers every chunk with FM_GET_ACK; at most
  // window chunks are on the way. With "at" the chunks carry their file offset
  // (FM_SEND_CHUNK_AT), so the remote can never put a late chunk in a wrong place.
  fm_in_get = true;
  fm_acks = 0;
  fm_cancel = false;
  uint8_t inFlight = 0;
  uint32_t pos = (offset > 0 && offset <= size) ? offset : 0;
  while (true) {
    fm_poll_get_input();
    while (fm_acks && inFlight) { fm_acks--; inFlight--; }
    if (fm_cancel) { status = FM_CANCELLED; break; }
    if (inFlight >= window) {                  // wait for the remote
      const uint32_t t0 = millis();
      while (inFlight >= window && !fm_cancel) {
        fm_poll_get_input();
        while (fm_acks && inFlight) { fm_acks--; inFlight--; }
        if (inFlight < window || fm_cancel) break;
        if (millis() - t0 > FM_GET_ACK_TIMEOUT) { status = FM_ERR_TIMEOUT; break; }
        yield();
      }
      if (fm_cancel) status = FM_CANCELLED;
      if (status != FM_OK)
        break;
    }
    FM_LOCK();
    const int n = f.read(fm_buf, piece);
    FM_UNLOCK();
    if (n < 0) {
      status = FM_ERR_IO;
      break;
    }
    if (n == 0)
      break;
    inFlight++;
    const bool sent = fm_write_chunk(at, pos, fm_buf, (size_t)n);
    pos += n;
    if (!sent) {                 // the computer does not take the data, or a cancel
      status = fm_cancel ? FM_CANCELLED : FM_ERR_IO;
      break;
    }
  }
  fm_in_get = false;
  FM_LOCK();
  f.close();
  FM_UNLOCK();
  fm_end(status);
}

FLASHMEM void sd_sendFile(const char* path)
{
  fm_send(path, 0);
}

// receive a file from the remote: chunks with CRC, each acknowledged
FLASHMEM static void fm_receive(const char* path, uint32_t size, uint32_t offset)
{
#if defined(DEBUG) && DEBUG == 2   // only with the log on its own serial port: on Serial it would break the protocol
  LOG.printf("RECV [%s] %lu bytes from %lu\n", path, (unsigned long)size, (unsigned long)offset);
#endif
  fm_frame(FM_START);

  FM_LOCK();
  if (offset == 0 && SD.exists(path))
    SD.remove(path);
  File f = SD.open(path, FILE_WRITE);
  uint32_t pos = 0;
  if (f) {
    const uint32_t cur = (uint32_t)f.size();
    pos = offset < cur ? offset : cur; // resume where both sides agree
    if (cur > pos)
      f.truncate(pos);
    f.seek(pos);
  }
  FM_UNLOCK();
  if (!f) {
    fm_ack(FM_ERR_IO, 0);
    fm_end(FM_ERR_IO);
    return;
  }

  fm_ack(FM_OK, pos);
  uint8_t status = FM_OK;
  while (pos < size) {
    // a chunk: mark, length, data, CRC32
    int b;
    uint32_t t0 = millis();
    while ((b = fm_io->read()) != FM_CHUNK_MARK) {
      if (b == FM_GET_CANCEL) {                // the remote resynchronises
        status = FM_CANCELLED;
        break;
      }
      if (b < 0 && millis() - t0 > 3000) {
        status = FM_ERR_TIMEOUT;
        break;
      }
    }
    if (status != FM_OK)
      break;
    uint8_t h[2];
    if (fm_io->readBytes((char*)h, 2) != 2) {
      status = FM_ERR_TIMEOUT;
      break;
    }
    const uint16_t len = h[0] | (h[1] << 8);
    if (len == 0) {
      status = FM_CANCELLED;
      break;
    }
    if (len > FM_CHUNK_SIZE) { // out of step: ask for this chunk again
      fm_ack(FM_RESEND, pos);
      continue;
    }
    uint8_t c[4];
    if (fm_io->readBytes((char*)fm_buf, len) != len || fm_io->readBytes((char*)c, 4) != 4) {
      status = FM_ERR_TIMEOUT;
      break;
    }
    const uint32_t crc = c[0] | (c[1] << 8) | ((uint32_t)c[2] << 16) | ((uint32_t)c[3] << 24);
    if (crc != fm_crc32(fm_buf, len)) {
      fm_ack(FM_RESEND, pos);
      continue;
    }
    FM_LOCK();
    const size_t w = f.write(fm_buf, len);
    FM_UNLOCK();
    if (w != len) {
      status = FM_ERR_IO;
      fm_ack(FM_ERR_IO, pos);
      break;
    }
    pos += len;
    fm_ack(FM_OK, pos);
  }
  FM_LOCK();
  f.close();
  FM_UNLOCK();
  fm_end(status);
#if defined(DEBUG) && DEBUG == 2   // only with the log on its own serial port: on Serial it would break the protocol
  LOG.printf("RECV done: %lu bytes, status %d\n", (unsigned long)pos, status);
#endif
}

// the old put: put!path, then the size (u32) and the raw data in 512 byte pieces
#define RX_BUFFER_SIZE 512
FLASHMEM void sd_receiveFile(const char* path)
{
  FM_LOCK();
  if (SD.exists(path))
    SD.remove(path);
  File myFile = SD.open(path, FILE_WRITE);
  FM_UNLOCK();
  if (!myFile)
    return;

  uint32_t fileSize = 0;
  fm_io->readBytes((char*)&fileSize, 4);
  uint32_t done = 0;
  while (done < fileSize) {
    const uint32_t n = (fileSize - done) < RX_BUFFER_SIZE ? (fileSize - done) : RX_BUFFER_SIZE;
    const size_t got = fm_io->readBytes((char*)fm_buf, n);
    if (got == 0)
      break; // timeout
    FM_LOCK();
    myFile.write(fm_buf, got);
    FM_UNLOCK();
    done += got;
  }
  FM_LOCK();
  myFile.close();
  FM_UNLOCK();
}

FLASHMEM void sd_deleteFile(const char* path)
{
#if defined(DEBUG) && DEBUG == 2   // only with the log on its own serial port: on Serial it would break the protocol
  LOG.printf("DELETE file: [%s]\n", path);
#endif
  fm_frame(FM_START);
  if (!fm_exists(path)) {
    fm_end(FM_ERR_NOT_FOUND);
    return;
  }
  FM_LOCK();
  const bool ok = SD.remove(path);
  FM_UNLOCK();
  fm_end(ok ? FM_OK : FM_ERR_IO);
}

// the old rename (copy and delete) is now a real rename: see sd_filemanager()
FLASHMEM void sd_renameFile(char* pathToSplit)
{
  char* f[2];
  if (fm_split(pathToSplit, f, 2) < 2)
    return;
  FM_LOCK();
  SD.rename(f[0], f[1]);
  FM_UNLOCK();
}

FLASHMEM static void fm_mkdir(const char* path)
{
  fm_frame(FM_START);
  if (fm_exists(path)) {
    fm_end(FM_ERR_EXISTS);
    return;
  }
  FM_LOCK();
  const bool ok = SD.mkdir(path);
  FM_UNLOCK();
  fm_end(ok ? FM_OK : FM_ERR_IO);
}

FLASHMEM static void fm_rmdir(const char* path)
{
  fm_frame(FM_START);
  FM_LOCK();
  File dir = SD.open(path);
  FM_UNLOCK();
  if (!dir || !dir.isDirectory()) {
    if (dir) {
      FM_LOCK();
      dir.close();
      FM_UNLOCK();
    }
    fm_end(FM_ERR_NOT_FOUND);
    return;
  }
  FM_LOCK();
  File first = dir.openNextFile();
  const bool empty = !first;
  if (first)
    first.close();
  dir.close();
  FM_UNLOCK();
  if (!empty) {
    fm_end(FM_ERR_NOT_EMPTY);
    return;
  }
  FM_LOCK();
  const bool ok = SD.rmdir(path);
  FM_UNLOCK();
  fm_end(ok ? FM_OK : FM_ERR_IO);
}

// copy a file on the card; FM_PROGRESS about every 64 KB
FLASHMEM static void fm_copy(const char* from, const char* to)
{
  fm_frame(FM_START);
  if (!fm_exists(from)) {
    fm_end(FM_ERR_NOT_FOUND);
    return;
  }
  if (fm_exists(to)) {
    fm_end(FM_ERR_EXISTS);
    return;
  }
  FM_LOCK();
  File src = SD.open(from, FILE_READ);
  File dst = SD.open(to, FILE_WRITE);
  FM_UNLOCK();
  const bool srcDir = src && src.isDirectory();
  if (!src || !dst || srcDir) {
    FM_LOCK();
    if (src) src.close();
    if (dst) dst.close();
    if (srcDir) SD.remove(to);  // the empty file just created
    FM_UNLOCK();
    fm_end(srcDir ? FM_ERR_BAD_REQUEST : FM_ERR_IO);
    return;
  }
  uint8_t status = FM_OK;
  uint32_t done = 0, reported = 0;
  while (true) {
    FM_LOCK();
    const int n = src.read(fm_buf, FM_CHUNK_SIZE);
    const size_t w = n > 0 ? dst.write(fm_buf, n) : 0;
    FM_UNLOCK();
    if (n < 0 || (n > 0 && w != (size_t)n)) {
      status = FM_ERR_IO;
      break;
    }
    if (n == 0)
      break;
    done += n;
    if (done - reported >= 65536) {
      uint8_t p[4];
      fm_u32(p, done);
      fm_frame(FM_PROGRESS, p, 4);
      reported = done;
    }
  }
  FM_LOCK();
  src.close();
  dst.close();
  FM_UNLOCK();
  fm_end(status);
}

// ---------------------------------------------------------------------------
//  wave: the format and a waveform summary of a WAV file, read on the card
// ---------------------------------------------------------------------------

FLASHMEM static uint32_t fm_rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

FLASHMEM static void fm_wave(const char* path, uint8_t points)
{
  fm_frame(FM_START);
  FM_LOCK();
  File f = SD.open(path, FILE_READ);
  FM_UNLOCK();
  if (!f || f.isDirectory()) {
    if (f) { FM_LOCK(); f.close(); FM_UNLOCK(); }
    fm_end(FM_ERR_NOT_FOUND);
    return;
  }

  // RIFF/WAVE: find "fmt " and "data"
  uint8_t h[12];
  uint16_t fmt = 0, channels = 0, bits = 0;
  uint32_t rate = 0, dataPos = 0, dataLen = 0;
  FM_LOCK();
  bool ok = f.read(h, 12) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4);
  while (ok) {
    uint8_t c[8];
    if (f.read(c, 8) != 8) { ok = false; break; }
    const uint32_t len = fm_rd32(c + 4);
    const uint32_t pos = (uint32_t)f.position();
    if (!memcmp(c, "fmt ", 4)) {
      uint8_t ff[16];
      if (len < 16 || f.read(ff, 16) != 16) { ok = false; break; }
      fmt = ff[0] | (ff[1] << 8);
      channels = ff[2] | (ff[3] << 8);
      rate = fm_rd32(ff + 4);
      bits = ff[14] | (ff[15] << 8);
      if (fmt == 0xFFFE && len >= 26) {         // WAVE_FORMAT_EXTENSIBLE: the sub format
        uint8_t ex[10];
        if (f.read(ex, 10) == 10) fmt = ex[8] | (ex[9] << 8);
      }
    }
    else if (!memcmp(c, "data", 4)) {
      dataPos = pos;
      dataLen = len;
      break;
    }
    f.seek(pos + len + (len & 1));              // chunks are padded to an even size
  }
  FM_UNLOCK();

  const uint16_t bytesPer = bits / 8;
  const uint16_t frameBytes = bytesPer * channels;
  if (!ok || !dataPos || !frameBytes || !(fmt == 1 || fmt == 3) || bytesPer > 4) {
    FM_LOCK();
    f.close();
    FM_UNLOCK();
    fm_end(FM_ERR_BAD_REQUEST);
    return;
  }
  const uint32_t fileLeft = (uint32_t)f.size() - dataPos;
  if (dataLen > fileLeft || dataLen == 0) dataLen = fileLeft;  // a header with a wrong or no length (streamed WAV)
  const uint32_t frames = dataLen / frameBytes;

  // min/max per point over all channels, in -1..1
  float mn[200], mx[200];
  for (uint8_t i = 0; i < points; i++) { mn[i] = 1.0f; mx[i] = -1.0f; }
  // Small files are read completely. Of larger files only a window at the start of
  // every point is read (at most FM_WAVE_READ_MAX bytes in all), so a waveform never
  // takes more than a moment, whatever the size of the file.
  const uint32_t perRead = (FM_CHUNK_SIZE / frameBytes) * frameBytes;
  const bool sparse = (uint64_t)frames * frameBytes > FM_WAVE_READ_MAX;
  uint32_t window = sparse ? (FM_WAVE_READ_MAX / points / frameBytes) : frames;   // frames read per point
  if (window == 0) window = 1;
  uint32_t sinceProgress = 0, total = 0;
  for (uint8_t pt = 0; pt < (sparse ? points : 1); pt++) {
  uint32_t frame = sparse ? (uint32_t)((uint64_t)pt * frames / points) : 0;
  const uint32_t stop = sparse ? (frame + window < frames ? frame + window : frames) : frames;
  FM_LOCK();
  f.seek(dataPos + (uint64_t)frame * frameBytes);
  FM_UNLOCK();
  while (frame < stop && perRead) {
    const uint32_t want = (stop - frame) * frameBytes < perRead ? (stop - frame) * frameBytes : perRead;
    FM_LOCK();
    const int n = f.read(fm_buf, want);
    FM_UNLOCK();
    if (n <= 0) break;
    total += n;
    sinceProgress += n;
    if (sinceProgress >= 65536) {             // keeps the remote's watchdog from firing on big files
      sinceProgress = 0;
      uint8_t pr[4];
      fm_u32(pr, total);
      fm_frame(FM_PROGRESS, pr, 4);
    }
    const uint32_t got = n / frameBytes;
    for (uint32_t k = 0; k < got; k++, frame++) {
      const uint8_t pi = (uint8_t)((uint64_t)frame * points / frames);
      const uint8_t* s = fm_buf + k * frameBytes;
      for (uint16_t ch = 0; ch < channels; ch++, s += bytesPer) {
        float v;
        if (fmt == 3 && bytesPer == 4) { memcpy(&v, s, 4); }
        else if (bytesPer == 1) v = (s[0] - 128) / 128.0f;              // 8 bit: unsigned
        else if (bytesPer == 2) v = (int16_t)(s[0] | (s[1] << 8)) / 32768.0f;
        else if (bytesPer == 3) v = (int32_t)((s[0] << 8) | (s[1] << 16) | ((uint32_t)s[2] << 24)) / 2147483648.0f;
        else v = (int32_t)fm_rd32(s) / 2147483648.0f;
        if (v < mn[pi]) mn[pi] = v;
        if (v > mx[pi]) mx[pi] = v;
      }
    }
  }
  }
  FM_LOCK();
  f.close();
  FM_UNLOCK();

  uint8_t p[12 + 2 * 200];
  p[0] = (uint8_t)fmt;
  p[1] = (uint8_t)channels;
  p[2] = (uint8_t)bits;
  fm_u32(p + 3, rate);
  fm_u32(p + 7, frames);
  p[11] = points;
  for (uint8_t i = 0; i < points; i++) {
    const float a = mn[i] > mx[i] ? 0.0f : mn[i], b = mn[i] > mx[i] ? 0.0f : mx[i];
    p[12 + 2 * i] = (uint8_t)(int8_t)constrain((int)(a * 127.0f), -127, 127);
    p[13 + 2 * i] = (uint8_t)(int8_t)constrain((int)(b * 127.0f), -127, 127);
  }
  fm_frame(FM_WAVE, p, 12 + 2 * points);
  fm_end(FM_OK);
}
