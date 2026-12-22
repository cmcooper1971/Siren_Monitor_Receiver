// 
// 
// 

// Main libraries

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <ArduinoJson.hpp>
#include <WiFi.h>
#include <Preferences.h>

// Local declarations

#include "wifiSystem.h"
#include "global.h"
#include "fileOperations.h"
#include "parseDataReceived.h"
#include "screenLayout.h"
#include "icons.h"
#include "drawBitmap.h"
#include "mainDisplay.h"
#include "Free_Fonts.h"
#include "logUpload.h"

// Debug serial prints

#define DEBUG 0

#if DEBUG==1
#define outputDebug(x); Serial.print(x);
#define outputDebugLn(x); Serial.println(x);
#else
#define outputDebug(x); 
#define outputDebugLn(x); 
#endif

/*---------------------------------------------------------------- */

// WiFi Configuration

boolean wiFiYN = false;				// WiFi reset
boolean apMode = false;

// Search for parameter in HTTP POST request

const char* PARAM_INPUT_1 = "ssid";
const char* PARAM_INPUT_2 = "pass";
const char* PARAM_INPUT_3 = "ip";
const char* PARAM_INPUT_4 = "subnet";
const char* PARAM_INPUT_5 = "gateway";
const char* PARAM_INPUT_6 = "dns";

// Variables to save values from HTML form

String ssid;
String pass;
String ip;
String subnet;
String gateway;
String dns;

// File paths to save input values permanently

const char* ssidPath = "/ssid.txt";
const char* passPath = "/pass.txt";
const char* ipPath = "/ip.txt";
const char* subnetPath = "/subnet.txt";
const char* gatewayPath = "/gateway.txt";
const char* dnsPath = "/dns.txt";

// Network variables

IPAddress localIP;
IPAddress Gateway;
IPAddress Subnet;
IPAddress dns1;

// Web Server configuration

AsyncWebServer server(80);			// Create AsyncWebServer object on port 80
AsyncEventSource events("/events");	// Create an Event Source on /events

// Changes requested from the web page
//
// Web server callbacks run in the AsyncTCP task. That task must not be held up (a 5 second
// watchdog reboots the ESP32) and must not use the TFT, SD card or dataEntries, as loop()
// is using them. So callbacks only add to this queue, and loop() does the work.

enum WebActionType : uint8_t { ACTION_MANUAL_ENTRY, ACTION_DELETE_LAST, ACTION_UPDATE_CATEGORY };

struct WebAction {							// Fixed size, as a queue cannot hold Strings
	WebActionType type;
	uint32_t id;
	char title[32];
	char date[12];
	char time[12];
	char category[8];
	char percentage[8];
	char direction[4];
};

struct WebActionResult {
	uint32_t id;
	const char* state;						// "pending", "done" or "failed"
	const char* message;
};

const int actionQueueSize = 4;
const int actionResultSize = 8;				// More than the queue size, so a waiting result is not overwritten

QueueHandle_t webActionQueue = NULL;
SemaphoreHandle_t webDataMutex = NULL;		// Protects the two variables below
WebActionResult actionResults[actionResultSize];
String latestReadings;						// Copy of the readings for the web server to send

// Timer variables (check wifi).

unsigned long wiFiR = 0;					// WiFi retry (wiFiR) to attempt connecting to the last known WiFi if connection lost
unsigned long wiFiRI = 60000;				// WiFi retry Interval (wiFiRI) used to retry connecting to the last known WiFi if connection lost
volatile bool disWiFi = false;				// Used in the sensor interrupt function to disable WiFi
volatile bool disWiFiF = false;				// Used in the sensor interrupt function to disable WiFi
unsigned long previousMillis = 0;			// Used in the WiFI Init function
const long interval = 10000;				// Interval to wait for Wi-Fi connection (milliseconds)

/*---------------------------------------------------------------- */

// WiFi settings are kept in the ESP32's settings memory (NVS), which uploading the data folder
// does not erase. Older firmware kept them in SPIFFS files, which it does, and which the web
// server would also show to anyone who asked for them.

static const char* settingsName = "wifi";

static String settingKey(const char* path) {

	String key = String(path + 1);				// "/ssid.txt" becomes "ssid"
	key.replace(".txt", "");
	return key;

} // Close function

/*-----------------------------------------------------------------*/

