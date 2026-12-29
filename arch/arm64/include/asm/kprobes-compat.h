/* Instruction helpers kprobes needs (from android-4.9); 3.18 lacks them. */
#ifndef __ARM64_KPROBES_COMPAT_H
#define __ARM64_KPROBES_COMPAT_H

#include <linux/types.h>
#include <asm/insn.h>

typedef bool (pstate_check_t)(unsigned long);
extern pstate_check_t * const aarch32_opcode_cond_checks[16];

#define KP_INSN_FUNC(abbr, mask, val)					\
static inline bool aarch64_insn_is_##abbr(u32 code)			\
{ return (code & (mask)) == (val); }
KP_INSN_FUNC(msr_imm, 0xFFF8F01F, 0xD500401F)
KP_INSN_FUNC(msr_reg, 0xFFF00000, 0xD5100000)
KP_INSN_FUNC(exception, 0xFF000000, 0xD4000000)
KP_INSN_FUNC(eret, 0xFFFFFFFF, 0xD69F03E0)
KP_INSN_FUNC(mrs, 0xFFF00000, 0xD5300000)
KP_INSN_FUNC(exclusive, 0x3F800000, 0x08000000)
KP_INSN_FUNC(ldr_lit, 0xBF000000, 0x18000000)
KP_INSN_FUNC(ldrsw_lit, 0xFF000000, 0x98000000)
KP_INSN_FUNC(store_ex, 0x3F400000, 0x08000000)
KP_INSN_FUNC(load_ex, 0x3F400000, 0x08400000)
KP_INSN_FUNC(adr, 0x9F000000, 0x10000000)
KP_INSN_FUNC(adrp, 0x9F000000, 0x90000000)
KP_INSN_FUNC(prfm_lit, 0xFF000000, 0xD8000000)

#define AARCH64_INSN_SPCLREG_DAIF	0xDA11

inline bool aarch64_insn_is_adr_adrp(u32 insn);
bool aarch64_insn_is_branch(u32 insn);
bool aarch64_insn_uses_literal(u32 insn);
u32 aarch64_insn_extract_system_reg(u32 insn);
s32 aarch64_insn_adrp_get_offset(u32 insn);
#endif
