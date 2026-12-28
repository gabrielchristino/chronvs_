#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Order of the emoji panel: those used come first, the latest on top, then
 * the rest in the set's own order. Kept in NVS and in RAM only while the
 * panel is open. The grid does not move under the finger: uses count from
 * the next time the panel opens. */
void chronvs_emoji_order_open(void);
/* Position in the set of the emoji shown at slot. */
unsigned chronvs_emoji_order_at(unsigned slot);
void chronvs_emoji_order_use(unsigned index);
/* Saves the uses, if any, and frees the order. */
void chronvs_emoji_order_close(void);
