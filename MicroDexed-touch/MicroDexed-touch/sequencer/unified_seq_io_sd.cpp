// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_io_sd.cpp : file access on the SD card (firmware)
//
//  Like the old performance code, the audio interrupts are paused while a
//  file is open.
// ============================================================================
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_io.h"
#include "sequencer/unified_seq_transport.h"
#include "sequencer/unified_seq_ui.h"       // useqSel

#include <Audio.h>           // AudioNoInterrupts / AudioInterrupts

#include <SD.h>
#include "synth_dexed.h"     // AudioNoInterrupts / AudioInterrupts, as in dexed_sd.cpp

namespace {

  class UseqSdIO : public UseqFileIO {
  public:
    USEQ_FLASHMEM bool exists(const char* path) override {
      AudioNoInterrupts();
      const bool r = SD.exists(path);
      AudioInterrupts();
      return r;
    }

    USEQ_FLASHMEM bool makeDir(const char* path) override {
      AudioNoInterrupts();
      const bool r = SD.exists(path) || SD.mkdir(path);
      AudioInterrupts();
      return r;
    }

    USEQ_FLASHMEM char* readAll(const char* path, uint32_t& size) override {
      size = 0;
      AudioNoInterrupts();
      File f = SD.open(path, FILE_READ);
      if (!f) { AudioInterrupts(); return nullptr; }
      const uint32_t n = f.size();
      char* b = (char*)useq_malloc(n + 1);
      if (b) {
        size = (uint32_t)f.read(b, n);
        b[size] = 0;
      }
      f.close();
      AudioInterrupts();
      return b;
    }

    USEQ_FLASHMEM bool openRead(const char* path) override {
      AudioNoInterrupts();
      f_ = SD.open(path, FILE_READ);
      if (!f_) { AudioInterrupts(); return false; }
      pos_ = len_ = 0;
      return true;
    }

    // lines from a 512 byte buffer (much faster than single reads)
    USEQ_FLASHMEM int readLine(char* buf, int max) override {
      int n = 0;
      bool any = false;
      for (;;) {
        if (pos_ >= len_) {
          len_ = f_ ? f_.read(block_, sizeof(block_)) : 0;
          pos_ = 0;
          if (len_ <= 0) { len_ = 0; break; }
        }
        const char c = block_[pos_++];
        any = true;
        if (c == '\n') break;
        if (c != '\r' && n < max - 1) buf[n++] = c;
      }
      buf[n] = 0;
      return any ? n : -1;
    }

    USEQ_FLASHMEM bool openWrite(const char* path) override {
      AudioNoInterrupts();
      SD.remove(path);
      f_ = SD.open(path, FILE_WRITE);
      if (!f_) { AudioInterrupts(); return false; }
      return true;
    }

    USEQ_FLASHMEM bool write(const char* s) override {
      const size_t n = strlen(s);
      return f_ && f_.write((const uint8_t*)s, n) == n;
    }

    USEQ_FLASHMEM void close() override {
      if (f_) f_.close();
      AudioInterrupts();
    }

    USEQ_FLASHMEM bool removeFile(const char* path) override {
      AudioNoInterrupts();
      const bool ok = SD.exists(path) && SD.remove(path);
      AudioInterrupts();
      return ok;
    }

    USEQ_FLASHMEM bool renameFile(const char* from, const char* to) override {
      AudioNoInterrupts();
      if (SD.exists(to)) SD.remove(to);
      const bool ok = SD.rename(from, to);
      AudioInterrupts();
      return ok;
    }

  private:
    File f_;
    char block_[512];
    int  pos_ = 0, len_ = 0;
  };

  UseqSdIO s_sdio;

}  // namespace

USEQ_FLASHMEM UseqFileIO* useq_sd_io() { return &s_sdio; }

// ---------------------------------------------------------------------------
//  The project as part of the performance (called from dexed_sd.cpp)
// ---------------------------------------------------------------------------
USEQ_FLASHMEM void useq_performance_save(uint8_t performance) {
  useq_setup();                                   // safe to call again
  useq_save(s_sdio, useqStore, useqEngine, performance);
}

USEQ_FLASHMEM bool useq_project_uses(uint8_t code) {
  return useqStore.isReady() && useq_uses_instrument(useqStore, code);
}

USEQ_FLASHMEM void useq_performance_load(uint8_t performance) {
  useq_setup();
  if (!useqStore.isReady()) return;
  useq_stop();
  if (useq_load(s_sdio, useqStore, useqEngine, performance)) return;
  // No useq.txt: a performance saved before the old sequencers were removed.
  // Their files (patterns, chains, song, Live Sequencer, Song Arranger) are
  // imported; saving the performance writes useq.txt from then on.
  UseqImportReport rep;
  if (useq_import_old(s_sdio, useqStore, performance, rep)) {
    if (rep.bpm > 0) useq_set_bpm(rep.bpm);
    // the old clock setting: 0 internal, 1 MIDI slave, 2 MIDI master
    useq_set_clock_mode(rep.clock == 1 ? USEQ_CLOCK_SLAVE : (rep.clock == 2 ? USEQ_CLOCK_MASTER : USEQ_CLOCK_INTERNAL));
    useqSel = UseqSelection();
  }
  else
    useqStore.clearAll();                         // nothing to import: start empty
}

