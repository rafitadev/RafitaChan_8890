// SPDX-License-Identifier: GPL-2.0
/*
 * pidfd_open() and pidfd_send_signal() for 3.18.
 * Based on the upstream implementation (Christian Brauner and others),
 * GPL-2.0.
 */
#include <linux/anon_inodes.h>
#include <linux/compat.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/pid.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/signal.h>
#include <linux/syscalls.h>
#include <linux/uaccess.h>

static int pidfd_release(struct inode *inode, struct file *file)
{
	put_pid(file->private_data);
	return 0;
}

static unsigned int pidfd_poll(struct file *file, poll_table *pts)
{
	struct pid *pid = file->private_data;
	struct task_struct *task;
	unsigned int mask = 0;

	poll_wait(file, &pid->wait_pidfd, pts);

	rcu_read_lock();
	task = pid_task(pid, PIDTYPE_PID);
	/* readable once the whole thread group has exited */
	if (!task || (task->exit_state && thread_group_empty(task)))
		mask = POLLIN | POLLRDNORM;
	rcu_read_unlock();

	return mask;
}

static const struct file_operations pidfd_fops = {
	.release	= pidfd_release,
	.poll		= pidfd_poll,
};

SYSCALL_DEFINE2(pidfd_open, pid_t, nr, unsigned int, flags)
{
	struct task_struct *task;
	struct pid *pid;
	int fd;

	if ((flags & ~O_NONBLOCK) || nr <= 0)
		return -EINVAL;

	pid = find_get_pid(nr);
	if (!pid)
		return -ESRCH;

	rcu_read_lock();
	task = pid_task(pid, PIDTYPE_PID);
	fd = !task ? -ESRCH : (thread_group_leader(task) ? 0 : -EINVAL);
	rcu_read_unlock();
	if (!fd)
		fd = anon_inode_getfd("[pidfd]", &pidfd_fops, pid,
				      O_RDWR | O_CLOEXEC | flags);
	if (fd < 0)
		put_pid(pid);
	return fd;
}

/* @info is NULL, or already copied from user space */
static long do_pidfd_send_signal(int pidfd, int sig, struct siginfo *info)
{
	struct siginfo kinfo;
	struct pid *pid;
	struct fd f;
	int ret = -EBADF;

	f = fdget(pidfd);
	if (!f.file)
		return -EBADF;
	if (f.file->f_op != &pidfd_fops)
		goto out;
	pid = f.file->private_data;

	if (info) {
		kinfo = *info;
		ret = -EINVAL;
		if (kinfo.si_signo != sig)
			goto out;
		/* do not allow faking kernel or tkill signals to others */
		ret = -EPERM;
		if ((kinfo.si_code >= 0 || kinfo.si_code == SI_TKILL) &&
		    task_tgid(current) != pid)
			goto out;
	} else {
		memset(&kinfo, 0, sizeof(kinfo));
		kinfo.si_signo = sig;
		kinfo.si_code = SI_USER;
		kinfo.si_pid = task_tgid_vnr(current);
		kinfo.si_uid = from_kuid_munged(current_user_ns(),
						current_uid());
	}

	ret = kill_pid_info(sig, &kinfo, pid);
out:
	fdput(f);
	return ret;
}

SYSCALL_DEFINE4(pidfd_send_signal, int, pidfd, int, sig,
		siginfo_t __user *, info, unsigned int, flags)
{
	struct siginfo kinfo;

	if (flags)
		return -EINVAL;
	if (info && copy_from_user(&kinfo, info, sizeof(kinfo)))
		return -EFAULT;
	return do_pidfd_send_signal(pidfd, sig, info ? &kinfo : NULL);
}

#ifdef CONFIG_COMPAT
COMPAT_SYSCALL_DEFINE4(pidfd_send_signal, int, pidfd, int, sig,
		       struct compat_siginfo __user *, info,
		       unsigned int, flags)
{
	struct siginfo kinfo;

	if (flags)
		return -EINVAL;
	if (info && copy_siginfo_from_user32(&kinfo, info))
		return -EFAULT;
	return do_pidfd_send_signal(pidfd, sig, info ? &kinfo : NULL);
}
#endif
