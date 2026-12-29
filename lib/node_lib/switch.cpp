#include "node.h"
#include "switch.h"
#include "pinio.h"

void setup_switches() {
    Serial.println("INFO: setup switches");
    for (int i = 0; i < num_switches; i++) {
        alloc_pin(switches[i].pin);
        pinio_mode(switches[i].pin, INPUT);
        pinio_write(switches[i].pin, HIGH);
    }
}

int invert(int val) {
    if (val == 1)
        return 0;
    return 1;
}

int get_edge(int value, int prev_value) {
    if (value == 1 && prev_value == 0)
        return 1;
    if (value == 0 && prev_value == 1)
        return -1;
    return 0;
}

String ident_string(int this_switch) {
    if (switches[this_switch].name == "")
        return "number: " + String(this_switch);
    return switches[this_switch].name;
}

// wall buttons with a label are event entities in home assistant, the pin keeps the id stable
String button_id(int i) { return node_info.unit_name + "/button_" + String(switches[i].pin); }

void button_event(int i, const char *type) {
    if (!switches[i].label or switches[i].is_public)
        return;
    send_state(button_id(i), String("{\"event_type\":\"") + type + "\"}");
}

void send_all_switches() {
    for (int i = 0; i < num_switches; i++) {
        if (switches[i].is_public)
            send_state(switches[i].name, switches[i].value);
    }
}

void post_all_switches() {
    static unsigned long last_time = millis();
    const unsigned long post_interval = 85000;
    if ((millis() - last_time) > post_interval) {
        last_time = millis();
        send_all_switches();
    }
}

// After an accepted edge a button is ignored for lock_time, this hides the bouncing of the contact.
// A new level counts only if it holds for confirm_time without a break. This drops pulses coupled into
// the long button lines; it is longer than a half wave of the mains (10 ms). The wait blocks the loop,
// but only on a real edge, on a pulse it ends at the first deviating sample.
const unsigned long lock_time = 100;
const unsigned long confirm_time = 12;

int read_debounced(const switch_t &sw) {
    int raw = invert(pinio_read(sw.pin));
    if (raw == sw.value or (millis() - sw.last_edge) < lock_time)
        return sw.value;
    unsigned long start = millis();
    while ((millis() - start) <= confirm_time) {
        if (invert(pinio_read(sw.pin)) != raw)
            return sw.value;
        delayMicroseconds(100);
    }
    return raw;
}

void update_switches() {
    static bool first_update = true;
    static int this_switch = 0;

    if (num_switches > 0) {
        switches[this_switch].prev_value = switches[this_switch].value;
        switches[this_switch].value = read_debounced(switches[this_switch]);
        int edge = get_edge(switches[this_switch].value, switches[this_switch].prev_value);
        switches[this_switch].press = false;
        switches[this_switch].release_early = false;
        switches[this_switch].release_late = false;
        switches[this_switch].edge = (edge != 0);

        if (edge == 1) {
            switches[this_switch].press = true;
            Serial.println("INFO: Switch: " + ident_string(this_switch) + " pressed.");
            button_event(this_switch, "press");
        }
        if (edge == -1) {
            if ((millis() - switches[this_switch].last_edge) < 500) {
                switches[this_switch].release_early = true;
                Serial.println("INFO: Switch: " + ident_string(this_switch) + " released early.");
                button_event(this_switch, "short");
            } else {
                switches[this_switch].release_late = true;
                Serial.println("INFO: Switch: " + ident_string(this_switch) + " released late.");
                button_event(this_switch, "long");
            }
        }
        if (edge != 0) {
            switches[this_switch].last_edge = millis();
        }
        if ((edge != 0) | first_update) {
            if (switches[this_switch].is_public)
                send_state(switches[this_switch].name, switches[this_switch].value);
        }

        this_switch = (this_switch + 1) % num_switches;
    }
    if (this_switch == 0) {
        first_update = false;
        user_logic();
    }
    post_all_switches();
}

bool get_switch(String name, String &value) {
    for (int i = 0; i < num_switches; i++) {
        if (switches[i].name == name and switches[i].is_public) {
            value = String(switches[i].value, DEC);
            return true;
        }
    }
    return false;
}

int get_switch(String name) {
    for (int i = 0; i < num_switches; i++) {
        if (switches[i].name == name) {
            return switches[i].value;
        }
    }
    return -99;
}