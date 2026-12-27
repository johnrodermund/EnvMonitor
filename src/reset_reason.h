#pragma once

//One lowercase word for esp_reset_reason(), for /diag and /api/status. Takes the number of ESP-IDF's
//esp_reset_reason_t so it needs no ESP headers; the sketch checks at compile time that the numbers match.
inline const char *resetReasonName(int reason) {
  switch (reason) {
    case 1: return "poweron";
    case 2: return "external";
    case 3: return "software";  //ESP.restart(), which also ends an OTA upload
    case 4: return "panic";     //a crash, including a failed allocation
    case 5: return "int_wdt";
    case 6: return "task_wdt";
    case 7: return "wdt";
    case 8: return "deepsleep";
    case 9: return "brownout";
    default: return "unknown";
  }
}
