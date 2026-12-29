/* SPDX-License-Identifier: GPL-2.0-only */
/* Helpers that EROFS (from android12-5.10) needs and 3.18 does not have. */
#ifndef __EROFS_COMPAT_H
#define __EROFS_COMPAT_H

#include <linux/fs.h>
#include <linux/bio.h>
#include <linux/mm.h>
#include <linux/pagemap.h>
#include <linux/radix-tree.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/vmalloc.h>
#include <linux/wait.h>

#define EROFS_SUPER_MAGIC_V1	0xE0F5E1E2
#ifndef EROFS_SUPER_MAGIC
#define EROFS_SUPER_MAGIC	EROFS_SUPER_MAGIC_V1
#endif

#ifndef fallthrough
#define fallthrough	do {} while (0)	/* fall through */
#endif

#ifndef lru_to_page
#define lru_to_page(head)	(list_entry((head)->prev, struct page, lru))
#endif
#define page_ref_count(page)	page_count(page)
#define mapping_gfp_constraint(mapping, mask)	(mapping_gfp_mask(mapping) & (mask))
#define d_really_is_negative(dentry)	((dentry)->d_inode == NULL)

#ifndef check_add_overflow
#if defined(__clang__) || __GNUC__ >= 5
#define check_add_overflow(a, b, d)	__builtin_add_overflow(a, b, d)
#else	/* GCC 4.9: non-negative operands only */
#define check_add_overflow(a, b, d) ({		\
	typeof(*(d)) _a = (a), _b = (b);	\
	*(d) = _a + _b;				\
	*(d) < _a;				\
})
#endif
#endif

static inline void *kvmalloc_array(size_t n, size_t size, gfp_t gfp)
{
	void *p;

	if (size && n > SIZE_MAX / size)
		return NULL;
	p = kmalloc(n * size, gfp | __GFP_NOWARN);
	if (!p)
		p = __vmalloc(n * size, gfp | __GFP_HIGHMEM, PAGE_KERNEL);
	return p;
}

static inline void *kvzalloc(size_t size, gfp_t gfp)
{
	return kvmalloc_array(1, size, gfp | __GFP_ZERO);
}

#ifndef __GFP_DIRECT_RECLAIM
#define __GFP_DIRECT_RECLAIM	__GFP_WAIT
#endif
#ifndef struct_size
#define struct_size(p, member, n)	\
	(sizeof(*(p)) + sizeof((p)->member[0]) * (size_t)(n))
#endif

static inline void attach_page_private(struct page *page, void *data)
{
	get_page(page);
	set_page_private(page, (unsigned long)data);
	SetPagePrivate(page);
}

static inline void *detach_page_private(struct page *page)
{
	void *data = (void *)page_private(page);

	if (!PagePrivate(page))
		return NULL;
	ClearPagePrivate(page);
	set_page_private(page, 0);
	put_page(page);
	return data;
}

static inline unsigned int i_blocksize(const struct inode *inode)
{
	return 1U << inode->i_blkbits;
}

#ifndef atomic_cond_read_relaxed
#define atomic_cond_read_relaxed(v, cond_expr) ({		\
	int VAL;						\
	for (;;) {						\
		VAL = atomic_read(v);				\
		if (cond_expr)					\
			break;					\
		cpu_relax();					\
	}							\
	VAL;							\
})
#endif

static inline void clear_and_wake_up_bit(int bit, void *word)
{
	clear_bit_unlock(bit, word);
	smp_mb__after_atomic();
	wake_up_bit(word, bit);
}

/*
 * Minimal XArray on top of the radix tree. Only what EROFS uses; the only
 * entries stored are struct erofs_workgroup, whose first member is its index.
 */
struct xarray {
	spinlock_t lock;
	struct radix_tree_root root;
};

static inline void xa_init(struct xarray *xa)
{
	spin_lock_init(&xa->lock);
	INIT_RADIX_TREE(&xa->root, GFP_ATOMIC);
}

#define xa_lock(xa)	spin_lock(&(xa)->lock)
#define xa_unlock(xa)	spin_unlock(&(xa)->lock)

static inline void *xa_load(struct xarray *xa, unsigned long index)
{
	return radix_tree_lookup(&xa->root, index);
}

static inline bool xa_is_err(const void *entry)
{
	return IS_ERR(entry);
}

static inline int xa_err(void *entry)
{
	return PTR_ERR(entry);
}

/* caller holds xa_lock */
static inline void *__xa_cmpxchg(struct xarray *xa, unsigned long index,
				 void *old, void *entry, gfp_t gfp)
{
	void *cur = radix_tree_lookup(&xa->root, index);
	int err;

	if (cur != old)
		return cur;
	err = radix_tree_insert(&xa->root, index, entry);
	return err ? ERR_PTR(err) : cur;
}

static inline void *__xa_erase(struct xarray *xa, unsigned long index)
{
	return radix_tree_delete(&xa->root, index);
}

static inline void *erofs_xa_find(struct xarray *xa, unsigned long *index)
{
	void *entry = NULL;

	if (!radix_tree_gang_lookup(&xa->root, &entry, *index, 1))
		return NULL;
	*index = *(pgoff_t *)entry;
	return entry;
}

#define xa_for_each(xa, index, entry)					\
	for ((index) = 0; ((entry) = erofs_xa_find(xa, &(index))) != NULL; \
	     ++(index))

#endif
