/* SPDX-License-Identifier: GPL-2.0 */
/* PSI scheduler hooks, from android-4.9 kernel/sched/stats.h (Johannes Weiner). */
#ifdef CONFIG_PSI
static inline void psi_enqueue(struct task_struct *p, bool wakeup)
{
	int clear = 0, set = TSK_RUNNING;

	if (unlikely(psi_disabled))
		return;
	if (!wakeup || p->sched_psi_wake_requeue) {
		if (p->flags & PF_MEMSTALL)
			set |= TSK_MEMSTALL;
		p->sched_psi_wake_requeue = 0;
	} else {
		if (p->in_iowait)
			clear |= TSK_IOWAIT;
	}
	psi_task_change(p, clear, set);
}

static inline void psi_dequeue(struct task_struct *p, bool sleep)
{
	int clear = TSK_RUNNING, set = 0;

	if (unlikely(psi_disabled))
		return;
	if (!sleep) {
		if (p->flags & PF_MEMSTALL)
			clear |= TSK_MEMSTALL;
	} else {
		if (p->in_iowait)
			set |= TSK_IOWAIT;
	}
	psi_task_change(p, clear, set);
}

/* a wakeup migrates the task: drop its sleeping states from the old CPU */
static inline void psi_ttwu_dequeue(struct task_struct *p)
{
	if (unlikely(psi_disabled))
		return;
	if (unlikely(p->in_iowait || (p->flags & PF_MEMSTALL))) {
		struct rq *rq;
		int clear = 0;

		if (p->in_iowait)
			clear |= TSK_IOWAIT;
		if (p->flags & PF_MEMSTALL)
			clear |= TSK_MEMSTALL;
		rq = __task_rq_lock(p);
		psi_task_change(p, clear, 0);
		p->sched_psi_wake_requeue = 1;
		__task_rq_unlock(rq);
	}
}

static inline void psi_task_tick(struct rq *rq)
{
	if (unlikely(psi_disabled))
		return;
	if (unlikely(rq->curr->flags & PF_MEMSTALL))
		psi_memstall_tick(rq->curr, cpu_of(rq));
}
#else
static inline void psi_enqueue(struct task_struct *p, bool wakeup) {}
static inline void psi_dequeue(struct task_struct *p, bool sleep) {}
static inline void psi_ttwu_dequeue(struct task_struct *p) {}
static inline void psi_task_tick(struct rq *rq) {}
#endif
