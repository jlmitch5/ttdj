// Included by board.c so the adapter can retire the actual ECM receive job.
static bool foreground = true;
static unsigned rx_packets, draws;
static unsigned state_at, timer_state;
static mon_snapshot view;

static uint8_t config[] = {
    9,2,59,0,2,2,0,0x80,50,
    9,4,0,0,0,2,6,0,0,
    5,0x24,6,0,1,
    13,0x24,0x0f,0,0,0,0,0,0xea,5,0,0,0,
    9,4,1,1,2,0x0a,0,0,0,
    7,5,0x81,2,64,0,0,
    7,5,2,2,64,0,0
};

bool uhd_ep_alloc(usb_add_t add, usb_ep_desc_t *ep)
{
    return add == 1 && (ep->bEndpointAddress == 0x81 || ep->bEndpointAddress == 2);
}

bool uhd_setup_request(usb_add_t add, usb_setup_req_t *req, uint8_t *data,
                       uint16_t size, uhd_callback_setup_run_t run,
                       uhd_callback_setup_end_t done)
{
    if (add != 1 || data || size || run || !done) return false;
    if (!((req->bRequest == USB_REQ_SET_INTERFACE && req->wValue == 1) ||
          (req->bRequest == 0x43 && req->wValue == 8))) return false;
    done(add, UHD_TRANS_NOERROR, 0);
    return true;
}

static void render(void)
{
    if (!draw_enabled) return;
    monitor_snapshot(&view, now);
    monitor_render(&view);
    ++draws;
}

static bool run_output_probe_enabled;
static void cv_output_sync(void);

static void run_output_sync(void)
{
    if (!run_output_probe_enabled) return;
    set_run_output(monitor_run_state());
    capture_edges();
}

API(run_output_probe) void run_output_probe(unsigned enabled)
{
    run_output_probe_enabled = enabled != 0;
    if (run_output_probe_enabled) run_output_sync();
    cv_output_sync();
}

API(sample) void sample(void)
{
    if (!foreground) return;
    ecm_poll(&counts);
    monitor_select(knob);
    monitor_service(now);
    render();
    if (draw_enabled) while (monitor_oled_step()) {}
    run_output_sync();
    cv_output_sync();
}

API(link) void set_link(unsigned up)
{
    if (busy) complete(address, display.endpoint, UHD_TRANS_ABORTED, 0, rx_token);
    ecm_stop(NULL);
    ecm_connection(up != 0);
    if (up) {
        uhc_device_t dev = {.address=1, .speed=UHD_SPEED_FULL, .conf_desc=(void *)config};
        ecm_mode(true);
        ecm_speed(dev.speed);
        if (ecm_install(&dev) != UHC_ENUM_SUCCESS) __builtin_trap();
        ecm_enable(&dev);
    }
    ecm_poll(&counts);
    run_output_sync();
}
API(rx_fault) void rx_fault(void)
{
    if (busy) complete(address, display.endpoint, UHD_TRANS_STALL, 0, rx_token);
    ecm_poll(&counts);
}

API(pressure) void pressure(unsigned enable) { foreground = enable != 0; }

API(vbus_sense) void vbus_sense(unsigned high, unsigned host)
{
    sim_vbus_high = high != 0;
    sim_host_mode = host != 0;
}

API(vbus_fault) void vbus_fault(void) { ecm_power_error(); }

API(vbus_data) const uint32_t *vbus_data(void)
{
    static uint32_t words[3];
    mon_vbus fault;
    ecm_vbus_snapshot(&fault);
    words[0] = fault.warning;
    words[1] = fault.count;
    words[2] = fault.at;
    return words;
}

API(cv_nonzero) unsigned cv_nonzero(void) { return physical_cv[0] | physical_cv[1] | physical_cv[2] | physical_cv[3]; }
API(cv_data) const uint16_t *cv_data(void) { return physical_cv; }
API(cv_target_data) const uint16_t *cv_target_data(void) { return cv; }

#ifdef __wasm__
API(monitor_cv_set) void monitor_cv_set(unsigned key, int cents)
{
    mon_pitch p = {.target=key, .target_cents=cents, .visible=key < 24};
    monitor_cv1_update(&p);
}
#endif

API(monitor_cv_target) void monitor_cv_target(unsigned key, int cents)
{
    mon_pitch p = {.target=key, .target_cents=cents, .visible=key < 24};
    dac_set_value_noslew(0, monitor_cv1_code(&p));
}

