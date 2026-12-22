// 
// 
// 

// Location declarations

#include "parseDataReceived.h"
#include "global.h"
#include "fileOperations.h"
#include "mainDisplay.h"
#include "csvLog.h"
#include "wifiSystem.h"

// Debug serial prints

#define DEBUG 0

#if DEBUG==1
#define outputDebug(x); Serial.print(x);
#define outputDebugLn(x); Serial.println(x);
#else
#define outputDebug(x); 
#define outputDebugLn(x); 
#endif

// Variables

int numEntries = 0;												// Number of entries currently in the array
unsigned long lastEventTime = 0;								// Time since the last event was recognized
const unsigned long firstDetectionTimeCheckPeriod = 5000;		// Period to wait before recognizing a new event

unsigned long waitSinceLastEventTime = 0;						// Time since the next event wait period
const unsigned long waitDetectionPeriod = 10000;				// Period to wait before recognizing a new event

/*-----------------------------------------------------------------*/

// Parse data from serial

void parseData() {

	// Event count

	static byte eventCount = 0;
	static const byte totalEvents = 2;

	// Set current millis time

	unsigned long currentMillis = millis();

	// Read data into String

	dataReceived = "";
	dataReceived = Serial2.readStringUntil('%');		// '%' isnt included in the data

	outputDebug("Data received from Serial 2: ");
	outputDebugLn(dataReceived);
	outputDebugLn("");

	// Parse the received data

	bleSignal newData = parseDataS(dataReceived);

	// Check if the title and percentage are not blank

	if (!newData.title.isEmpty() || !newData.percentage.isEmpty()) {

		// Check if signal is within first wait period

		if (currentMillis - waitSinceLastEventTime >= waitDetectionPeriod) {

			// Check if over all period has exceeded and reset event count

			if ((currentMillis - lastEventTime >= firstDetectionTimeCheckPeriod)) {

				eventCount = 0;

				Serial.print("Reset Event Count:  ");
				Serial.println(eventCount);

			}

			// Increment event count

			eventCount++;

			// Update the last event time

			lastEventTime = currentMillis;

			Serial.print("Event Count:          ");
			Serial.println(eventCount);

			// Check if event count has reached preset quantity and within time period

			if (eventCount >= totalEvents && (currentMillis - lastEventTime <= firstDetectionTimeCheckPeriod)) {

				Serial.print("Event Count:          ");
				Serial.println(eventCount);

				Serial.println("Event detected");

				// Update display

				newDataReceived = true;

				// Add the new entry to the array

				addEntryToArray(newData);

				// Update CSV file with the new entry

				appendFile(SD, fileName, newData);

				// Update the last event time

				lastEventTime = currentMillis;

				// clear event count

				Serial.print("Reset Event Count*: ");
				Serial.println(eventCount);

				waitSinceLastEventTime = currentMillis;

				eventCount = 0;

			}

			// Display received data

			if (DEBUG == 1) {

				Serial.println("");
				Serial.println("New Data in Parse Data Received");
				Serial.println("");
				Serial.print("Title:      ");
				Serial.println(newData.title);
				Serial.print("Date:       ");
				Serial.println(newData.date);
				Serial.print("Time:       ");
				Serial.println(newData.time);
				Serial.print("Catagory:   ");
				Serial.println(newData.category);
				Serial.print("Accuracy:   ");
				Serial.println(newData.percentage);
				Serial.println();

			}

		}

		else {

			// After successful event, wait 10 seconds before a new event can be recorded

			Serial.print("Wait 10 seconds...");
			Serial.println("");

		}

	}

	else {
		outputDebugLn("Error: Title or percentage is blank!");
		clearSerialBuffer();

		return;

	}

}  // Close function

/*-----------------------------------------------------------------*/

// CSV data parsing

