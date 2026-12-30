/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _LINUX_STATE_NOTIFIER_H
#define _LINUX_STATE_NOTIFIER_H

#include <linux/notifier.h>
#include <linux/types.h>

#define STATE_NOTIFIER_ACTIVE	0x01
#define STATE_NOTIFIER_SUSPEND	0x02

#ifdef CONFIG_STATE_NOTIFIER
extern bool state_suspended;	/* true while the screen is off */
int state_register_client(struct notifier_block *nb);
int state_unregister_client(struct notifier_block *nb);
#else
#define state_suspended false
static inline int state_register_client(struct notifier_block *nb) { return 0; }
static inline int state_unregister_client(struct notifier_block *nb) { return 0; }
#endif

#endif
