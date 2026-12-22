// logUpload.h - sends the siren log to the home server once every entry is classified
//
// Only call these from the loop() task, as they read the SD card.

#ifndef _LOGUPLOAD_h
#define _LOGUPLOAD_h

#include <Arduino.h>

// The log has been written to, so it needs checking and sending

void logChanged();

// Check or send the log if it is time to. Call from loop()

void processLogUpload();

// For the web page: "ok", "waiting" or "error", with a short description

const char* logUploadState();

String logUploadText();

// How long the last attempt to send held up loop(), in milliseconds

unsigned long logUploadDuration();

#endif
