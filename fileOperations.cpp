// 
// fileOperations.cpp
// 

// Main libraries

#include <FS.h>						// Files system library
#include <SD.h>						// SD Card library
#include <SPIFFS.h>					// Spiffs library

// Local declarations

#include "global.h"
#include "fileOperations.h"
#include "csvLog.h"
#include "logUpload.h"
#include "mainDisplay.h"
#include "drawBitmap.h"
#include "icons.h"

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

// File name

const char* fileName = "/data.csv";			// File object to handle CSV file

// Data array

String dataReceived;						// Storing received data from Nano BLE
bleSignal dataEntries[maxEntries];			// Array to store the last 10 entries
boolean newDataReceived = false;			// Flag for each time serial data is received

/*-----------------------------------------------------------------*/

// Read File

String readFile(fs::FS& fs, const char* path) {

	Serial.printf("Reading file: %s\r\n", path);

	File file = fs.open(path);

	if (!file || file.isDirectory()) {

		outputDebugLn("- failed to open file for reading");
		return String();
	}

	String fileContent;

	while (file.available()) {

		fileContent = file.readStringUntil('\n');
		break;
	}

	return fileContent;

} // Close function.

/*-----------------------------------------------------------------*/

// Write file

void writeFile(fs::FS& fs, const char* path, const char* message) {

	Serial.printf("Writing file: %s\r\n", path);

	File file = fs.open(path, FILE_WRITE);

	if (!file) {

		outputDebugLn("- failed to open file for writing");
		return;
	}

	if (file.print(message)) {

		outputDebugLn("- file written");
	}

	else
	{
		outputDebugLn("- write failed");
	}

} // Close function.

/*-----------------------------------------------------------------*/

// List directory

void listDir(fs::FS& fs, const char* dirname, uint8_t levels) {

	Serial.printf("Listing directory: %s\n", dirname);

	File root = fs.open(dirname);

	if (!root) {
		outputDebugLn("Failed to open directory");
		return;
	}

	if (!root.isDirectory()) {
		outputDebugLn("Not a directory");
		return;
	}

	File file = root.openNextFile();

	while (file) {

		if (file.isDirectory()) {
			Serial.print("  DIR : ");
			Serial.println(file.name());
			if (levels) {
				listDir(fs, file.name(), levels - 1);
			}
		}

		else {

			Serial.print("  FILE: ");
			Serial.print(file.name());
			Serial.print("  SIZE: ");
			Serial.println(file.size());
		}

		file = root.openNextFile();
	}

} // Close function

/*-----------------------------------------------------------------*/

// Create CSV file

bool createCSVFile(const char* fileName) {

	// Open the CSV file in write mode

	File file = SD.open(fileName, FILE_WRITE);

	if (file) {

		// Write header to the file

		file.println("Test,01-01-2024,00:00:00,M,100%,O");
		file.close();
		return true;
	}

	else {
		return false;
	}

} // Close function

/*-----------------------------------------------------------------*/

// Update CSV file

bool appendFile(fs::FS& fs, const char* path, bleSignal newData) {

	Serial.printf("Appending to file: %s\r\n", path);

	// Open the file in append mode

	File file = fs.open(path, FILE_APPEND);

	if (!file) {
		outputDebugLn("Failed to open file for appending");
		return false;
	}

	// Construct the message from the bleSignal struct fields

	String message = toCSVLine(newData);
	bool ok = false;

	// Append the message to the file

	if (file.println(message)) {

		ok = true;
		
		outputDebug("Message appended = ");
		outputDebug(message);
		outputDebugLn("");
	}

	else {
		outputDebugLn("Append failed");

	}

	// Close the file

	file.close();
	logChanged();

	return ok;

} // Close function

/*-----------------------------------------------------------------*/

// Convert String to CSV line

String toCSVLine(const bleSignal& data) {

	return data.title + "," + data.date + "," + data.time + "," + data.category + "," + data.percentage + "," + data.direction;

} // Close function

/*-----------------------------------------------------------------*/

// Wait for one of the four buttons. letters has the letter to return for each button, with a
// space for a button not in use. Returns an empty string if nothing is pressed in time

