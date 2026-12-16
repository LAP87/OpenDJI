/* Host test for video_state.h — sticky analog video decisions. */
#include <stdio.h>
#include "video_state.h"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

int main(void)
{
    /* Before the first lock: meters canvas, render every tick. */
    CHECK(odji_video_use_video(0, 0) == 0, "pre-lock is meters");
    CHECK(!odji_video_render_loop(1, 1, 1), "no second AP8 publish");
    CHECK(!odji_video_render_loop(1, 0, 1), "no duplicate during hold");
    CHECK(odji_video_render_loop(0, 0, 1), "meters before AP8 lock");
    CHECK(odji_video_render_loop(1, 1, 0), "buffered file route publishes");
    CHECK(odji_video_render_now(0, 0) == 1, "meters render every tick");
    CHECK(odji_video_render_now(0, 1) == 1, "meters render on field too");

    /* Fresh lock: video, render on the new field. */
    CHECK(odji_video_use_video(0, 1) == 1, "fresh lock is video");
    CHECK(odji_video_render_now(1, 1) == 1, "video renders on new field");
    CHECK(odji_video_render_now(1, 0) == 0, "video holds without a new field");

    /* Sticky after a transient unlock: still video, no meters fallback. */
    CHECK(odji_video_use_video(1, 0) == 1, "sticky holds video on unlock");
    CHECK(odji_video_render_now(1, 0) == 0, "sticky does not repaint meters");
    CHECK(odji_video_render_now(1, 1) == 1, "sticky repaints on new field");

    if (fails) { printf("video_state host test: %d FAIL\n", fails); return 1; }
    printf("video_state host test: ALL PASS\n");
    return 0;
}
