#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Browser acceptance for the HP-41 reader and one-way Program Library actions."""
import json
from pathlib import Path

from web_test_support import Checks, arguments, chromium, new_page, open_model, served

check = Checks()


def programs(page, every=False):
    return json.loads(page.evaluate("""every => {
      const m = window.nonpareilTest.module();
      return m.UTF8ToString(m._npw_program_library_json(+every));
    }""", every))["books"]


def choose(page, book_id, title, model, every=False):
    books = programs(page, every)
    book = next(i for i, row in enumerate(books) if row["id"] == book_id)
    page.select_option("#program-book", str(book))
    entry = next(row for row in books[book]["programs"]
                 if row["title"] == title and row["model"] == model)
    page.select_option("#program-entry", str(entry["index"]))
    # The button is painted with the list, before the translation.
    shown = page.evaluate("""() => { const b = document.querySelector('#program-library-load');
      return b.hidden ? 'hidden' : b.textContent; }""")
    assert shown == "Load into HP-41", shown
    page.wait_for_function("""() => programPreview ||
      document.querySelector('#program-details').textContent.includes('Could not prepare this listing')
    """)
    details = page.locator("#program-details").text_content()
    assert "Could not prepare this listing" not in details, details
    page.get_by_role("button", name="Load into HP-41", exact=True).wait_for()
    page.click("#program-library-load")
    page.locator("#confirm-dialog[open]").wait_for()
    return page.locator("#confirm-message").text_content()


def docs_menu(page):
    """Help > HP documentation's text, as the menu shows it."""
    page.click("#docs-button")
    page.locator("#docs-menu").wait_for()
    shown = page.locator("#docs-menu").text_content()
    page.keyboard.press("Escape")
    return shown


def main():
    args = arguments(__doc__, output=Path("build/hp41-card-web-test"))
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        missing = []

        def record_missing(response):
            if response.status == 404:
                missing.append(response.url)

        page.on("response", record_missing)
        open_model(page, "41cx")
        page.click('[data-tab="stack"]')
        page.locator("#program-book option").first.wait_for(state="attached")
        page.wait_for_function("""() => {
          const m = window.nonpareilTest.module();
          const books = JSON.parse(m.UTF8ToString(m._npw_program_library_json(0))).books;
          return books.length && books[0].programs[0].room >= 0;
        }""")
        check("HP-41 listings by default", all(p["format"] == "hp41"
              for b in programs(page) for p in b["programs"]))
        check("data controls hidden without reader", page.locator("#hp41-data-tracks").is_hidden())
        page.check("#program-all-models")
        page.wait_for_function("document.querySelector('#program-book').options.length > 40")
        preview = choose(page, "hp25-applications", "Quadratic Equation", "25", True)
        check("bridge action previews name and storage", 'XEQ "LIB' in preview and "SIZE" in preview, preview)
        page.click("#confirm-cancel")
        choose(page, "hp25-applications", "Quadratic Equation", "25", True)
        page.click("#program-import")
        page.wait_for_function("document.querySelector('#program-library-out').textContent.includes('XEQ')")
        check("one-way program appended", 'XEQ "LIB' in page.locator("#program-library-out").text_content())
        page.uncheck("#program-all-models")

        check("Help lists the 41CX's manual, not the reader's", "HP-41CX Owner's Manual" in docs_menu(page) and
              "82104A" not in docs_menu(page))
        page.select_option("#module-select", "CARD-RDR.MOD")
        page.select_option("#module-port", "4")
        page.click("#module-load")
        # The Card Library's button comes with the reader, once its module is fetched.
        page.locator('#tabs button[data-tab="cards"]').wait_for()
        page.locator("#hp41-data-tracks").wait_for()
        check("Help lists the installed card reader's manual", "82104A" in docs_menu(page))
        page.wait_for_function("document.querySelector('#program-book').options.length > 40")
        result_panel = page.locator("#program-library-out")
        for model in ("67", "97"):
            preview = choose(page, "ul6797/space", "Kepler's Equation", model)
            check(f"HP-{model} reader action provides track/register preview", "82104A" in preview and
                  "2 card tracks" in preview and "R20" in preview, preview)
            page.screenshot(path=args.output / f"hp{model}-reader-preview.png")
            previous = result_panel.text_content()
            page.click("#program-import")
            page.wait_for_function("""previous => {
              const result = document.querySelector('#program-library-out').textContent;
              return result !== previous && !result.startsWith('Keying in ');
            }""", arg=previous)
            result = result_panel.text_content()
            check(f"HP-{model} reader program appended", 'Translated with the 82104A.' in result and
                  'XEQ "CRD' in result, result)
        page.click("#hp41-data-write")
        check("blank track needs a write prompt", "WDTA prompt" in page.locator("#files-out").text_content())

        page.click('[data-tab="cards"]')
        check("ACT recording controls hidden", page.locator("#act-card-controls").is_hidden())
        page.fill("#library-search", "Moving Average")
        page.wait_for_function("""Array.from(document.querySelector('#library-list').options)
          .some(option => option.textContent.includes('manual Rev D, side 1/2'))""", timeout=120000)
        card = page.locator("#library-list option").filter(has_text="manual Rev D, side 1/2").first
        page.select_option("#library-list", card.get_attribute("value"))
        page.click("#library-load")
        page.locator("#confirm-hp41-card").wait_for()
        check("application card previews both tracks", "2 tracks" in page.locator("#confirm-message").text_content())
        page.click("#confirm-hp41-card")
        check("application card reads both tracks", "2 tracks" in page.locator("#card-out").text_content())
        page.screenshot(path=args.output / "application-card-read.png")

        page.click('[data-tab="stack"]')
        page.select_option("#module-port", "4")
        page.click("#module-remove")
        page.click("#confirm-module")
        page.locator("#hp41-data-tracks").wait_for(state="hidden")
        check("removal refreshes filters", all(p["format"] == "hp41"
              for b in programs(page) for p in b["programs"]))
        check("no missing assets while using the reader", not missing, missing)
    return check.finish()


if __name__ == "__main__":
    raise SystemExit(main())
