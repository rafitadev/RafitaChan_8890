// SPDX-License-Identifier: GPL-2.0
/*
 * Screen on/off notifier for other drivers, driven by fbdev blank events.
 * API modelled on state_notifier by Pranav Vashi / faux123 (GPL-2.0).
 */
#include <linux/export.h>
#include <linux/fb.h>
#include <linux/init.h>
#include <linux/state_notifier.h>

bool state_suspended;
EXPORT_SYMBOL(state_suspended);

static BLOCKING_NOTIFIER_HEAD(state_notifier_list);

int state_register_client(struct notifier_block *nb)
{
	return blocking_notifier_chain_register(&state_notifier_list, nb);
}
EXPORT_SYMBOL(state_register_client);

int state_unregister_client(struct notifier_block *nb)
{
	return blocking_notifier_chain_unregister(&state_notifier_list, nb);
}
EXPORT_SYMBOL(state_unregister_client);

static int state_fb_callback(struct notifier_block *nb, unsigned long action,
			     void *data)
{
	struct fb_event *evdata = data;
	bool off;

	if (action != FB_EVENT_BLANK || !evdata || !evdata->data)
		return NOTIFY_OK;

	off = *(int *)evdata->data != FB_BLANK_UNBLANK;
	if (off != state_suspended) {
		state_suspended = off;
		blocking_notifier_call_chain(&state_notifier_list,
				off ? STATE_NOTIFIER_SUSPEND :
				      STATE_NOTIFIER_ACTIVE, NULL);
	}
	return NOTIFY_OK;
}

static struct notifier_block state_fb_nb = {
	.notifier_call = state_fb_callback,
};

static int __init state_notifier_init(void)
{
	return fb_register_client(&state_fb_nb);
}
subsys_initcall(state_notifier_init);
