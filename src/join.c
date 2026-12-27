// Makes one file of what was downloaded: picture and sound come from YouTube as two files. Nothing is encoded
// again, only packed differently, except for MP3, which YouTube does not have. A program of its own, so that it
// can run below the priority of everything else and be stopped at any time. FFmpeg does the reading and writing,
// LAME makes the MP3.
//
//   join.exe FORMAT OUTPUT TITLE ARTIST INPUT [INPUT]
//
// FORMAT is mp4, matroska, webm, ipod (.m4a), opus, adts (.aac) or mp3. It prints "@@" and the percentage as it
// goes on, and at the end "@@DONE". Anything else that it prints is an error message.
#include <fcntl.h>
#include <io.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <windows.h>
#include "libavcodec/avcodec.h"
#include "libavformat/avformat.h"
#include "lame/lame.h"

enum { BUFFER = 1 << 18, MOST_INPUTS = 2, MOST_STREAMS = 4, MOST_HELD = 2000, MP3_KBITS = 192 };

typedef struct { int fd; long long at, size; } File;

// One stream that goes into the new file. Pictures of H.264 are held until the next key picture, see SetTimes.
typedef struct {
    AVStream *from, *to;
    AVCodecParserContext* parser;
    AVCodecContext* codec;
    AVPacket* held[MOST_HELD];
    int order[MOST_HELD];              // in which they are shown, counted from the key picture
    int count;
    double step;                       // the time from one picture to the next, which can be a part of a tick
    long long last;                    // the time of the last one written
    long long early;                   // how much earlier than shown a picture has to be decoded
} Stream;

typedef struct {
    AVFormatContext* c;
    File file;
    long long start;                   // what its clock says at the beginning, in microseconds
    Stream streams[MOST_STREAMS];
    int count, over;
    double now;                        // how far it has been read, in seconds
    AVPacket* next;
    Stream* nextStream;
} Input;

static Input g_in[MOST_INPUTS];
static int g_inputs;
static AVFormatContext* g_out;
static File g_file;

static int Fail(const char* what, int error) {
    char b[128] = "";
    if (error) av_strerror(error, b, sizeof b);
    fprintf(stderr, "%s%s%s\n", what, error ? ": " : "", b);
    return 1;
}

