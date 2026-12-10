#ifndef NETWATCH_ROTARY_EVENT_H
#define NETWATCH_ROTARY_EVENT_H

#include <linux/types.h>

/* One read() returns exactly one signed 32-bit event. */
typedef __s32 rotary_event_t;

#define ROTARY_EVENT_CW       1
#define ROTARY_EVENT_CCW     -1
#define ROTARY_EVENT_PRESS    2

#endif
