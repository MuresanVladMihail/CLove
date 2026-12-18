#include "duel.h"
#include "program.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *intent_name(Intent state) {
    static const char *names[] = {"work",  "suspicious", "investigate", "engage",
                                  "cover", "search",     "return",      "down"};
    return names[state];
}
static void fault(Duel *d, Entity id, const char *reason) {
    snprintf(d->error, sizeof d->error, "scripts/porter.fh ai_decide [%u] %s", id, reason);
    fprintf(stderr, "%s\n", d->error);
}

static bool compile(struct fh_program *vm, const char *source) {
    // Keep the protected call outside the editable script, preserving its line numbers.
    const char guard[] =
        "\nfn dispatch(hp,dist,sees,lost,alert,token,allies,searching,away,threshold){"
        "let s={\"hp\":hp,\"shield\":0,\"dist\":dist,\"sees_player\":sees,\"lost_t\":lost,"
        "\"alert\":alert,\"has_token\":token,\"allies\":allies,\"searching\":searching,"
        "\"away\":away,\"threshold\":threshold,\"leader_lost_t\":0,\"grenade_near\":false};"
        "let result=pcall(ai_decide,\"porter\",s);"
        "if (!result.ok){return \"line \"+result.line+\" \"+result.error;}return result.value;}\n";
    size_t n = strlen(source);
    char *text = malloc(n + sizeof guard);
    if (!text)
        return false;
    memcpy(text, source, n);
    memcpy(text + n, guard, sizeof guard);
    struct fh_input *input = fh_open_input_string(text);
    bool ok = input && fh_compile_input(vm, input) == 0 && fh_function_exists(vm, "ai_decide");
    free(text);
    return ok;
}
static bool request(Duel *d, struct fh_program *vm, Porter *p, bool away, float distance,
                    Intent *intent) {
    struct fh_value args[] = {fh_new_number(p->body.health),
                              fh_new_number(distance),
                              fh_new_bool(p->sees),
                              fh_new_number(p->lost),
                              fh_new_number(p->alert),
                              fh_new_bool(p->token),
                              fh_new_integer(d->alive - 1),
                              fh_new_bool(p->searching),
                              fh_new_bool(away),
                              fh_new_number(d->rules.porter.investigate)};
    struct fh_value out;
    bool running = fh_running;
    int status = fh_call_function(vm, "dispatch", args, sizeof args / sizeof args[0], &out);
    fh_running = running;
    if (status < 0) {
        fault(d, p->body.id, fh_get_error(vm));
        return false;
    }
    if (!fh_is_string(&out)) {
        fault(d, p->body.id, "expected a decision name");
        return false;
    }
    const char *name = fh_get_string(&out);
    for (Intent i = WORK; i < DOWN; i++) {
        if (strcmp(name, intent_name(i)) == 0) {
            *intent = i;
            return true;
        }
    }
    fault(d, p->body.id, name);
    return false;
}
void close_brain(Duel *d) {
    if (d->brain)
        fh_free_program(d->brain);
    d->brain = NULL;
}
bool load_brain(Duel *d, const char *source) {
    bool running = fh_running;
    struct fh_program *candidate = fh_new_program();
    bool ok = candidate && compile(candidate, source);
    fh_running = running;
    if (!ok)
        fault(d, 0, candidate ? fh_get_error(candidate) : "out of memory");
    Intent intent;
    Porter probe = {.body.health = d->rules.porter.health};
    if (ok)
        ok = request(d, candidate, &probe, false, 0, &intent);
    if (!ok) {
        if (candidate)
            fh_free_program(candidate);
        return false;
    }
    close_brain(d);
    d->brain = candidate;
    d->error[0] = 0;
    return true;
}
Intent decide(Duel *d, Porter *p, bool away, float distance) {
    Intent intent;
    if (!d->brain)
        return COVER;
    if (request(d, d->brain, p, away, distance, &intent))
        return intent;
    // Quarantine the bad script until the next successful F5.
    close_brain(d);
    return COVER;
}
