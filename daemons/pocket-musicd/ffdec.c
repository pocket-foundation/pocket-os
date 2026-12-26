/* SPDX-License-Identifier: AGPL-3.0-only */
/* FFmpeg decoding backend for miniaudio (ffdec.h). Works with the device's
 * FFmpeg 4.4 (libavcodec 58) and a desktop FFmpeg 5..7: the only API split is
 * the channel count (AVChannelLayout since libavutil 57.28). One decoder
 * thread: a song is cheap to decode and the A133P has other work to do. */
#include "ffdec.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 28, 100)
#define FF_CH(x) ((x)->ch_layout.nb_channels)
#else
#define FF_CH(x) ((x)->channels)
#endif

typedef struct {
    ma_data_source_base ds;
    AVFormatContext *fmt;
    AVCodecContext  *cc;
    AVPacket        *pkt;
    AVFrame         *frm;
    int              st;          /* audio stream index */
    ma_uint32        ch, rate;
    float           *buf;         /* the current decoded frame, interleaved */
    size_t           buf_cap, buf_len, buf_pos;   /* in PCM frames */
    ma_uint64        cursor, length;              /* PCM frames; length 0 = unknown */
    ma_uint64        drop_to;     /* after a seek: discard output before this frame */
    int              flushed, ended;
} ffdec_t;

int ffdec_wants(const char *path) {
    static const char *const ext[] = {".opus", ".m4a", ".aac", ".ogg", ".oga"};
    const char *dot = path ? strrchr(path, '.') : NULL;
    if (!dot) return 0;
    for (size_t i = 0; i < sizeof(ext) / sizeof(ext[0]); ++i)
        if (strcasecmp(dot, ext[i]) == 0) return 1;
    return 0;
}

/* Sample n of channel c of the frame as float. */
static float sample_at(const AVFrame *f, int c, int n, int fch) {
    int planar = av_sample_fmt_is_planar((enum AVSampleFormat)f->format);
    int i = planar ? n : n * fch + c;
    const uint8_t *p = planar ? f->extended_data[c] : f->extended_data[0];
    switch (f->format) {
    case AV_SAMPLE_FMT_FLT: case AV_SAMPLE_FMT_FLTP: return ((const float *)p)[i];
    case AV_SAMPLE_FMT_DBL: case AV_SAMPLE_FMT_DBLP: return (float)((const double *)p)[i];
    case AV_SAMPLE_FMT_S16: case AV_SAMPLE_FMT_S16P: return (float)((const int16_t *)p)[i] / 32768.0f;
    case AV_SAMPLE_FMT_S32: case AV_SAMPLE_FMT_S32P: return (float)((const int32_t *)p)[i] / 2147483648.0f;
    case AV_SAMPLE_FMT_U8:  case AV_SAMPLE_FMT_U8P:  return (float)((int)p[i] - 128) / 128.0f;
    default: return 0.0f;
    }
}

/* Frame -> buf (channels beyond the stream's count dropped, missing ones silent). */
static int take_frame(ffdec_t *d) {
    const AVFrame *f = d->frm;
    int n = f->nb_samples, fch = FF_CH(f);
    if (n <= 0 || fch <= 0) return 0;
    if ((size_t)n > d->buf_cap) {
        float *nb = realloc(d->buf, (size_t)n * d->ch * sizeof(float));
        if (!nb) return -1;
        d->buf = nb; d->buf_cap = (size_t)n;
    }
    for (int s = 0; s < n; ++s)
        for (ma_uint32 c = 0; c < d->ch; ++c)
            d->buf[(size_t)s * d->ch + c] = (int)c < fch ? sample_at(f, (int)c, s, fch) : 0.0f;
    d->buf_len = (size_t)n; d->buf_pos = 0;
    return 1;
}

/* Position (PCM frames) of the decoded frame's first sample; -1 unknown. */
static int64_t frame_pos(const ffdec_t *d) {
    const AVStream *s = d->fmt->streams[d->st];
    int64_t ts = d->frm->best_effort_timestamp;
    if (ts == AV_NOPTS_VALUE) return -1;
    if (s->start_time != AV_NOPTS_VALUE && s->start_time > 0) ts -= s->start_time;
    return av_rescale_q(ts, s->time_base, (AVRational){1, (int)d->rate});
}

