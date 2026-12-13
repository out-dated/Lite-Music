#include "litemusic/player_engine.h"

#include <stdlib.h>
#include <string.h>

lm_status lm_player_engine_wrap(lm_player_engine **out,
                                const lm_player_engine_ops *ops, void *impl,
                                char err[LM_ERR_BUF])
{
    lm_player_engine *engine;

    if (out == NULL || ops == NULL || impl == NULL) {
        lm_err_set(err, "engine: out, ops or impl is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out = NULL;
    if (ops->destroy == NULL) {
        lm_err_set(err, "engine: ops->destroy is required");
        return LM_ERR_INVALID_ARG;
    }
    engine = calloc(1, sizeof(*engine));
    if (engine == NULL) {
        lm_err_set(err, "engine: out of memory");
        return LM_ERR_NOMEM;
    }
    engine->ops = ops;
    engine->impl = impl;
    *out = engine;
    return LM_OK;
}

void lm_player_engine_free(lm_player_engine *engine)
{
    if (engine == NULL) {
        return;
    }
    if (engine->ops != NULL && engine->ops->destroy != NULL) {
        engine->ops->destroy(engine->impl);
    }
    free(engine);
}

lm_status lm_player_engine_load(lm_player_engine *engine, const char *url,
                                int64_t start_ms, char err[LM_ERR_BUF])
{
    if (engine == NULL || engine->ops->load == NULL || url == NULL) {
        lm_err_set(err, "engine: load needs an engine and a url");
        return LM_ERR_INVALID_ARG;
    }
    return engine->ops->load(engine->impl, url, start_ms, err);
}

lm_status lm_player_engine_play(lm_player_engine *engine, char err[LM_ERR_BUF])
{
    if (engine == NULL || engine->ops->play == NULL) {
        lm_err_set(err, "engine: play is not available");
        return LM_ERR_STATE;
    }
    return engine->ops->play(engine->impl, err);
}

lm_status lm_player_engine_pause(lm_player_engine *engine, char err[LM_ERR_BUF])
{
    if (engine == NULL || engine->ops->pause == NULL) {
        lm_err_set(err, "engine: pause is not available");
        return LM_ERR_STATE;
    }
    return engine->ops->pause(engine->impl, err);
}

lm_status lm_player_engine_seek(lm_player_engine *engine, int64_t position_ms,
                                char err[LM_ERR_BUF])
{
    if (engine == NULL || engine->ops->seek == NULL) {
        lm_err_set(err, "engine: seek is not available");
        return LM_ERR_STATE;
    }
    return engine->ops->seek(engine->impl, position_ms, err);
}

lm_status lm_player_engine_set_volume(lm_player_engine *engine, int volume,
                                      char err[LM_ERR_BUF])
{
    if (engine == NULL || engine->ops->set_volume == NULL) {
        lm_err_set(err, "engine: set_volume is not available");
        return LM_ERR_STATE;
    }
    return engine->ops->set_volume(engine->impl, volume, err);
}

void lm_player_engine_get_time(const lm_player_engine *engine,
                               int64_t *position_ms, int64_t *duration_ms)
{
    if (position_ms != NULL) {
        *position_ms = 0;
    }
    if (duration_ms != NULL) {
        *duration_ms = 0;
    }
    if (engine == NULL || engine->ops->get_time == NULL) {
        return;
    }
    (void)engine->ops->get_time(engine->impl, position_ms, duration_ms);
}

void lm_player_engine_set_listener(lm_player_engine *engine,
                                   const lm_engine_listener *listener)
{
    if (engine == NULL || engine->ops->set_listener == NULL) {
        return;
    }
    engine->ops->set_listener(engine->impl, listener);
}

lm_status lm_player_engine_set_property(lm_player_engine *engine,
                                        const char *name, const char *value,
                                        char err[LM_ERR_BUF])
{
    if (engine == NULL || name == NULL || value == NULL) {
        lm_err_set(err, "engine: set_property needs an engine, name and value");
        return LM_ERR_INVALID_ARG;
    }
    if (engine->ops->set_property == NULL) {
        lm_err_set(err, "engine: properties are not supported by this backend");
        return LM_ERR_UNSUPPORTED;
    }
    return engine->ops->set_property(engine->impl, name, value, err);
}
