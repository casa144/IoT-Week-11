// Google Apps Script — receives attendance from the ESP32 and appends a row.
// Setup: open your Google Sheet > Extensions > Apps Script, paste this, then
// Deploy > New deployment > Web app (Execute as: Me, Who has access: Anyone).
// Copy the /exec URL into GSHEET_URL in sketch/sketch.ino.

function doGet(e) {
  var sheet = SpreadsheetApp.getActiveSpreadsheet().getActiveSheet();
  if (sheet.getLastRow() === 0) {
    sheet.appendRow(["Timestamp", "Tanggal", "Jam", "Nama", "NIM", "Status"]);
  }
  var p = e.parameter;
  sheet.appendRow([new Date(), p.tanggal || "", p.jam || "", p.nama || "", p.nim || "", p.status || ""]);
  return ContentService.createTextOutput("OK");
}
