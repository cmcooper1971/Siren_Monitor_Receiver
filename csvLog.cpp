//
// csvLog.cpp - fast, reboot-safe operations on the siren log
//
// Rows are changed in place rather than by rewriting the whole file, so there is no
// moment at which the log does not exist on the card, and the time taken by an edit
// does not depend on a full rewrite.
//

#include <unistd.h>					// truncate()

#include "csvLog.h"

static const size_t TAIL_SIZE = 4096;		// Plenty for 10 rows of approx. 36 characters
static char ioBuffer[TAIL_SIZE + 1];		// Shared, as only loop() uses these functions

/*-----------------------------------------------------------------*/

// Split a row into its five fields

static bool parseRow(const String& line, bleSignal& data) {

	int c1 = line.indexOf(',');
	int c2 = (c1 < 0) ? -1 : line.indexOf(',', c1 + 1);
	int c3 = (c2 < 0) ? -1 : line.indexOf(',', c2 + 1);
	int c4 = (c3 < 0) ? -1 : line.indexOf(',', c3 + 1);

	if (c4 < 0) return false;

	data.title = line.substring(0, c1);
	data.date = line.substring(c1 + 1, c2);
	data.time = line.substring(c2 + 1, c3);
	data.category = line.substring(c3 + 1, c4);
	data.percentage = line.substring(c4 + 1);

	data.title.trim();
	data.date.trim();
	data.time.trim();
	data.category.trim();
	data.percentage.trim();

	return true;

} // Close function

/*-----------------------------------------------------------------*/

// Load the end of the file into ioBuffer. start is the file position of ioBuffer[0]

static bool loadTail(fs::FS& fs, const char* path, uint32_t& start, size_t& length) {

	File file = fs.open(path, FILE_READ);

	if (!file) return false;

	size_t size = file.size();

	start = (size > TAIL_SIZE) ? size - TAIL_SIZE : 0;
	length = size - start;

	bool ok = file.seek(start) && file.read((uint8_t*)ioBuffer, length) == length;

	file.close();
	ioBuffer[ok ? length : 0] = '\0';

	return ok;

} // Close function

/*-----------------------------------------------------------------*/

// Step back to the previous non-blank row in ioBuffer. end is moved to the start of that row

static bool previousRow(size_t& end, uint32_t start, size_t& rowStart, size_t& rowEnd) {

	while (end > 0 && isspace((unsigned char)ioBuffer[end - 1])) end--;

	if (end == 0) return false;

	rowEnd = end;

	while (end > 0 && ioBuffer[end - 1] != '\n') end--;

	// The row began before the buffer did, so it is incomplete

	if (end == 0 && start > 0) return false;

	rowStart = end;
	return true;

} // Close function

/*-----------------------------------------------------------------*/

int csvReadLatest(fs::FS& fs, const char* path, bleSignal* entries, int maxRows) {

	uint32_t start;
	size_t end, rowStart, rowEnd;

	if (!loadTail(fs, path, start, end)) return -1;

	int count = 0;

	while (count < maxRows && previousRow(end, start, rowStart, rowEnd)) {

		ioBuffer[rowEnd] = '\0';

		if (parseRow(String(ioBuffer + rowStart), entries[count])) count++;

	}

	return count;

} // Close function

/*-----------------------------------------------------------------*/

bool csvFindUncategorised(fs::FS& fs, const char* path, bleSignal& entry, uint32_t& offset) {

	File file = fs.open(path, FILE_READ);

	if (!file) return false;

	String line;
	uint32_t position = 0;			// File position of the byte being looked at
	uint32_t rowNumber = 0;
	bool headerPresent = false;
	int commas = 0;					// Commas so far in this row
	int fieldLength = 0;			// Non-space characters so far in the category
	uint32_t candidate = 0;			// Position of a "U" in the category
	bool isU = false;
	bool found = false;
	size_t length;

	while (!found && (length = file.read((uint8_t*)ioBuffer, TAIL_SIZE)) > 0) {

		size_t lineFrom = 0;

		for (size_t i = 0; i < length; i++, position++) {

			char c = ioBuffer[i];

			if (c == '\n') {

				line.concat(ioBuffer + lineFrom, i - lineFrom);
				lineFrom = i + 1;

				if (rowNumber == 0) headerPresent = line.startsWith("Title,");

				// The row straight after the header has never been offered for update (it used to
				// be read as part of the header). Keep skipping it, so that an old entry is not
				// changed in place of a new one.

				bool skip = headerPresent && rowNumber <= 1;

				if (!skip && commas >= 4 && isU && fieldLength == 1 && parseRow(line, entry)) {
					offset = candidate;
					found = true;
					break;
				}

				line = "";
				rowNumber++;
				commas = 0;
				fieldLength = 0;
				isU = false;
			}

			else if (c == ',') commas++;

			else if (commas == 3 && !isspace((unsigned char)c)) {
				fieldLength++;
				isU = (c == 'U');
				candidate = position;
			}
		}

		if (!found && lineFrom < length) line.concat(ioBuffer + lineFrom, length - lineFrom);

	}

	file.close();
	return found;

} // Close function

