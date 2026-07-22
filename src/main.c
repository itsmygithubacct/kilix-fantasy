#include "game.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static kittyts_session terminal_session;
static volatile sig_atomic_t terminal_active;

static void restore_on_signal(int signal_number)
{
    if (terminal_active) kittyts_emergency_restore(&terminal_session);
    _exit(128 + signal_number);
}

static void install_signals(void)
{
    static const int handled[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};
    struct sigaction action;
    size_t index;
    (void)memset(&action, 0, sizeof action);
    action.sa_handler = restore_on_signal;
    (void)sigemptyset(&action.sa_mask);
    for (index = 0u; index < sizeof handled / sizeof handled[0]; ++index)
        (void)sigaction(handled[index], &action, NULL);
    action.sa_handler = SIG_IGN;
    (void)sigaction(SIGPIPE, &action, NULL);
}

static bool event_letter(const kittykb_event *event, char lower)
{
    char upper = (char)(lower - 'a' + 'A');
    return kittykb_event_matches_key(event, (uint32_t)(unsigned char)lower) ||
           kittykb_event_matches_key(event, (uint32_t)(unsigned char)upper);
}

static void play_event(game_audio *audio, game_event event)
{
    if (event == GAME_EVENT_CONFIRM)
        game_audio_play(audio, GAME_AUDIO_CONFIRM);
    else if (event == GAME_EVENT_ENCOUNTER)
        game_audio_play(audio, GAME_AUDIO_ENCOUNTER);
    else if (event == GAME_EVENT_SAVE)
        game_audio_play(audio, GAME_AUDIO_SAVE);
}

static bool init_state_store(kilixstate_store *store, const char *base)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "campaign.save";
    options.max_payload = GAME_SAVE_BYTES;
    options.base_directory = base;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

static int selftest(void)
{
    game_state game;
    uint8_t payload[GAME_SAVE_BYTES];
    char error[160];
    int tick;
    game_init(&game);
    for (tick = 0; tick < 1200; ++tick) {
        game_autopilot(&game);
        game_update(&game);
        if (!game_validate(&game, error, sizeof error)) {
            (void)fprintf(stderr, "FAIL tick=%d: %s\n", tick, error);
            return EXIT_FAILURE;
        }
    }
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES) {
        (void)fprintf(stderr, "FAIL: save encoding\n");
        return EXIT_FAILURE;
    }
    (void)printf("PASS selftest game=%s ticks=%u steps=%u progress=%d hash=%08x\n",
                 GAME_PROFILE.id, game.tick, game.steps, game.progress,
                 kilixstate_crc32(payload, sizeof payload));
    return EXIT_SUCCESS;
}