static char* Utf8(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char* s = malloc(n + 1);
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

// ---------------------------------------------------------------- files, which FFmpeg cannot open by such names on XP

static int ReadIt(void* p, uint8_t* b, int n) {
    File* f = p;
    n = _read(f->fd, b, n);
    if (n > 0) f->at += n;
    return n > 0 ? n : n ? AVERROR(EIO) : AVERROR_EOF;
}

static int WriteIt(void* p, const uint8_t* b, int n) {
    File* f = p;
    return _write(f->fd, b, n) == n ? n : AVERROR(errno == ENOSPC ? ENOSPC : EIO);
}

static int64_t SeekIt(void* p, int64_t to, int how) {
    File* f = p;
    if (how & AVSEEK_SIZE) return _filelengthi64(f->fd);
    return f->at = _lseeki64(f->fd, to, how & ~AVSEEK_FORCE);
}

static AVIOContext* Open(File* f, const wchar_t* path, int write) {
    f->fd = write ? _wopen(path, _O_RDWR | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE)
                  : _wopen(path, _O_RDONLY | _O_BINARY);
    if (f->fd < 0) return NULL;
    f->size = _filelengthi64(f->fd);
    uint8_t* b = av_malloc(BUFFER);
    return b ? avio_alloc_context(b, BUFFER, write, f, write ? NULL : ReadIt, write ? (int (*)(void*, uint8_t*, int))WriteIt : NULL, SeekIt) : NULL;
}

static void ShowProgress(void) {
    static int last = -1;
    long long at = 0, size = 0;
    for (int i = 0; i < g_inputs; i++) { at += g_in[i].file.at; size += g_in[i].file.size; }
    int now = size ? (int)(at * 100 / size) : 0;
    if (now == last) return;
    last = now;
    printf("@@%d\n", now);
}

// ---------------------------------------------------------------- reading

static int OpenInput(Input* in, const wchar_t* path) {
    int e;
    in->c = avformat_alloc_context();
    if (!in->c || !(in->c->pb = Open(&in->file, path, 0))) return Fail("The downloaded file cannot be read", 0);
    if ((e = avformat_open_input(&in->c, NULL, NULL, NULL)) < 0) return Fail("The downloaded file is not understood", e);
    if ((e = avformat_find_stream_info(in->c, NULL)) < 0) return Fail("The downloaded file has nothing in it", e);
    // The clocks of these two say nothing about the other file. Those of the others begin where the video does.
    if (strstr(in->c->iformat->name, "mpegts") || !strcmp(in->c->iformat->name, "aac"))
        in->start = in->c->start_time == AV_NOPTS_VALUE ? 0 : in->c->start_time;
    for (unsigned i = 0; i < in->c->nb_streams; i++) {
        AVStream* s = in->c->streams[i];
        s->discard = AVDISCARD_ALL;
        if (s->codecpar->codec_type != AVMEDIA_TYPE_VIDEO && s->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;
        if (in->count == MOST_STREAMS) break;
        s->discard = AVDISCARD_DEFAULT;
        Stream* t = &in->streams[in->count++];
        t->from = s;
        t->last = AV_NOPTS_VALUE;
    }
    in->next = av_packet_alloc();
    return in->count && in->next ? 0 : Fail("The downloaded file has neither picture nor sound", 0);
}

static Stream* StreamOf(Input* in, const AVPacket* p) {
    for (int i = 0; i < in->count; i++) if (in->streams[i].from->index == p->stream_index) return &in->streams[i];
    return NULL;
}

// Fetches the next packet of a file. 1: here it is, 0: the file is over, below 0: an error.
static int ReadNext(Input* in) {
    for (;;) {
        int e = av_read_frame(in->c, in->next);
        ShowProgress();
        if (e == AVERROR_EOF) { in->over = 1; return 0; }
        if (e < 0) return e;
        in->nextStream = StreamOf(in, in->next);
        if (!in->nextStream) { av_packet_unref(in->next); continue; }
        AVRational base = in->nextStream->from->time_base;
        long long t = in->next->dts != AV_NOPTS_VALUE ? in->next->dts : in->next->pts;
        if (t != AV_NOPTS_VALUE) in->now = t * av_q2d(base) - in->start / 1e6;
        return 1;
    }
}

// ---------------------------------------------------------------- writing

static int WritePacket(Stream* s, AVPacket* p) {
    if (s->last != AV_NOPTS_VALUE && p->dts <= s->last) {      // two at the same time are not allowed
        p->dts = s->last + 1;
        if (p->pts < p->dts) p->pts = p->dts;
    }
    s->last = p->dts;
    p->stream_index = s->to->index;
    p->pos = -1;
    return av_interleaved_write_frame(g_out, p);
}

static long long Steps(const Stream* s, int n) { return llround(n * s->step); }

static int Compare(const void* a, const void* b) {
    long long x = *(const long long*)a, y = *(const long long*)b;
    return x < y ? -1 : x > y;
}

// Writes the pictures from one key picture up to the next. YouTube leaves out the time of some H.264 pictures.
// The picture itself says in which order it is shown, and from the others follows how long each one lasts.
static int WriteHeld(Stream* s) {
    static long long shown[MOST_HELD];
    int n = s->count, known = -1, e = 0;
    s->count = 0;
    if (!n) return 0;
    // The pictures are counted in steps of one or two.
    int unit = 2;
    for (int i = 0; i < n; i++) if ((s->order[i] - s->order[0]) & 1) unit = 1;
    // How long a picture lasts: from the two with a time that are the furthest apart.
    int low = -1, high = -1;
    for (int i = 0; i < n; i++) {
        if (s->held[i]->pts == AV_NOPTS_VALUE) continue;
        if (known < 0) known = i;
        if (low < 0 || s->order[i] < s->order[low]) low = i;
        if (high < 0 || s->order[i] > s->order[high]) high = i;
    }
    if (low >= 0 && s->order[high] > s->order[low]) {
        double step = (double)(s->held[high]->pts - s->held[low]->pts) * unit / (s->order[high] - s->order[low]);
        if (step > 0) s->step = step;
    }
    for (int i = 0; i < n; i++) {
        AVPacket* p = s->held[i];
        if (p->pts != AV_NOPTS_VALUE) continue;
        if (known >= 0) p->pts = s->held[known]->pts + Steps(s, (s->order[i] - s->order[known]) / unit);
        else p->pts = (s->last == AV_NOPTS_VALUE ? 0 : s->last + s->early + Steps(s, 1)) + Steps(s, (s->order[i] - s->order[0]) / unit);
    }
    // They are decoded in the order in which they came, each early enough for all that are shown before it.
    for (int i = 0; i < n; i++) shown[i] = s->held[i]->pts;
    qsort(shown, n, sizeof *shown, Compare);
    for (int i = 0; i < n; i++) if (shown[i] - s->held[i]->pts > s->early) s->early = shown[i] - s->held[i]->pts;
    for (int i = 0; i < n; i++) {
        AVPacket* p = s->held[i];
        p->dts = shown[i] - s->early;
        p->duration = Steps(s, 1);
        if (e >= 0) e = WritePacket(s, p);
        av_packet_free(&s->held[i]);
    }
    return e;
}

static int Hold(Stream* s, AVPacket* p) {
    uint8_t* data;
    int size, e;
    av_parser_parse2(s->parser, s->codec, &data, &size, p->data, p->size, p->pts, p->dts, p->pos);
    if ((p->flags & AV_PKT_FLAG_KEY || s->count == MOST_HELD) && (e = WriteHeld(s)) < 0) return e;
    AVPacket* copy = av_packet_alloc();
    if (!copy) return AVERROR(ENOMEM);
    av_packet_move_ref(copy, p);
    s->order[s->count] = s->parser->output_picture_number;
    s->held[s->count++] = copy;
    return 0;
}

static int Write(Input* in, Stream* s, AVPacket* p) {
    AVRational us = { 1, 1000000 };
    long long start = av_rescale_q(in->start, us, s->from->time_base);
    if (p->pts != AV_NOPTS_VALUE) p->pts -= start;
    if (p->dts != AV_NOPTS_VALUE) p->dts -= start;
    av_packet_rescale_ts(p, s->from->time_base, s->to->time_base);
    if (s->parser) return Hold(s, p);
    if (p->dts == AV_NOPTS_VALUE) p->dts = p->pts != AV_NOPTS_VALUE ? p->pts : s->last == AV_NOPTS_VALUE ? 0 : s->last + Steps(s, 1);
    if (p->pts == AV_NOPTS_VALUE) p->pts = p->dts;
    if (p->duration > 0) s->step = p->duration;
    return WritePacket(s, p);
}

static int AddStream(Stream* s, int ts) {
    AVCodecParameters* c;
    if (!(s->to = avformat_new_stream(g_out, NULL)) || avcodec_parameters_copy(s->to->codecpar, s->from->codecpar) < 0) return -1;
    c = s->to->codecpar;
    c->codec_tag = 0;                  // each kind of file has its own
    if (c->codec_id == AV_CODEC_ID_VP9 && c->format < 0) c->format = AV_PIX_FMT_YUV420P;     // MP4 must say it
    s->to->time_base = s->from->time_base;
    s->to->avg_frame_rate = s->from->avg_frame_rate;
    s->to->disposition = AV_DISPOSITION_DEFAULT;
    if (!ts || c->codec_id != AV_CODEC_ID_H264) return 0;
    s->parser = av_parser_init(AV_CODEC_ID_H264);
    s->codec = avcodec_alloc_context3(NULL);
    if (!s->parser || !s->codec || avcodec_parameters_to_context(s->codec, s->from->codecpar) < 0) return -1;
    s->parser->flags |= PARSER_FLAG_COMPLETE_FRAMES;
    return 0;
}

static int Pack(const char* format, const wchar_t* path, const char* title, const char* artist) {
    int e;
    if ((e = avformat_alloc_output_context2(&g_out, NULL, format, NULL)) < 0) return Fail("This kind of file cannot be made", e);
    for (int i = 0; i < g_inputs; i++) for (int k = 0; k < g_in[i].count; k++)
        if (AddStream(&g_in[i].streams[k], !!strstr(g_in[i].c->iformat->name, "mpegts"))) return Fail("Out of memory", 0);
    av_dict_set(&g_out->metadata, "title", title, 0);
    av_dict_set(&g_out->metadata, "artist", artist, 0);
    if (!(g_out->pb = Open(&g_file, path, 1))) return Fail("The new file cannot be written", 0);
    if ((e = avformat_write_header(g_out, NULL)) < 0) return Fail("This kind of file cannot hold the video or sound", e);
    for (int i = 0; i < g_inputs; i++) for (int k = 0; k < g_in[i].count; k++) {
        Stream* s = &g_in[i].streams[k];
        AVRational rate = s->from->avg_frame_rate;
        // Until it is known better.
        s->step = rate.num > 0 && rate.den > 0 ? 1 / av_q2d(rate) / av_q2d(s->to->time_base) : 1;
    }
    for (int i = 0; i < g_inputs; i++) if (ReadNext(&g_in[i]) < 0) return Fail("The downloaded file cannot be read", 0);
    for (;;) {
        Input* in = NULL;              // the one that is behind
        for (int i = 0; i < g_inputs; i++) if (!g_in[i].over && (!in || g_in[i].now < in->now)) in = &g_in[i];
        if (!in) break;
        if ((e = Write(in, in->nextStream, in->next)) < 0) return Fail("The new file cannot be written", e);
        av_packet_unref(in->next);
        if ((e = ReadNext(in)) < 0) return Fail("The downloaded file cannot be read", e);
    }
    for (int i = 0; i < g_inputs; i++) for (int k = 0; k < g_in[i].count; k++)
        if ((e = WriteHeld(&g_in[i].streams[k])) < 0) return Fail("The new file cannot be written", e);
    if ((e = av_write_trailer(g_out)) < 0) return Fail("The new file cannot be written", e);
    avio_flush(g_out->pb);
    if (g_out->pb->error < 0) return Fail("The new file cannot be written", g_out->pb->error);
    return _close(g_file.fd) ? Fail("The new file cannot be written", 0) : 0;
}

// ---------------------------------------------------------------- MP3

static int Put(FILE* f, const void* b, int n) {
    if (n < 0) return Fail("The sound cannot be made into MP3", 0);
    return n && fwrite(b, 1, n, f) != (size_t)n ? Fail("The new file cannot be written", 0) : 0;
}

static int EncodeFrames(AVCodecContext* c, AVFrame* a, lame_t* lame, FILE* f, const wchar_t* title, const wchar_t* artist) {
    static uint8_t out[1 << 17];
    int e;
    while ((e = avcodec_receive_frame(c, a)) >= 0) {
        if (a->format != AV_SAMPLE_FMT_FLTP || a->nb_samples > 16384) return Fail("This sound is not understood", 0);
        if (!*lame) {
            lame_t l = *lame = lame_init();
            if (!l) return Fail("Out of memory", 0);
            lame_set_in_samplerate(l, a->sample_rate);
            lame_set_out_samplerate(l, a->sample_rate);
            lame_set_num_channels(l, a->ch_layout.nb_channels > 1 ? 2 : 1);
            lame_set_brate(l, a->ch_layout.nb_channels > 1 ? MP3_KBITS : MP3_KBITS / 2);
            lame_set_quality(l, 4);
            lame_set_write_id3tag_automatic(l, 0);
            id3tag_init(l);
            id3tag_v2_only(l);
            // The first character tells LAME the order of the bytes.
            wchar_t mark[1024];
            _snwprintf(mark, 1023, L"\xFEFF%s", title); mark[1023] = 0;
            id3tag_set_textinfo_utf16(l, "TIT2", mark);
            _snwprintf(mark, 1023, L"\xFEFF%s", artist); mark[1023] = 0;
            id3tag_set_textinfo_utf16(l, "TPE1", mark);
            if (lame_init_params(l) < 0) return Fail("The sound cannot be made into MP3", 0);
            int n = (int)lame_get_id3v2_tag(l, out, sizeof out);
            if (n > (int)sizeof out) n = 0;
            if (Put(f, out, n)) return 1;
        }
        const float* left = (const float*)a->extended_data[0];
        const float* right = a->ch_layout.nb_channels > 1 ? (const float*)a->extended_data[1] : left;
        if (Put(f, out, lame_encode_buffer_ieee_float(*lame, left, right, a->nb_samples, out, sizeof out))) return 1;
    }
    return e == AVERROR(EAGAIN) || e == AVERROR_EOF ? 0 : Fail("The sound cannot be decoded", e);
}

static int MakeMp3(const wchar_t* path, const wchar_t* title, const wchar_t* artist) {
    static uint8_t out[1 << 16];
    Input* in = &g_in[0];
    Stream* s = NULL;
    for (int i = 0; i < in->count; i++) if (in->streams[i].from->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) s = &in->streams[i];
    if (!s) return Fail("The downloaded file has no sound", 0);
    const AVCodec* d = avcodec_find_decoder(s->from->codecpar->codec_id);
    AVCodecContext* c = d ? avcodec_alloc_context3(d) : NULL;
    AVFrame* a = av_frame_alloc();
    if (!c || !a || avcodec_parameters_to_context(c, s->from->codecpar) < 0) return Fail("This sound is not understood", 0);
    c->pkt_timebase = s->from->time_base;
    if (avcodec_open2(c, d, NULL) < 0) return Fail("This sound is not understood", 0);
    FILE* f = _wfopen(path, L"w+b");
    if (!f) return Fail("The new file cannot be written", 0);
    lame_t lame = NULL;
    int e, bad = 0;
    while ((e = ReadNext(in)) > 0) {
        if (in->nextStream == s) {
            // A damaged piece is skipped, unless nothing is right.
            if (avcodec_send_packet(c, in->next) < 0 && ++bad > 100) return Fail("The sound cannot be decoded", 0);
            if (EncodeFrames(c, a, &lame, f, title, artist)) return 1;
        }
        av_packet_unref(in->next);
    }
    if (e < 0) return Fail("The downloaded file cannot be read", e);
    avcodec_send_packet(c, NULL);
    if (EncodeFrames(c, a, &lame, f, title, artist)) return 1;
    if (!lame) return Fail("The downloaded file has no sound", 0);
    if (Put(f, out, lame_encode_flush(lame, out, sizeof out))) return 1;
    // The first frame gets how long it all is, which is only known now.
    long at = (long)lame_get_id3v2_tag(lame, NULL, 0);
    int n = (int)lame_get_lametag_frame(lame, out, sizeof out);
    if (n > 0 && n <= (int)sizeof out && (fseek(f, at, SEEK_SET) || Put(f, out, n))) return 1;
    return fclose(f) ? Fail("The new file cannot be written", 0) : 0;
}

int wmain(int n, wchar_t** v) {
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (n < 6 || n > 5 + MOST_INPUTS) return Fail("join.exe FORMAT OUTPUT TITLE ARTIST INPUT [INPUT]", 0);
    av_log_set_level(AV_LOG_ERROR);
    for (int i = 5; i < n; i++) if (OpenInput(&g_in[g_inputs++], v[i])) return 1;
    char *format = Utf8(v[1]), *title = Utf8(v[3]), *artist = Utf8(v[4]);
    if (!format || !title || !artist) return Fail("Out of memory", 0);
    if (strcmp(format, "mp3") ? Pack(format, v[2], title, artist) : MakeMp3(v[2], v[3], v[4])) return 1;
    printf("@@100\n@@DONE\n");
    return 0;
}
