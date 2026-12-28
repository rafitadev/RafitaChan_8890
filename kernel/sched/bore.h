/* SPDX-License-Identifier: GPL-2.0 */
/*
 * BORE (Burst-Oriented Response Enhancer) for the 3.18 CFS.
 * Design and algorithm: Masahito Suzuki (firelzrd),
 * https://github.com/firelzrd/bore-scheduler , GPL-2.0.
 * Hand adaptation: CPU time used since the last sleep ("burst") gives a
 * score, and a higher score makes vruntime advance faster.
 */
#ifdef CONFIG_SCHED_BORE
#define BORE_PENALTY_OFFSET	24	/* log2(ns): ~16 ms of burst is free */
#define BORE_PENALTY_SCALE	1280	/* 1024 = one score per doubling */

/* log2(v) with 10 fraction bits */
static inline u32 bore_log2(u64 v)
{
	u32 msb;

	if (!v)
		return 0;
	msb = fls64(v) - 1;
	return (msb << 10) | (u32)(((v << (63 - msb)) >> 53) & 0x3ff);
}

static inline u8 bore_score(u64 burst_time)
{
	s32 greed = bore_log2(burst_time) - (BORE_PENALTY_OFFSET << 10);

	if (greed <= 0)
		return 0;
	return min_t(u32, 39, ((u64)greed * BORE_PENALTY_SCALE) >> 20);
}

/* account @delta_exec and return the vruntime increment to use */
static inline u64 bore_account(struct sched_entity *se, u64 delta_exec,
			       u64 delta_fair)
{
	int idx, pen;

	se->burst_time += delta_exec;
	se->burst_score = max(bore_score(se->burst_time), se->prev_burst_score);
	if (!sysctl_sched_bore || !se->burst_score)
		return delta_fair;

	idx = task_of(se)->static_prio - MAX_RT_PRIO;
	if (idx < 0 || idx > 39)
		return delta_fair;
	pen = min(39, idx + se->burst_score);
	return div_u64(delta_fair * prio_to_weight[idx], prio_to_weight[pen]);
}

/* the task went to sleep: remember a smoothed score, start a new burst */
static inline void bore_restart(struct sched_entity *se)
{
	se->prev_burst_score = (se->prev_burst_score +
				bore_score(se->burst_time) + 1) >> 1;
	if (!se->burst_time)
		se->prev_burst_score >>= 1;
	se->burst_time = 0;
}
#endif
