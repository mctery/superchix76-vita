# numdiff.py <a.num> <b.num> [n]: which functions took more time in the second run (loadtime.py --save)
import pickle, sys
a, b = (pickle.load(open(f, 'rb')) for f in sys.argv[1:3]); n = int(sys.argv[3]) if len(sys.argv) > 3 else 30; ms = lambda c: c / 16 / 444e3
d = sorted(range(len(b['own'])), key=lambda i: a['own'][i] - b['own'][i]); print('total %.1f ms more' % ms(b['T'] - a['T']))
for i in d[:n]: print('%7.2f ms own %7.2f ms all %8d calls  %s' % (ms(b['own'][i] - a['own'][i]), ms(b['whole'][i] - a['whole'][i]), b['count'][i] - a['count'][i], b['names'][i]))
