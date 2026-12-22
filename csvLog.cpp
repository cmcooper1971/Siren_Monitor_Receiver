//
// csvLog.cpp - fast, reboot-safe operations on the siren log
//
// Rows are changed in place rather than by rewriting the whole file, so there is no
// moment at which the log does not exist on the card, and the time taken by an edit
// does not depend on a full rewrite. The one exception is csvAddDirection().
//
// Row format: title,date,time,category,percentage,direction
//

#include <unistd.h>					// truncate()

#include "csvLog.h"
#include "logUpload.h"

static const size_t TAIL_SIZE = 4096;		// Plenty for 10 rows of approx. 36 characters
static char ioBuffer[TAIL_SIZE + 1];		// Shared, as only loop() uses these functions

/*-----------------------------------------------------------------*/

// Reads a file one row at a time, using ioBuffer

class RowReader {

public:

	RowReader(File& file) : file(file) {}

	// start is the position of the row in the file. The line ending is not included

	bool next(String& row, uint32_t& start) {

		row = "";
		start = position;

		while (true) {

			if (used == length) {
				length = file.read((uint8_t*)ioBuffer, TAIL_SIZE);
				used = 0;
				if (length == 0) return row.length() > 0;
			}

			const char* from = ioBuffer + used;
			const char* newLine = (const char*)memchr(from, '\n', length - used);
			size_t count = newLine ? newLine - from : length - used;

			row.concat(from, count);
			used += count;
			position += count;

			if (newLine) {
				used++;
				position++;
				return true;
			}
		}
	}

	// How far through the file it has got

	uint32_t bytesRead() const { return position; }

private:

	File& file;
	size_t length = 0;
	size_t used = 0;
	uint32_t position = 0;
};

/*-----------------------------------------------------------------*/

static int countCommas(const String& row) {

	int count = 0;

	for (const char* c = row.c_str(); *c; c++) if (*c == ',') count++;

	return count;

} // Close function

/*-----------------------------------------------------------------*/

// Find where a field's letter is in a row. Returns -1 unless the field is a single letter

static int letterPosition(const String& row, int field) {

	int found = -1;

	for (int i = 0; row.c_str()[i]; i++) {

		char c = row.c_str()[i];

		if (c == ',') field--;

		else if (field == 0 && !isspace((unsigned char)c)) {
			if (found >= 0) return -1;
			found = i;
		}
	}

	return found;

} // Close function

/*-----------------------------------------------------------------*/

// Split a row into its fields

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

	int c5 = line.indexOf(',', c4 + 1);

	data.percentage = (c5 < 0) ? line.substring(c4 + 1) : line.substring(c4 + 1, c5);
	data.direction = (c5 < 0) ? String("O") : line.substring(c5 + 1);

	data.title.trim();
	data.date.trim();
	data.time.trim();
	data.category.trim();
	data.percentage.trim();
	data.direction.trim();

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

bool csvFindUncategorised(fs::FS& fs, const char* path, bleSignal& entry, uint32_t& categoryAt, uint32_t& directionAt) {

	File file = fs.open(path, FILE_READ);

	if (!file) return false;

	RowReader reader(file);
	String row;
	uint32_t start;
	bool found = false;

	while (!found && reader.next(row, start)) {

		int category = letterPosition(row, 3);
		int direction = letterPosition(row, 5);

		if (category >= 0 && direction >= 0 && row.c_str()[category] == 'U') {
			categoryAt = start + category;
			directionAt = start + direction;
			found = parseRow(row, entry);
		}
	}

	file.close();
	return found;

} // Close function

/*-----------------------------------------------------------------*/

int csvCountUnclassified(fs::FS& fs, const char* path) {

	File file = fs.open(path, FILE_READ);

	if (!file) return -1;

	size_t size = file.size();

	RowReader reader(file);
	String row;
	uint32_t start;
	int count = 0;

	while (reader.next(row, start)) {

		// The category is the fourth field

		int from = 0;

		for (int field = 0; field < 3 && from >= 0; field++) {
			from = row.indexOf(',', from);
			if (from >= 0) from++;
		}

		if (from < 0) continue;

		int to = row.indexOf(',', from);
		String category = (to < 0) ? row.substring(from) : row.substring(from, to);

		category.trim();

		if (strcasecmp(category.c_str(), "U") == 0 || strcasecmp(category.c_str(), "ME-U") == 0) count++;
	}

	file.close();

	// A read error looks the same as the end of the file, so check it got there

	return (size > 0 && reader.bytesRead() == size) ? count : -1;

} // Close function

