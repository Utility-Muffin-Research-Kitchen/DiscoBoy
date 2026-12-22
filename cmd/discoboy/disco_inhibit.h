/* Keep-awake lease for playback.
 *
 * jawakad's Auto Sleep goes by input idle: it turns off the screen, then puts
 * the device to sleep, which stops the music. The daemon owns the mechanism (a
 * `block-suspend` lease: the screen may go off, the device stays awake; tied to
 * our pid, so a crash drops it). This app owns only the policy: hold the lease
 * while music plays, and only then.
 *
 * Best-effort and silent. A direct launch with no daemon is a normal case, and
 * playback never depends on the lease. */
#ifndef DISCO_INHIBIT_H
#define DISCO_INHIBIT_H

#include <stdbool.h>

/* Take the lease when `playing`, drop it when not. Call it regularly, from one
   thread that may block: a hung daemon costs up to 250 ms per socket step. */
void disco_inhibit_update(bool playing);

/* True while this process holds the lease. */
bool disco_inhibit_held(void);

#endif /* DISCO_INHIBIT_H */
