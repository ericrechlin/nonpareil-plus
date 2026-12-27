#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in browser checks for saved cards across tabs and package upgrades."""
import copy
import hashlib
import json
import xml.etree.ElementTree as ET

from test_web import face_key
from web_test_support import Checks, arguments, chromium, fetch, firefox, pin_test_listing, press_face_point, served


PAC = 'cards-hp65-ee1'
ROOT = '/cards/' + PAC + '/'


def open_cards(context, base):
    page = context.new_page()
    page.goto(base + '/index.html#65')
    page.wait_for_function("window.nonpareilTest?.currentModel === '65'")
    page.click('[data-tab="cards"]')
    page.evaluate('bundledLoad')
    page.evaluate('cardStoreQueue')
    return page


def seed_label(page, label):
    """Labels edited in an earlier version are kept in storage as overrides; the Card Library
    no longer edits them, so the test stores one as that version did."""
    card = page.evaluate("""([key, label]) => {
      const lib = cardLibraries.find(l => l.storageKey === key), card = lib.cards[0];
      lib.labelEdits = {...lib.labelEdits, [cardLabelKey(card.pac, card.id)]: [label, '', '', '', '']};
      persistCardLibraries([lib]);
      return card.id;
    }""", ['pac:' + PAC, label])
    page.evaluate('cardStoreQueue')
    return card


def card_label(page, card):
    return page.evaluate("""([key, id]) => cardLibraries.find(l => l.storageKey === key)
      .cards.find(c => c.id === id).labels[0]""", ['pac:' + PAC, card])


def serve_older(context, base, older, path, data):
    digest = hashlib.sha256(data).hexdigest()
    older['card_pacs']['collections'][0]['files'][path.rsplit('/', 1)[1]] = digest
    if 'web_assets' in older:
        listing = fetch(base + '/assets-' + older['web_assets'][:16] + '.txt')
        row = ('  ' + path.lstrip('/') + '\n').encode()
        assert listing.count(row) == 1
        start = listing.index(row) - 64
        listing = listing[:start] + digest.encode() + listing[start + 64:]
        older['web_assets'] = pin_test_listing(context, base, '/index.html', listing)
    context.route('**/models.json', lambda r: r.fulfill(json=older))
    context.route('**' + path + '*', lambda r: r.fulfill(body=data))


def serve_current(context, catalog):
    context.unroute_all(behavior='wait')
    context.route('**/models.json', lambda r: r.fulfill(json=catalog))


def added_card(check, context, base, catalog):
    # Start with one card, then serve the real two-card package at the same URL.
    older = copy.deepcopy(catalog)
    pac = older['card_pacs']['collections'][0]
    old_xml = ET.fromstring(fetch(base + ROOT + 'manifest.xml'))
    second = next(c for c in old_xml.findall('card') if c.findtext('file') == pac['cards'][-1]['file'])
    old_xml.remove(second)
    new_file = pac['cards'].pop()['file']
    pac['files'] = {k: v for k, v in pac['files'].items() if not k.startswith(new_file)}
    manifest = ET.tostring(old_xml, encoding='utf-8')
    serve_older(context, base, older, ROOT + 'manifest.xml', manifest)
    first = open_cards(context, base)
    assert first.locator('#library-list option').count() == len(pac['cards'])
    card = seed_label(first, 'My bench label')
    first.close()
    serve_current(context, catalog)
    fresh = open_cards(context, base)
    assert fresh.locator('#library-list option').count() == len(pac['cards']) + 1
    label = card_label(fresh, card)
    check('Adding a packaged card preserves saved labels on existing cards',
          label == 'My bench label', f'after upgrade label={label!r}')


def revised_card(check, context, base, catalog):
    # Two consistent package versions with identical card IDs and different program bytes.
    older = copy.deepcopy(catalog)
    pac = older['card_pacs']['collections'][0]
    name = pac['cards'][0]['file']
    revised = fetch(base + ROOT + name)
    prior = fetch(base + ROOT + pac['cards'][1]['file'])
    assert revised != prior
    serve_older(context, base, older, ROOT + name, prior)
    open_cards(context, base).close()
    serve_current(context, catalog)
    page = open_cards(context, base)
    staged = bytes(page.evaluate("""([key, name]) => {
      const lib = cardLibraries.find(l => l.storageKey === key);
      return Array.from(M.FS.readFile(lib.dir + '/' + name));
    }""", ['pac:' + PAC, name]))
    check('The next start picks up corrected program bytes of a bundled pac',
          staged == revised, f'{name}: staged previous version={staged == prior}, '
          f'staged installed version={staged == revised}')


