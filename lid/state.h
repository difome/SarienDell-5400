#pragma once
typedef struct {
    unsigned known,opened,low,failures,pending;
} LidState;

/* Require two closed samples. Open immediately. Fail open after read errors. */
static void observe(LidState *s,unsigned raw)
{
    if (raw>1) {
        s->low=0;
        if (s->failures<3) ++s->failures;
        if (s->failures<3 || !s->known || s->opened) return;
        raw=1;
    } else s->failures=0;
    if (!raw) {
        if (s->low<2) ++s->low;
        if (s->low<2) return;
    } else s->low=0;
    if (s->known && raw==s->opened) return;
    s->pending=SYS_BUTTON_LID | (raw?SYS_BUTTON_LID_OPEN:SYS_BUTTON_LID_CLOSED) |
        (s->known?SYS_BUTTON_LID_CHANGED:SYS_BUTTON_LID_INITIAL);
    s->known=1;
    s->opened=raw;
}