API(monitor_cv_commit) void monitor_cv_commit(void)
{
    dac_update_now();
}

static void cv_output_sync(void)
{
    mon_snapshot snapshot;
    monitor_snapshot(&snapshot, now);
    monitor_cv1_update(&snapshot.pitch);
}

API(boot_empty) void boot_empty(uint16_t adc, uint32_t offset)
{
    now = offset & MON_TIME_MASK;
    memset(gates, 1, sizeof gates);
    memset(cv, 0xff, sizeof cv);
    init_outputs();
    turn(adc);
    ecm_power_start();
    sample();
}

API(boot_at) void boot_at(uint16_t adc, uint32_t offset)
{
    boot_empty(adc, offset);
    set_link(1);
    sample();
}

API(advance) uint32_t advance(uint32_t target_ms)
{
    while (elapsed < target_ms && edge_count < EDGE_CAPACITY) {
        ++elapsed;
        now = (now + 1) & MON_TIME_MASK;
        monitor_tick(NULL);
        capture_edges();
        if (foreground) {
            ecm_poll(&counts);
            monitor_service(now);
            if (elapsed % 100 == 0) { monitor_select(knob); render(); }
            if (draw_enabled) monitor_oled_step();
            run_output_sync();
        }
        mon_clock c;
        clock_snapshot(&c, now);
        if (c.state != timer_state) {
            timer_state = c.state;
            state_at = elapsed;
        }
    }
    return elapsed;
}

API(beat) unsigned beat(void)
{
    if (!ready || !busy || !foreground) return 0;
    unsigned before = pins();
    inject(frame, sizeof frame);
    rx_packets += 3; // One 138-byte frame, received as 64 + 64 + 10.
    capture_edges();
    return before != pins() ? pins() : 0;
}

API(master_signal) unsigned master_signal(unsigned p, unsigned role, unsigned handoff, uint32_t sequence)
{
    if (!ready || !busy || !foreground) return 0;
    // One short ECM transfer. Ethernet padding is outside IPv4 total length.
    uint8_t relay[60] = {
        255,255,255,255,255,255, [12]=8, [14]=0x45, [17]=20+8+TTDJ_MASTER_BYTES, [23]=17,
        [36]=TTDJ_MASTER_PORT >> 8, TTDJ_MASTER_PORT & 255, [39]=8+TTDJ_MASTER_BYTES
    };
    mon_master report = {.player=p, .role=role, .handoff=handoff != 0, .sequence=sequence};
    encode_master(relay + 42, &report);
    inject(relay, sizeof relay);
    return 1;
}

static uint8_t deck_payload[TTDJ_DECK_BYTES];
API(deck_payload) uint8_t *deck_payload_data(void) { return deck_payload; }

API(deck_signal) unsigned deck_signal(void)
{
    if (!ready || !busy || !foreground) return 0;
    uint8_t relay[42 + TTDJ_DECK_BYTES] = {
        255,255,255,255,255,255, [12]=8, [14]=0x45, [17]=20+8+TTDJ_DECK_BYTES, [23]=17,
        [36]=TTDJ_DECK_PORT >> 8, TTDJ_DECK_PORT & 255, [39]=8+TTDJ_DECK_BYTES
    };
    memcpy(relay + 42, deck_payload, sizeof deck_payload);
    inject(relay, sizeof relay);
    run_output_sync();
    return 1;
}

API(status) void status(unsigned p, unsigned load, unsigned source, unsigned slot,
    unsigned type, unsigned transport, unsigned known, unsigned flags, unsigned mt,
    int speed, unsigned position, int cue, unsigned motion, unsigned age)
{
    if (!foreground) return;
    mon_status s = {.identity={.track=load,.source=source,.slot=slot,.type=type},
        .speed=speed < 0 ? 0 : (unsigned)speed, .position_ms=position,
        .cue_ms=cue < 0 ? 0 : (unsigned)cue, .transport=transport, .known=known,
        .flags=flags, .mt=mt, .motion=motion, .speed_known=speed >= 0, .cue_known=cue >= 0};
    monitor_status(p, &s, (now - age) & MON_TIME_MASK);
    monitor_service(now);
    run_output_sync();
    cv_output_sync();
}

API(request_data) const uint32_t *request_data(void)
{
    mon_request r;
    static uint32_t words[8];
    monitor_request(&r);
    words[0] = r.player; words[1] = r.session; words[2] = r.generation; words[3] = r.token;
    words[4] = r.identity.source; words[5] = r.identity.slot;
    words[6] = r.identity.type; words[7] = r.identity.track;
    return words;
}

