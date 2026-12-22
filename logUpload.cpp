//
// logUpload.cpp - sends the siren log to the home server once every entry is classified
//
// The whole file is sent, untouched, and never while an entry is still "U". Sending holds up
// loop(), which also listens for sirens, so the timeouts are short and it waits for a quiet
// moment. Sirens arriving meanwhile wait in the Serial2 buffer.
//

#include <WiFi.h>
#include <HTTPClient.h>
#include <SD.h>
#include <time.h>

#include "logUpload.h"
#include "csvLog.h"
#include "fileOperations.h"
#include "parseDataReceived.h"
#include "wifiSystem.h"

#if __has_include("serverConfig.h")
#include "serverConfig.h"
#endif

#ifndef LOG_SERVER_URL
#pragma message("serverConfig.h not found, so this build will not send the log")
#define LOG_SERVER_URL ""
#endif

/*-----------------------------------------------------------------*/

const unsigned long quietPeriod = 10000;			// Wait after the last change or siren before sending
const unsigned long firstRetry = 60000;				// Doubles after each failure...
const unsigned long longestRetry = 30 * 60000UL;	// ...up to this
const int connectTimeout = 1000;
const int replyTimeout = 3000;

enum UploadStatus : uint8_t { NOT_CHECKED, UNCLASSIFIED, READY, SENT, SEND_FAILED, REFUSED, UNREADABLE, NO_SERVER };

static UploadStatus status = NOT_CHECKED;
static bool needsCheck = true;						// True at startup, in case a reboot stopped a send
static bool needsSend = false;
static int unclassified = 0;
static int lastReply = 0;
static unsigned long changedAt = 0;
static unsigned long triedAt = 0;
static unsigned long retryDelay = 0;				// 0 when the last attempt did not fail
static unsigned long duration = 0;
static char sentAt[20] = "";

/*-----------------------------------------------------------------*/

void logChanged() {

	needsCheck = true;
	needsSend = false;
	changedAt = millis();
	retryDelay = 0;

} // Close function

/*-----------------------------------------------------------------*/

// Set the status and show it on the web page

static void setStatus(UploadStatus newStatus) {

	status = newStatus;
	updateWebServer();

} // Close function

/*-----------------------------------------------------------------*/

static void retryLater() {

	triedAt = millis();
	retryDelay = (retryDelay == 0) ? firstRetry : retryDelay * 2;
	if (retryDelay > longestRetry) retryDelay = longestRetry;

} // Close function

/*-----------------------------------------------------------------*/

// Send the file. Returns the HTTP reply, or a negative number if there was none

static int sendLog() {

	File file = SD.open(fileName, FILE_READ);

	if (!file || file.size() == 0) return -1;

	HTTPClient http;

	http.setReuse(false);
	http.setConnectTimeout(connectTimeout);
	http.setTimeout(replyTimeout);

	int reply = -1;

	if (http.begin(LOG_SERVER_URL)) {
		http.addHeader("Content-Type", "text/csv");
		reply = http.sendRequest("POST", &file, file.size());		// Reads from the card as it sends
		http.end();
	}

	file.close();
	return reply;

} // Close function

/*-----------------------------------------------------------------*/

void processLogUpload() {

	if (!needsCheck && !needsSend) return;

	if (retryDelay > 0 && millis() - triedAt < retryDelay) return;

	// Is there anything left to classify?

	if (needsCheck) {

		unclassified = csvCountUnclassified(SD, fileName);

		if (unclassified < 0) {			// Card fault, which must not be mistaken for a finished log
			retryLater();
			setStatus(UNREADABLE);
			return;
		}

		needsCheck = false;
		needsSend = (unclassified == 0);
		retryDelay = 0;
		setStatus(needsSend ? READY : UNCLASSIFIED);
		return;
	}

	if (strlen(LOG_SERVER_URL) == 0) {
		needsSend = false;
		setStatus(NO_SERVER);
		return;
	}

	// Wait for a quiet moment

	if (millis() - changedAt < quietPeriod || millis() - lastEventTime < quietPeriod) return;

	if (WiFi.status() != WL_CONNECTED) return;

	unsigned long start = millis();
	lastReply = sendLog();
	duration = millis() - start;

	Serial.printf("Log upload: reply %d after %lu ms\n", lastReply, duration);

	if (lastReply == 200) {

		needsSend = false;
		retryDelay = 0;

		time_t now = time(nullptr);
		struct tm timeinfo;
		localtime_r(&now, &timeinfo);
		strftime(sentAt, sizeof(sentAt), "%d %b, %H:%M", &timeinfo);
		setStatus(SENT);
	}

	// Sending the same file again would get the same answer, so wait for the log to change

	else if (lastReply == 411 || lastReply == 413 || lastReply == 422) {

		needsSend = false;
		setStatus(REFUSED);
	}

	else {

		retryLater();
		setStatus(SEND_FAILED);
	}

} // Close function

/*-----------------------------------------------------------------*/

const char* logUploadState() {

	switch (status) {
	case SENT: return "ok";
	case NOT_CHECKED:
	case UNCLASSIFIED:
	case READY: return "waiting";
	default: return "error";
	}

} // Close function

/*-----------------------------------------------------------------*/

String logUploadText() {

	char text[48];

	switch (status) {
	case NOT_CHECKED: return "Checking log";
	case UNCLASSIFIED: snprintf(text, sizeof(text), "%d left to classify", unclassified); break;
	case READY: return "Waiting to send";
	case SENT: snprintf(text, sizeof(text), "Sent %s", sentAt); break;
	case SEND_FAILED: snprintf(text, sizeof(text), "Could not send (%d), will retry", lastReply); break;
	case REFUSED: snprintf(text, sizeof(text), "Server refused the log (%d)", lastReply); break;
	case UNREADABLE: return "Could not read the log";
	default: return "No server address in this build";
	}

	return text;

} // Close function

/*-----------------------------------------------------------------*/

unsigned long logUploadDuration() {

	return duration;

} // Close function

/*-----------------------------------------------------------------*/
