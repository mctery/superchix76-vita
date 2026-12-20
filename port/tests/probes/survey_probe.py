# Runs on after the loading until the game updates the camera for the first picture of the race, with the flight along the track (SURVEY=1) or without
native = address['_ZN4sc766native10sub_417a30EPN5win3214WinApplicationERN3x863CPUE'] & ~1; guest = address['_ZN4sc7616sub_417a30_guestEPN5win3214WinApplicationERN3x863CPUE'] & ~1
state = [0]
def entered(uc, a, size, data):
    state[0] = 1; print('the flight begins' if os.environ.get('SURVEY') else 'no flight', 'at %.0f ms' % (lib.cyclesNow() / 16 / 444e3))
    if os.environ.get('SURVEY'): uc.reg_write(UC_ARM_REG_PC, guest + slide | 1)
uc.hook_add(UC_HOOK_CODE, entered, begin=native + slide, end=native + slide)
n = [0]
def camera(a):
    if state[0]: print('stopped at the first update of the camera after it, %.0f ms' % (lib.cyclesNow() / 16 / 444e3)); uc.emu_stop()
on('488820', camera)
