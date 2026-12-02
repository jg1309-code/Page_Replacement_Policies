#!/usr/bin/env python3
import csv
import re
import subprocess
import sys

# Usage: python3 collect.py 10 ls -l
if len(sys.argv) < 3 or not sys.argv[1].isdigit() or int(sys.argv[1]) < 1:
    sys.exit('Usage: python3 collect.py INCREMENT command [args...]')
step = int(sys.argv[1])
command = sys.argv[2:]
policies = ['fifo', 'lru', 'clock', 'lfu']
name = command[0].rsplit('/', 1)[-1] + '-stats.csv'
with open(name, 'w', newline='') as file:
    writer = csv.writer(file)
    writer.writerow(['Allocation', 'FIFO', 'LRU', 'Clock', 'LFU'])
    previous = None
    for point in range(1, 101):
        allocation = point * step
        counts = []
        for policy in policies:
            result = subprocess.run(['./vmtrace', '-q', '-p', policy, '-n', str(allocation)] + command,
                                    stdout=subprocess.PIPE, text=True, check=True)
            matches = re.findall(r'Page Allocation: \d+, RefCount: \d+, Page Faults: (\d+)', result.stdout)
            if not matches:
                sys.exit('Missing summary for ' + policy)
            counts.append(int(matches[-1]))
        writer.writerow([allocation] + counts)
        file.flush()
        print(allocation, *counts, flush=True)
        if point >= 8 and len(set(counts)) == 1 and counts == previous:
            print('Convergence observed:', counts[0], 'faults')
            break
        previous = counts
    else:
        print('No confirmed convergence after 100 allocations; inspect the CSV.')
print('Saved', name)