/*-----------------------------------------------------------------*/

// Change one letter in the file, but only if it is currently one of those expected

static bool replaceLetter(fs::FS& fs, const char* path, uint32_t position, const char* expected, char letter) {

	File file = fs.open(path, "r+");		// Read and write, without emptying the file

	if (!file || !file.seek(position)) return false;

	int current = file.read();

	bool ok = current > 0 && strchr(expected, current) && file.seek(position) && file.write((uint8_t)letter) == 1;

	file.close();

	if (!ok) return false;

	// Writes are buffered, so read back to be sure it reached the card

	file = fs.open(path, FILE_READ);
	ok = file && file.seek(position) && file.read() == letter;
	file.close();

	return ok;

} // Close function

/*-----------------------------------------------------------------*/

bool csvSetEntry(fs::FS& fs, const char* path, uint32_t categoryAt, uint32_t directionAt, char category, char direction) {

	// Category last, as "U" there is what marks the row as still to do. If there is a reboot
	// between the two, the row will be offered again.

	bool ok = replaceLetter(fs, path, directionAt, "UEWO", direction) && replaceLetter(fs, path, categoryAt, "U", category);

	logChanged();		// Even if it failed, as part of it may have been written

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

	bool ok = truncate(fullPath.c_str(), start + rowStart) == 0;

	logChanged();

	return ok;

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

bool csvAddDirection(fs::FS& fs, const char* path) {

	File source = fs.open(path, FILE_READ);

	if (!source) return false;

	String row;
	uint32_t start;
	bool needed = false;

	RowReader check(source);

	while (!needed && check.next(row, start)) needed = (countCommas(row) == 4);

	if (!needed) {
		source.close();
		return true;
	}

	Serial.println("Adding the direction column to the log...");

	// Write a complete new file first, leaving the log alone

	String newPath = String(path) + ".new";
	File target = fs.open(newPath.c_str(), FILE_WRITE);

	if (!target || !source.seek(0)) return false;

	RowReader reader(source);
	size_t expected = 0;
	bool ok = true;
	bool afterHeader = false;

	while (ok && reader.next(row, start)) {

		row.trim();

		if (row.length() == 0) continue;

		bool isHeader = row.startsWith("Title,");

		if (countCommas(row) == 4) {

			// The first entry was never offered for update, as it used to be read as part of
			// the header, so its category has been left as "U"

			int category = letterPosition(row, 3);

			if (afterHeader && category >= 0 && row.c_str()[category] == 'U') {
				row = row.substring(0, category) + "O" + row.substring(category + 1);
			}

			row = row + (isHeader ? ",Direction" : ",O");
		}

		row = row + "\r\n";
		ok = target.write((const uint8_t*)row.c_str(), row.length()) == row.length();
		expected += row.length();
		afterHeader = isHeader;
	}

	source.close();
	target.close();

	// Check the size on the card, in case it is full

	target = fs.open(newPath.c_str(), FILE_READ);
	ok = ok && target && target.size() == expected;
	target.close();

	if (!ok) {
		fs.remove(newPath.c_str());
		Serial.println("Could not add the direction column");
		return false;
	}

	// Keep the original, without replacing an earlier backup

	String base = String(path);
	base.replace(".csv", ".before-direction");

	String backupPath = base + ".csv";

	while (fs.exists(backupPath.c_str())) {
		base = base + "-";
		backupPath = base + ".csv";
	}

	// If there is a reboot between these two, csvRecover() completes the job

	return fs.rename(path, backupPath.c_str()) && fs.rename(newPath.c_str(), path);

} // Close function

/*-----------------------------------------------------------------*/

void csvRecover(fs::FS& fs, const char* path) {

	// The log is only moved out of the way once the .new file is complete (see above)

	String newPath = String(path) + ".new";

	if (fs.exists(newPath.c_str())) {

		if (fs.exists(path)) fs.remove(newPath.c_str());
		else fs.rename(newPath.c_str(), path);
	}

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