static void saveSetting(const char* path, const String& value) {

	Preferences settings;
	String key = settingKey(path);
	bool ok = false;

	if (settings.begin(settingsName, false)) {
		settings.putString(key.c_str(), value);
		ok = settings.isKey(key.c_str()) && settings.getString(key.c_str()) == value;
		settings.end();
	}

	if (!ok) writeFile(SPIFFS, path, value.c_str());		// Better than losing it

	else if (SPIFFS.exists(path)) SPIFFS.remove(path);

} // Close function

/*-----------------------------------------------------------------*/

static String loadSetting(const char* path) {

	// A file is either from older firmware or because NVS failed, so move it to NVS

	if (SPIFFS.exists(path)) {

		String value = readFile(SPIFFS, path);
		if (!value.isEmpty()) saveSetting(path, value);		// Empty may mean it could not be read
		return value;
	}

	Preferences settings;
	String key = settingKey(path);
	String value;

	if (settings.begin(settingsName, true)) {
		if (settings.isKey(key.c_str())) value = settings.getString(key.c_str());
		settings.end();
	}

	return value;

} // Close function

/*-----------------------------------------------------------------*/

void  checkWiFiReset(boolean& wiFiYN) {

	// Check if WiFi is to be reset

	if (wiFiYN == false) {

		ssid = "blank";
		pass = "blank";
		ip = "blank";
		subnet = "blank";
		gateway = "blank";
		dns = "blank";

		saveSetting(ssidPath, ssid);
		saveSetting(passPath, pass);
		saveSetting(ipPath, ip);
		saveSetting(subnetPath, subnet);
		saveSetting(gatewayPath, gateway);
		saveSetting(dnsPath, dns);

	}

} // Close function

/*---------------------------------------------------------------- */

// WiFi title page

void wiFiTitle() {

	// WiFi title screen

	tft.setFreeFont(&FreeSans9pt7b);
	tft.setTextSize(1);
	tft.setTextColor(BLACK);
	tft.setCursor(13, 26);
	tft.println("Setting up WiFi");
	tft.setFreeFont();

	tft.setTextColor(BLACK);
	tft.setFreeFont();
	tft.setCursor(23, 50);
	tft.print("WiFi Status: ");
	tft.setCursor(23, 65);
	tft.print("SSID: ");
	tft.setCursor(23, 80);
	tft.print("IP Address: ");
	tft.setCursor(23, 95);
	tft.print("DNS Address: ");
	tft.setCursor(23, 110);
	tft.print("Gateway Address: ");
	tft.setCursor(23, 125);
	tft.print("Signal Strenght: ");
	tft.setCursor(23, 140);
	tft.print("Time Server: ");

} // Close function

/*-----------------------------------------------------------------*/

// Initialize WiFi