static String waitForSelection(const char* letters) {

	static const int buttonX[4] = { BUTTON1_X, BUTTON2_X, BUTTON3_X, BUTTON4_X };
	static const int buttonY[4] = { BUTTON1_Y, BUTTON2_Y, BUTTON3_Y, BUTTON4_Y };
	static const int buttonW[4] = { BUTTON1_W, BUTTON2_W, BUTTON3_W, BUTTON4_W };
	static const int buttonH[4] = { BUTTON1_H, BUTTON2_H, BUTTON3_H, BUTTON4_H };

	uint16_t x, y;		// variables for touch data.
	String selection = "";

	// 1) If the screen is currently being touched, wait until the touch is released

	unsigned long releaseStart = millis();

	while (tft.getTouch(&x, &y)) {
		if (millis() - releaseStart > 2000) break;		// avoid blocking forever
		delay(10);
	}

	// 2) Wait for a new touch (user response). Use a timeout to avoid blocking forever.

	const unsigned long timeout = 15000; // ms - adjust as needed
	unsigned long start = millis();

	while (selection.isEmpty() && millis() - start < timeout) {

		if (tft.getTouch(&x, &y)) {

			// Debounce: small delay then read again to stabilise

			delay(30);
			if (!tft.getTouch(&x, &y)) continue;

			for (int i = 0; i < 4; i++) {

				if (letters[i] != ' ' &&
					x > buttonX[i] && x < buttonX[i] + buttonW[i] &&
					y > buttonY[i] && y <= buttonY[i] + buttonH[i]) {

					playTone(buzzerP, buzzerF, buzzerD);
					selection = String(letters[i]);
					break;
				}
			}
		}

		delay(20);
	}

	// Hide selection buttons

	for (int i = 0; i < 4; i++) {
		tft.fillRect(buttonX[i], buttonY[i], buttonW[i], buttonH[i], WHITE);
	}

	return selection;

} // Close function

/*-----------------------------------------------------------------*/

// Wait for category selection: Police, Ambulance, Fire or Other (false positive)

String waitForCategorySelection() {

	return waitForSelection("PAFO");

} // Close function

/*-----------------------------------------------------------------*/

// Draw the direction buttons and wait for selection: East, West or Other (not known)

String waitForDirectionSelection() {

	drawBitmap(tft, BUTTON1_Y + 1, BUTTON1_X + 1, directionEast, BUTTON1_W - 2, BUTTON1_H - 2);
	drawBitmap(tft, BUTTON2_Y + 1, BUTTON2_X + 1, directionWest, BUTTON2_W - 2, BUTTON2_H - 2);
	drawBitmap(tft, BUTTON4_Y + 1, BUTTON4_X + 1, falsePositive, BUTTON4_W - 2, BUTTON4_H - 2);

	return waitForSelection("EW O");

} // Close function

/*-----------------------------------------------------------------*/

// Categorise entries

void categorizeEntries(fs::FS& fs, const char* path) {

	bleSignal data;
	uint32_t categoryAt, directionAt;

	if (csvFindUncategorised(fs, path, data, categoryAt, directionAt)) {

		// Print the original data
		outputDebugLn("");
		outputDebug("Title:              ");
		outputDebugLn(data.title);
		outputDebug("Date:               ");
		outputDebugLn(data.date);
		outputDebug("Time:               ");
		outputDebugLn(data.time);
		outputDebug("Category:           ");
		outputDebugLn(data.category);
		outputDebug("Percentage:         ");
		outputDebug(data.percentage);
		outputDebugLn("");

		// Print and display the original data

		drawWhiteBox();

		tft.setFreeFont(&FreeSans9pt7b);
		tft.setTextSize(1);
		tft.setTextColor(BLACK);
		tft.setCursor(13, 26);
		tft.print("Update Entry");

		tft.fillRect(39, 60, 183, 40, WHITE);
		tft.setFreeFont(&FreeSans9pt7b);
		tft.setTextSize(1);
		tft.setTextColor(DKBLUE);
		tft.setCursor(20, 88);
		tft.print("Title:");
		tft.setCursor(130, 88);
		tft.println(data.title);
		tft.setCursor(20, 108);
		tft.print("Date:");
		tft.setCursor(130, 108);
		tft.println(data.date);
		tft.setCursor(20, 128);
		tft.print("Time:");
		tft.setCursor(130, 128);
		tft.println(data.time);
		tft.setCursor(20, 148);
		tft.print("Category:");
		tft.setCursor(130, 148);
		tft.println(data.category);
		tft.setCursor(20, 168);
		tft.print("Accuracy:");
		tft.setCursor(130, 168);
		tft.println(data.percentage);

		tft.setCursor(20, 188);
		tft.print("Direction:");
		tft.setCursor(130, 188);
		tft.println(data.direction);

		// Both must be chosen. If either times out nothing is saved, so the entry stays as "U"

		String category = waitForCategorySelection();

		if (!category.isEmpty()) {

			// Show the choice made, and ask for the direction

			tft.fillRect(125, 133, 120, 20, WHITE);
			tft.setCursor(130, 148);
			tft.print(category);

			tft.fillRect(13, 12, 145, 20, WHITE);
			tft.setTextColor(BLACK);
			tft.setCursor(13, 26);
			tft.print("Set Direction");

			String direction = waitForDirectionSelection();

			if (!direction.isEmpty()) {

				csvSetEntry(fs, path, categoryAt, directionAt, category[0], direction[0]);
			}
		}

	}

	else {

		// Display a message on the TFT saying no 'U' was found

		drawWhiteBox();

		tft.fillRect(39, 60, 183, 40, WHITE);
		tft.setFreeFont(&FreeSans12pt7b);
		tft.setTextSize(1);
		tft.setTextColor(DKBLUE); tft.setCursor(40, 88);
		tft.print("All Categories Set");

		delay(1500);

	}

} // Close function

