; ObhidHvcRegs(ULONG64 Regs[4]): x0..x3 = Regs[0..3], hvc #0, Regs[0..3] = x0..x3 (SMCCC may return in x0..x3).
; SMCCC 1.2 lets the callee clobber x4-x17, so the pointer is kept in callee-saved x19 (saved and restored on the stack,
; with unwind data from ksarm64.h).
; Used by obhid, obtb and obatc; tools/build.ps1 assembles it. A Clang build of obhid uses inline assembly in obhid_hvc.c.
#include "ksarm64.h"
    TEXTAREA
    EXPORT ObhidHvcRegs
    NESTED_ENTRY ObhidHvcRegs
    PROLOG_SAVE_REG x19, #-16!
    mov     x19, x0
    ldp     x0, x1, [x19]
    ldp     x2, x3, [x19, #16]
    hvc     #0
    stp     x0, x1, [x19]
    stp     x2, x3, [x19, #16]
    EPILOG_RESTORE_REG x19, #16!
    EPILOG_RETURN
    NESTED_END ObhidHvcRegs
    END
