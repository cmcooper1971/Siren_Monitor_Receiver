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
#include "mainDisplay.h"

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

		file.println("Test,01-01-2024,00:00:00,M,100%");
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

	return ok;

} // Close function

/*-----------------------------------------------------------------*/

// Convert String to CSV line

String toCSVLine(const bleSignal& data) {

	return data.title + "," + data.date + "," + data.time + "," + data.category + "," + data.percentage;

} // Close function

/*-----------------------------------------------------------------*/

// Wait for category selection

String waitForCategorySelection() {

	uint16_t x, y;		// variables for touch data.

	// 1) If the screen is currently being touched, wait until the touch is released
	unsigned long releaseStart = millis();
	while (tft.getTouch(&x, &y)) {
		// avoid blocking forever
		if (millis() - releaseStart > 2000) break;
		delay(10);
	}

	// 2) Wait for a new touch (user response). Use a timeout to avoid blocking forever.
	const unsigned long timeout = 15000; // ms - adjust as needed
	unsigned long start = millis();
	while (millis() - start < timeout) {
		if (tft.getTouch(&x, &y)) {
			// Debounce: small delay then read again to stabilise
			delay(30);
			if (!tft.getTouch(&x, &y)) continue;

			// Button one = P (Police)
			if ((x > BUTTON1_X) && (x < (BUTTON1_X + BUTTON1_W))) {
				if ((y > BUTTON1_Y) && (y <= (BUTTON1_Y + BUTTON1_H))) {
					playTone(buzzerP, buzzerF, buzzerD);
					outputDebugLn("");
					outputDebug("Button 1 pressed - P Returned");
					outputDebugLn("");
					// hide selection buttons
					tft.fillRect(BUTTON1_X, BUTTON1_Y, BUTTON1_W, BUTTON1_H, WHITE);
					tft.fillRect(BUTTON2_X, BUTTON2_Y, BUTTON2_W, BUTTON2_H, WHITE);
					tft.fillRect(BUTTON3_X, BUTTON3_Y, BUTTON3_W, BUTTON3_H, WHITE);
					tft.fillRect(BUTTON4_X, BUTTON4_Y, BUTTON4_W, BUTTON4_H, WHITE);
					return "P";
				}
			}

			// Button two = A (Ambulance)
			if ((x > BUTTON2_X) && (x < (BUTTON2_X + BUTTON2_W))) {
				if ((y > BUTTON2_Y) && (y <= (BUTTON2_Y + BUTTON2_H))) {
					playTone(buzzerP, buzzerF, buzzerD);
					outputDebugLn("");
					outputDebug("Button 2 pressed - A Returned");
					outputDebugLn("");
					tft.fillRect(BUTTON1_X, BUTTON1_Y, BUTTON1_W, BUTTON1_H, WHITE);
					tft.fillRect(BUTTON2_X, BUTTON2_Y, BUTTON2_W, BUTTON2_H, WHITE);
					tft.fillRect(BUTTON3_X, BUTTON3_Y, BUTTON3_W, BUTTON3_H, WHITE);
					tft.fillRect(BUTTON4_X, BUTTON4_Y, BUTTON4_W, BUTTON4_H, WHITE);
					return "A";
				}
			}

			// Button three = F (Fire)
			if ((x > BUTTON3_X) && (x < (BUTTON3_X + BUTTON3_W))) {
				if ((y > BUTTON3_Y) && (y <= (BUTTON3_Y + BUTTON3_H))) {
					playTone(buzzerP, buzzerF, buzzerD);
					outputDebugLn("");
					outputDebug("Button 3 hit - F Returned");
					outputDebugLn("");
					tft.fillRect(BUTTON1_X, BUTTON1_Y, BUTTON1_W, BUTTON1_H, WHITE);
					tft.fillRect(BUTTON2_X, BUTTON2_Y, BUTTON2_W, BUTTON2_H, WHITE);
					tft.fillRect(BUTTON3_X, BUTTON3_Y, BUTTON3_W, BUTTON3_H, WHITE);
					tft.fillRect(BUTTON4_X, BUTTON4_Y, BUTTON4_W, BUTTON4_H, WHITE);
					return "F";
				}
			}

			// Button four = O (Other / False positive)
			if ((x > BUTTON4_X) && (x < (BUTTON4_X + BUTTON4_W))) {
				if ((y > BUTTON4_Y) && (y <= (BUTTON4_Y + BUTTON4_H))) {
					playTone(buzzerP, buzzerF, buzzerD);
					outputDebugLn("");
					outputDebug("Button 4 hit - O Returned");
					outputDebugLn("");
					tft.fillRect(BUTTON1_X, BUTTON1_Y, BUTTON1_W, BUTTON1_H, WHITE);
					tft.fillRect(BUTTON2_X, BUTTON2_Y, BUTTON2_W, BUTTON2_H, WHITE);
					tft.fillRect(BUTTON3_X, BUTTON3_Y, BUTTON3_W, BUTTON3_H, WHITE);
					tft.fillRect(BUTTON4_X, BUTTON4_Y, BUTTON4_W, BUTTON4_H, WHITE);
					return "O";
				}
			}

			// If touch was elsewhere, ignore and keep waiting until timeout
		}
		delay(20);
	}

	// Timeout: hide selection buttons and return empty to indicate cancel
	tft.fillRect(BUTTON1_X, BUTTON1_Y, BUTTON1_W, BUTTON1_H, WHITE);
	tft.fillRect(BUTTON2_X, BUTTON2_Y, BUTTON2_W, BUTTON2_H, WHITE);
	tft.fillRect(BUTTON3_X, BUTTON3_Y, BUTTON3_W, BUTTON3_H, WHITE);
	tft.fillRect(BUTTON4_X, BUTTON4_Y, BUTTON4_W, BUTTON4_H, WHITE);
	return "";
} // Close function

/*-----------------------------------------------------------------*/

// Categorise entries

void categorizeEntries(fs::FS& fs, const char* path) {

	bleSignal data;
	uint32_t offset;

	if (csvFindUncategorised(fs, path, data, offset)) {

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

		// Update the category. Nothing is returned if no button was pressed in time

		String category = waitForCategorySelection();

		if (category.length() == 1) {

			csvSetCategory(fs, path, offset, category[0]);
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

bool categorizeWebEntries(fs::FS& fs, const char* path, char newCategory) {

	bleSignal data;
	uint32_t offset;

	return csvFindUncategorised(fs, path, data, offset) && csvSetCategory(fs, path, offset, newCategory);

} // Close function

/*-----------------------------------------------------------------*/

// Function to add a manual entry to the CSV file

void addManualEntry(fs::FS& fs, const char* path) {

	// Get current time and date

	char timeBuffer[20];
	time_t now = time(nullptr);
	strftime(timeBuffer, sizeof(timeBuffer), "%d-%m-%Y,%H:%M:%S", localtime(&now));

	// Construct the new entry with 'M' for manual and update the category

	String tempCat = waitForCategorySelection();

	String newEntry = "Manual," + String(timeBuffer) + ",ME-" + tempCat + ",100%";

	// Open the file in append mode

	File file = fs.open(path, FILE_APPEND);

	if (!file) {

		Serial.println("Failed to open file for appending.");
		return;

	}

	// Append the new entry

	file.println(newEntry);
	file.close();

	Serial.println("Manual entry added: " + newEntry);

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