def standard_revision(check, context, base, catalog):
    key = 'pac:cards-hp65-standard'
    root = '/cards/cards-hp65-standard/'
    older = copy.deepcopy(catalog)
    manifest = ET.fromstring(fetch(base + root + 'manifest.xml'))
    revisions = [('STD14A', 'STD 14A', 'STD 14B'), ('STD15A', 'STD 15A', 'STD 15B')]
    for card_id, old_name, new_name in revisions:
        name = manifest.find(f'card[id="{card_id}"]/name')
        assert name is not None and name.text == new_name, card_id
        name.text = old_name
    old_xml = ET.tostring(manifest, encoding='utf-8')
    serve_older(context, base, older, root + 'manifest.xml', old_xml)
    page = open_cards(context, base)
    states = page.evaluate("""([key, revisions]) => {
      const lib = cardLibraries.find(l => l.storageKey === key);
      lib.labelEdits = {...lib.labelEdits};
      const saved = revisions.map(([id, name]) => {
        const card = lib.cards.find(c => c.id === id);
        if (!card || card.name !== name) throw new Error('Missing old selection: ' + id);
        lib.labelEdits[cardLabelKey(card.pac, id)] = ['My ' + id, ...card.labels.slice(1)];
        activeCard = card;
        return new TextDecoder().decode(stateWithCardLibrary(new TextEncoder().encode('<state/>')));
      });
      activeCard = null;
      persistCardLibraries([lib]);
      return saved;
    }""", [key, revisions])
    page.evaluate('cardStoreQueue')
    page.close()
    serve_current(context, catalog)
    page = open_cards(context, base)
    restored = page.evaluate("""async states => {
      const cards = await Promise.all(states.map(xml => restoreStateCard(new TextEncoder().encode(xml))));
      return cards.map(c => c && [c.id, c.name, c.labels[0]]);
    }""", states)
    check('Old Standard Pac selections restore with the B names and edited labels',
          restored == [[card_id, new_name, 'My ' + card_id] for card_id, _, new_name in revisions],
          repr(restored))


def confirmed_write(check, name, browser, base, output):
    """A successful put can still be followed by an abort. Only completion counts."""
    context = browser.new_context(viewport={'width': 1400, 'height': 1100})
    context.add_init_script("""{
      const put = IDBObjectStore.prototype.put;
      window.receipts = [];
      IDBObjectStore.prototype.put = function (...args) {
        const request = put.apply(this, args);
        if (this.transaction.db.name === 'nonpareil-card-libraries') {
          request.addEventListener('success', () => {
            receipts.push(document.getElementById('card-out').textContent);
            if (window.abortCards) this.transaction.abort();
          });
        }
        return request;
      };
    }""")
    page = open_cards(context, base)
    message = page.locator('#card-out')
    check(f'{name}: bundled cards wait for commit', 'added' not in page.evaluate('receipts[0]')
          and 'added' in message.inner_text())
    page.fill('#library-search', 'STD08A')
    page.select_option('#library-list', page.locator('#library-list option').first.get_attribute('value'))
    page.click('#library-load')
    assert 'Loaded STD 08A' in message.inner_text()
    (x, y), (w, h) = face_key(base, '65', 1, 'switch')
    press_face_point(page, x / w, y / h, 60)
    page.wait_for_timeout(600)
    page.click('#card-blank')
    if message.inner_text() == 'Card removed.':
        page.click('#card-blank')
    assert 'Blank card inserted' in message.inner_text()
    page.wait_for_timeout(600)
    press_face_point(page, x / w, y / h, 60)
    page.wait_for_timeout(600)
    page.fill('#card-title', 'My saved card')
    page.evaluate('window.abortCards = true')
    page.click('#card-author')
    page.evaluate('cardStoreQueue')
    check(f'{name}: no early success for a snapshot', 'added' not in page.evaluate('receipts[1]'))
    check(f'{name}: aborted snapshot reports a storage error', 'not saved' in message.inner_text()
          or 'storage unavailable' in message.inner_text(),
          message.inner_text())
    message.scroll_into_view_if_needed()
    page.screenshot(path=str(output / f'card-save-failed-{name}.png'))
    with page.expect_download() as download:
        page.click('#library-export')
    # Give the import handler the exported bytes without opening a system file picker.
    page.evaluate("""async bytes => {
      const pick = pickFile;
      pickFile = async () => ({name: 'card.zip', data: Uint8Array.from(bytes)});
      try { await document.getElementById('library-import').onclick(); }
      finally { pickFile = pick; }
    }""", list(download.value.path().read_bytes()))
    page.evaluate('cardStoreQueue')
    check(f'{name}: failed ZIP import never reports success', 'imported' not in page.evaluate('receipts[2]')
          and 'not saved' in message.inner_text(), message.inner_text())
    page.evaluate('window.abortCards = false')
    page.click('#card-author')
    page.evaluate('cardStoreQueue')
    check(f'{name}: snapshot confirmed after commit', 'added' not in page.evaluate('receipts[3]')
          and 'Card snapshot added' in message.inner_text())
    page.reload()
    page.wait_for_function("window.nonpareilTest?.currentModel === '65'")
    check(f'{name}: only the confirmed snapshot survived reload',
          page.evaluate("cardLibraries.filter(l => l.storageKey.startsWith('import:')).map(l => l.source)")
          == ['user-created'])
    context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', chromium), ('firefox', firefox)):
            with launch() as browser:
                confirmed_write(check, name, browser, base, args.output)
    with served(args.url) as base, chromium() as browser:
        catalog = json.loads(fetch(base + '/models.json'))
        inventory = catalog['card_pacs']
        standard = copy.deepcopy(catalog)
        standard['card_pacs']['collections'] = [
            next(c for c in inventory['collections'] if c['id'] == 'cards-hp65-standard')]
        inventory['collections'] = [next(c for c in inventory['collections'] if c['id'] == PAC)]
        for scenario, fixture in ((added_card, catalog), (revised_card, catalog),
                                  (standard_revision, standard)):
            context = browser.new_context()
            scenario(check, context, base, fixture)
            context.close()
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