bleSignal parseDataS(String dataReceived) {

	bleSignal newData;

	// Ensure struct is empty

	newData.title = "";
	newData.date = "";
	newData.time = "";
	newData.category = "";
	newData.percentage = "";
	newData.direction = "U";		// Not known until set by the user
	
	// Get current local time

	struct tm timeinfo;
	if (getLocalTime(&timeinfo)) {

		// Extract date from timeinfo

		char date[11]; // Format: DD-MM-YYYY

		snprintf(date, sizeof(date), "%02d-%02d-%04d", timeinfo.tm_mday, timeinfo.tm_mon + 1, timeinfo.tm_year + 1900);

		// Assign date to newData

		newData.date = String(date);

		// Extract time from timeinfo

		char time[9]; // Format: HH:MM:SS

		snprintf(time, sizeof(time), "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);

		// Assign time to newData

		newData.time = String(time);
	}

	// Find the positions of the commas

	int commaIndex1 = dataReceived.indexOf(',');

	int commaIndex2 = dataReceived.indexOf(',', commaIndex1 + 1);

	if (commaIndex1 != -1 && commaIndex2 != -1) {

		// Extract and trim title - Trim is needed to remove control characters from serial inputs

		newData.title = dataReceived.substring(0, commaIndex1);

		newData.title.trim();		// Properly apply trim to the extracted substring

		// Extract and trim category

		newData.category = dataReceived.substring(commaIndex1 + 1, commaIndex2);

		newData.category.trim();	// Properly apply trim to the extracted substring

		// Extract and trim percentage

		newData.percentage = dataReceived.substring(commaIndex2 + 1);

		newData.percentage.trim();  // Properly apply trim to the extracted substring
		newData.percentage += '%';	// Append percentage sign

	}

	return newData;

}  // Close function

/*-----------------------------------------------------------------*/

// Update temporary array

void addEntryToArray(bleSignal entry) {

	// Shift existing entries to make space for the new entry

	for (int i = maxEntries - 1; i > 0; i--) {
		dataEntries[i] = dataEntries[i - 1];
	}

	// Add the new entry to the first position in the array

	dataEntries[0] = entry;

	// Update the number of entries

	numEntries = min(numEntries + 1, maxEntries);

} // Close function

/*-----------------------------------------------------------------*/

// Populate temporary array from CSV file

void populateArrayFromCSV(fs::FS& fs, const char* path, bleSignal* dataEntries, int maxEntries) {

	// Clear first, so a deleted row does not stay behind when there are less than 10

	for (int i = 0; i < maxEntries; i++) {
		dataEntries[i] = bleSignal();
	}

	// Read the newest rows from the end of the file

	int count = csvReadLatest(fs, path, dataEntries, maxEntries);

	if (count < 0) {
		outputDebugLn("Failed to read CSV file");
		count = 0;
	}

	numEntries = count;

} // Close function

/*-----------------------------------------------------------------*/

// Update table on TFT display

void updateTable() {

	drawWhiteBox();

	tft.setFreeFont(&FreeSans9pt7b);
	tft.setTextSize(1);
	tft.setTextColor(BLACK);
	tft.setCursor(13, 26);
	tft.print("Siren Monitor");

	tft.setFreeFont();
	tft.setTextColor(BLACK);

	// Column positions. Characters are 6 pixels wide

	const int timeX = 15, dateX = 72, typeX = 141, dirX = 180, accX = 213;

	tft.setCursor(timeX, 47);
	tft.print("Time");
	tft.setCursor(dateX, 47);
	tft.print("Date");
	tft.setCursor(typeX, 47);
	tft.print("Type");
	tft.setCursor(dirX, 47);
	tft.print("Dir");
	tft.setCursor(accX, 47);
	tft.print("Acc");
	tft.drawFastHLine(15, 55, 230, BLACK);

	for (int i = 0; i < maxEntries; i++) {

		int rowY = 60 + i * 13;

		tft.setCursor(timeX, rowY);
		tft.print(dataEntries[i].time);
		tft.setCursor(dateX, rowY);
		tft.print(dataEntries[i].date);
		tft.setCursor(typeX, rowY);
		tft.print(dataEntries[i].category);
		tft.setCursor(dirX, rowY);
		tft.print(dataEntries[i].direction);
		tft.setCursor(accX, rowY);
		tft.print(dataEntries[i].percentage);
	}

	newDataReceived = false;

	// Send the same data to the web page

	updateWebServer();

} // Close function


/*-----------------------------------------------------------------*/
// Clear any serial data

void clearSerialBuffer() {

	while (Serial.available() > 0) {
		char c = Serial.read(); // Read and discard each character
	}

} // Close function

/*-----------------------------------------------------------------*/