bool initWiFi() {

	wiFiTitle();

	outputDebugLn("");

	ssid = loadSetting(ssidPath);
	pass = loadSetting(passPath);
	ip = loadSetting(ipPath);
	subnet = loadSetting(subnetPath);
	gateway = loadSetting(gatewayPath);
	dns = loadSetting(dnsPath);

	outputDebugLn();
	outputDebugLn(ssid);
	outputDebugLn(pass);
	outputDebugLn(ip);
	outputDebugLn(subnet);
	outputDebugLn(gateway);
	outputDebugLn(dns);
	outputDebugLn();

	// If ESP32 inits successfully in station mode, recolour WiFi to red.

	drawBitmap(tft, WIFI_ICON_Y, WIFI_ICON_X, wiFiRed, WIFI_ICON_W, WIFI_ICON_H);

	// Check if settings are available to connect to WiFi.

	if (ssid == "" || ip == "") {
		outputDebugLn("Undefined SSID or IP address.");
		return false;
	}

	WiFi.mode(WIFI_STA);
	localIP.fromString(ip.c_str());
	Gateway.fromString(gateway.c_str());
	Subnet.fromString(subnet.c_str());
	dns1.fromString(dns.c_str());

	if (!WiFi.config(localIP, Gateway, Subnet, dns1)) {
		outputDebugLn("STA Failed to configure");
		return false;
	}



	WiFi.begin(ssid.c_str(), pass.c_str());
	outputDebugLn("Connecting to WiFi...");

	// If ESP32 inits successfully in station mode, recolour WiFi to amber.

	drawBitmap(tft, WIFI_ICON_Y, WIFI_ICON_X, wiFiAmber, WIFI_ICON_W, WIFI_ICON_H);

	unsigned long currentMillis = millis();
	previousMillis = currentMillis;

	while (WiFi.status() != WL_CONNECTED) {
		currentMillis = millis();
		if (currentMillis - previousMillis >= interval) {
			outputDebugLn("Failed to connect.");
			// If ESP32 fails to connect, recolour WiFi to red.
			drawBitmap(tft, WIFI_ICON_Y, WIFI_ICON_X, wiFiRed, WIFI_ICON_W, WIFI_ICON_H);
			drawWhiteBox();
			return false;
		}

	}

	outputDebugLn(WiFi.localIP());
	outputDebugLn("");
	outputDebug("RRSI: ");
	outputDebugLn(WiFi.RSSI());

	// Update TFT with settings.

	tft.setTextColor(BLACK);
	tft.setFreeFont();
	tft.setCursor(23, 50);
	tft.print("WiFi Status: ");
	tft.setTextColor(DKBLUE);
	tft.setCursor(150, 50);
	tft.print(WiFi.status());
	tft.println("");

	tft.setCursor(23, 65);
	tft.setTextColor(BLACK);
	tft.print("SSID: ");
	tft.setTextColor(DKBLUE);
	tft.setCursor(150, 65);
	tft.print(WiFi.SSID());
	tft.println("");

	tft.setCursor(23, 80);
	tft.setTextColor(BLACK);
	tft.print("IP Address: ");
	tft.setTextColor(DKBLUE);
	tft.setCursor(150, 80);
	tft.print(WiFi.localIP());
	tft.println("");

	tft.setCursor(23, 95);
	tft.setTextColor(BLACK);
	tft.print("DNS Address: ");
	tft.setTextColor(DKBLUE);
	tft.setCursor(150, 95);
	tft.print(WiFi.dnsIP());
	tft.println("");

	tft.setCursor(23, 110);
	tft.setTextColor(BLACK);
	tft.print("Gateway Address: ");
	tft.setTextColor(DKBLUE);
	tft.setCursor(150, 110);
	tft.print(WiFi.gatewayIP());
	tft.println("");

	tft.setCursor(23, 125);
	tft.setTextColor(BLACK);
	tft.print("Signal Strenght: ");
	tft.setTextColor(DKBLUE);
	tft.setCursor(150, 125);
	tft.print(WiFi.RSSI());
	tft.println("");

	tft.setCursor(23, 140);
	tft.setTextColor(BLACK);
	tft.print("Time Server: ");
	tft.setTextColor(DKBLUE);
	//tft.setCursor(150, 140);
	//tft.print(ntpServer);

	// If ESP32 inits successfully in station mode, recolour WiFi to green.

	drawBitmap(tft, WIFI_ICON_Y, WIFI_ICON_X, wiFiGreen, WIFI_ICON_W, WIFI_ICON_H);

	// Update message to advise unit is starting.

	tft.setFreeFont(&FreeSans9pt7b);
	tft.setTextSize(1);
	tft.setTextColor(BLACK);
	tft.println("");
	tft.setCursor(20, 175);
	tft.print("Unit is starting...");
	tft.setFreeFont();

	screenR = 1;

	delay(1500);	// Wait a moment.

	return true;

} // Close function.

/*-----------------------------------------------------------------*/

// Send a web page, telling the browser not to keep a copy

static void sendPage(AsyncWebServerRequest* request, const char* path) {

	AsyncWebServerResponse* response = request->beginResponse(SPIFFS, path, "text/html");
	response->addHeader("Cache-Control", "no-store");
	request->send(response);

} // Close function

/*-----------------------------------------------------------------*/

// Serve the files used by the web pages
//
// The web server tells browsers whether a file has changed by its date, but uploading the data
// folder gives every file the same blank date. Browsers would then use their old copies for
// ever, so do not let them keep the files that get edited. The fonts and icons can be kept.

static void serveWebFiles() {

	server.serveStatic("/style.css", SPIFFS, "/style.css", "no-store");
	server.serveStatic("/script.js", SPIFFS, "/script.js", "no-store");
	server.serveStatic("/", SPIFFS, "/");

} // Close function

/*-----------------------------------------------------------------*/

// Copy a form field, refusing anything that would damage the CSV file

static bool getField(AsyncWebServerRequest* request, const char* name, char* buffer, size_t size) {

	if (!request->hasParam(name, true)) return false;

	String value = request->getParam(name, true)->value();
	value.trim();

	if (value.isEmpty() || value.length() >= size) return false;

	for (size_t i = 0; i < value.length(); i++) {
		if (value[i] == ',' || value[i] == '"' || (unsigned char)value[i] < ' ') return false;
	}

	strlcpy(buffer, value.c_str(), size);
	return true;

} // Close function

