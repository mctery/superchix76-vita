native = address['_ZN4sc766native10sub_454be0EPN5win3214WinApplicationERN3x863CPUE'] & ~1; guest = address['_ZN4sc7616sub_454be0_guestEPN5win3214WinApplicationERN3x863CPUE'] & ~1
def redirect(uc, a, size, data): uc.reg_write(UC_ARM_REG_PC, guest + slide | 1)
uc.hook_add(UC_HOOK_CODE, redirect, begin=native + slide, end=native + slide)