/* Decode the next frame into buf: 1 = got one, 0 = end of stream, -1 = error. */
static int next_frame(ffdec_t *d) {
    for (;;) {
        int rc = avcodec_receive_frame(d->cc, d->frm);
        if (rc == 0) {
            int t = take_frame(d);
            if (t <= 0) { av_frame_unref(d->frm); if (t < 0) return -1; continue; }
            if (d->drop_to) {   /* after a seek: skip up to the asked frame */
                int64_t at = frame_pos(d);
                if (at >= 0 && (ma_uint64)at + d->buf_len <= d->drop_to) { av_frame_unref(d->frm); continue; }
                if (at >= 0 && (ma_uint64)at < d->drop_to) d->buf_pos = (size_t)(d->drop_to - (ma_uint64)at);
                d->drop_to = 0;
            }
            av_frame_unref(d->frm);
            return 1;
        }
        if (rc == AVERROR_EOF) return 0;
        if (rc != AVERROR(EAGAIN)) return -1;
        if (d->flushed) return 0;
        rc = av_read_frame(d->fmt, d->pkt);
        if (rc < 0) {   /* end of file (or a read error): drain the decoder */
            d->flushed = 1;
            avcodec_send_packet(d->cc, NULL);
            continue;
        }
        if (d->pkt->stream_index == d->st) avcodec_send_packet(d->cc, d->pkt);   /* a bad packet is skipped */
        av_packet_unref(d->pkt);
    }
}

static ma_result src_read(ma_data_source *ds, void *out, ma_uint64 count, ma_uint64 *read) {
    ffdec_t *d = (ffdec_t *)ds;
    float *o = (float *)out;
    ma_uint64 done = 0;
    while (done < count && !d->ended) {
        if (d->buf_pos >= d->buf_len) {
            int rc = next_frame(d);
            if (rc <= 0) { d->ended = 1; break; }
            continue;
        }
        size_t take = d->buf_len - d->buf_pos;
        if (take > count - done) take = (size_t)(count - done);
        memcpy(o + done * d->ch, d->buf + d->buf_pos * d->ch, take * d->ch * sizeof(float));
        d->buf_pos += take; done += take;
    }
    d->cursor += done;
    if (read) *read = done;
    return done == 0 && count > 0 ? MA_AT_END : MA_SUCCESS;
}

static ma_result src_seek(ma_data_source *ds, ma_uint64 frame) {
    ffdec_t *d = (ffdec_t *)ds;
    const AVStream *s = d->fmt->streams[d->st];
    int64_t ts = av_rescale_q((int64_t)frame, (AVRational){1, (int)d->rate}, s->time_base);
    if (s->start_time != AV_NOPTS_VALUE && s->start_time > 0) ts += s->start_time;
    if (av_seek_frame(d->fmt, d->st, ts, AVSEEK_FLAG_BACKWARD) < 0 &&   /* no index: a restart still works */
        (frame != 0 || av_seek_frame(d->fmt, -1, 0, AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_BYTE) < 0)) return MA_ERROR;
    avcodec_flush_buffers(d->cc);
    d->buf_len = d->buf_pos = 0;
    d->flushed = d->ended = 0;
    d->drop_to = frame;
    d->cursor = frame;
    return MA_SUCCESS;
}

static ma_result src_format(ma_data_source *ds, ma_format *fmt, ma_uint32 *ch, ma_uint32 *rate, ma_channel *map, size_t cap) {
    const ffdec_t *d = (const ffdec_t *)ds;
    if (fmt) *fmt = ma_format_f32;
    if (ch) *ch = d->ch;
    if (rate) *rate = d->rate;
    if (map) ma_channel_map_init_standard(ma_standard_channel_map_default, map, cap, d->ch);
    return MA_SUCCESS;
}

static ma_result src_cursor(ma_data_source *ds, ma_uint64 *c) { *c = ((const ffdec_t *)ds)->cursor; return MA_SUCCESS; }
static ma_result src_length(ma_data_source *ds, ma_uint64 *l) {
    *l = ((const ffdec_t *)ds)->length;
    return *l ? MA_SUCCESS : MA_NOT_IMPLEMENTED;
}

static ma_data_source_vtable g_src = {src_read, src_seek, src_format, src_cursor, src_length, NULL, 0};

