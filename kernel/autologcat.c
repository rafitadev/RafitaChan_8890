// SPDX-License-Identifier: GPL-2.0
/*
 * AutoLogCat: append an init service to init.rc when init reads it, so that
 * every boot saves logcat and dmesg to /data/local/tmp/autolog/boot-<date>/.
 * The file_operations of that one open file are replaced by a proxy that
 * returns the real content and then our text at EOF. Nothing on disk is
 * touched. "$$" is how init spells a literal "$".
 */
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/dcache.h>
#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/uio.h>

bool autologcat_armed __read_mostly = true;

static const char autologcat_rc[] =
	"\n"
	"service autologcat /system/bin/sh -c \""
	"umask 000; D=/data/local/tmp/autolog; mkdir -p $$D; "
	"N=$$(date +%Y%m%d-%H%M%S); B=$$D/boot-$$N; mkdir -p $$B; "
	"ls -1dt $$D/boot-* | tail -n +7 | xargs rm -rf; "
	"echo $$N >> $$D/boots.txt; dmesg > $$B/dmesg-early.txt; "
	"(while [ x$$(getprop sys.boot_completed) != x1 ]; do sleep 3; done; "
	"sleep 15; dmesg > $$B/dmesg-booted.txt; "
	/* keep collecting root-manager messages while the system runs */
	"while true; do "
	"dmesg | grep -iE 'ksu|kernelsu|throne|manager' >> $$B/ksu.txt; "
	"sort -u -o $$B/ksu.txt $$B/ksu.txt; "
	"sleep 5; done) & "
	"exec logcat -b all -v threadtime -f $$B/logcat.txt -r 8192 -n 3\"\n"
	"\tuser root\n"
	"\tgroup root log system shell\n"
	"\tdisabled\n"
	"\toneshot\n"
	"\n"
	"on post-fs-data\n"
	"\tstart autologcat\n"
	"\n";

static const size_t rc_len = sizeof(autologcat_rc) - 1;
static size_t rc_pos;
static struct file_operations fops_proxy;
static ssize_t (*orig_read)(struct file *, char __user *, size_t, loff_t *);
static ssize_t (*orig_read_iter)(struct kiocb *, struct iov_iter *);

static ssize_t read_proxy(struct file *file, char __user *buf, size_t count,
			  loff_t *pos)
{
	ssize_t ret = 0;
	size_t n;

	if (!(rc_pos && rc_pos < rc_len)) {
		ret = orig_read(file, buf, count, pos);
		if (ret != 0 || rc_pos >= rc_len)
			return ret;
	}
	n = min(rc_len - rc_pos, count - (size_t)ret);
	if (!copy_to_user(buf + ret, autologcat_rc + rc_pos, n)) {
		rc_pos += n;
		ret += n;
	}
	return ret;
}

static ssize_t read_iter_proxy(struct kiocb *iocb, struct iov_iter *to)
{
	ssize_t ret = 0;
	size_t n;

	if (!(rc_pos && rc_pos < rc_len)) {
		ret = orig_read_iter(iocb, to);
		if (ret != 0 || rc_pos >= rc_len)
			return ret;
	}
	n = copy_to_iter((void *)autologcat_rc + rc_pos, rc_len - rc_pos, to);
	rc_pos += n;
	return ret + n;
}

static bool is_init_rc(struct file *fp)
{
	char path[256], *p;
	size_t l;

	if (!d_is_reg(fp->f_path.dentry) ||
	    strcmp(fp->f_path.dentry->d_name.name, "init.rc"))
		return false;
	p = d_path(&fp->f_path, path, sizeof(path));
	if (IS_ERR(p))
		return false;
	l = strlen(p);
	return !strcmp(p, "/init.rc") ||
	       (l >= 11 && !strcmp(p + l - 11, "/hw/init.rc"));
}

/* called from sys_read() for pid 1 only, until init.rc has been hooked */
void autologcat_handle_read(unsigned int fd)
{
	struct file *file = fget(fd);

	if (!file)
		return;
	if (!is_init_rc(file))
		goto out;

	autologcat_armed = false;
	memcpy(&fops_proxy, file->f_op, sizeof(fops_proxy));
	orig_read = file->f_op->read;
	if (orig_read)
		fops_proxy.read = read_proxy;
	orig_read_iter = file->f_op->read_iter;
	if (orig_read_iter)
		fops_proxy.read_iter = read_iter_proxy;
	if (orig_read || orig_read_iter) {
		file->f_op = &fops_proxy;
		pr_info("autologcat: init.rc proxy installed\n");
	}
out:
	fput(file);
}