/*-----------------------------------------------------------------*/

// Copy a form field that must be one of the letters allowed

static bool getLetter(AsyncWebServerRequest* request, const char* name, char* buffer, size_t size, const char* allowed) {

	return getField(request, name, buffer, size) && strlen(buffer) == 1 && strchr(allowed, buffer[0]);

} // Close function

/*-----------------------------------------------------------------*/

// Record how a web page change is progressing

static void setActionResult(uint32_t id, const char* state, const char* message) {

	xSemaphoreTake(webDataMutex, portMAX_DELAY);
	actionResults[id % actionResultSize] = { id, state, message };
	xSemaphoreGive(webDataMutex);

} // Close function

/*-----------------------------------------------------------------*/

// Pass a change to loop() and reply straight away with an id the web page can check on

static void queueWebAction(AsyncWebServerRequest* request, WebAction& action) {

	// Start from a random id, so an id from before a reboot is not mistaken for a new one

	static uint32_t nextId = (esp_random() & 0x3FFFFFFF) + 1;

	if (uxQueueSpacesAvailable(webActionQueue) == 0) {
		request->send(503, "text/plain", "Busy, please try again");
		return;
	}

	action.id = nextId++;

	setActionResult(action.id, "pending", "");
	xQueueSend(webActionQueue, &action, 0);		// Only this task adds, so there is still space

	request->send(202, "application/json", "{\"id\":" + String(action.id) + "}");

} // Close function

/*-----------------------------------------------------------------*/

// Carry out one change requested from the web page. Runs in loop()

void processWebActions() {

	WebAction action;

	if (webActionQueue == NULL || xQueueReceive(webActionQueue, &action, 0) != pdTRUE) return;

	bool ok = false;
	const char* message = "";

	switch (action.type) {

	case ACTION_MANUAL_ENTRY: {
		bleSignal entry;
		entry.title = action.title;
		entry.date = action.date;
		entry.time = action.time;
		entry.category = action.category;
		entry.percentage = action.percentage;
		entry.direction = action.direction;
		ok = appendFile(SD, fileName, entry);
		message = ok ? "Entry added successfully" : "Could not write to the SD card";
		break;
	}

	case ACTION_DELETE_LAST:
		ok = deleteLastEntry(SD, fileName);
		message = ok ? "Last entry deleted successfully" : "Could not delete the last entry";
		break;

	case ACTION_UPDATE_CATEGORY:
		ok = categorizeWebEntries(SD, fileName, action.category[0], action.direction[0]);
		message = ok ? "Entry updated successfully" : "No uncategorised entry was updated";
		break;
	}

	// Refresh the TFT, which also updates the web page

	populateArrayFromCSV(SD, fileName, dataEntries, maxEntries);
	updateTable();

	setActionResult(action.id, ok ? "done" : "failed", message);

} // Close function

/*-----------------------------------------------------------------*/

// Initialize WiFi

