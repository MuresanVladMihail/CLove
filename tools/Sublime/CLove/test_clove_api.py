#!/usr/bin/env python3
"""Check the logic of clove_api.py outside Sublime Text.

Sublime has no headless mode, so this replaces the sublime and
sublime_plugin modules with small stand-ins and calls the plugin's
completion code directly:

    python3 tools/Sublime/CLove/test_clove_api.py

It checks what the plugin offers after each love.* prefix, not how Sublime
renders it.
"""

import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))


class CompletionItem:
    def __init__(self, trigger, annotation='', completion='', completion_format=0, kind=None, details=''):
        self.trigger, self.annotation, self.completion = trigger, annotation, completion
        self.kind, self.details = kind, details


def install_stubs():
    sublime = types.ModuleType('sublime')
    sublime.CompletionItem = CompletionItem
    sublime.CompletionList = lambda items, flags=0: items
    sublime.Region = lambda a, b: (a, b)
    sublime.KIND_NAMESPACE, sublime.KIND_FUNCTION = 'namespace', 'function'
    sublime.COMPLETION_FORMAT_SNIPPET = 1
    sublime.INHIBIT_WORD_COMPLETIONS = sublime.INHIBIT_EXPLICIT_COMPLETIONS = 0

    def load_resource(name):
        assert name == 'Packages/CLove/clove_api.json', name
        return open(os.path.join(HERE, 'clove_api.json'), encoding='utf-8').read()

    sublime.load_resource = load_resource
    plugin = types.ModuleType('sublime_plugin')
    plugin.EventListener = object
    sys.modules['sublime'], sys.modules['sublime_plugin'] = sublime, plugin


def offered(api, text):
    items = api.completions_after(text)
    return None if items is None else {i.trigger: i.completion for i in items}


def main():
    install_stubs()
    sys.path.insert(0, HERE)
    import clove_api as api

    top = offered(api, 'let w = love.')
    assert top['graphics'] == 'graphics.' and top['nav'] == 'nav.', top
    assert top['getVersion'] == 'getVersion($0)', top
    assert 'draw' not in top, 'functions belong to their area, not to love.'

    graphics = offered(api, '\tlove.graphics.dr')
    assert graphics['draw'] == 'draw($0)' and graphics['batch'] == 'batch.', sorted(graphics)
    assert offered(api, 'love.graphics.batch.')['add'] == 'add($0)'
    assert 'begin_window' in offered(api, 'love.ui.')
    assert 'setLength' in offered(api, 'love . distancejoint . ')

    for text in ('self.love.', 'mylove.', 'love.nope.', 'love', 'x = 1'):
        assert offered(api, text) is None, text
    print('clove_api.py: completions after love., love.area. and love.graphics.batch. are right')


if __name__ == '__main__':
    main()
