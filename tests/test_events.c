/* The audio-to-interface event ring: ring mechanics, then the events the engine
 * reports while playing the demo song. */
#include "test_util.h"
#include "sc/sc_events.h"

static void ring_mechanics(void)
{
    size_t need = sc_ui_ring_size();
    void *mem = malloc(need);
    CHECK(sc_ui_ring_init(mem, need - 1) == NULL || need == 0);
    sc_ui_ring *r = sc_ui_ring_init(mem, need);
    CHECK(r != NULL);

    sc_ui_event ev, out;
    memset(&ev, 0, sizeof ev);
    CHECK(!sc_ui_ring_pop(r, &out));

    int pushed = 0;
    for (int i = 0; i < 2000; ++i) {
        ev.frame = i;
        if (sc_ui_ring_push(r, &ev)) ++pushed;
    }
    CHECK_MSG(pushed == (int)SC_UI_RING_CAP, "pushed %d", pushed);
    CHECK_MSG(sc_ui_ring_dropped(r) == 2000u - SC_UI_RING_CAP, "dropped %u",
              sc_ui_ring_dropped(r));

    /* FIFO order, and the oldest events are the ones kept */
    int ok = 1;
    for (int i = 0; i < (int)SC_UI_RING_CAP; ++i)
        ok &= sc_ui_ring_pop(r, &out) && out.frame == i;
    CHECK(ok);
    CHECK(!sc_ui_ring_pop(r, &out));

    /* wrap-around over many laps */
    ok = 1;
    int64_t next_in = 0, next_out = 0;
    for (int lap = 0; lap < 100; ++lap) {
        for (int i = 0; i < 300; ++i) {
            ev.frame = next_in++;
            ok &= sc_ui_ring_push(r, &ev);
        }
        for (int i = 0; i < 300; ++i)
            ok &= sc_ui_ring_pop(r, &out) && out.frame == next_out++;
    }
    CHECK(ok);
    free(mem);
}

static void engine_events(void)
{
    const uint32_t rate = 48000u;
    test_engine t = te_make(rate, 256u);
    size_t need = sc_ui_ring_size();
    void *mem = malloc(need);
    sc_ui_ring *r = sc_ui_ring_init(mem, need);
    sc_engine_set_ui_ring(t.e, r);

    sc_song s;
    sc_song_demo(&s);
    CHECK(te_post_song(&t, &s));
    free(te_render(&t, 512, 256)); /* song adopted while stopped */
    CHECK(te_post(&t, SC_CMD_PLAY));

    const double beat_frames = 60.0 * rate / (double)s.tempo_bpm;
    const size_t total = (size_t)(beat_frames * 8.0) - 512; /* just under two bars */
    int transport_on = 0, beats = 0, ons[SC_MAX_SEATS] = { 0 }, offs = 0;
    int64_t play_frame = -1, last_beat_frame = -1, last_on_frame = -1;
    int beat_order_ok = 1, beat_spacing_ok = 1, on_order_ok = 1, off_after_on = 1;
    int64_t on_frame_by_pitch[SC_MAX_SEATS][128];
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        for (int k = 0; k < 128; ++k)
            on_frame_by_pitch[p][k] = -1;

    float *buf = (float *)malloc(sizeof(float) * 2u * 256u);
    for (size_t done = 0; done < total; done += 256) {
        sc_engine_render(t.e, buf, 256);
        sc_ui_event ev;
        while (sc_ui_ring_pop(r, &ev)) {
            switch (ev.type) {
            case SC_UI_TRANSPORT:
                if (ev.pitch == 1) { transport_on++; play_frame = ev.frame; }
                break;
            case SC_UI_BEAT: {
                int expect_beat = beats % 4, expect_bar = beats / 4;
                if (ev.beat != expect_beat || ev.bar != expect_bar) beat_order_ok = 0;
                if (beats == 0 && ev.frame != play_frame) beat_order_ok = 0;
                if (last_beat_frame >= 0) {
                    double d = (double)(ev.frame - last_beat_frame);
                    if (fabs(d - beat_frames) > 1.0) beat_spacing_ok = 0;
                }
                last_beat_frame = ev.frame;
                beats++;
                break;
            }
            case SC_UI_NOTE_ON:
                if (ev.seat < SC_MAX_SEATS) ons[ev.seat]++;
                if (ev.frame < last_on_frame) on_order_ok = 0;
                last_on_frame = ev.frame;
                if (ev.seat < SC_MAX_SEATS && ev.pitch < 128)
                    on_frame_by_pitch[ev.seat][ev.pitch] = ev.frame;
                if (ev.flags & SC_UI_FLAG_LIVE) on_order_ok = 0; /* none posted yet */
                break;
            case SC_UI_NOTE_OFF:
                offs++;
                if (ev.seat >= SC_MAX_SEATS || ev.pitch >= 128 ||
                    on_frame_by_pitch[ev.seat][ev.pitch] < 0 ||
                    ev.frame < on_frame_by_pitch[ev.seat][ev.pitch])
                    off_after_on = 0;
                break;
            default:
                break;
            }
        }
    }
    CHECK(transport_on == 1);
    CHECK_MSG(beats == 8, "beats %d", beats);
    CHECK(beat_order_ok);
    CHECK(beat_spacing_ok);
    CHECK_MSG(ons[SC_SEAT_CHORDS] > 0 && ons[SC_SEAT_BASS] > 0 && ons[SC_SEAT_ARP] > 0,
              "ons %d %d %d", ons[0], ons[1], ons[2]);
    CHECK(ons[SC_SEAT_LEAD] == 0);
    CHECK(on_order_ok);
    CHECK(offs > 0);
    CHECK(off_after_on);
    CHECK(sc_ui_ring_dropped(r) == 0u);

    /* live notes are flagged and stamped with the current frame */
    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 76, 40000));
    sc_engine_render(t.e, buf, 256);
    sc_ui_event ev;
    int live_seen = 0;
    while (sc_ui_ring_pop(r, &ev))
        if (ev.type == SC_UI_NOTE_ON && (ev.flags & SC_UI_FLAG_LIVE) && ev.seat == SC_SEAT_LEAD &&
            ev.pitch == 76 && ev.velocity == 40000)
            live_seen = 1;
    CHECK(live_seen);
    CHECK(te_post_note(&t, SC_CMD_NOTE_OFF, SC_SEAT_LEAD, 76, 0));
    CHECK(te_post(&t, SC_CMD_STOP));
    sc_engine_render(t.e, buf, 256);
    int live_off = 0, stop_seen = 0;
    while (sc_ui_ring_pop(r, &ev)) {
        if (ev.type == SC_UI_NOTE_OFF && (ev.flags & SC_UI_FLAG_LIVE) && ev.pitch == 76) live_off = 1;
        if (ev.type == SC_UI_TRANSPORT && ev.pitch == 0) stop_seen = 1;
    }
    CHECK(live_off);
    CHECK(stop_seen);

    /* an undrained ring fills, drops the newest, and never disturbs the audio */
    CHECK(te_post(&t, SC_CMD_PLAY));
    int finite = 1;
    for (size_t done = 0; done < (size_t)(beat_frames * 256.0); done += 256) {
        sc_engine_render(t.e, buf, 256);
        finite &= buf_finite(buf, 512);
    }
    CHECK(finite);
    int kept = 0;
    while (sc_ui_ring_pop(r, &ev)) ++kept;
    CHECK_MSG(kept == (int)SC_UI_RING_CAP, "kept %d", kept);
    CHECK(sc_ui_ring_dropped(r) > 0u);

    /* detached: rendering goes on, nothing is pushed */
    sc_engine_set_ui_ring(t.e, NULL);
    free(te_render(&t, 4096, 256));
    CHECK(!sc_ui_ring_pop(r, &ev));

    free(buf);
    free(mem);
    te_free(&t);
}

