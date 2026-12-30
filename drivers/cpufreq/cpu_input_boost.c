// SPDX-License-Identifier: GPL-2.0
/*
 * Short CPU frequency floor on touch and key input, plus a longer one when
 * the home button (fingerprint sensor) is pressed with the screen off.
 * Idea and tunables from cpu_input_boost by Sultan Alsawaf (GPL-2.0);
 * written for Exynos 8890 (cpu0-3 little, cpu4-7 big). Only the minimum
 * frequency is raised: thermal limits on the maximum still apply.
 */
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/input.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/state_notifier.h>
#include <linux/workqueue.h>

static bool enabled = true;
module_param(enabled, bool, 0644);
static unsigned int input_boost_freq_little = 1066000;
module_param(input_boost_freq_little, uint, 0644);
static unsigned int input_boost_freq_big = 1248000;
module_param(input_boost_freq_big, uint, 0644);
static unsigned int input_boost_ms = 80;
module_param(input_boost_ms, uint, 0644);
#ifdef CONFIG_FINGERPRINT_BOOST
static unsigned int fp_boost_ms = 1000;
module_param(fp_boost_ms, uint, 0644);
#endif

enum { BOOST_NONE, BOOST_INPUT, BOOST_WAKE };
static int boost_state;
static struct workqueue_struct *boost_wq;

static void update_policies(void)
{
	get_online_cpus();
	cpufreq_update_policy(0);
	cpufreq_update_policy(4);
	put_online_cpus();
}

static void boost_off_fn(struct work_struct *work)
{
	boost_state = BOOST_NONE;
	update_policies();
}
static DECLARE_DELAYED_WORK(boost_off_work, boost_off_fn);

static void boost_on_fn(struct work_struct *work)
{
	update_policies();
}
static DECLARE_WORK(boost_on_work, boost_on_fn);

static void do_boost(int state, unsigned int ms)
{
	if (boost_state < state) {
		boost_state = state;
		queue_work(boost_wq, &boost_on_work);
	}
	mod_delayed_work(boost_wq, &boost_off_work, msecs_to_jiffies(ms));
}

static int boost_policy_cb(struct notifier_block *nb, unsigned long action,
			   void *data)
{
	struct cpufreq_policy *policy = data;
	unsigned int freq;

	if (action != CPUFREQ_ADJUST || boost_state == BOOST_NONE || !enabled)
		return NOTIFY_OK;

	if (boost_state == BOOST_WAKE)
		freq = policy->cpuinfo.max_freq;
	else
		freq = policy->cpu < 4 ? input_boost_freq_little :
					 input_boost_freq_big;
	freq = min(freq, policy->max);
	if (freq > policy->min)
		policy->min = freq;
	return NOTIFY_OK;
}

static struct notifier_block boost_policy_nb = {
	.notifier_call = boost_policy_cb,
};

static void boost_input_event(struct input_handle *handle, unsigned int type,
			      unsigned int code, int value)
{
	if (!enabled || type == EV_SYN)
		return;

	if (state_suspended) {
#ifdef CONFIG_FINGERPRINT_BOOST
		if (type == EV_KEY && code == KEY_HOMEPAGE && value == 1 &&
		    fp_boost_ms)
			do_boost(BOOST_WAKE, fp_boost_ms);
#endif
		return;
	}
	if (input_boost_ms)
		do_boost(BOOST_INPUT, input_boost_ms);
}

static int boost_input_connect(struct input_handler *handler,
			       struct input_dev *dev,
			       const struct input_device_id *id)
{
	struct input_handle *handle;
	int ret;

	handle = kzalloc(sizeof(*handle), GFP_KERNEL);
	if (!handle)
		return -ENOMEM;
	handle->dev = dev;
	handle->handler = handler;
	handle->name = "cpu_input_boost";

	ret = input_register_handle(handle);
	if (ret)
		goto free;
	ret = input_open_device(handle);
	if (ret)
		goto unregister;
	return 0;

unregister:
	input_unregister_handle(handle);
free:
	kfree(handle);
	return ret;
}

static void boost_input_disconnect(struct input_handle *handle)
{
	input_close_device(handle);
	input_unregister_handle(handle);
	kfree(handle);
}

static const struct input_device_id boost_ids[] = {
	/* multi-touch screens */
	{
		.flags = INPUT_DEVICE_ID_MATCH_EVBIT |
			 INPUT_DEVICE_ID_MATCH_ABSBIT,
		.evbit = { BIT_MASK(EV_ABS) },
		.absbit = { [BIT_WORD(ABS_MT_POSITION_X)] =
			    BIT_MASK(ABS_MT_POSITION_X) },
	},
	/* buttons, including home */
	{
		.flags = INPUT_DEVICE_ID_MATCH_EVBIT |
			 INPUT_DEVICE_ID_MATCH_KEYBIT,
		.evbit = { BIT_MASK(EV_KEY) },
		.keybit = { [BIT_WORD(KEY_HOMEPAGE)] = BIT_MASK(KEY_HOMEPAGE) },
	},
	{ },
};

static struct input_handler boost_input_handler = {
	.event		= boost_input_event,
	.connect	= boost_input_connect,
	.disconnect	= boost_input_disconnect,
	.name		= "cpu_input_boost",
	.id_table	= boost_ids,
};

static int __init cpu_input_boost_init(void)
{
	int ret;

	boost_wq = alloc_workqueue("cpu_input_boost", WQ_HIGHPRI, 1);
	if (!boost_wq)
		return -ENOMEM;
	ret = cpufreq_register_notifier(&boost_policy_nb,
					CPUFREQ_POLICY_NOTIFIER);
	if (ret)
		goto wq;
	ret = input_register_handler(&boost_input_handler);
	if (ret)
		goto notifier;
	return 0;

notifier:
	cpufreq_unregister_notifier(&boost_policy_nb, CPUFREQ_POLICY_NOTIFIER);
wq:
	destroy_workqueue(boost_wq);
	return ret;
}
late_initcall(cpu_input_boost_init);
