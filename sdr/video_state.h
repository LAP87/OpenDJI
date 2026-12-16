/*
 * video_state.h — tiny pure helpers for the daemon's sticky analog video.
 *
 * The daemon must not flash the spectrum/meters canvas whenever the FM-CVBS
 * demod loses lock for one capture window.  Once a field has been decoded the
 * video stays sticky until the channel/search/digital state is reset.
 */
#ifndef ODJI_VIDEO_STATE_H
#define ODJI_VIDEO_STATE_H

/* Keep video sticky once locked; a fresh lock also makes it sticky. */
static inline int odji_video_use_video(int sticky, int live)
{
    return (sticky || live) ? 1 : 0;
}

/* In video mode publish only when a field completed.  Before the first lock
 * (or when the caller explicitly wants meters) publish every canvas tick. */
static inline int odji_video_render_now(int use_video, int field_new)
{
    return (field_new || !use_video) ? 1 : 0;
}

/* Shared-memory AP8 already published inside consume_ap8. Keep the
 * outer-loop spectrum refresh until video locks. */
static inline int odji_video_render_loop(int use_video, int field_new, int per_field)
{
    return !(per_field && use_video) && odji_video_render_now(use_video, field_new);
}

#endif /* ODJI_VIDEO_STATE_H */