/* A song change is reported once, on the bar line where it becomes audible, before any
 * note of the new song. */
static void song_events(void)
{
    const uint32_t rate = 48000u;
    test_engine t = te_make(rate, 256u);
    size_t need = sc_ui_ring_size();
    void *mem = malloc(need);
    sc_ui_ring *r = sc_ui_ring_init(mem, need);
    sc_engine_set_ui_ring(t.e, r);
    float *buf = (float *)malloc(sizeof(float) * 2u * 256u);
    sc_ui_event ev;

    /* adopted while stopped: reported at once */
    sc_song a, b;
    sc_song_demo(&a);
    CHECK(te_post_song(&t, &a));
    sc_engine_render(t.e, buf, 256);
    CHECK(sc_ui_ring_pop(r, &ev) && ev.type == SC_UI_SONG && ev.serial == 1u && ev.frame == 0);
    CHECK(!sc_ui_ring_pop(r, &ev));

    CHECK(te_post(&t, SC_CMD_PLAY));
    int64_t origin = 256;
    for (int i = 0; i < 40; ++i)
        sc_engine_render(t.e, buf, 256);
    while (sc_ui_ring_pop(r, &ev))
        CHECK(ev.type != SC_UI_SONG);

    /* posted mid-bar: the new song has only its bass seat, so its notes can be told apart */
    b = a;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        b.seats[i].enabled = i == SC_SEAT_BASS;
    sc_song_compile(&b);
    CHECK(te_post_song(&t, &b));
    const double beat_frames = 60.0 * rate / (double)a.tempo_bpm;
    int songs = 0, order_ok = 1;
    int64_t at = -1;
    sc_stats st;
    for (size_t done = 0; done < (size_t)(beat_frames * 6.0); done += 256) {
        sc_engine_render(t.e, buf, 256);
        while (sc_ui_ring_pop(r, &ev)) {
            if (ev.type == SC_UI_SONG) {
                ++songs;
                at = ev.frame;
                CHECK(ev.serial == 2u);
            } else if (ev.type == SC_UI_NOTE_ON) {
                if (songs && ev.seat != SC_SEAT_BASS) order_ok = 0;
                if (!songs && ev.frame >= origin + (int64_t)(beat_frames * 4.0 + 0.5)) order_ok = 0;
            }
        }
    }
    CHECK_MSG(songs == 1, "songs %d", songs);
    CHECK_MSG(fabs((double)(at - origin) - beat_frames * 4.0) <= 1.0, "at %lld", (long long)at);
    CHECK(order_ok);
    sc_engine_stats(t.e, &st);
    CHECK(st.song_serial == 2u);

    /* stopping before the bar line makes the waiting song audible at once */
    CHECK(te_post_song(&t, &a));
    CHECK(te_post(&t, SC_CMD_STOP));
    sc_engine_render(t.e, buf, 256);
    songs = 0;
    while (sc_ui_ring_pop(r, &ev))
        if (ev.type == SC_UI_SONG) { ++songs; CHECK(ev.serial == 3u); }
    CHECK(songs == 1);

    free(buf);
    free(mem);
    te_free(&t);
}

int main(void)
{
    ring_mechanics();
    engine_events();
    song_events();
    return test_finish("test_events");
}