/*-----------------------------------------------------------------*/

// Update the oldest uncategorised entry from the web page

bool categorizeWebEntries(fs::FS& fs, const char* path, char newCategory, char newDirection) {

	bleSignal data;
	uint32_t categoryAt, directionAt;

	return csvFindUncategorised(fs, path, data, categoryAt, directionAt) &&
		csvSetEntry(fs, path, categoryAt, directionAt, newCategory, newDirection);

} // Close function

/*-----------------------------------------------------------------*/

// Function to add a manual entry to the CSV file. Returns false if cancelled

bool addManualEntry(fs::FS& fs, const char* path) {

	// Get current time and date

	char timeBuffer[20];
	time_t now = time(nullptr);
	strftime(timeBuffer, sizeof(timeBuffer), "%d-%m-%Y,%H:%M:%S", localtime(&now));

	// Construct the new entry with 'M' for manual and update the category

	String tempCat = waitForCategorySelection();

	if (tempCat.isEmpty()) return false;

	tft.fillRect(15, 60, 233, 40, LTRED);
	tft.setCursor(50, 88);
	tft.print("Select direction");

	String tempDir = waitForDirectionSelection();

	if (tempDir.isEmpty()) return false;

	String newEntry = "Manual," + String(timeBuffer) + ",ME-" + tempCat + ",100%," + tempDir;

	// Open the file in append mode

	File file = fs.open(path, FILE_APPEND);

	if (!file) {

		Serial.println("Failed to open file for appending.");
		return false;

	}

	// Append the new entry

	bool ok = file.println(newEntry) > 0;
	file.close();
	logChanged();

	Serial.println("Manual entry added: " + newEntry);

	return ok;

} // Close function

/*-----------------------------------------------------------------*/

// Take a copy of the CSV file

bool createDataCopy(fs::FS& fs, const char* path) {

	bool createCopy = areYouSure();

	if (createCopy == true) {

		int counter = 1;
		String baseFilename = path;
		baseFilename.replace(".csv", "");  // Remove the .csv extension to append numbers
		String newFilename = baseFilename + String(counter) + ".csv";

		// Check for existing files and increment the counter to find a new filename

		while (fs.exists(newFilename.c_str())) {
			counter++;
			newFilename = baseFilename + String(counter) + ".csv";
		}

		return csvCopy(fs, path, newFilename.c_str());

	}

	else return false;

} // Close function

/*-----------------------------------------------------------------*/

// Automatic data copy (no confirmation prompt)

bool createDataCopyAuto(fs::FS& fs, const char* path) {

	// Find next filename: path is e.g. "/data.csv"
	int counter = 1;
	String baseFilename = path;
	baseFilename.replace(".csv", "");  // Remove the .csv extension to append numbers
	String newFilename = baseFilename + String(counter) + ".csv";

	// Increment until unused name found
	while (fs.exists(newFilename.c_str())) {
		counter++;
		newFilename = baseFilename + String(counter) + ".csv";
	}

	return csvCopy(fs, path, newFilename.c_str());

} // Close function

/*-----------------------------------------------------------------*/

// Delete last entry

bool deleteLastEntry(fs::FS& fs, const char* path) {

	return csvDeleteLast(fs, path);

} // Close function

/*-----------------------------------------------------------------*/
