/* SPDX-License-Identifier: GPL-2.0 */
/* Scheduler -> cpufreq utilization hooks (upstream design, Rafael J. Wysocki) */
#ifndef _LINUX_CPUFREQ_UPDATE_UTIL_H
#define _LINUX_CPUFREQ_UPDATE_UTIL_H

#include <linux/percpu.h>
#include <linux/rcupdate.h>
#include <linux/types.h>

struct update_util_data {
	void (*func)(struct update_util_data *data, u64 time,
		     unsigned long util, unsigned long max);
};

DECLARE_PER_CPU(struct update_util_data __rcu *, cpufreq_update_util_data);

void cpufreq_add_update_util_hook(int cpu, struct update_util_data *data,
		void (*func)(struct update_util_data *data, u64 time,
			     unsigned long util, unsigned long max));
void cpufreq_remove_update_util_hook(int cpu);

#endif
