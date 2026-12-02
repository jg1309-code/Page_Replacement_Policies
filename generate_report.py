#!/usr/bin/env python3
"""Generate the CIS 452 page replacement report from collect.py CSV files."""
import argparse
import csv
from pathlib import Path
import sys

try:
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    from matplotlib.backends.backend_pdf import PdfPages
except ImportError:
    sys.exit('Install matplotlib: sudo apt install python3-matplotlib')

ROOT = Path(__file__).resolve().parent
COLUMNS = ['Allocation', 'FIFO', 'LRU', 'Clock', 'LFU']


def read_stats(path):
    with path.open(newline='') as file:
        reader = csv.DictReader(file)
        if reader.fieldnames != COLUMNS:
            raise ValueError(f'{path.name}: expected columns {COLUMNS}')
        rows = [[int(row[c]) for c in COLUMNS] for row in reader]
    if not rows or any(r[0] <= 0 or min(r[1:]) < 0 for r in rows):
        raise ValueError(f'{path.name}: missing or invalid measurements')
    increments = [b[0]-a[0] for a,b in zip(rows, rows[1:])]
    if len(rows) < 8 or not increments or min(increments) <= 0 or len(set(increments)) != 1:
        raise ValueError(f'{path.name}: need at least eight allocations at a fixed positive increment')
    return rows


def convergence(rows):
    final = rows[-1][1:]
    if len(set(final)) != 1 or rows[-2][1:] != final:
        return None
    return next((r[0], final[0]) for i,r in enumerate(rows)
                if all(x[1:] == final for x in rows[i:]))


def make_page(rows, command, number):
    fig = plt.figure(figsize=(8.5, 11), facecolor='white')
    fig.text(.09,.95,'CIS 452  |  PAGE REPLACEMENT POLICIES',fontsize=10,color='#475569')
    fig.text(.09,.905,f'Experiment {number}: {command}',fontsize=20,weight='bold')
    fig.text(.09,.875,'Simulated instruction-page faults by allocated page frames',fontsize=10)
    ax = fig.add_axes([.09,.52,.82,.32]); ax.axis('off')
    table = ax.table(cellText=rows,colLabels=COLUMNS,cellLoc='center',bbox=[0,0,1,1])
    table.auto_set_font_size(False); table.set_fontsize(10)
    for (r,c),cell in table.get_celld().items():
        cell.set_edgecolor('#dbe2ea'); cell.set_linewidth(.5)
        if r == 0:
            cell.set_facecolor('#23364d'); cell.set_text_props(color='white',weight='bold')
        else:
            cell.set_facecolor('#f1f5f9' if r%2==0 else 'white')
    chart=fig.add_axes([.13,.20,.78,.26])
    xs=list(range(len(rows))); width=.25
    for index,policy in enumerate(COLUMNS[1:4]):
        chart.bar([x+(index-1)*width for x in xs], [r[index+1] for r in rows],width,label=policy)
    chart.set_xticks(xs, [str(r[0]) for r in rows]); chart.set_xlabel('Allocated page frames')
    chart.set_ylabel('Page faults'); chart.set_ylim(bottom=0); chart.legend(ncol=3,frameon=False)
    chart.grid(axis='y',alpha=.2); chart.set_axisbelow(True)
    chart.spines[['top','right']].set_visible(False)
    result=convergence(rows)
    note=(f'All four policies stabilize at {result[1]} faults from {result[0]} frames onward.'
          if result else 'Convergence has not yet been confirmed; collect additional measurements.')
    fig.text(.09,.13,note,fontsize=10,weight='bold',wrap=True)
    fig.text(.09,.10,'LFU is included in the table but omitted from the chart for readability.',fontsize=9)
    fig.text(.09,.075,'Counts represent instruction pages only, not the full memory usage of the process.',fontsize=9)
    fig.text(.91,.035,str(number),ha='right',fontsize=9,color='#475569')
    return fig


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',default='Page_Replacement_Report.pdf')
    args=parser.parse_args()
    inputs=[('true-stats.csv','/bin/true'),('hostname-stats.csv','/usr/bin/hostname')]
    try:
        datasets=[(read_stats(ROOT/name),command) for name,command in inputs]
    except (OSError,ValueError,TypeError) as exc:
        sys.exit(f'Cannot generate report: {exc}')
    output=ROOT/args.output
    with PdfPages(output) as pdf:
        for number,(rows,command) in enumerate(datasets,1):
            fig=make_page(rows,command,number)
            pdf.savefig(fig)
            plt.close(fig)
            print(f'{command}: {len(rows)} data points; convergence: {convergence(rows)}')
    print(f'Saved {output}')


if __name__=='__main__':
    main()