API(reply) void reply(unsigned player, unsigned session, unsigned generation, unsigned token,
    unsigned source, unsigned slot, unsigned type, unsigned track, unsigned key)
{
    if (!foreground) return;
    mon_request r = {.identity={.track=track,.source=source,.slot=slot,.type=type},
        .player=player,.session=session,.generation=generation,.token=token};
    monitor_reply(&r, key, now);
    monitor_service(now);
}

API(policy) void policy(unsigned keep) { monitor_policy(keep != 0); }
API(mute) void mute(unsigned on) { monitor_mute(on != 0); }
API(local_play) void local_play(void) { monitor_override(); }
// The panel supplies one debounced press, including while virtual time is frozen.
API(mt_target) unsigned mt_target(void) { return foreground ? monitor_mt_target(now) : 0; }
API(front) unsigned front(void)
{
    if (!foreground) return 0;
    monitor_select(knob);
    unsigned player = monitor_toggle_mt(now);
    sample();
    return player;
}
API(timer_state_at) unsigned timer_state_at(void) { return state_at; }
API(field) const mon_field *field(unsigned i) { return monitor_field(i); }
API(value) const char *value(unsigned i) { return monitor_value(i); }

// Versioned, fixed-width words so neither the JS nor native test has to
// interpret the compiler's C structure padding or boolean representation.
API(clock_data) const uint32_t *clock_data(void)
{
    static uint32_t words[18];
    monitor_snapshot(&view, now);
    mon_clock *c = &view.clock;
    words[0] = c->player; words[1] = c->state; words[2] = c->period;
    words[3] = c->error; words[4] = c->age; words[5] = c->tr1; words[6] = c->tr2;
    words[7] = c->local_beats; words[8] = view.usb; words[9] = now;
    words[10] = tx_submissions; words[11] = rx_packets; words[12] = c->keep; words[13] = draws;
    words[14] = view.auto_master; words[15] = view.master_wait; words[16] = view.master_target;
    words[17] = view.run;
    return words;
}

API(pitch_data) const uint32_t *pitch_data(void)
{
    static uint32_t words[7];
    monitor_snapshot(&view, now);
    words[0] = view.pitch.target;
    words[1] = view.pitch.target_cents;
    words[2] = view.pitch.tracked;
    words[3] = view.pitch.tracked_cents;
    words[4] = view.pitch.slewing;
    words[5] = view.pitch.mt;
    words[6] = view.pitch.visible;
    return words;
}

API(key_label) const char *key_label(unsigned key) { return key_name(key); }

API(deck_data) const uint32_t *deck_data(unsigned p)
{
    static uint32_t words[37];
    if (p < 1 || p > 2) return NULL;
    monitor_snapshot(&view, now);
    const mon_deck *d = &view.deck[p - 1];
    words[0] = d->beats; words[1] = d->repeats; words[2] = d->invalid;
    words[3] = d->stale; words[4] = d->failed; words[5] = d->status_valid;
    words[6] = d->beat_valid ? mon_age(now, d->beat_at) : UINT32_MAX;
    words[7] = d->status_valid ? mon_age(now, d->status_at) : UINT32_MAX;
    words[8] = d->bpm100; words[9] = d->position; words[10] = d->transport;
    words[11] = d->known; words[12] = d->flags; words[13] = d->identity.track;
    words[14] = d->key.original; words[15] = d->key.nearest; words[16] = d->key.cents;
    words[17] = d->mt; words[18] = d->speed; words[19] = d->note;
    words[20] = d->metadata; words[21] = d->identity.source; words[22] = d->identity.slot;
    words[23] = d->identity.type; words[24] = d->stop_latched;
    words[25] = d->position_ms; words[26] = d->cue_known ? d->cue_ms : UINT32_MAX;
    words[27] = d->base; words[28] = d->beat_speed; words[29] = d->generation;
    words[30] = mon_beat_fresh(d, now);
    words[31] = d->note ? mon_age(now, d->note_at) : UINT32_MAX;
    words[32] = d->key.original < 24 ? mon_age(now, d->key_at) : UINT32_MAX;
    words[33] = view.master_age[p - 1]; words[34] = view.master_role[p - 1];
    words[35] = mon_mt(d); words[36] = mon_mt_local(d);
    return words;
}