static void ff_close(ffdec_t *d) {
    if (d->cc) avcodec_free_context(&d->cc);
    if (d->fmt) avformat_close_input(&d->fmt);
    if (d->pkt) av_packet_free(&d->pkt);
    if (d->frm) av_frame_free(&d->frm);
    free(d->buf);
}

static ma_result ff_open(ffdec_t *d, const char *path) {
    av_log_set_level(AV_LOG_ERROR);
    if (avformat_open_input(&d->fmt, path, NULL, NULL) < 0) return MA_INVALID_FILE;
    if (avformat_find_stream_info(d->fmt, NULL) < 0) return MA_INVALID_FILE;
#if LIBAVFORMAT_VERSION_MAJOR >= 59
    const AVCodec *codec = NULL;
#else
    AVCodec *codec = NULL;
#endif
    d->st = av_find_best_stream(d->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
    if (d->st < 0 || !codec) return MA_INVALID_FILE;
    for (unsigned i = 0; i < d->fmt->nb_streams; ++i)   /* cover art and other streams: not read */
        if ((int)i != d->st) d->fmt->streams[i]->discard = AVDISCARD_ALL;
    AVStream *s = d->fmt->streams[d->st];
    d->cc = avcodec_alloc_context3(codec);
    if (!d->cc || avcodec_parameters_to_context(d->cc, s->codecpar) < 0) return MA_ERROR;
    d->cc->thread_count = 1;
    if (avcodec_open2(d->cc, codec, NULL) < 0) return MA_INVALID_FILE;
    int ch = FF_CH(d->cc);
    if (ch <= 0 || d->cc->sample_rate <= 0) return MA_INVALID_FILE;
    d->ch = (ma_uint32)(ch > MA_MAX_CHANNELS ? MA_MAX_CHANNELS : ch);
    d->rate = (ma_uint32)d->cc->sample_rate;
    d->pkt = av_packet_alloc();
    d->frm = av_frame_alloc();
    if (!d->pkt || !d->frm) return MA_OUT_OF_MEMORY;
    if (s->duration != AV_NOPTS_VALUE && s->duration > 0)
        d->length = (ma_uint64)av_rescale_q(s->duration, s->time_base, (AVRational){1, (int)d->rate});
    else if (d->fmt->duration != AV_NOPTS_VALUE && d->fmt->duration > 0)
        d->length = (ma_uint64)av_rescale(d->fmt->duration, d->rate, AV_TIME_BASE);
    return MA_SUCCESS;
}

static ma_result be_init(void *user, ma_read_proc rd, ma_seek_proc sk, ma_tell_proc tl, void *rst,
                         const ma_decoding_backend_config *cfg, const ma_allocation_callbacks *al, ma_data_source **out) {
    (void)user; (void)rd; (void)sk; (void)tl; (void)rst; (void)cfg; (void)al; (void)out;
    return MA_NOT_IMPLEMENTED;   /* files only (the player opens paths) */
}

static ma_result be_init_file(void *user, const char *path, const ma_decoding_backend_config *cfg,
                              const ma_allocation_callbacks *al, ma_data_source **out) {
    (void)user; (void)cfg; (void)al;
    if (!ffdec_wants(path)) return MA_INVALID_FILE;   /* miniaudio's own decoders take the rest */
    ffdec_t *d = calloc(1, sizeof(*d));
    if (!d) return MA_OUT_OF_MEMORY;
    ma_data_source_config dc = ma_data_source_config_init();
    dc.vtable = &g_src;
    ma_result r = ma_data_source_init(&dc, &d->ds);
    if (r == MA_SUCCESS) r = ff_open(d, path);
    if (r != MA_SUCCESS) { ff_close(d); free(d); return r; }
    *out = d;
    return MA_SUCCESS;
}

static void be_uninit(void *user, ma_data_source *ds, const ma_allocation_callbacks *al) {
    (void)user; (void)al;
    ffdec_t *d = (ffdec_t *)ds;
    if (!d) return;
    ma_data_source_uninit(&d->ds);
    ff_close(d);
    free(d);
}

static ma_decoding_backend_vtable g_backend = {be_init, be_init_file, NULL, NULL, be_uninit};

ma_decoding_backend_vtable *ffdec_vtable(void) { return &g_backend; }
