#include "thumbs.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "gl3.h"

#ifndef _WIN32
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <unistd.h>
#else
#include <io.h>
#include "img.h"
#endif

#include "litemusic/os_paths.h"

#include <curl/curl.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define JOB_MAX 1024
#define DONE_MAX 1024

typedef struct Job {
    char id[LM_VIDEO_ID];
    char url[LM_THUMB];
} Job;

typedef struct Done {
    char id[LM_VIDEO_ID];
    bool ok;
    unsigned char *pixels; /* decoded square cover, made by the worker */
} Done;

static char cache_dir[1024];

static void cache_path(char *out, size_t size, const char *id)
{
    snprintf(out, size, "%s/%s@2x.jpg", cache_dir, id);
}

static void ensure_cache_dir(void)
{
    char base[1024];

    lm_os_cache(base, sizeof(base));
    lm_os_mkdirs(base);
    snprintf(cache_dir, sizeof(cache_dir), "%s/covers", base);
    lm_os_mkdir(cache_dir);
}

static size_t write_file(void *ptr, size_t size, size_t n, void *user)
{
    return fwrite(ptr, size, n, (FILE *)user);
}

static bool download(const char *url, const char *path)
{
    CURL *curl;
    CURLcode rc;
    FILE *f;
    char tmp[1200];

    snprintf(tmp, sizeof(tmp), "%s.part", path);
    f = fopen(tmp, "wb");
    if (f == NULL) {
        return false;
    }
    curl = curl_easy_init();
    if (curl == NULL) {
        fclose(f);
        unlink(tmp);
        return false;
    }
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, f);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "LiteMusic/1.0 (macOS)");
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    rc = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    {
        FILE *check = fopen(tmp, "rb");
        bool empty = true;
        if (check != NULL) {
            (void)fseek(check, 0, SEEK_END);
            empty = ftell(check) <= 0;
            fclose(check);
        }
        if (rc != CURLE_OK || empty) {
            fclose(f);
            unlink(tmp);
            return false;
        }
    }
    fclose(f);
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

#ifdef _WIN32
/* Windows: decode the cover with stb_image, then cut the square. */
static unsigned char *decode_square(const char *path)
{
    unsigned char *src;
    unsigned char *out;
    int w = 0;
    int h = 0;

    src = lm_img_load_rgba(path, THUMB_SIZE * 3, &w, &h);
    if (src == NULL) {
        return NULL;
    }
    out = lm_img_cover_square(src, w, h, THUMB_SIZE);
    free(src);
    return out;
}

#else
/* Music thumbnails from YouTube put the square cover in the middle of the
 * frame and fill the sides with a blurred copy of the art. Find that sharp
 * middle square, so the cover fills the tile with no side bars. The result
 * is a square crop in image pixels. */
