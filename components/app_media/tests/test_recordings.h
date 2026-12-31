// Exercise the public APIs through the worker, once with fresh NAND and
// once after reboot with a delayed mount and a partially free NOR tail.
static bool archive_test, reboot, early_mount, damaged;
static int16_t exported[MAX_SAMPLES];

static bool read_flash(size_t offset, void *dst, size_t size)
{
    return esp_partition_read(&partition, offset, dst, size) == ESP_OK;
}
static bool erase_flash(size_t offset, size_t size)
{
    return esp_partition_erase_range(&partition, offset, size) == ESP_OK;
}
static bool write_flash(size_t offset, const void *src, size_t size)
{
    return esp_partition_write(&partition, offset, src, size) == ESP_OK;
}

static void prepare_flash(void)
{
    static message_log_t log;
    static uint8_t raw[MAX_SAMPLES];
    memset(storage, 255, sizeof storage);
    assert(message_scan(&log, (message_io_t){read_flash, erase_flash, write_flash}));
    for (int i=0; i<6; ++i) {
        memset(raw, i+2, sizeof raw);
        assert(message_append(&log, raw, sizeof raw));
    }
    if (damaged) storage[(size_t)log.pages[1]*PAGE_BYTES + 16] ^= 1;
    assert(log.next_page < MAX_PAGES); // would fit some short recordings
}

static pthread_t reader;

static void *export_while_appending(void *unused)
{
    (void)unused;
    static int16_t independent[MAX_SAMPLES];
    for (int i = 0; i < 12; ++i) {
        unsigned ordinal = reboot ? 6 : 0;
        size_t samples = app_media_message_export(ordinal, independent, MAX_SAMPLES);
        assert(samples == (reboot ? SAMPLE_RATE/4 : MAX_SAMPLES));
        assert(reboot ? independent[0] > 5000 : independent[0] == decode_voice(2));
    }
    return NULL;
}

static unsigned duration_ms;
static uint8_t peaks[48];

static void check_info(unsigned ordinal, unsigned ms, int first)
{
    assert(app_media_message_info(ordinal,&duration_ms,peaks));
    assert(duration_ms==ms);
    for (unsigned i=0;i<48;++i) assert(peaks[i]==(abs(first)*255+16062)/32124);
}

