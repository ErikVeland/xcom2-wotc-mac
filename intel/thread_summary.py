#!/usr/bin/env python3
"""Summarise macOS `sample` reports per thread: busy share, wait share and hottest exclusive frames.

Counts are stack observations, not frame times or CPU percentages. Read-only.
"""
import collections, re, sys

NODE = re.compile(r'^(?P<pre>[ +!:|]*)(?P<n>\d+) (?P<name>.*)$')
WAIT = re.compile(r'__semwait|semaphore_(timed)?wait|__psynch|mach_msg2?_trap|__ulock_wait|kevent|__select|'
                  r'__workq_kernreturn|__sigwait|mach_wait_until|__recvfrom|__accept|swtch_pri|poll|__wait4|iokit_user_client_trap|mach_msg_overwrite')


def label(name):
    m = re.match(r'(.*?)  \(in (.*?)\)(.*)', name)
    if not m:
        return name.strip()
    sym, image, rest = m.groups()
    if sym == '???':
        off = re.search(r'\+ (0x[0-9a-f]+)', rest)
        sym = off.group(1) if off else '?'
    return f'{sym[:70]} [{image[:28]}]'


def parse(path):
    threads, stack, on = [], [], False
    for line in open(path, errors='replace'):
        if line.startswith('Call graph:'):
            on = True
            continue
        if not on:
            continue
        if not line.strip() or line.startswith('Total number'):
            break
        m = NODE.match(line.rstrip('\n'))
        if not m:
            continue
        depth, n, name = len(m['pre']), int(m['n']), m['name']
        if name.startswith('Thread_'):
            node = [name.strip(), n, depth, []]
            threads.append(node)
            stack = [node]
            continue
        node = [label(name), n, depth, []]
        while stack and stack[-1][2] >= depth:
            stack.pop()
        if stack:
            stack[-1][3].append(node)
        stack.append(node)
    return threads


def leaves(node, path=()):
    path = path + (node[0],)
    own = node[1] - sum(c[1] for c in node[3])
    if own > 0:
        yield path, own
    for c in node[3]:
        yield from leaves(c, path)


def known(path):
    """Drop trailing frames that Rosetta leaves unsymbolicated, keeping the nearest real caller."""
    while len(path) > 1 and ('<unknown binary>' in path[-1] or 'Rosetta' in path[-1]):
        path = path[:-1]
    return path


def main():
    want = sys.argv[1]
    top = int(sys.argv[2])
    for path in sys.argv[3:]:
        print('==', '/'.join(path.split('/')[-2:]))
        for t in parse(path):
            if want != '-' and want not in t[0]:
                continue
            busy = collections.Counter()
            wait = collections.Counter()
            for p, n in leaves(t):
                p = known(p)
                (wait if WAIT.search(p[-1]) else busy)[p] += n
            b, w = sum(busy.values()), sum(wait.values())
            if want == '-' and b < 0.05 * (b + w):
                continue
            print(f'  {t[0][:80]}  busy {b} wait {w}')
            flat = collections.Counter()
            for p, n in busy.items():
                flat[p[-1]] += n
            for name, n in flat.most_common(top):
                print(f'      {n:4} {name}')
            flat = collections.Counter()
            for p, n in wait.items():
                flat[' < '.join(reversed(p[-5:]))] += n
            for name, n in flat.most_common(max(1, top // 3)) if want != '-' else []:
                print(f'      wait {n:4} {name}')


if __name__ == '__main__':
    main()
