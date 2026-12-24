# SPDX-License-Identifier: GPL-2.0-or-later
"""Browser tests written against the bitmap skins (stock key positions, stock
canvas sizes) run with this init script. Since 0.16 a model opens on
its adaptive face unless the user chose another skin; this makes every model
read as having chosen its stock bitmap skin (nonpareil.skinChoice.<id> = ''),
exactly the path a user's saved bitmap choice takes, unless the test sets a
choice itself. tools/test_web_default_skin.py tests the default itself.

    context.add_init_script(BITMAP_SKINS)
"""
BITMAP_SKINS = '''(() => {
  const get = Storage.prototype.getItem;
  Storage.prototype.getItem = function (key) {
    const value = get.call(this, key);
    return value === null && String(key).startsWith('nonpareil.skinChoice.') ? '' : value;
  };
})();'''