void initialiseWiFi() {

	if (initWiFi()) {

		// Must exist before the web server can use them

		webActionQueue = xQueueCreate(actionQueueSize, sizeof(WebAction));
		webDataMutex = xSemaphoreCreateMutex();
		latestReadings = getJSONReadings();

		// Handle the Web Server in Station Mode and route for root / web page
		server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
			sendPage(request, "/index.html");
			});

		// Serve static files from SPIFFS
		serveWebFiles();

		// Request for the latest data readings
		server.on("/readings", HTTP_GET, [](AsyncWebServerRequest* request) {
			xSemaphoreTake(webDataMutex, portMAX_DELAY);
			String json = latestReadings;
			xSemaphoreGive(webDataMutex);
			request->send(200, "application/json", json);
			});

		// Add a manual entry
		server.on("/manual-entry", HTTP_POST, [](AsyncWebServerRequest* request) {
			WebAction action = {};
			action.type = ACTION_MANUAL_ENTRY;

			if (!getField(request, "title", action.title, sizeof(action.title)) ||
				!getField(request, "date", action.date, sizeof(action.date)) ||
				!getField(request, "time", action.time, sizeof(action.time)) ||
				!getField(request, "category", action.category, sizeof(action.category)) ||
				!getField(request, "accuracy", action.percentage, sizeof(action.percentage)) ||
				!getLetter(request, "direction", action.direction, sizeof(action.direction), "EWO")) {
				request->send(400, "text/plain", "Missing or invalid field. Try refreshing the page.");
				return;
			}

			queueWebAction(request, action);
			});

		// Delete the last entry
		server.on("/delete-last-entry", HTTP_POST, [](AsyncWebServerRequest* request) {
			WebAction action = {};
			action.type = ACTION_DELETE_LAST;
			queueWebAction(request, action);
			});

		// Set the category and direction of the oldest uncategorised entry
		server.on("/update-category", HTTP_POST, [](AsyncWebServerRequest* request) {
			WebAction action = {};
			action.type = ACTION_UPDATE_CATEGORY;

			if (!getLetter(request, "category", action.category, sizeof(action.category), "APFO") ||
				!getLetter(request, "direction", action.direction, sizeof(action.direction), "EWO")) {
				request->send(400, "text/plain", "Category or direction not valid. Try refreshing the page.");
				return;
			}

			queueWebAction(request, action);
			});

		// Has a queued change been carried out yet?
		server.on("/action-status", HTTP_GET, [](AsyncWebServerRequest* request) {
			uint32_t id = request->hasParam("id") ? strtoul(request->getParam("id")->value().c_str(), NULL, 10) : 0;
			const char* state = "unknown";
			const char* message = "The unit restarted before confirming the change";

			xSemaphoreTake(webDataMutex, portMAX_DELAY);
			const WebActionResult& result = actionResults[id % actionResultSize];
			if (id != 0 && result.id == id) {
				state = result.state;
				message = result.message;
			}
			xSemaphoreGive(webDataMutex);

			request->send(200, "application/json", String("{\"state\":\"") + state + "\",\"message\":\"" + message + "\"}");
			});

		// Current date and time as JSON: { "date":"DD-MM-YYYY", "time":"HH:MM:SS" }
		server.on("/time", HTTP_GET, [](AsyncWebServerRequest* request) {
			time_t now = time(nullptr);
			struct tm timeinfo;
			localtime_r(&now, &timeinfo);
			char buf[48];
			strftime(buf, sizeof(buf), "{\"date\":\"%d-%m-%Y\",\"time\":\"%H:%M:%S\"}", &timeinfo);
			request->send(200, "application/json", buf);
			});

		// Event handling for real-time updates
		events.onConnect([](AsyncEventSourceClient* client) {
			if (client->lastId()) {
				Serial.printf("Client reconnected! Last message ID that it got is: %u\n", client->lastId());
			}
			});
		server.addHandler(&events);

		outputDebugLn("");
		outputDebugLn("Web Server Events Started...");
		outputDebugLn("");

		// Start the server
		server.begin();
		outputDebugLn("");
		outputDebugLn("Web Server Started...");
		outputDebugLn("");
	}


	else

	{
		apMode = true;	// Set variable to be true so void loop is by passed and doesnt run until false

		// WiFi title page

		wiFiTitle();

		// Initialize the ESP32 in Access Point mode, recolour to WiFI red

		drawBitmap(tft, WIFI_ICON_Y, WIFI_ICON_X, wiFiRed, WIFI_ICON_W, WIFI_ICON_H);
		delay(1000);

		// Set Access Point

		outputDebugLn("Setting AP (Access Point)");

		// Secured WPA2 Access Point. An open (NULL) AP is unreliable with modern
		// iOS/Android clients ("unable to connect"); a password (8+ chars) fixes it.

		WiFi.softAP("WIFI-MANAGER", "sirenmonitor");

		IPAddress IP = WiFi.softAPIP();
		outputDebug("AP IP address: ");
		outputDebugLn(IP);

		// Web Server Root URL For WiFi Manager Web Page

		server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
			sendPage(request, "/wifimanager.html");
			});

		serveWebFiles();

		// Get the parameters submited on the form

		server.on("/", HTTP_POST, [](AsyncWebServerRequest* request) {
			int params = request->params();
			for (int i = 0; i < params; i++) {
				const AsyncWebParameter* p = request->getParam(i);
				if (p->isPost()) {
					// HTTP POST ssid value
					if (p->name() == PARAM_INPUT_1) {
						ssid = p->value().c_str();
						outputDebug("SSID set to: ");
						outputDebugLn(ssid);
						// Save value
						saveSetting(ssidPath, ssid);
					}
					// HTTP POST pass value
					if (p->name() == PARAM_INPUT_2) {
						pass = p->value().c_str();
						outputDebug("Password set to: ");
						outputDebugLn(pass);
						// Save value
						saveSetting(passPath, pass);
					}
					// HTTP POST ip value
					if (p->name() == PARAM_INPUT_3) {
						ip = p->value().c_str();
						outputDebug("IP Address set to: ");
						outputDebugLn(ip);
						// Save value
						saveSetting(ipPath, ip);
					}
					// HTTP POST ip value
					if (p->name() == PARAM_INPUT_4) {
						subnet = p->value().c_str();
						outputDebug("Subnet Address: ");
						outputDebugLn(subnet);
						// Save value
						saveSetting(subnetPath, subnet);
					}
					// HTTP POST ip value
					if (p->name() == PARAM_INPUT_5) {
						gateway = p->value().c_str();
						outputDebug("Gateway set to: ");
						outputDebugLn(gateway);
						// Save value
						saveSetting(gatewayPath, gateway);
					}
					// HTTP POST ip value
					if (p->name() == PARAM_INPUT_6) {
						dns = p->value().c_str();
						outputDebug("DNS Address set to: ");
						outputDebugLn(dns);
						// Save value
						saveSetting(dnsPath, dns);
					}
					//Serial.printf("POST[%s]: %s\n", p->name().c_str(), p->value().c_str());
				}
			}

			request->send(200, "text/plain", "Done. ESP will restart, connect to your router and go to IP address: " + ip);
			delay(3000);

			// After saving the parameters, restart the ESP32

			ESP.restart();
			});

		server.begin();

		tft.fillRect(39, 60, 183, 109, RED);
		tft.drawRect(38, 59, 185, 111, WHITE);
		tft.drawRect(37, 58, 187, 113, WHITE);
		tft.setFreeFont(&FreeSans9pt7b);
		tft.setTextSize(1);
		tft.setTextColor(WHITE); tft.setCursor(50, 78);
		tft.print("Access Point Mode");

		tft.setFreeFont();
		tft.setTextColor(WHITE);
		tft.setCursor(50, 90);
		tft.print("Could not connect to WiFi");
		tft.setCursor(50, 106);
		tft.print("1) Using your mobile phone");
		tft.setCursor(50, 118);
		tft.print("2) Connect to WiFI Manager");
		tft.setCursor(50, 130);
		tft.print("3) Browse to 192.168.4.1");
		tft.setCursor(50, 142);
		tft.print("4) Enter network settings");
		tft.setCursor(50, 154);
		tft.print("5) Unit will then restart");

		unsigned long previousMillis = millis();
		unsigned long interval = 120000;

		while (1) {

			// Hold from starting loop while in AP mode

			unsigned long currentMillis = millis();

			// Restart after 2 minutes in case of failed reconnection with correc WiFi details

			if (currentMillis - previousMillis >= interval) {

				ESP.restart();

			}

			delay(10);	// Yield so the AP/TCP stack and task watchdog stay happy

		}

	}

} // Close function

