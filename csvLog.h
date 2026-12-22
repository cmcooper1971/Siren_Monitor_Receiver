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

// Find the oldest row with category "U". The positions returned are where the category and
// direction letters are in the file

bool csvFindUncategorised(fs::FS& fs, const char* path, bleSignal& entry, uint32_t& categoryAt, uint32_t& directionAt);

// Count the rows with category "U" or "ME-U". Returns -1 unless the whole file could be read, so
// that a card fault is not mistaken for a finished log. Also -1 if the file is empty

int csvCountUnclassified(fs::FS& fs, const char* path);

// Overwrite the category and direction letters at those positions

bool csvSetEntry(fs::FS& fs, const char* path, uint32_t categoryAt, uint32_t directionAt, char category, char direction);

// Remove the last row by shortening the file

bool csvDeleteLast(fs::FS& fs, const char* path);

// Copy a file

bool csvCopy(fs::FS& fs, const char* from, const char* to);

// Add the direction column to a log made by older firmware, keeping the original as a backup.
// Does nothing if every row already has one

bool csvAddDirection(fs::FS& fs, const char* path);

// Put right anything left by a rewrite that was interrupted by a reboot

void csvRecover(fs::FS& fs, const char* path);

#endif
