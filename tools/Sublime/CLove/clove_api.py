# Completions for the CLove API (love.area.name).
#
# Sublime matches a completion against the word before the caret, and "." is
# a word separator, so a static "love.graphics.draw" completion would replace
# only the "dr" being typed and leave "love.graphics.love.graphics.draw". This
# plugin reads the love.* path before the caret instead and offers the next
# level: after "love." the areas (graphics, audio, ...), after
# "love.graphics." that area's functions, after "love.graphics.batch." the
# sprite batch functions.
#
# clove_api.json is generated from the binding tables by update_api.py; do not
# edit it by hand.

import json
import re

import sublime
import sublime_plugin

# love.  /  love.area.  /  love.area.sub.   followed by the word being typed
PATH_BEFORE = re.compile(r'(?<![.\w])love((?:\s*\.\s*\w+)*)\s*\.\s*\w*$')
SELECTOR = 'source.fh - comment - string'

_tree = None


def tree():
    global _tree
    if _tree is None:
        _tree = json.loads(sublime.load_resource('Packages/CLove/clove_api.json'))['love']
    return _tree


def line_before(view, pt):
    return view.substr(sublime.Region(view.line(pt).begin(), pt))


def node_at(path):
    node = tree()
    for part in path:
        node = node.get('areas', {}).get(part)
        if node is None:
            return None
    return node


def completions_after(text):
    """The CompletionItems for the love.* path that ends `text`, or None."""
    m = PATH_BEFORE.search(text)
    if not m:
        return None
    path = [p for p in re.split(r'\s*\.\s*', m.group(1).strip()) if p]
    node = node_at(path)
    if node is None:
        return None
    where = '.'.join(['love'] + path)
    items = []
    for area in sorted(node.get('areas', {})):
        items.append(sublime.CompletionItem(
            area, annotation=where + '.' + area, completion=area + '.',
            kind=sublime.KIND_NAMESPACE, details='CLove API area'))
    for name, source in sorted(node.get('functions', {}).items()):
        items.append(sublime.CompletionItem(
            name, annotation=where, completion=name + '($0)',
            completion_format=sublime.COMPLETION_FORMAT_SNIPPET,
            kind=sublime.KIND_FUNCTION, details=source))
    return items


class CloveApiListener(sublime_plugin.EventListener):

    def on_query_completions(self, view, prefix, locations):
        pt = locations[0]
        if not view.match_selector(pt, SELECTOR):
            return None
        items = completions_after(line_before(view, pt))
        if items is None:
            return None
        return sublime.CompletionList(
            items, sublime.INHIBIT_WORD_COMPLETIONS | sublime.INHIBIT_EXPLICIT_COMPLETIONS)
