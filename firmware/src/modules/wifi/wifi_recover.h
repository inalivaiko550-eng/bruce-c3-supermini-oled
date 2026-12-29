// --- wifi_recover.h ---
#ifndef WIFI_RECOVER_H
#define WIFI_RECOVER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Called from WifiMenu::optionsMenu()
void wifi_recover_menu();

// Ensure /wordlists/default.txt exists (built-in top-1000 wordlist).
void wifi_recover_ensure_default_wordlist(void);

// Non-blocking background cracker used by EvilPortal Auto.
typedef enum {
    WR_CRACK_IDLE = 0,
    WR_CRACK_RUNNING,
    WR_CRACK_FOUND,
    WR_CRACK_NO_MATCH,
    WR_CRACK_ERROR,
    WR_CRACK_ABORTED,
} wr_crack_status_t;

bool wifi_crack_start_bg(const char *wordlist_path, const char *pcap_path, const char *ssid_override);
wr_crack_status_t wifi_crack_poll_bg(int *attempts, int *total, float *rate);
void wifi_crack_abort_bg(void);
const char *wifi_crack_found_password_bg(void);
const char *wifi_crack_error_bg(void);

#ifdef __cplusplus
}
#endif
#endif // WIFI_RECOVER_H
