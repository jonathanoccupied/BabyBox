#include "app_media.h"
#include "message_archive.h"
#include "media_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static message_archive_t archive;
static uint8_t raw[MAX_SAMPLES], copy[MAX_SAMPLES];

static unsigned checks;
static bool preempt(void) { return ++checks == 2; }

static void make_file(const char *path)
{
    FILE *fp = fopen(path, "wb");
    assert(fp && fwrite("unrelated", 1, 9, fp) == 9 && !fclose(fp));
}

int main(void)
{
    assert(message_archive_scan(&archive) && !archive.count);
    assert(!message_archive_append(&archive, raw, MAX_SAMPLES)); // no free-space grant
    app_media_message_set_budget(64 * 1024);
    assert(!message_archive_append(&archive, raw, MAX_SAMPLES));
    app_media_message_set_budget(8 * 1024 * 1024);
    assert(!message_archive_append(&archive, raw, 0));
    assert(!message_archive_append(&archive, raw, MAX_SAMPLES + 1));
    memset(raw, 71, sizeof raw);
    assert(message_archive_append(&archive, raw, MAX_SAMPLES));
    assert(!message_archive_read(&archive, 0, copy, MAX_SAMPLES - 1));
    assert(message_archive_read(&archive, 0, copy, MAX_SAMPLES) == MAX_SAMPLES);
    assert(!memcmp(copy, raw, MAX_SAMPLES));
    memset(copy, 0, sizeof copy);
    assert(!message_archive_read_idle(&archive,0,copy,MAX_SAMPLES,preempt));
    assert(checks==2 && copy[4095]==71 && copy[4096]==0);
    make_file("recordings/.00000002.tmp"); // power cut before atomic rename
    make_file("recordings/other");
    assert(!message_archive_append(&archive, raw, 1024)); // cannot truncate the staged file
    assert(message_archive_scan(&archive) && archive.count == 1);
    memset(raw, 15, sizeof raw);
    assert(message_archive_append(&archive, raw, 3210));
    assert(message_archive_scan(&archive) && archive.count == 2);
    assert(message_archive_read(&archive, 0, copy, MAX_SAMPLES) == MAX_SAMPLES && copy[0] == 71);
    assert(message_archive_read(&archive, 1, copy, MAX_SAMPLES) == 3210 && copy[0] == 15);
    assert(!message_archive_read(&archive, 2, copy, MAX_SAMPLES));
    struct stat st;
    assert(!stat("recordings/.00000002.tmp", &st) && st.st_size == 9);
    assert(!stat("recordings/other", &st) && st.st_size == 9);
    FILE *fp = fopen("recordings/00000003.ddm", "r+b");
    assert(fp && !fseek(fp, 32, SEEK_SET) && fputc(42, fp) == 42 && !fclose(fp));
    assert(!message_archive_read(&archive, 1, copy, MAX_SAMPLES));
    // A damaged committed item must not cause its ordinal to be reused.
    assert(message_archive_scan(&archive) && archive.count == 2);
    assert(message_archive_append(&archive, raw, 5000));
    assert(message_archive_read(&archive, 2, copy, MAX_SAMPLES) == 5000);
    make_file("recordings/00000005.ddm");
    assert(!message_archive_append(&archive, raw, 100));
    assert(!stat("recordings/00000005.ddm", &st) && st.st_size == 9);
    assert(message_archive_scan(&archive) && archive.count == 4);
    assert(!message_archive_read(&archive, 3, copy, MAX_SAMPLES));
    archive.count = MESSAGE_LIMIT;
    assert(!message_archive_append(&archive, raw, 128));
    puts("NAND recording journal, recovery, ordering, checksums and capacity PASS");
}