static void drive_archive(void)
{
    static int16_t voice[SAMPLE_RATE/4];
    switch (++stage) {
    case 1:
        if (damaged) {
            // The second old payload is corrupt. Its physical identifier is
            // never assigned to the third message or to either NAND file.
            assert(app_media_messages_ready() && app_media_message_count() == 5);
            assert(app_media_message_identity(0) == 1);
            assert(app_media_message_identity(1) == 2*79 + 1);
            assert(app_media_message_identity(4) == 5*79 + 1);
            assert(!app_media_message_identity(5));
            app_media_message_mount();
            assert(app_media_message_count() == 7);
            assert(app_media_message_identity(5) == 0x80000001u);
            assert(app_media_message_identity(6) == 0x80000002u);
            assert(!app_media_message_identity(7));
            assert(app_media_message_export(5, exported, MAX_SAMPLES) == SAMPLE_RATE/4);
            assert(exported[0] > 5000);
            longjmp(exit_test, 1);
        }
        if (early_mount) {
            assert(app_media_messages_ready() && app_media_message_count() == 8);
            assert(app_media_message_identity(6) == 0x80000001u);
            assert(app_media_message_identity(7) == 0x80000002u);
            assert(app_media_message_export(7, exported, MAX_SAMPLES) == SAMPLE_RATE/4);
            assert(exported[0] > 2500 && exported[0] < 3500);
            longjmp(exit_test, 1);
        }
        assert(app_media_messages_ready() && app_media_message_count() == 6);
        assert(app_media_message_identity(0) == 1 && app_media_message_identity(1) == 80);
        assert(!app_media_message_identity(6) && !app_media_message_identity(UINT32_MAX));
        assert(!app_media_message_info(0,NULL,peaks));
        assert(!app_media_message_info(0,&duration_ms,NULL));
        assert(!app_media_message_info(6,&duration_ms,peaks));
        assert(!app_media_message_info(UINT32_MAX,&duration_ms,peaks));
        assert(app_media_message_export(0, exported, MAX_SAMPLES) == MAX_SAMPLES);
        check_info(0,20000,decode_voice(2));
        assert(exported[0] == decode_voice(2) && exported[MAX_SAMPLES-1] == decode_voice(2));
        assert(!app_media_message_export(5, exported, 400));
        assert(!app_media_message_export(0, NULL, MAX_SAMPLES));
        assert(!app_media_message_export(6, exported, MAX_SAMPLES));
        assert(!app_media_message_info(1,&duration_ms,peaks)); // Queue lazy reload.
        storage[2*79*PAGE_BYTES + 16] ^= 1;
        assert(!app_media_message_info(2,&duration_ms,peaks));
        assert(!app_media_message_info(2,&duration_ms,peaks)); // One wake per pending item.
        app_media_record(1); // cannot insert into the old prefix before mount
        break;
    case 2:
        assert(last_event == APP_MEDIA_ERROR && last_token == 1);
        check_info(1,20000,decode_voice(3));
        assert(!app_media_message_info(2,&duration_ms,peaks) && !pending);
        storage[2*79*PAGE_BYTES + 16] ^= 1;
        assert(app_media_message_export(2, exported, MAX_SAMPLES) == MAX_SAMPLES);
        check_info(2,20000,decode_voice(4));
        app_media_message_set_budget(2 * 1024 * 1024);
        assert(!app_media_message_play_ordinal(6, 2));
        assert(!app_media_message_play_ordinal(UINT32_MAX, 2));
        assert(app_media_message_play_ordinal(5, 2)); // selection must survive NAND publication
        app_media_message_mount();
        app_media_message_mount();
        assert(app_media_message_count() == (reboot ? 7 : 6));
        if (reboot) assert(!app_media_message_info(6,&duration_ms,peaks));
        if (!reboot) {
            assert(app_media_message_export(5, exported, MAX_SAMPLES) == MAX_SAMPLES);
            assert(exported[0] == decode_voice(7));
        }
        break;
    case 3:
        assert(last_event == APP_MEDIA_DONE && last_token == 2);
        assert(samples_out == MAX_SAMPLES + SAMPLE_RATE/10);
        assert(app_media_position_ms(2)==20000);
        if (reboot) {
            assert(app_media_message_info(6,&duration_ms,peaks) && duration_ms==250);
            assert(peaks[0]>40 && peaks[0]<55);
        }
        app_media_record(3);
        break;
    case 4:
        for (int i=0; i<SAMPLE_RATE/4; i++) voice[i]=(i%2 ? -1 : 1)*(reboot?3000:6000);
        app_media_pcm(voice, SAMPLE_RATE/4);
        assert(app_media_message_export(0, exported, MAX_SAMPLES) == MAX_SAMPLES);
        assert(!pthread_create(&reader, NULL, export_while_appending, NULL));
        app_media_finish();
        break;
    case 5: {
        assert(!pthread_join(reader, NULL));
        assert(last_event == APP_MEDIA_SAVED && last_token == 3);
        assert(app_media_message_count() == (reboot ? 8 : 7));
        assert(app_media_message_identity(6) == 0x80000001u);
        assert(app_media_message_identity(7) == (reboot ? 0x80000002u : 0));
        assert(app_media_message_info(reboot ? 7 : 6,&duration_ms,peaks));
        assert(duration_ms==250 && peaks[0]>(reboot ? 19 : 40));
        assert(!app_media_message_export(6, exported, SAMPLE_RATE/4-1));
        assert(app_media_message_export(6, exported, MAX_SAMPLES) == SAMPLE_RATE/4);
        assert(exported[0] > 5000 && exported[1] < -5000);
        if (reboot) {
            assert(app_media_message_export(7, exported, SAMPLE_RATE/4) == SAMPLE_RATE/4);
            assert(exported[0] > 2500 && exported[0] < 3500);
        }
        assert(app_media_message(0, 4));
        break;
    }
    case 6:
        assert(last_event == APP_MEDIA_DONE && last_token == 4);
        app_media_message_set_budget(0);
        app_media_record(5);
        break;
    case 7:
        assert(last_event == APP_MEDIA_ERROR && last_token == 5);
        assert(app_media_message_count() == (reboot ? 8 : 7));
        assert(app_media_message_identity(6) == 0x80000001u);
        assert(app_media_message_identity(7) == (reboot ? 0x80000002u : 0));
        longjmp(exit_test, 1);
    default: assert(0);
    }
}
