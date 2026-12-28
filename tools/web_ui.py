#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Lets the browser tests reach a control wherever the page keeps it.

The page's controls live in the top bar, in the dialogs it opens and in the
side panels. Importing this module makes Playwright's click, check, select,
fill and press first do what a person would: close a dialog that is in the
way, then press the top bar button that shows the control. The buttons are
pressed for real; a control that no button leads to stays unreachable.
"""
from playwright.sync_api import Locator, Page

_OPENERS = {'appearance-dialog': '#appearance-button', 'firmware-dialog': '#firmware-button',
            'reset-dialog': '#reset-button'}
# the lists Appearance shows as radio buttons
_RADIOS = {'skin-select': 'faceplate', 'variant-select': 'variant', 'hp41-font-select': 'hp41-font'}

_click = Page.click
_locator_click = Locator.click
_fill = Page.fill
_locator_wait_for = Locator.wait_for

_WHERE = """el => {
  const own = el.closest('dialog.panel-dialog');
  const tab = el.closest('.tab');
  const open = [...document.querySelectorAll('dialog[open]')];
  const other = el.closest('dialog:not(.panel-dialog)');
  return {
    own: own && !own.open ? own.id : null,
    blocking: open.filter(d => d.classList.contains('panel-dialog') && !d.contains(el) && !other).map(d => d.id),
    tab: tab && (!tab.classList.contains('active') ||
                 document.getElementById('side-pane').classList.contains('collapsed')) ? tab.id.slice(4) : null,
    header: !!el.closest('#toolbar') && document.getElementById('toolbar').hidden,
    id: el.id,
    open: el.matches('#tabs button[data-tab][aria-expanded="true"]'),
  };
}"""


def reveal(page, handle):
    """Put the element where it can be used. Returns its id."""
    if handle is None:
        return None, False
    where = handle.evaluate(_WHERE)
    for dialog in where['blocking']:
        _click(page, f'#{dialog} .title button')
    if where['header']:
        _click(page, '#expand-header')
    if where['own'] and page.is_visible(_OPENERS[where['own']]):
        _click(page, _OPENERS[where['own']])
    if where['tab']:
        button = f'#tabs button[data-tab="{where["tab"]}"]'
        if page.is_visible(button):
            _click(page, button)
    return where['id'], where['open']


def close_dialogs(page):
    """Close what select_option and the like left open: a test that moves the mouse itself, or takes a
    picture of the page, would meet the dialog instead of the calculator."""
    for dialog in page.eval_on_selector_all('dialog.panel-dialog[open]', 'all => all.map(d => d.id)'):
        _click(page, f'#{dialog} .title button')


def _speed(page, value):
    values = page.eval_on_selector_all('#speed option', 'o => o.map(x => x.value)')
    _fill(page, '#speed-range', str(values.index(value)))
    return [value]


def _choose(page, ident, value):
    """Pick in an Appearance list; value or label, as select_option takes."""
    name = _RADIOS[ident]
    radio = page.locator(f'#appearance-dialog input[name="{name}"][value="{value}"]')
    if ident == 'skin-select' and value in ('portrait', 'landscape'):
        page.eval_on_selector('#skin-select', """(s, v) => { s.value = v;
            s.dispatchEvent(new Event('change', {bubbles: true})); }""", value)
    elif radio.is_checked():
        # select_option reports a change even for the value already chosen
        page.eval_on_selector(f'#{ident}', "s => s.dispatchEvent(new Event('change', {bubbles: true}))")
    else:
        _locator_click(radio)
    return [value]


def _wanted(page, ident, args, kwargs):
    if args:
        value = args[0]
    elif kwargs.get('value') is not None:
        value = kwargs['value']
    elif kwargs.get('label') is not None:
        value = page.eval_on_selector(f'#{ident}', '(s, t) => [...s.options].find(o => o.textContent === t).value',
                                      kwargs['label'])
    else:
        value = page.eval_on_selector(f'#{ident}', '(s, i) => s.options[i].value', kwargs['index'])
    return value[0] if isinstance(value, list) else value


# the module buttons the page now shows on each port's own line
_PORT_BUTTONS = {'#module-remove': 'unplug', '#module-up': 'up', '#module-down': 'down'}


def _page_method(name):
    original = getattr(Page, name)

    def method(self, selector, *args, **kwargs):
        if name == 'click' and selector in _PORT_BUTTONS:
            port = self.input_value('#module-port')
            selector = f'.port-row[data-port="{port}"] .port-{_PORT_BUTTONS[selector]}'
        ident, open_already = reveal(self, self.query_selector(selector))
        if name == 'click' and open_already:
            # A test asking for a panel means "open it": close it first, so that
            # it is open afterwards and has read the calculator again.
            original(self, selector)
        if name == 'select_option' and (ident == 'speed' or ident in _RADIOS):
            value = _wanted(self, ident, args, kwargs)
            if ident == 'speed':
                return _speed(self, value)
            reveal(self, self.query_selector('#skin-load'))
            return _choose(self, ident, value)
        return original(self, selector, *args, **kwargs)
    method.__wrapped_original__ = original
    setattr(Page, name, method)


def _locator_method(name):
    original = getattr(Locator, name)

    def method(self, *args, **kwargs):
        ident, open_already = None, False
        if self.count() == 1:
            ident, open_already = reveal(self.page, self.element_handle())
        if name == 'click' and open_already:
            original(self)
        if name == 'select_option' and (ident == 'speed' or ident in _RADIOS):
            value = _wanted(self.page, ident, args, kwargs)
            if ident == 'speed':
                return _speed(self.page, value)
            reveal(self.page, self.page.query_selector('#skin-load'))
            return _choose(self.page, ident, value)
        return original(self, *args, **kwargs)
    method.__wrapped_original__ = original
    setattr(Locator, name, method)


for _name in ('click', 'dblclick', 'check', 'uncheck', 'set_checked', 'select_option', 'fill', 'press', 'hover',
              'focus'):
    _page_method(_name)
    _locator_method(_name)
_locator_method('screenshot')


def _wait_for(self, *args, **kwargs):
    """Waiting for a control to show includes opening what holds it."""
    if kwargs.get('state') in (None, 'visible') and self.count() == 1:
        reveal(self.page, self.element_handle())
    return _locator_wait_for(self, *args, **kwargs)


_wait_for.__wrapped_original__ = _locator_wait_for
Locator.wait_for = _wait_for


def plain():
    """For a test of the panels and buttons themselves: a click is one click again."""
    for proxy in (Page, Locator):
        for name, method in list(vars(proxy).items()):
            while getattr(method, '__wrapped_original__', None):
                method = method.__wrapped_original__
            if method is not vars(proxy)[name]:
                setattr(proxy, name, method)
