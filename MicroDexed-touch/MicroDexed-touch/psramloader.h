#ifndef PSRAMLOADER_H
#define PSRAMLOADER_H

#include "config.h"
#include "drums.h"
#include <SD.h> 

class PsramLoader {
public:
  PsramLoader(uint32_t &freeBytes);

  void loadSampleToDrums(const String filename, drum_config_t &slot, SDClass &sd);
  uint8_t* loadSample(const String filename, uint32_t &bytesRead, uint8_t &channels);
  void unloadSample(const uint8_t *data, uint32_t length);
  
private:
  uint32_t &freeBytesPSRAM;
  static constexpr uint32_t DEFAULT_SD_BUFSIZE = 4 * 1024;
};

// before a sample's memory is freed: stops the sample players that read it,
// under AudioNoInterrupts() (on the ports the audio renders on another
// thread, which would read the freed memory; in the sketch)
void sample_release(const void* data, size_t bytes);

#endif //PSRAMLOADER_H