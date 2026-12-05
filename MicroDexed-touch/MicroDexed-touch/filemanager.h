#ifndef _FILEMANAGER_H
#define _FILEMANAGER_H

#include <SD.h>
#include "config.h"
#include <math.h>

/*
   SD card file manager for the web remote (pages: js/filemanager.js), over
   the USB serial line, or inside MIDI SysEx messages over USB MIDI for
   browsers without Web Serial (see FmMidiStream in filemanager.cpp).

   Requests from the remote, text:  %command!arguments!%
     several arguments are separated by '|'; a '!' inside a path is sent as
     byte 0x01 (it ends the field otherwise)

     ver!                    protocol version                  -> FM_INFO
     free!                   size and use of the card          -> FM_SPACE
     dir!path                folder content                    -> FM_DIR ...
     get!path[|offset[|piece[|window]]] send a file (from offset: resume; chunks of piece bytes,
                             64..4096, default 512; at most window bytes unacknowledged, default 1024) -> FM_SEND, FM_SEND_CHUNK ...
                             the remote answers every chunk with one byte 0x06 (0x18: stop);
                             (protocol 3)
     put!path|size|offset    receive a file (see below)        -> FM_ACK ...
     probe!len               diagnostics: one FM_SEND_CHUNK with the bytes 0..255 repeated (len bytes)
     sync!number             resynchronisation after an error  -> FM_SYNC (the number)
                             a byte 0x18 first stops a running get or put
     delete!path             delete a file
     mkdir!path              create a folder
     rmdir!path              delete an empty folder
     rename!from|to[|]       rename or move a file or folder
     copy!from|to            copy a file on the card           -> FM_PROGRESS ...
     wave!path|points        format and waveform of a WAV file -> FM_WAVE
                             (for the remote's file lists, without sending the file)
     slots!                  what is loaded in the custom sample slots now
                             -> FM_SLOTS, then FM_SLOT for each slot (protocol 5)
     menu!                   the menu entries of this build (for the quick-jump buttons)
                             -> FM_MENU for each entry (protocol 6)

   Responses to the remote, frames:  99, type, payload, 88
     every request is answered FM_START ... FM_END(status); the payload
     lengths are fixed per type (or given), so 88/99 inside data are fine

     FM_START       -
     FM_DIR         size (u32), name length (u8), name (folders: name + "§§")
     FM_SEND        file size (u32)
     FM_SEND_CHUNK  length (u16, high byte first), data, CRC32 of the data (u32)
     FM_ACK         status (u8), next offset (u32)
     FM_INFO        version (u8), chunk size (u16)
     FM_SPACE       total bytes (u64), used bytes (u64)
     FM_PROGRESS    bytes done (u32)
     FM_SEND_CHUNK_AT offset (u32), length (u16), data, CRC32 of the data (protocol 4 get)
     FM_SYNC        the number of the sync request (u32)
     FM_WAVE        format (u8: 1 PCM, 3 float), channels (u8), bits (u8),
                    sample rate (u32), frames (u32), points n (u8),
                    n x (min, max) of all channels (int8 each, full scale 127)
     FM_SLOTS       performance number loaded on MDT (u8), number of slots (u8)
     FM_SLOT        slot (u8, from 0), flags (u8: 1 = a sample is loaded),
                    drum class (u8), loop (u8), start (u16), end (u16, 0..1000),
                    length in samples (u32), channels (u8), name length (u8),
                    path length (u8), name, full path of the loaded file
                    (name and path empty when nothing is loaded)
     FM_MENU        ID (u8), parent ID (u8, 255: top level), kind (u8: 1 a page,
                    2 a submenu), name length (u8), name; in menu order
     FM_END         status (u8)
   numbers little endian unless noted.

   put: MDT answers FM_ACK(offset to start from: the given offset, or less if
   the file on the card is shorter). The remote then sends chunks
     0x55, length (u16), data, CRC32 of the data (u32)
   each answered by FM_ACK(FM_OK, next offset) or FM_ACK(FM_RESEND, offset
   expected). A chunk of length 0 cancels. When all bytes are in: FM_END.
*/

#define FM_PROTOCOL_VERSION 6
#define FM_CHUNK_SIZE 4096
#define FM_GET_PIECE 512                // get: default chunk size (the remote can ask for another)
#define FM_GET_WINDOW_BYTES 1024        // get: bytes sent before the remote must acknowledge (the
                                        // Teensy USB serial loses more than ~1.5 KB if the browser is slow)
#define FM_WRITE_TIMEOUT 3000           // ms the computer may take to read before a request is given up
#define FM_WRITE_PIECE 256              // bytes per USB write (then flush), like the first file manager
#define FM_WRITE_GAP_US 200             // µs pause after each write
#define FM_GET_ACK 0x06                 // get: the remote has a chunk
#define FM_GET_CANCEL 0x18              // get: the remote stops the transfer
#define FM_GET_ACK_TIMEOUT 5000         // get: ms without acknowledgement -> stop
#define FM_WAVE_READ_MAX (256u * 1024u)   // wave: bytes read at most per file (larger files: windows)

enum
{
    FM_START = 10,
    FM_DIR = 11,
    FM_SEND = 12,
    FM_SEND_CHUNK = 13,
    FM_RECEIVE = 14,
    FM_DELETE = 15,
    FM_ACK = 16,
    FM_INFO = 17,
    FM_SPACE = 18,
    FM_PROGRESS = 19,
    FM_END = 20,
    FM_WAVE = 21,
    FM_SEND_CHUNK_AT = 22,
    FM_SYNC = 23,
    FM_SLOTS = 24,
    FM_SLOT = 25,
    FM_MENU = 26
};

// status in FM_END and FM_ACK
enum
{
    FM_OK = 0,
    FM_ERR_NOT_FOUND = 1,
    FM_ERR_EXISTS = 2,
    FM_ERR_IO = 3,
    FM_ERR_BAD_REQUEST = 4,
    FM_RESEND = 5,
    FM_ERR_TIMEOUT = 6,
    FM_CANCELLED = 7,
    FM_ERR_NOT_EMPTY = 8
};

void sd_filemanager();
bool fm_midi_sysex(const uint8_t* data, unsigned len);   // USB MIDI SysEx: for the file manager?
void fm_midi_loop();                                     // main loop: requests that came over MIDI
void sd_sendDirectory(const char *path);
void sd_sendFile(const char *path);
void sd_receiveFile(const char *path);
void sd_deleteFile(const char *path);
void sd_renameFile(char *path);

#endif
