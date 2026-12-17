#include "thumbs.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <OpenGL/gl3.h>

#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <curl/curl.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define JOB_MAX 1024
#define DONE_MAX 1024

typedef struct Job {
    char id[LM_VIDEO_ID];
    char url[LM_THUMB];
} Job;

typedef struct Done {
    char id[LM_VIDEO_ID];
    bool ok;
} Done;

static char cache_dir[1024];

static void cache_path(char *out, size_t size, const char *id)
{
    snprintf(out, size, "%s/%s.jpg", cache_dir, id);
}

static void ensure_cache_dir(void)
{
    const char *home = getenv("HOME");
    char base[1024];

    snprintf(cache_dir, sizeof(cache_dir), "%s/Library/Caches/LiteMusic",
             home != NULL ? home : ".");
    mkdir(cache_dir, 0755);
    snprintf(base, sizeof(base), "%s/covers", cache_dir);
    mkdir(base, 0755);
    lm_copy(cache_dir, sizeof(cache_dir), base);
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
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "LiteMusic/1.0 (macOS)");
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    rc = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    fclose(f);
    if (rc != CURLE_OK) {
        unlink(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

static void *worker_main(void *arg)
{
    Thumbs *t = arg;

    for (;;) {
        Job job;
        Done done;
        char path[1200];
        bool ok;
        const char *urls[3];
        char yt1[256], yt2[256];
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
        if (access(path, R_OK) == 0) {
            ok = true;
        } else {
            snprintf(yt1, sizeof(yt1),
                     "https://i.ytimg.com/vi/%s/maxresdefault.jpg", job.id);
            snprintf(yt2, sizeof(yt2),
                     "https://i.ytimg.com/vi/%s/mqdefault.jpg", job.id);
            urls[0] = job.url[0] != '\0' ? job.url : yt1;
            urls[1] = yt1;
            urls[2] = yt2;
            ok = false;
            for (i = 0; i < 3 && !ok; i++) {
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

        done.ok = ok;
        lm_copy(done.id, sizeof(done.id), job.id);
        pthread_mutex_lock(&t->lock);
        if (t->done_count < DONE_MAX) {
            ((Done *)t->done)[t->done_tail] = done;
            t->done_tail = (t->done_tail + 1) % DONE_MAX;
            t->done_count++;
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

unsigned int thumb_for(Thumbs *t, const Track *track)
{
    Thumb *th;
    char path[1200];

    if (track == NULL || track->video_id[0] == '\0') {
        return 0;
    }
    th = find(t, track->video_id);
    if (th == NULL) {
        Job job;
        if (t->count >= THUMB_MAX) {
            return 0;
        }
        th = &t->items[t->count++];
        memset(th, 0, sizeof(*th));
        lm_copy(th->id, sizeof(th->id), track->video_id);
        th->loading = true;
        memset(&job, 0, sizeof(job));
        lm_copy(job.id, sizeof(job.id), track->video_id);
        lm_copy(job.url, sizeof(job.url), track->thumb);
        pthread_mutex_lock(&t->lock);
        if (t->job_count < JOB_MAX) {
            ((Job *)t->jobs)[t->job_tail] = job;
            t->job_tail = (t->job_tail + 1) % JOB_MAX;
            t->job_count++;
            pthread_cond_signal(&t->wake);
        }
        pthread_mutex_unlock(&t->lock);
        return 0;
    }
    th->used++;
    if (th->tex != 0) {
        return th->tex;
    }
    cache_path(path, sizeof(path), th->id);
    if (access(path, R_OK) == 0 && !th->loading) {
        th->loading = true;
    }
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

static unsigned int load_texture(const char *path)
{
    CFURLRef url;
    CGImageSourceRef src;
    CGImageRef img;
    CGContextRef ctx;
    CGColorSpaceRef space;
    unsigned char *pixels;
    size_t stride = THUMB_SIZE * 4;
    GLuint tex = 0;
    size_t sw, sh;
    float scale;
    CGRect dst;

    url = CFURLCreateFromFileSystemRepresentation(
        NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    if (url == NULL) {
        return 0;
    }
    src = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (src == NULL) {
        return 0;
    }
    /* Decode straight to cover size instead of loading the full 1280 px JPEG
     * on the UI thread. This keeps scrolling smooth when covers arrive. */
    {
        const void *keys[3] = {kCGImageSourceCreateThumbnailFromImageAlways,
                               kCGImageSourceThumbnailMaxPixelSize,
                               kCGImageSourceCreateThumbnailWithTransform};
        int maxpx = THUMB_SIZE;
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
        return 0;
    }
    sw = CGImageGetWidth(img);
    sh = CGImageGetHeight(img);
    if (sw == 0 || sh == 0) {
        CGImageRelease(img);
        return 0;
    }
    pixels = calloc(1, stride * THUMB_SIZE);
    if (pixels == NULL) {
        CGImageRelease(img);
        return 0;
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
        return 0;
    }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationMedium);
    scale = (float)THUMB_SIZE / (float)(sw < sh ? sw : sh);
    if (scale > 1.0f) {
        scale = 1.0f;
    }
    dst.size.width = (CGFloat)sw * scale;
    dst.size.height = (CGFloat)sh * scale;
    dst.origin.x = ((CGFloat)THUMB_SIZE - dst.size.width) * 0.5f;
    dst.origin.y = ((CGFloat)THUMB_SIZE - dst.size.height) * 0.5f;
    CGContextDrawImage(ctx, dst, img);

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, THUMB_SIZE, THUMB_SIZE, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    CGContextRelease(ctx);
    CGImageRelease(img);
    free(pixels);
    return tex;
}

void thumbs_poll(Thumbs *t)
{
    int guard = 0;
    Done d;

    /* At most two covers are decoded per frame. The rest wait for the next
     * frame, so the window never freezes while a feed fills with art. */
    for (;;) {
        bool got = false;
        pthread_mutex_lock(&t->lock);
        if (t->done_count > 0) {
            d = ((Done *)t->done)[t->done_head];
            t->done_head = (t->done_head + 1) % DONE_MAX;
            t->done_count--;
            got = true;
        }
        pthread_mutex_unlock(&t->lock);
        if (!got || guard >= 2) {
            break;
        }
        guard++;
        {
            Thumb *th = find(t, d.id);
            char path[1200];
            if (th == NULL) {
                continue;
            }
            th->loading = false;
            if (d.ok) {
                cache_path(path, sizeof(path), d.id);
                th->tex = load_texture(path);
                th->failed = th->tex == 0;
            } else {
                th->failed = true;
            }
        }
    }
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
    }
}

float thumb_placeholder_tone(const char *video_id)
{
    uint64_t h = hash_str(video_id != NULL ? video_id : "");
    return (float)(h % 1000) / 1000.0f;
}
