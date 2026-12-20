native = address['_ZN4sc766native10sub_417a30EPN5win3214WinApplicationERN3x863CPUE'] & ~1; begun = []
uc.hook_add(UC_HOOK_CODE, lambda uc, a, size, data: begun.append(lib.cyclesNow()), begin=native + slide, end=native + slide)
def camera(a):
    if begun: print('the hidden flight along the track: %.0f ms' % ((lib.cyclesNow() - begun[0]) / 16 / 444e3)); uc.emu_stop()
on('488820', camera)
