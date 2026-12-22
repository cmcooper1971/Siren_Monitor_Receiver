//
// csvLog.h - fast, reboot-safe operations on the siren log
//
// Only ever call these from the loop() task. The web server callbacks run in the
// AsyncTCP task, which is guarded by a 5 second watchdog, so they queue work instead
// (see wifiSystem.cpp).
//

#ifndef _CSVLOG_h
#define _CSVLOG_h

#include <Arduino.h>
#include <FS.h>

#include "fileOperations.h"

// Read the newest rows (newest first) from the end of the file. Returns the number read, -1 on error

int csvReadLatest(fs::FS& fs, const char* path, bleSignal* entries, int maxRows);

// Find the oldest row with category "U". offset is the position of the "U" in the file

bool csvFindUncategorised(fs::FS& fs, const char* path, bleSignal& entry, uint32_t& offset);

// Overwrite the "U" at offset with a new single letter category

bool csvSetCategory(fs::FS& fs, const char* path, uint32_t offset, char category);

// Remove the last row by shortening the file

bool csvDeleteLast(fs::FS& fs, const char* path);

// Copy a file

bool csvCopy(fs::FS& fs, const char* from, const char* to);

// Put right anything left by a rewrite that was interrupted by a reboot (older firmware)

void csvRecover(fs::FS& fs, const char* path);

#endif
