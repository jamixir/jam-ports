"""Compare a common ancestor of all six finalized tips and its deployed service state."""
import base64
import hashlib
import json
from pathlib import Path
import sys
import time
from urllib.request import Request, urlopen

PORTS = range(19800, 19806)


def rpc(port, method, *params):
    body = json.dumps(dict(jsonrpc="2.0", id=1, method=method, params=params)).encode()
    req = Request(f'http://127.0.0.1:{port}/rpc', body, {'Content-Type': 'application/json'})
    with urlopen(req, timeout=3) as response:
        return json.load(response)['result']


def header(port, method='finalizedBlock', *params):
    block = rpc(port, method, *params)
    if not isinstance(block['slot'], int) or len(base64.b64decode(block['header_hash'], validate=True)) != 32:
        raise ValueError(f'Invalid {method} header from port {port}')
    return block


def common(tips, minimum):
    """Compare the slowest tip with the same block in each faster node's finalized history."""
    slot = min(t['slot'] for t in tips)
    if slot < minimum:
        return None
    blocks = []
    for port, tip in zip(PORTS, tips):
        block = tip
        while block['slot'] > slot:
            parent = header(port, 'parent', block['header_hash'])
            if parent['slot'] >= block['slot']:
                raise ValueError('Non-decreasing parent slot')
            block = parent
        blocks.append(block)
    if len(blocks) != 6 or any(b != blocks[0] for b in blocks):
        raise ValueError(f'Conflicting finalized histories at slot {slot}: {blocks}')
    return blocks


def main(run, program, service):
    first = max(header(port)['slot'] for port in PORTS)
    deadline = time.monotonic() + 80
    while time.monotonic() < deadline:
        if (run / 'stopped').exists():
            sys.exit((run / 'stopped').read_text())
        tips = [header(port) for port in PORTS]
        blocks = common(tips, first + 3)
        if blocks:
            key = blocks[0]['header_hash']
            accounts = [rpc(port, 'serviceData', key, service) for port in PORTS]
            if not accounts[0] or len(set(accounts)) != 1:
                sys.exit('Missing or divergent finalized service account')
            digest = hashlib.sha256(base64.b64decode(accounts[0], validate=True)).hexdigest()
            print('All six finalized', blocks[0], 'with matching service state')
            evidence = dict(program=program, service=service, nodes=blocks, tips=tips, account_sha256=digest)
            with (run / 'consensus.jsonl').open('a') as f:
                print(json.dumps(evidence), file=f)
            return
        time.sleep(2)
    sys.exit('No agreement on a new finalized block')


if __name__ == '__main__':
    main(Path(sys.argv[1]), sys.argv[2], int(sys.argv[3]))
