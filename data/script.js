// script.js - consolidated, instrumented version

console.debug("script.js loaded");

// Utility: pad numbers
function pad(n) { return n < 10 ? '0' + n : n; }

// Update footer datetime (existing)
function updateDateTime() {
    var currentdate = new Date();
    var datetime = pad(currentdate.getDate()) + "/" +
        pad(currentdate.getMonth() + 1) + "/" +
        currentdate.getFullYear() + " at " +
        pad(currentdate.getHours()) + ":" +
        pad(currentdate.getMinutes()) + ":" +
        pad(currentdate.getSeconds());
    var el = document.getElementById("update-time");
    if (el) el.innerHTML = datetime;
    console.debug("updateDateTime:", datetime);
}

// Apply values into manual entry inputs (guarded)
function applyManualDefaults(dateStr, timeStr) {
    console.debug("applyManualDefaults()", dateStr, timeStr);
    var d = document.getElementById("dateInput");
    var t = document.getElementById("timeInput");
    if (d) d.value = dateStr;
    else console.warn("dateInput element not found");
    if (t) t.value = timeStr;
    else console.warn("timeInput element not found");
}

// Set defaults: apply browser time to manual entry inputs
function setManualEntryDefaults() {
    var now = new Date();
    var browserDate = pad(now.getDate()) + "-" + pad(now.getMonth() + 1) + "-" + now.getFullYear();
    var browserTime = pad(now.getHours()) + ":" + pad(now.getMinutes()) + ":" + pad(now.getSeconds());
    applyManualDefaults(browserDate, browserTime);
}

// Show the category-update popup
function triggerUpdateCategories() {
    var popup = document.getElementById("categoryPopup");
    if (popup) popup.style.display = "flex";
}

// Hide the category-update popup
function closePopup() {
    var popup = document.getElementById("categoryPopup");
    if (popup) popup.style.display = "none";
}

// Submit the selected category to /update-category
function submitCategoryUpdate() {
    var sel = document.getElementById("newCategory");
    if (!sel) return;
    var body = new URLSearchParams({ category: sel.value });
    fetch('/update-category', { method: 'POST', body: body })
        .then(function (response) {
            if (response.ok) {
                closePopup();
                getReadings();
            } else {
                alert("Error updating category.");
            }
        })
        .catch(function (error) {
            console.error("submitCategoryUpdate error:", error);
            alert("Failed to update category.");
        });
}

// Submit manual entry form to /manual-entry (called from form onsubmit)
function submitManualEntry() {
    var form = document.getElementById("manualEntryForm");
    if (!form) return false;
    var body = new URLSearchParams(new FormData(form));
    fetch('/manual-entry', { method: 'POST', body: body })
        .then(function (response) {
            if (response.ok) {
                getReadings();
            } else {
                alert("Error adding entry.");
            }
        })
        .catch(function (error) {
            console.error("submitManualEntry error:", error);
            alert("Failed to add entry.");
        });
    return false;
}

// Keep table/reading functions as-is (no changes)
function clearTable() {
    for (let i = 0; i < 10; i++) {
        var t0 = document.getElementById("sessionTitleArray" + i);
        if (t0) t0.innerHTML = "";
        var d0 = document.getElementById("sessionDateArray" + i);
        if (d0) d0.innerHTML = "";
        var tm = document.getElementById("sessionTimeArray" + i);
        if (tm) tm.innerHTML = "";
        var c = document.getElementById("sessionCategory" + i);
        if (c) c.innerHTML = "";
        var p = document.getElementById("sessionPercentageArray" + i);
        if (p) p.innerHTML = "";
    }
}

// getReadings() using fetch with automatic retry for slow networks (e.g. iOS + SPIFFS contention)
function getReadings(attempt) {
    attempt = attempt || 0;
    clearTable();
    fetch('/readings')
        .then(function(resp) {
            if (!resp.ok) throw new Error('status ' + resp.status);
            return resp.json();
        })
        .then(function(myObj) {
            for (var i = 0; i < myObj.readings.length; i++) {
                var titleEl = document.getElementById("sessionTitleArray" + i);
                if (titleEl) titleEl.innerHTML = myObj.readings[i].title;
                var dateEl = document.getElementById("sessionDateArray" + i);
                if (dateEl) dateEl.innerHTML = myObj.readings[i].date;
                var timeEl = document.getElementById("sessionTimeArray" + i);
                if (timeEl) timeEl.innerHTML = myObj.readings[i].time;
                var catEl = document.getElementById("sessionCategory" + i);
                if (catEl) catEl.innerHTML = myObj.readings[i].category;
                var pctEl = document.getElementById("sessionPercentageArray" + i);
                if (pctEl) pctEl.innerHTML = myObj.readings[i].percentage;
            }
            updateDateTime();
        })
        .catch(function(err) {
            console.warn('getReadings() attempt ' + attempt + ' failed:', err.message);
            if (attempt < 5) setTimeout(function() { getReadings(attempt + 1); }, 3000);
        });
}

function initEventSource() {
    if (!window.EventSource) return;
    try {
        var source = new EventSource('/events');
        source.addEventListener('open', function () { console.debug("Events Connected"); }, false);
        source.addEventListener('error', function (e) {
            if (e.target.readyState != EventSource.OPEN) console.debug("Events Disconnected");
        }, false);
        source.addEventListener('new_readings', function (e) {
            try {
                var obj = JSON.parse(e.data);
                for (var i = 0; i < obj.readings.length; i++) {
                    var t = document.getElementById("sessionTitleArray" + i);
                    if (t) t.innerHTML = obj.readings[i].title;
                    var d = document.getElementById("sessionDateArray" + i);
                    if (d) d.innerHTML = obj.readings[i].date;
                    var tm = document.getElementById("sessionTimeArray" + i);
                    if (tm) tm.innerHTML = obj.readings[i].time;
                    var c = document.getElementById("sessionCategory" + i);
                    if (c) c.innerHTML = obj.readings[i].category;
                    var p = document.getElementById("sessionPercentageArray" + i);
                    if (p) p.innerHTML = obj.readings[i].percentage;
                }
                updateDateTime();
            } catch (e) { console.error("new_readings handler error:", e); }
        }, false);
    } catch (e) {
        console.error("EventSource init error:", e);
    }
}

// Single consolidated DOMContentLoaded handler
document.addEventListener("DOMContentLoaded", function () {

    // 1. Top table - fire fetch immediately, first priority
    getReadings();

    // 2. Manual entry defaults - TEMPORARILY DISABLED to test iOS delay
    setManualEntryDefaults();

    // 3. Footer clock - independent of server, starts immediately
    updateDateTime();
    setInterval(updateDateTime, 1000);

    // 4. EventSource - starts 3s later so it does not compete with /readings fetch
    setTimeout(initEventSource, 3000);

    // 5. Wire delete button
    var delBtn = document.getElementById("deleteLastEntryButton");
    if (delBtn) {
        delBtn.addEventListener("click", function () {
            fetch('/delete-last-entry', { method: "POST" })
                .then(response => {
                    if (response.ok) {
                        alert("Last entry deleted successfully.");
                        getReadings();
                    } else {
                        alert("Error deleting the last entry.");
                    }
                })
                .catch(error => {
                    console.error("Error:", error);
                    alert("Failed to delete last entry.");
                });
        });
    }
});