/*-----------------------------------------------------------------*/

// Return JSON String from sensor Readings

String getJSONReadings() {

	// Get siren activity

	JsonDocument doc;
	JsonArray readings = doc["readings"].to<JsonArray>();

	for (int i = 0; i < 10; ++i) {
		JsonObject entry = readings.add<JsonObject>();
		entry["title"] = dataEntries[i].title;
		entry["date"] = dataEntries[i].date;
		entry["time"] = dataEntries[i].time;
		entry["category"] = dataEntries[i].category;
		entry["percentage"] = dataEntries[i].percentage;
		entry["direction"] = dataEntries[i].direction;
	}

	// Has the log been sent to the home server?

	JsonObject upload = doc["upload"].to<JsonObject>();
	upload["state"] = logUploadState();
	upload["text"] = logUploadText();
	upload["ms"] = logUploadDuration();

	String jsonString;
	serializeJson(doc, jsonString);
	return jsonString;

}  // Close function

/*-----------------------------------------------------------------*/

// Update webserver with latest events. Only call from loop() or setup()

void updateWebServer() {

	if (webDataMutex == NULL) return;		// Web server not started

	String message = getJSONReadings();

	xSemaphoreTake(webDataMutex, portMAX_DELAY);
	latestReadings = message;
	xSemaphoreGive(webDataMutex);

	events.send(message.c_str(), "new_readings", millis());

} // Close function

/*-----------------------------------------------------------------*/
