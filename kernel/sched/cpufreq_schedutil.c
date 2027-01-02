// SPDX-License-Identifier: GPL-2.0
/*
 * schedutil for 3.18. Algorithm from upstream kernel/sched/cpufreq_schedutil.c
 * (Rafael J. Wysocki): next = 1.25 * max_freq * util / max. Utilization here
 * is the runqueue busy time, which is frequency invariant on this kernel
 * (CONFIG_HMP_FREQUENCY_INVARIANT_SCALE).
 */
#include <linux/cpufreq.h>
#include <linux/cpufreq_update_util.h>
#include <linux/irq_work.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/workqueue.h>

static unsigned int rate_limit_us = 4000;
module_param(rate_limit_us, uint, 0644);

struct sugov_policy {
	struct cpufreq_policy *policy;
	raw_spinlock_t lock;
	u64 last_update;
	unsigned int next_freq;
	bool in_progress;
	struct irq_work irq_work;
	struct work_struct work;
	struct mutex work_lock;
};

struct sugov_cpu {
	struct update_util_data update;
	struct sugov_policy *sg;
	unsigned long util, max;
	u64 last_update;
};

static DEFINE_PER_CPU(struct sugov_cpu, sugov_cpus);
static struct workqueue_struct *sugov_wq;

static unsigned int sugov_next_freq(struct sugov_policy *sg, u64 time)
{
	struct cpufreq_policy *policy = sg->policy;
	unsigned long util = 0, max = 1;
	unsigned int freq;
	int cpu;

	for_each_cpu(cpu, policy->cpus) {
		struct sugov_cpu *sc = &per_cpu(sugov_cpus, cpu);

		/* an idle CPU stops updating: ignore stale values */
		if ((s64)(time - sc->last_update) > 2 * TICK_NSEC || !sc->max)
			continue;
		if (sc->util * max > util * sc->max) {
			util = sc->util;
			max = sc->max;
		}
	}
	freq = policy->cpuinfo.max_freq;
	freq = (u64)(freq + (freq >> 2)) * util / max;
	return clamp(freq, policy->min, policy->max);
}

/* called with a runqueue lock held and interrupts off */
static void sugov_update(struct update_util_data *data, u64 time,
			 unsigned long util, unsigned long max)
{
	struct sugov_cpu *sc = container_of(data, struct sugov_cpu, update);
	struct sugov_policy *sg = sc->sg;
	unsigned int next;

	raw_spin_lock(&sg->lock);
	sc->util = util;
	sc->max = max;
	sc->last_update = time;

	if (!sg->in_progress &&
	    (s64)(time - sg->last_update) >= (s64)rate_limit_us * NSEC_PER_USEC) {
		next = sugov_next_freq(sg, time);
		if (next != sg->next_freq) {
			sg->next_freq = next;
			sg->last_update = time;
			sg->in_progress = true;
			irq_work_queue(&sg->irq_work);
		}
	}
	raw_spin_unlock(&sg->lock);
}

static void sugov_work(struct work_struct *work)
{
	struct sugov_policy *sg = container_of(work, struct sugov_policy, work);

	mutex_lock(&sg->work_lock);
	__cpufreq_driver_target(sg->policy, sg->next_freq, CPUFREQ_RELATION_L);
	mutex_unlock(&sg->work_lock);
	sg->in_progress = false;
}

static void sugov_irq_work(struct irq_work *irq_work)
{
	struct sugov_policy *sg =
		container_of(irq_work, struct sugov_policy, irq_work);

	queue_work(sugov_wq, &sg->work);
}

static int sugov_governor(struct cpufreq_policy *policy, unsigned int event)
{
	struct sugov_policy *sg = policy->governor_data;
	int cpu;

	switch (event) {
	case CPUFREQ_GOV_POLICY_INIT:
		sg = kzalloc(sizeof(*sg), GFP_KERNEL);
		if (!sg)
			return -ENOMEM;
		sg->policy = policy;
		raw_spin_lock_init(&sg->lock);
		mutex_init(&sg->work_lock);
		init_irq_work(&sg->irq_work, sugov_irq_work);
		INIT_WORK(&sg->work, sugov_work);
		policy->governor_data = sg;
		break;
	case CPUFREQ_GOV_POLICY_EXIT:
		policy->governor_data = NULL;
		kfree(sg);
		break;
	case CPUFREQ_GOV_START:
		sg->next_freq = policy->cur;
		sg->last_update = 0;
		sg->in_progress = false;
		for_each_cpu(cpu, policy->cpus) {
			struct sugov_cpu *sc = &per_cpu(sugov_cpus, cpu);

			memset(sc, 0, sizeof(*sc));
			sc->sg = sg;
			cpufreq_add_update_util_hook(cpu, &sc->update,
						     sugov_update);
		}
		break;
	case CPUFREQ_GOV_STOP:
		for_each_cpu(cpu, policy->cpus)
			cpufreq_remove_update_util_hook(cpu);
		synchronize_sched();
		irq_work_sync(&sg->irq_work);
		cancel_work_sync(&sg->work);
		break;
	case CPUFREQ_GOV_LIMITS:
		mutex_lock(&sg->work_lock);
		if (policy->max < policy->cur)
			__cpufreq_driver_target(policy, policy->max,
						CPUFREQ_RELATION_H);
		else if (policy->min > policy->cur)
			__cpufreq_driver_target(policy, policy->min,
						CPUFREQ_RELATION_L);
		mutex_unlock(&sg->work_lock);
		break;
	}
	return 0;
}

static struct cpufreq_governor cpufreq_gov_schedutil = {
	.name		= "schedutil",
	.governor	= sugov_governor,
	.owner		= THIS_MODULE,
};

static int __init sugov_init(void)
{
	sugov_wq = alloc_workqueue("schedutil", WQ_HIGHPRI, 0);
	if (!sugov_wq)
		return -ENOMEM;
	return cpufreq_register_governor(&cpufreq_gov_schedutil);
}
late_initcall(sugov_init);