static void cover_crop(CGImageRef img, size_t sw, size_t sh,
                       double *out_side, double *out_x, double *out_y)
{
    enum { AW = 128 };
    unsigned char *px;
    CGColorSpaceRef space;
    CGContextRef ctx;
    double diff[AW];
    double side = (double)(sw < sh ? sw : sh);
    double cx = 0.0;
    double cy = 0.0;
    int ah = (int)lround((double)AW * (double)sh / (double)sw);
    int x;
    int y;
    int first = -1;
    int last = -1;
    bool padded = false;

    *out_side = side;
    *out_x = (double)((sw - (size_t)side) * 0.5);
    *out_y = (double)((sh - (size_t)side) * 0.5);
    if (ah < 8) {
        ah = 8;
    }
    px = calloc((size_t)AW * (size_t)ah * 4, 1);
    if (px == NULL) {
        return;
    }
    space = CGColorSpaceCreateDeviceRGB();
    ctx = CGBitmapContextCreate(px, AW, ah, 8, AW * 4, space,
                                kCGImageAlphaPremultipliedLast |
                                    kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (ctx == NULL) {
        free(px);
        return;
    }
    CGContextDrawImage(ctx, CGRectMake(0, 0, AW, ah), img);
    CGContextRelease(ctx);

    for (x = 1; x < AW; x++) {
        double d = 0.0;
        for (y = 0; y < ah; y++) {
            const unsigned char *c = px + ((size_t)y * AW + (size_t)x) * 4;
            const unsigned char *p = c - 4;
            double l1 = ((double)c[0] + c[1] + c[2]) / 3.0;
            double l2 = ((double)p[0] + p[1] + p[2]) / 3.0;
            d += fabs(l1 - l2);
        }
        diff[x] = d / (double)ah;
    }
    free(px);
    for (x = 1; x < AW; x++) {
        if (diff[x] > 1.0) {
            if (first < 0) {
                first = x;
            }
            last = x;
        }
    }
    if (first >= 6 && last > first && AW - 1 - last >= 6) {
        double band = (double)(last - first);
        double mid = (double)(first + last) * 0.5 - (double)AW * 0.5;
        double tail = 0.0;
        bool flat = true;

        for (x = 1; x < first; x++) {
            if (diff[x] > tail) {
                tail = diff[x];
            }
        }
        for (x = last + 1; x < AW; x++) {
            if (diff[x] > tail) {
                tail = diff[x];
            }
        }
        if (tail >= 0.75) {
            flat = false;
        }
        /* The side bars are near copies of the next column, so their
         * column-to-column change is almost zero. A full-bleed photo keeps
         * small changes even in its soft areas and stays a centre crop. */
        if (flat && band >= 0.30 * AW && band <= 0.88 * AW &&
            fabs(mid) <= 0.05 * AW) {
            padded = true;
        }
    }
    if (padded) {
        side = (double)(last - first) * (double)sw / (double)AW;
        if (side > (double)sh) {
            side = (double)sh;
        }
        cx = (double)first * (double)sw / (double)AW;
        cy = ((double)sh - side) * 0.5;
    } else {
        cx = ((double)sw - side) * 0.5;
        cy = ((double)sh - side) * 0.5;
    }
    if (cx < 0.0) {
        cx = 0.0;
    }
    if (cy < 0.0) {
        cy = 0.0;
    }
    *out_side = side;
    *out_x = cx;
    *out_y = cy;
}

/* Decode a cover file into a THUMB_SIZE square RGBA buffer. This runs on a
 * worker thread, never on the UI thread, so scrolling stays smooth. */
static unsigned char *decode_square(const char *path)
{
    CFURLRef url;
    CGImageSourceRef src;
    CGImageRef img;
    CGContextRef ctx;
    CGColorSpaceRef space;
    unsigned char *pixels;
    size_t stride = THUMB_SIZE * 4;
    size_t sw, sh;
    double side;
    double cx, cy;
    double scale;
    CGRect dst;

    url = CFURLCreateFromFileSystemRepresentation(
        NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    if (url == NULL) {
        return NULL;
    }
    src = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (src == NULL) {
        return NULL;
    }
    {
        const void *keys[3] = {kCGImageSourceCreateThumbnailFromImageAlways,
                               kCGImageSourceThumbnailMaxPixelSize,
                               kCGImageSourceCreateThumbnailWithTransform};
        /* Decode at a high size, so the cropped square still has full
         * THUMB_SIZE pixels on its side and stays sharp on Retina. */
        int maxpx = THUMB_SIZE * 3;
        const void *vals[3] = {kCFBooleanTrue,
                               CFNumberCreate(NULL, kCFNumberIntType, &maxpx),
                               kCFBooleanTrue};
        CFDictionaryRef opts = CFDictionaryCreate(
            NULL, keys, vals, 3, &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks);
        img = CGImageSourceCreateThumbnailAtIndex(src, 0, opts);
        CFRelease(opts);
        CFRelease(vals[1]);
    }
    CFRelease(src);
    if (img == NULL) {
        return NULL;
    }
    sw = CGImageGetWidth(img);
    sh = CGImageGetHeight(img);
    if (sw == 0 || sh == 0) {
        CGImageRelease(img);
        return NULL;
    }
    pixels = calloc(1, stride * THUMB_SIZE);
    if (pixels == NULL) {
        CGImageRelease(img);
        return NULL;
    }
    space = CGColorSpaceCreateDeviceRGB();
    ctx = CGBitmapContextCreate(pixels, THUMB_SIZE, THUMB_SIZE, 8, stride,
                                space,
                                kCGImageAlphaPremultipliedLast |
                                    kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (ctx == NULL) {
        free(pixels);
        CGImageRelease(img);
        return NULL;
    }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationMedium);
    /* Fill the whole square with the cover crop, so the art covers the card
     * with no empty bars or blurred side strips. */
    cover_crop(img, sw, sh, &side, &cx, &cy);
    scale = (double)THUMB_SIZE / side;
    dst.size.width = (CGFloat)((double)sw * scale);
    dst.size.height = (CGFloat)((double)sh * scale);
    dst.origin.x = (CGFloat)(-cx * scale);
    dst.origin.y = (CGFloat)(-cy * scale);
    CGContextDrawImage(ctx, dst, img);

    CGContextRelease(ctx);
    CGImageRelease(img);
    return pixels;
}

#endif

/* Upload a decoded cover to the GPU. This runs on the UI thread and is
 * fast: no file read and no JPEG decode. */
static unsigned int upload_texture(const unsigned char *pixels)
{
    GLuint tex = 0;

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, THUMB_SIZE, THUMB_SIZE, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

static void *worker_main(void *arg)
{
    Thumbs *t = arg;

    for (;;) {
        Job job;
        Done done;
        char path[1200];
        bool ok;
        const char *urls[6];
        char yt1[256], yt2[256], yt3[256], yt4[256];
        int i;

        pthread_mutex_lock(&t->lock);
        while (t->job_count == 0 && t->running) {
            pthread_cond_wait(&t->wake, &t->lock);
        }
        if (!t->running) {
            pthread_mutex_unlock(&t->lock);
            break;
        }
        job = ((Job *)t->jobs)[t->job_head];
        t->job_head = (t->job_head + 1) % JOB_MAX;
        t->job_count--;
        pthread_mutex_unlock(&t->lock);

        cache_path(path, sizeof(path), job.id);
        if (access(path, 4) == 0) {
            ok = true;
        } else {
            char upgraded[LM_THUMB];
            const char *p;
            size_t u = 0;
            snprintf(yt1, sizeof(yt1),
                     "https://i.ytimg.com/vi/%s/sddefault.jpg", job.id);
            snprintf(yt2, sizeof(yt2),
                     "https://i.ytimg.com/vi/%s/hqdefault.jpg", job.id);
            snprintf(yt3, sizeof(yt3),
                     "https://i.ytimg.com/vi/%s/mqdefault.jpg", job.id);
            snprintf(yt4, sizeof(yt4),
                     "https://i.ytimg.com/vi/%s/maxresdefault.jpg", job.id);
            /* Feed thumbnails often arrive as 120 px avatars. Ask for a
             * larger copy so the covers stay sharp in the grid. */
            p = job.url;
            while (*p != '\0' && u + 1 < sizeof(upgraded)) {
                if (strncmp(p, "w120-h120", 10) == 0) {
                    const char *rep = "w256-h256";
                    size_t rl = strlen(rep);
                    if (u + rl < sizeof(upgraded)) {
                        memcpy(upgraded + u, rep, rl);
                        u += rl;
                        p += 10;
                        continue;
                    }
                }
                upgraded[u++] = *p++;
            }
            upgraded[u] = '\0';
            /* The video thumbnail CDN always knows the song, while feed
             * thumbnails are often only channel avatars. Ask for the large
             * frame first so the middle cover is sharp, then step down. */
            urls[0] = yt4;
            urls[1] = yt1;
            urls[2] = yt2;
            urls[3] = yt3;
            urls[4] = (job.url[0] != '\0' &&
                       strstr(job.url, "yt3.googleusercontent.com") == NULL)
                          ? (upgraded[0] != '\0' ? upgraded : job.url)
                          : NULL;
            urls[5] = NULL;
            ok = false;
            for (i = 0; i < 5 && !ok; i++) {
                if (urls[i] == NULL || urls[i][0] == '\0') {
                    continue;
                }
                if (i > 0 && urls[i - 1] != NULL &&
                    strcmp(urls[i], urls[i - 1]) == 0) {
                    continue;
                }
                ok = download(urls[i], path);
            }
        }

        done.pixels = NULL;
        if (ok) {
            done.pixels = decode_square(path);
            if (done.pixels == NULL) {
                unlink(path);
                ok = false;
            }
        }
        done.ok = ok;
        lm_copy(done.id, sizeof(done.id), job.id);
        pthread_mutex_lock(&t->lock);
        if (t->done_count < DONE_MAX) {
            ((Done *)t->done)[t->done_tail] = done;
            t->done_tail = (t->done_tail + 1) % DONE_MAX;
            t->done_count++;
        } else {
            free(done.pixels);
        }
        pthread_mutex_unlock(&t->lock);
    }
    return NULL;
}

void thumbs_init(Thumbs *t)
{
    int i;

    memset(t, 0, sizeof(*t));
    ensure_cache_dir();
    curl_global_init(CURL_GLOBAL_DEFAULT);
    t->jobs = calloc(JOB_MAX, sizeof(Job));
    t->done = calloc(DONE_MAX, sizeof(Done));
    pthread_mutex_init(&t->lock, NULL);
    pthread_cond_init(&t->wake, NULL);
    t->running = true;
    for (i = 0; i < THUMB_WORKERS; i++) {
        if (pthread_create(&t->threads[i], NULL, worker_main, t) == 0) {
            t->thread_count++;
        }
    }
    if (t->thread_count == 0) {
        t->running = false;
    }
}

void thumbs_free(Thumbs *t)
{
    int i;

    pthread_mutex_lock(&t->lock);
    t->running = false;
    pthread_cond_broadcast(&t->wake);
    pthread_mutex_unlock(&t->lock);
    for (i = 0; i < t->thread_count; i++) {
        pthread_join(t->threads[i], NULL);
    }
    t->thread_count = 0;
    while (t->done_count > 0) {
        Done *d = &((Done *)t->done)[t->done_head];
        free(d->pixels);
        t->done_head = (t->done_head + 1) % DONE_MAX;
        t->done_count--;
    }
    for (i = 0; i < t->count; i++) {
        if (t->items[i].tex != 0) {
            GLuint tex = t->items[i].tex;
            glDeleteTextures(1, &tex);
        }
    }
    pthread_mutex_destroy(&t->lock);
    pthread_cond_destroy(&t->wake);
    free(t->jobs);
    free(t->done);
    curl_global_cleanup();
    memset(t, 0, sizeof(*t));
}

static Thumb *find(Thumbs *t, const char *id)
{
    int i;
    for (i = 0; i < t->count; i++) {
        if (strcmp(t->items[i].id, id) == 0) {
            return &t->items[i];
        }
    }
    return NULL;
}

/* Put one cover on the worker queue. Returns false when the queue is full. */
static bool enqueue(Thumbs *t, Thumb *th, const Track *track)
{
    Job job;

    if (t->job_count >= JOB_MAX) {
        return false;
    }
    memset(&job, 0, sizeof(job));
    lm_copy(job.id, sizeof(job.id), th->id);
    lm_copy(job.url, sizeof(job.url), track->thumb);
    pthread_mutex_lock(&t->lock);
    ((Job *)t->jobs)[t->job_tail] = job;
    t->job_tail = (t->job_tail + 1) % JOB_MAX;
    t->job_count++;
    pthread_cond_signal(&t->wake);
    pthread_mutex_unlock(&t->lock);
    th->loading = true;
    th->attempts++;
    return true;
}

unsigned int thumb_for(Thumbs *t, const Track *track)
{
    Thumb *th;
    char path[1200];

    if (track == NULL || track->video_id[0] == '\0') {
        return 0;
    }
    th = find(t, track->video_id);
    if (th == NULL) {
        if (t->count >= THUMB_MAX) {
            /* Table is full. Drop the least used cover so new songs still
             * get art while the feed keeps growing. */
            int i;
            int victim = -1;
            for (i = 0; i < t->count; i++) {
                if (t->items[i].loading) {
                    continue;
                }
                if (victim < 0 || t->items[i].used < t->items[victim].used) {
                    victim = i;
                }
            }
            if (victim < 0) {
                return 0;
            }
            if (t->items[victim].tex != 0) {
                GLuint tex = t->items[victim].tex;
                glDeleteTextures(1, &tex);
            }
            th = &t->items[victim];
        } else {
            th = &t->items[t->count++];
        }
        memset(th, 0, sizeof(*th));
        lm_copy(th->id, sizeof(th->id), track->video_id);
        (void)enqueue(t, th, track);
        return 0;
    }
    th->used++;
    if (th->tex != 0) {
        return th->tex;
    }
    if (th->loading) {
        return 0;
    }
    cache_path(path, sizeof(path), th->id);
    if (th->failed && access(path, 4) != 0) {
        /* Retry a failed cover a few times, with a short gap. */
        double now = (double)time(NULL);
        {
            double gap = 2.0 * (double)(th->attempts > 0 ? th->attempts : 1);
            if (gap > 8.0) {
                gap = 8.0;
            }
            if (th->attempts >= 2 || now - th->failed_at < gap) {
                return 0;
            }
        }
        th->failed = false;
    } else if (th->failed) {
        th->failed = false;
    }
    /* No texture yet and no worker running: ask for the cover again. This
     * also decodes covers that already sit in the disk cache. */
    (void)enqueue(t, th, track);
    return 0;
}

unsigned int thumb_texture(Thumbs *t, const char *video_id)
{
    Thumb *th;
    if (video_id == NULL) {
        return 0;
    }
    th = find(t, video_id);
    return th != NULL ? th->tex : 0;
}

/* True when the cover is on screen, or when loading is over for now. */
bool thumb_ready(Thumbs *t, const char *video_id)
{
    Thumb *th;
    if (video_id == NULL || video_id[0] == '\0') {
        return true;
    }
    th = find(t, video_id);
    if (th == NULL) {
        return false;
    }
    if (th->tex != 0) {
        return true;
    }
    return !th->loading;
}

/* A cover is settled when the texture is ready, or when the current try is
 * over. A failed cover shows its gradient fallback at once and never holds
 * back the cards below it. A later retry can still fill in the art. */
bool thumb_settled(Thumbs *t, const char *video_id)
{
    Thumb *th;
    if (video_id == NULL || video_id[0] == '\0') {
        return true;
    }
    th = find(t, video_id);
    if (th == NULL) {
        return false;
    }
    if (th->tex != 0) {
        return true;
    }
    return !th->loading;
}

int thumbs_poll(Thumbs *t)
{
    int guard = 0;

    /* Decode covers fast enough to fill a new feed, but keep the work
     * spread across frames rather than all in one frame. For a small feed
     * we still drain the whole queue so the first cards finish sooner.
     * For a heavy feed we cap the work per frame so scrolling stays smooth. */
    {
        int cap;
        int pending;

        pthread_mutex_lock(&t->lock);
        pending = t->done_count;
        pthread_mutex_unlock(&t->lock);
        cap = pending < 6 ? pending : 6;

        while (guard < cap) {
            Done d;

            pthread_mutex_lock(&t->lock);
            if (t->done_count == 0) {
                pthread_mutex_unlock(&t->lock);
                break;
            }
            d = ((Done *)t->done)[t->done_head];
            t->done_head = (t->done_head + 1) % DONE_MAX;
            t->done_count--;
            pthread_mutex_unlock(&t->lock);
            guard++;
            {
                Thumb *th = find(t, d.id);
                if (th == NULL) {
                    free(d.pixels);
                    continue;
                }
                th->loading = false;
                if (d.ok && d.pixels != NULL) {
                    th->tex = upload_texture(d.pixels);
                    if (th->tex == 0) {
                        char path[1200];
                        cache_path(path, sizeof(path), d.id);
                        unlink(path);
                        th->failed = true;
                        th->failed_at = (double)time(NULL);
                    }
                } else {
                    th->failed = true;
                    th->failed_at = (double)time(NULL);
                }
                free(d.pixels);
            }
        }
    }
    return guard;
}

void thumbs_clear(Thumbs *t)
{
    int i;
    for (i = 0; i < t->count; i++) {
        char path[1200];
        if (t->items[i].tex != 0) {
            GLuint tex = t->items[i].tex;
            glDeleteTextures(1, &tex);
            t->items[i].tex = 0;
        }
        cache_path(path, sizeof(path), t->items[i].id);
        unlink(path);
        t->items[i].failed = false;
        t->items[i].loading = false;
        t->items[i].attempts = 0;
    }
}

float thumb_placeholder_tone(const char *video_id)
{
    uint64_t h = hash_str(video_id != NULL ? video_id : "");
    return (float)(h % 1000) / 1000.0f;
}
