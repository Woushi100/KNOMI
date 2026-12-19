#ifndef MOONRAKER_H
#define MOONRAKER_H

#include <WString.h>

// typedef enum {
//     MOONRAKER_STATE_HOMING = 0,
//     MOONRAKER_STATE_PROBING,
//     MOONRAKER_STATE_QGLING,
//     MOONRAKER_STATE_NOZZLE_HEATING,
//     MOONRAKER_STATE_BED_HEATING,
//     MOONRAKER_STATE_PRINTING,
//     MOONRAKER_STATE_IDLE,
// } moonraker_status_t;

typedef struct {
    int16_t bed_actual;
    int16_t bed_target;
    int16_t nozzle_actual;
    int16_t nozzle_target;
    int16_t heatbreak_actual;   // [temperature_sensor chube_heatbreak], when the printer has one
    bool heatbreak_valid;
    uint8_t progress;
    char file_path[32];

    bool pause;
    bool printing;    // is klipper in a printing task (including printing, pausing, paused, cancelling)
    bool homing;
    bool probing;
    bool qgling;
    bool heating_nozzle;
    bool heating_bed;
    bool shaping;     // input shaper calibration
    bool pid_tuning;
    bool cleaning;    // nozzle wipe/brush
    bool filament;    // filament load/unload
    bool paused_ext;  // paused outside the print job API (M600, MMU, macro) per plugin/_KNOMI_STATUS
    bool runout;      // out of filament (plugin: M600 or a runout message), until resumed
    uint8_t fan;      // part cooling fan %, from the plugin (0 = off or unknown)
    uint16_t speed;   // speed factor % (M220), from the plugin; 0 = unknown
    char msg[65];     // last display message (M117 / SET_DISPLAY_TEXT / action:notification)
    uint16_t msg_id;  // bumps on every new message (Coaster says it)
    char material[8]; // filament of the current print ("PETG"), from the plugin (0.9+); "" if unknown

    // printing screen extras
    uint32_t print_time;   // seconds elapsed
    int32_t time_left;     // seconds, -1 = unknown
    uint8_t progress_mode; // OctoPrint dashboard progress: 0 unknown (no plugin), 1 file position, 2 time-based (PrintTimeGenius)
    int32_t z_um;          // current Z in micrometers, INT32_MIN = unknown
    uint16_t layer;        // 0 = unknown
    uint16_t layer_total;
} moonraker_data_t;

#define QUEUE_LEN 5
typedef struct {
    String queue[QUEUE_LEN];
    uint8_t index_r;  // Ring buffer read position
    uint8_t index_w;  // Ring buffer write position
    uint8_t count;    // Count of commands in the queue
} post_queue_t;

class MOONRAKER {
    public:
        bool unconnected;   // is KNOMI connected to moonraker
        bool unready; // is moonraker connected to klipper
        bool auth_failed; // OctoPrint rejected the API key (401/403)
        int last_code;    // HTTP status of the last send_request()
        bool data_unlock; //
        moonraker_data_t data;
        void http_get_loop(void);
        void http_post_loop(void);
        bool post_to_queue(String path);
        bool post_gcode_to_queue(String gcode);
        String send_request(const char * type, String path, String body = "");
        // Fill `out` with newline separated printable file paths. Returns false on failure.
        bool get_file_list(String &out);

    private:
        post_queue_t post_queue;
        void get_printer_ready(void);
        void get_printer_info(void);
        void get_progress(void);
        void get_knomi_status(void);
        // OctoPrint backend
        uint32_t octo_plugin_retry_ms; // when to retry /api/plugin/knomi after a 404
        void octoprint_get_loop(void);
        void octoprint_parse_printer(const String &printer_info);
        void octoprint_get_knomi_status(void);
        void octoprint_get_progress(void);
        void octoprint_post(String path);
        void octoprint_send_gcode(String gcode);
};

extern MOONRAKER moonraker;
// new display message: ext_id is the sender's counter (plugin), or -1 to compare the text
void moonraker_set_msg(const char * text, long ext_id);

#endif
