// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_io.h : save / load and import of the old sequencers
//
//  Own format: /PERFORMANCE/<n>/useq.txt, a line based text file written
//  and read line by line (no big JSON document in memory):
//
//    USEQ 1                         header, format version
//    INSTIDS 2                      the instrument codes' numbering (USEQ_INSTIDS)
//    BPM <bpm x 10>
//    CLOCK <mode>
//    LOOP <start> <end>             255 = not set
//    TRACK <t> <mode> <device> <instrument> <channel> <quantize> <velocity>
//          <swing> <transpose> <layerMute> <flags> <harmonize>
//          <arp: enabled mode rate octaves gate steps maxNotes euclid
//                euclidOffs velocity octShift latch noteRepeat freerun swing>
//    ROW <r> <chain track 1> ... <chain track 16>     only rows that are used
//    CHAIN <c> <slots> { <pattern> <transpose> <layerMask> <repeat> } ...
//    TAPE <t> <segment> <pattern>
//    PAT <p> <length> <style> <chance> <velVar> <color> <flags>
//    N <step> <tick> <note> <vel> <len> <flags> <aux>    events of that pattern
//    F <step> <slot> <cmd> <val> <target> <flags>        FX of that pattern
//    END
//  Unknown lines are skipped, so later versions can add lines.
//
//  Import: reads the LSDJ sequencer and the Live Sequencer data of an old
//  performance (read only) and builds a new project from it. Only tracks
//  that contain data are taken, LSDJ tracks first, then Live Sequencer
//  pattern tracks, then Live Sequencer song recordings as TAPE tracks.
// ============================================================================
#pragma once
#include "sequencer/unified_seq_engine.h"


// File access, implemented for the SD card (unified_seq_io_sd.cpp) and for
// the PC tests.
class UseqFileIO {
public:
  virtual ~UseqFileIO() {}
  virtual bool exists(const char* path) = 0;
  virtual bool makeDir(const char* path) = 0;
  // whole file into a new buffer (0 terminated, free with useq_free)
  virtual char* readAll(const char* path, uint32_t& size) = 0;
  // line by line reading
  virtual bool openRead(const char* path) = 0;
  virtual int  readLine(char* buf, int max) = 0;      // -1 at the end
  // writing (an existing file is replaced)
  virtual bool openWrite(const char* path) = 0;
  virtual bool write(const char* s) = 0;
  virtual void close() = 0;
  // optional (safe saving with backups); a port without them saves directly
  virtual bool removeFile(const char* path) { (void)path; return false; }
  virtual bool renameFile(const char* from, const char* to) { (void)from; (void)to; return false; }
};

UseqFileIO* useq_sd_io();          // the SD card (firmware)

// Part of the firmware's performance save / load (dexed_sd.cpp): the project
// of the new sequencer is /PERFORMANCE/<n>/useq.txt. Loading without that
// file starts an empty project. Both run outside the paused audio interrupts.
void useq_performance_save(uint8_t performance);
void useq_performance_load(uint8_t performance);

struct UseqImportReport {
  bool     lsdjFound = false;
  bool     liveFound = false;
  uint8_t  lsdjTracks = 0;         // imported tracks per source
  uint8_t  liveTracks = 0;
  uint8_t  tapeTracks = 0;
  uint8_t  skipped = 0;            // tracks with data that did not fit
  uint16_t patterns = 0;
  uint32_t events = 0;
  float    bpm = 0;
  uint8_t  clock = 0;              // the old sequencer's clock: 0 internal, 1 MIDI slave, 2 MIDI master
};

// own format
// Saving is safe: the project is written to useq.tmp; only when that worked
// the older versions move on (useq.txt -> useq1.bak ... useq5.bak, the oldest
// dropped) and useq.tmp becomes useq.txt. A failed save leaves all as it was.
bool useq_save(UseqFileIO& io, const UseqStore& st, const UseqEngine& eng, uint8_t performance);
// the 5 previous saves: n = 1 (the one before the last save) .. 5
constexpr uint8_t USEQ_BACKUPS = 5;
// save number of a backup (counts every save of the project; 0 = unknown)
bool useq_backup_info(UseqFileIO& io, uint8_t performance, uint8_t n, uint32_t& saveNo);
// the backup into the sequencer (as a load; saving the performance keeps it)
bool useq_restore_backup(UseqFileIO& io, UseqStore& st, UseqEngine& eng, uint8_t performance, uint8_t n);
uint32_t useq_save_number();          // of the project in memory
bool useq_load(UseqFileIO& io, UseqStore& st, UseqEngine& eng, uint8_t performance);

// The instrument codes' numbering, the line "INSTIDS n" (written since
// 2026-12-31). 2: this tree's own instruments at the top of the byte (LXR
// Drums 200, the plugin slots 201..208), upstream's VintageSynthCollection
// codes 67..81 as upstream's. A file without it has the old numbering, either
// this tree's (LXR 67, the plugin slots 68..75: converted while loading) or
// upstream's (kept): upstream's when it uses a code 76..81, or when its
// performance has vintage.json and neither plugins.json nor lxrdrums.json.
// port/tools/useq_ids.py converts the files on a card the same way.
constexpr uint8_t USEQ_INSTIDS = 2;
enum UseqLoadIds : uint8_t {
  USEQ_IDS_FILE = 0,       // the file has INSTIDS
  USEQ_IDS_CONVERTED = 1,  // none: this tree's old numbering, converted
  USEQ_IDS_UPSTREAM = 2    // none: upstream's, kept
};
uint8_t useq_load_ids();   // the last load's
// the project plays this instrument code (a track, TAPE1-4, an FX INS or target)
bool useq_uses_instrument(const UseqStore& st, uint8_t code);
uint8_t useq_ins_from_old(uint8_t code, bool upstream);   // a code of the old numbering in today's
bool useq_saved_exists(UseqFileIO& io, uint8_t performance);
// name of a performance (seq_name in its sequencer.json); "" if none
bool useq_performance_name(UseqFileIO& io, uint8_t performance, char* out, uint8_t max);

// old sequencers -> new project (replaces the current project)
bool useq_import_old(UseqFileIO& io, UseqStore& st, uint8_t performance, UseqImportReport& rep);

// SONG patterns have one layer: layers switched off by the chain slot are
// dropped, the rest goes to layer 1; a pattern used with different slot masks
// gets a copy per mask. Called after loading (older files). Returns the
// number of patterns changed.
uint16_t useq_flatten_song_patterns(UseqStore& st);
// tracks 1-12 are SONG tracks, 13-24 LIVE / TAPE tracks; older files are moved
void useq_fix_parts(UseqStore& st);

// mapping helpers (also used by the tests)
uint8_t useq_dest_from_old_instrument(uint8_t oldInstrument);     // LSDJ instrument code
uint8_t useq_dest_from_live(uint8_t device, uint8_t instrument);  // Live Sequencer track
void useq_track_from_dest(UseqTrack& t, uint8_t dest);
