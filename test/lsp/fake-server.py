#!/usr/bin/env python3
# A scripted language server used by the 'LspClient' tests.
#
# Usage: fake-server.py [--crash-after-init]

import json
import sys

crash_after_init = '--crash-after-init' in sys.argv
stdin = sys.stdin.buffer
stdout = sys.stdout.buffer
initialized = False
order_ok = True  # Whether the client respected the initialization order.


def read_message():
    length = None
    while True:
        line = stdin.readline()
        if not line:
            return None
        line = line.strip()
        if not line:
            break
        name, _, value = line.decode().partition(':')
        if name.strip().lower() == 'content-length':
            length = int(value.strip())
    return json.loads(stdin.read(length))


def send(msg):
    body = json.dumps(msg).encode()
    stdout.write(b'Content-Length: %d\r\n\r\n' % len(body) + body)
    stdout.flush()


sys.stderr.write('fake server ready\n')
sys.stderr.flush()

while True:
    msg = read_message()
    if msg is None:
        break
    method = msg.get('method')
    if method != 'initialize' and not initialized and method != 'initialized':
        order_ok = False
    if method == 'initialize':
        send({'jsonrpc': '2.0', 'id': msg['id'], 'result': {
            'capabilities': {'positionEncoding': 'utf-8', 'textDocumentSync': 2},
        }})
    elif method == 'initialized':
        initialized = True
        if crash_after_init:
            sys.exit(3)
        # A server -> client request that must be answered.
        send({'jsonrpc': '2.0', 'id': 'srv-1', 'method': 'workspace/configuration',
              'params': {'items': [{'section': 'a'}, {'section': 'b'}]}})
    elif msg.get('id') == 'srv-1' and 'method' not in msg:
        send({'jsonrpc': '2.0', 'method': 'test/configOk',
              'params': {'ok': msg.get('result') == [None, None]}})
    elif method == 'test/echo':
        result = dict(msg.get('params', {}))
        result['orderOk'] = order_ok
        send({'jsonrpc': '2.0', 'id': msg['id'], 'result': result})
    elif method == 'test/fail':
        send({'jsonrpc': '2.0', 'id': msg['id'], 'error': {'code': -1, 'message': 'failed on purpose'}})
    elif method == 'test/hang':
        pass  # Never answered.
    elif method == 'shutdown':
        send({'jsonrpc': '2.0', 'id': msg['id'], 'result': None})
    elif method == 'exit':
        sys.exit(0)