static int render_test(const char *path)
{
    ki_td_soft_renderer renderer = {0};
    game_state game;
    uint8_t *rgba;
    uint32_t hash;
    int tick;
    if (!path || !ki_td_soft_renderer_init(&renderer, 960, 540))
        return EXIT_FAILURE;
    game_init(&game);
    for (tick = 0; tick < 240; ++tick) {
        game_autopilot(&game);
        game_update(&game);
    }
    (void)game_begin_encounter(&game);
    if (!game_render(&renderer, &game)) {
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (!sr_write_ppm(ki_td_soft_canvas(&renderer), path)) {
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }
    (void)printf("PASS render game=%s size=%dx%d crc=%08x file=%s\n",
                 GAME_PROFILE.id, renderer.width, renderer.height, hash, path);
    ki_td_soft_renderer_destroy(&renderer);
    return EXIT_SUCCESS;
}

static int save_test(const char *base_directory)
{
    kilixstate_store store;
    game_state expected;
    game_state loaded;
    uint8_t expected_bytes[GAME_SAVE_BYTES];
    uint8_t loaded_bytes[GAME_SAVE_BYTES];
    if (!base_directory || base_directory[0] != '/' ||
        !init_state_store(&store, base_directory)) {
        (void)fprintf(stderr, "FAIL: state store initialization\n");
        return EXIT_FAILURE;
    }
    game_init(&expected);
    expected.currency = 314;
    expected.progress = 7;
    expected.steps = 42u;
    expected.resource = 11;
    if (game_save_store(&store, &expected) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    game_init(&loaded);
    loaded.currency = 0;
    if (game_load_store(&store, &loaded) != KILIXSTATE_OK ||
        game_save_encode(&expected, expected_bytes) != GAME_SAVE_BYTES ||
        game_save_encode(&loaded, loaded_bytes) != GAME_SAVE_BYTES ||
        memcmp(expected_bytes, loaded_bytes, GAME_SAVE_BYTES) != 0) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    if (kilixstate_remove(&store) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    kilixstate_store_close(&store);
    (void)printf("PASS save game=%s bytes=%u\n",
                 GAME_PROFILE.id, (unsigned int)GAME_SAVE_BYTES);
    return EXIT_SUCCESS;
}

static int audio_test(void)
{
    size_t loaded_cues = 0u;
    if (!game_audio_selftest() ||
        !game_audio_assets_selftest(&loaded_cues)) {
        (void)fprintf(stderr, "FAIL: offline PCM mixer integration\n");
        return EXIT_FAILURE;
    }
    (void)printf("PASS audio game=%s mixer=offline bank=variant assets=%zu\n",
                 GAME_PROFILE.id, loaded_cues);
    return EXIT_SUCCESS;
}

static void set_status(game_state *game, const char *prefix,
                       kilixstate_result result)
{
    (void)snprintf(game->message, sizeof game->message, "%s: %s",
                   prefix, kilixstate_result_name(result));
}

static void handle_key(const kittykb_event *event, game_state *game,
                       game_audio *audio, kilixstate_store *store,
                       bool store_ready)
{
    bool repeat = event->action == KITTYKB_ACTION_REPEAT;
    game_event result = GAME_EVENT_NONE;
    if (event->action == KITTYKB_ACTION_RELEASE) return;
    if ((event_letter(event, 'c') &&
         (event->modifiers & KITTYKB_MOD_CTRL) != 0u) ||
        event_letter(event, 'q')) {
        game->quit = true;
        return;
    }
    if (event->key == KITTYKB_KEY_LEFT || event_letter(event, 'a'))
        result = game_move(game, -1, 0);
    else if (event->key == KITTYKB_KEY_RIGHT || event_letter(event, 'd'))
        result = game_move(game, 1, 0);
    else if (event->key == KITTYKB_KEY_UP || event_letter(event, 'w'))
        result = game_move(game, 0, -1);
    else if (event->key == KITTYKB_KEY_DOWN || event_letter(event, 's'))
        result = game_move(game, 0, 1);
    else if (!repeat && (event->key == KITTYKB_KEY_ENTER ||
                         kittykb_event_matches_key(event, ' ')))
        result = game_action(game);
    else if (!repeat && event_letter(event, 'b'))
        result = game_begin_encounter(game);
    else if (!repeat && event->key == KITTYKB_KEY_ESCAPE)
        result = game_back(game);
    else if (!repeat && event->key == KITTYKB_KEY_F5) {
        kilixstate_result saved = store_ready ?
            game_save_store(store, game) : KILIXSTATE_NOT_INITIALIZED;
        set_status(game, "Save", saved);
        if (saved == KILIXSTATE_OK) result = GAME_EVENT_SAVE;
    } else if (!repeat && event->key == KITTYKB_KEY_F9) {
        kilixstate_result loaded = store_ready ?
            game_load_store(store, game) : KILIXSTATE_NOT_INITIALIZED;
        if (loaded != KILIXSTATE_OK) set_status(game, "Load", loaded);
        else result = GAME_EVENT_CONFIRM;
    }
    play_event(audio, result);
}

static int run_interactive(void)
{
    kittyts_options terminal_options;
    kilix_game_clock clock;
    kilixstate_store store;
    ki_td_soft_renderer renderer = {0};
    game_audio audio;
    game_state game;
    bool store_ready;
    bool failed = false;
    int width;
    int height;
    int64_t next_frame;

    game_init(&game);
    store_ready = init_state_store(&store, NULL);
    if (store_ready) (void)game_load_store(&store, &game);
    (void)game_audio_init(&audio, true);

    kittyts_session_init(&terminal_session);
    kittyts_options_init(&terminal_options);
    terminal_options.framebuffer.min_width = 640;
    terminal_options.framebuffer.min_height = 400;
    terminal_options.framebuffer.max_width = 1280;
    terminal_options.framebuffer.max_height = 800;
    if (kittyts_start(&terminal_session, STDIN_FILENO, STDOUT_FILENO,
                      &terminal_options) != 0) {
        (void)fprintf(stderr, "%s: terminal start failed: %s\n",
                      GAME_PROFILE.id, strerror(errno));
        game_audio_shutdown(&audio);
        if (store_ready) kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    terminal_active = 1;
    width = kittyts_width(&terminal_session);
    height = kittyts_height(&terminal_session);
    if (!ki_td_soft_renderer_init(&renderer, width, height)) {
        failed = true;
        game.quit = true;
    }
    if (!failed && !kilix_game_clock_init(&clock, NULL)) {
        failed = true;
        game.quit = true;
    }
    next_frame = kilix_game_monotonic_ns();
    if (!failed) kilix_game_clock_reset(&clock, next_frame);

    while (!game.quit) {
        int resized_width;
        int resized_height;
        int64_t now;
        kilix_game_frame frame;
        uint32_t step;
        kittykb_event event;

        if (kittyts_check_resize(&terminal_session, &resized_width,
                                 &resized_height) &&
            !ki_td_soft_renderer_resize(&renderer, resized_width,
                                        resized_height)) {
            failed = true;
            break;
        }
        if (kittyts_read_input(&terminal_session) < 0) {
            failed = true;
            break;
        }
        while (kittyts_next_key_event(&terminal_session, &event))
            handle_key(&event, &game, &audio, &store, store_ready);

        now = kilix_game_monotonic_ns();
        frame = kilix_game_clock_advance(&clock, now);
        for (step = 0u; step < frame.steps; ++step) game_update(&game);
        if (now >= next_frame) {
            if (!game_render(&renderer, &game) ||
                !kittyts_present(&terminal_session, renderer.rgba,
                                 renderer.width, renderer.height)) {
                failed = true;
                break;
            }
            next_frame += KILIX_GAME_NANOSECONDS_PER_SECOND / INT64_C(30);
            if (next_frame < now)
                next_frame = now + KILIX_GAME_NANOSECONDS_PER_SECOND /
                                   INT64_C(30);
        }
        (void)kilix_game_sleep_until_ns(
            kilix_game_monotonic_ns() + INT64_C(2000000));
    }

    if (store_ready) (void)game_save_store(&store, &game);
    terminal_active = 0;
    kittyts_stop(&terminal_session);
    ki_td_soft_renderer_destroy(&renderer);
    game_audio_shutdown(&audio);
    if (store_ready) kilixstate_store_close(&store);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

static void usage(const char *program)
{
    (void)fprintf(stderr,
        "usage: %s [--selftest | --render-test FILE | --save-test DIR | "
        "--audio-test | --version]\n", program);
}

int main(int argc, char **argv)
{
    install_signals();
    if (argc == 1) return run_interactive();
    if (argc == 2 && strcmp(argv[1], "--selftest") == 0) return selftest();
    if (argc == 3 && strcmp(argv[1], "--render-test") == 0)
        return render_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--save-test") == 0)
        return save_test(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--audio-test") == 0)
        return audio_test();
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        (void)printf("%s 0.1.0\n", GAME_PROFILE.id);
        return EXIT_SUCCESS;
    }
    usage(argv[0]);
    return 2;
}
