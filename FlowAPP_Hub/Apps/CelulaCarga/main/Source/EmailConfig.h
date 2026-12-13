#pragma once

namespace celulacarga {

/** Web App do Google Apps Script que envia o CSV por e-mail. */
constexpr const char* EMAIL_RELAY_URL =
    "https://script.google.com/macros/s/AKfycbyhauMmb_p2T41u9InG3QKiqpalxQFMpTAE4RRV0B84-rwdp_YLOps9N_zq1BkoIH1vuA/exec";

/** Arquivo de Preferences onde fica apenas o SHARED_SECRET. */
constexpr const char* EMAIL_PROPERTIES_FILE = "email.properties";
constexpr const char* EMAIL_SECRET_KEY = "shared_secret";

} // namespace celulacarga