/*-----------------------------------------------------------------*/

bool csvSetCategory(fs::FS& fs, const char* path, uint32_t offset, char category) {

	File file = fs.open(path, "r+");		// Read and write, without emptying the file

	if (!file) return false;

	// Make sure this really is a "U" before changing it

	bool ok = file.seek(offset) && file.read() == 'U' && file.seek(offset) && file.write((uint8_t)category) == 1;

	file.close();

	if (!ok) return false;

	// Writes are buffered, so read back to be sure it reached the card

	file = fs.open(path, FILE_READ);
	ok = file && file.seek(offset) && file.read() == category;
	file.close();

	return ok;

} // Close function

/*-----------------------------------------------------------------*/

bool csvDeleteLast(fs::FS& fs, const char* path) {

	uint32_t start;
	size_t end, rowStart, rowEnd;

	if (!loadTail(fs, path, start, end)) return false;

	if (!previousRow(end, start, rowStart, rowEnd)) return false;

	// Never delete the header

	if (start + rowStart == 0 && strncmp(ioBuffer, "Title,", 6) == 0) return false;

	if (!fs.mountpoint()) return false;

	// Arduino's File cannot shorten a file, but the underlying file system can

	String fullPath = String(fs.mountpoint()) + path;

	return truncate(fullPath.c_str(), start + rowStart) == 0;

} // Close function

/*-----------------------------------------------------------------*/

bool csvCopy(fs::FS& fs, const char* from, const char* to) {

	File source = fs.open(from, FILE_READ);

	if (!source) return false;

	File target = fs.open(to, FILE_WRITE);

	if (!target) {
		source.close();
		return false;
	}

	size_t expected = source.size();
	size_t length;
	bool ok = true;

	while (ok && (length = source.read((uint8_t*)ioBuffer, TAIL_SIZE)) > 0) {
		ok = target.write((uint8_t*)ioBuffer, length) == length;
	}

	source.close();
	target.close();

	// Check the size on the card, in case it is full

	target = fs.open(to, FILE_READ);
	ok = ok && target && target.size() == expected;
	target.close();

	return ok;

} // Close function

/*-----------------------------------------------------------------*/

void csvRecover(fs::FS& fs, const char* path) {

	String tempPath = String(path) + ".tmp";

	if (!fs.exists(tempPath.c_str())) return;

	// Older firmware deleted the log and then renamed the .tmp file. If the log is missing
	// then the .tmp file is the complete, updated log.

	if (!fs.exists(path)) {

		bool ok = fs.rename(tempPath.c_str(), path);
		Serial.println(ok ? "Log recovered from .tmp file" : "Log recovery failed");
		return;
	}

	File log = fs.open(path, FILE_READ);
	File temp = fs.open(tempPath.c_str(), FILE_READ);

	if (!log || !temp) return;

	size_t logSize = log.size();
	size_t tempSize = temp.size();

	log.close();
	temp.close();

	// A smaller .tmp is only a part finished rewrite. A larger one may be the real history,
	// left behind when a new log was started, so keep it.

	if (tempSize <= logSize) {
		fs.remove(tempPath.c_str());
		return;
	}

	String keepPath = String(path);
	keepPath.replace(".csv", ".recovered.csv");

	if (!fs.exists(keepPath.c_str())) {
		fs.rename(tempPath.c_str(), keepPath.c_str());
		Serial.println("Larger .tmp file kept as " + keepPath);
	}

} // Close function

/*-----------------------------------------------------------------*/
