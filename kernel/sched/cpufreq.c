// SPDX-License-Identifier: GPL-2.0
/* Per-CPU utilization update hooks (from upstream kernel/sched/cpufreq.c) */
#include <linux/cpufreq_update_util.h>
#include <linux/export.h>

DEFINE_PER_CPU(struct update_util_data __rcu *, cpufreq_update_util_data);
EXPORT_PER_CPU_SYMBOL_GPL(cpufreq_update_util_data);

void cpufreq_add_update_util_hook(int cpu, struct update_util_data *data,
		void (*func)(struct update_util_data *data, u64 time,
			     unsigned long util, unsigned long max))
{
	if (WARN_ON(!data || !func))
		return;
	data->func = func;
	rcu_assign_pointer(per_cpu(cpufreq_update_util_data, cpu), data);
}

void cpufreq_remove_update_util_hook(int cpu)
{
	rcu_assign_pointer(per_cpu(cpufreq_update_util_data, cpu), NULL);
}
