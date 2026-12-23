# Siren Monitor receiver: project instructions

ESP32 firmware that logs emergency sirens. An Arduino Nano BLE Sense detects them and reports
over Serial2. This unit logs them to `/data.csv` on an SD card, shows them on a TFT, and serves
a small web page where Christopher classifies each one. Supplements `~/.claude/CLAUDE.md`.

**This GitHub repo is public.** Do not commit passwords, tokens, account names or details of the
home network. Those are in `../../Siren Integrations/CLAUDE.md`, which is private.

## Who owns what

| Project | Its part |
|---|---|
| **Siren Monitor** (here) | Sends the log once everything is classified |
| Siren Integrations (`../../Siren Integrations`) | Receives it on the home server, checks it, forwards it |
| Siren Watch (`../../Siren Watch`) | Counting rules, Cloudflare Worker, website |

Work on each part in its own project.

## Do this next: send the log to Siren Integrations

**Status, 22 Dec 2026: built on `feature/send-log` and flashed; a first file reached the server.** See
`logUpload.cpp`. The receiving service is installed and running. Still to do: the tests below.
The server address goes in `serverConfig.h`, which git ignores (see `serverConfig.example.h`).

### Agreed with Christopher

- **Send the whole CSV, and only when no `U` rows remain.** Finishing the classifying is what
  publishes. Never send while there is a `U`.
- Check after every classification, manual entry or deletion. Deleting the last `U` counts too.
- Send the file untouched. Do not remove `O` rows or apply counting rules.
- The unit talks only to the home server. It holds no Cloudflare token and never uses HTTPS.

### The interface

`POST http://<server>:8091/siren-log`, body = the raw file. The server address is in the Siren
Integrations brief. `Content-Length` is required; chunked uploads are refused.

| Reply | Meaning | What to do |
|---|---|---|
| 200 | Stored. `changed: false` means it already had this file | Done |
| 400, 500 or no reply | Cut off, not stored, or server down | Try again later |
| 403 | This unit's IP address is not on the allowed list | Log it; retry slowly |
| 411 / 413 / 422 | No length / over 1 MB / header row missing | Log it; do not retry until the log changes |

200 means the server has it, not that the website does. The server handles that part.

### Design as built

Differs from the list below in these ways: the change is marked where the file is written
(`csvSetEntry()`, `csvDeleteLast()`, `appendFile()`, `addManualEntry()`); it waits for 10 quiet
seconds before sending; retries go from 1 minute up to 30; `csvCountUnclassified()` returns -1 if
the card could not be fully read. A 403 may show as a dropped connection, because the server
refuses before reading the file. WiFi settings are now in NVS, so data uploads do not erase them.

- One "log changed" flag, set wherever the file is successfully changed. `loop()` acts on it, so
  there is one place that sends. The places that change the file:
  - `processWebActions()` in `wifiSystem.cpp`: manual entry, delete and classify from the web page
  - `categorizeEntries()` and `addManualEntry()` in `fileOperations.cpp`, and the delete button in
    `loop()`: the same three from the touchscreen
  - `appendFile()` from `parseData()`: a newly detected siren, which arrives as `U`
- Set the flag at startup too, so a send lost to a reboot is made up. Repeats are harmless.
- Clear the flag only on a 200. After a failure wait about a minute before trying again, and
  longer if it keeps failing.
- `HTTPClient` with `sendRequest("POST", &file, file.size())` streams from the SD card with a
  `Content-Length`, so the 80 KB file never has to fit in memory.
- Show the state on the web page: "3 left to classify", "Sent 14:32" or "Could not send".

### Things to get right

- **Only `loop()` may touch the SD card** (see `csvLog.h`). Do not send from a web callback or
  another task. Web callbacks run under a 5 second watchdog.
- **Sending blocks `loop()`, which also listens for sirens.** Use short timeouts (about 1 second to
  connect), and enlarge the Serial2 receive buffer (`setRxBufferSize()` before `begin()`; the
  default is 256 bytes). Measure how long a send takes and test a siren arriving during one.
- **`csvFindUncategorised()` returns false both for "no `U` left" and for "could not open the
  file".** The check before sending must tell these apart, or a card fault looks like a tidy log.
- Do not send if WiFi is down, the SD card is missing or the file is empty.
- `createCSVFile()` starts a new log with a `Test,...` row instead of a header row, so the server
  would refuse it with 422. That usefully stops a blank card replacing the real log, but a
  genuinely new log would need the proper header.

### Test before relying on it

1. A `U` present: nothing is sent.
2. The last `U` classified from the web page, then again from the touchscreen: one send each.
3. Manual entry and delete, with no `U` left: sent.
4. Server stopped: the unit stays responsive, still logs sirens, and sends once it is back.
5. Reboot before a send completes: it is sent after startup.
6. The copy on the server matches the SD card byte for byte.

Take a copy of the SD card's `data.csv` before flashing. The log is over two years of evidence
and cannot be recreated.

## The log

- Header `Title,Date,Time,Category,Percentage,Direction`. Dates are day-first; older rows use `/`
  and newer ones `-`.
- Category: `P` police, `A` ambulance, `F` fire, `O` other, `U` not yet classified. `ME-` in front
  means a manual entry. Direction: `E`, `W` or `O` (not known).
- Times are UK clock time, including summer time. The zeros passed to `configTime()` look wrong but
  are not: `printLocalTime()` in `global.cpp` sets the UK time zone straight afterwards.

## Building

- Christopher builds and flashes with Visual Studio and Visual Micro. Ask them to flash; do not
  upload to the device without asking.
- `platformio.ini` exists, so `pio run` may work as a compile check, but its display settings are
  marked "ACTION REQUIRED" and are not confirmed. Do not flash a PlatformIO build.
