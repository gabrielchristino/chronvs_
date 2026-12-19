#pragma once

#include <stdbool.h>

/* Main task: shows the caller and answer/reject or end controls. */
void chronvs_c3_phone_call_poll(void);
/* True while Gadgetbridge reports a ringing, outgoing or ongoing call. */
bool chronvs_c3_phone_call_active(void);
