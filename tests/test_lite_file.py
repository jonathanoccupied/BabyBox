"""Run after npm run build. No server and no network even for the first visit."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import lite_file


class PortableLite(unittest.TestCase):
    def test_never_inline_local_paths(self):
        for src in ('/assets/../../.env', '/assets/%2e%2e/secret', 'https://host/a.js',
                    '/assets/anything.js', '/assets/.png', '/assets/a.exe'):
            with self.assertRaises(ValueError):
                lite_file.asset(lite_file.SITE, src)

    def test_reject_unknown_bundle_shapes_and_linked_assets(self):
        with tempfile.TemporaryDirectory() as tmp:
            site = Path(tmp)
            assets = site / "assets"
            assets.mkdir()
            script = assets / 'index-X.js'
            script.write_text('</script>')
            html = site / 'index.html'
            html.write_text('<head></head>')
            with self.assertRaisesRegex(ValueError,'single script'):
                lite_file.page(site)
            html.write_text('<head><script type="module" crossorigin src="/assets/index-X.js"></script></head>')
            with self.assertRaisesRegex(ValueError,'Unescaped'):
                lite_file.page(site)
            (assets / 'cub-X.png').symlink_to(html)
            with self.assertRaisesRegex(ValueError,'outside'):
                lite_file.asset(site,'/assets/cub-X.png')

    def test_local_file_without_network(self):
        from playwright.sync_api import expect, sync_playwright
        with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
            page_path = Path(tmp) / 'BabyBox 亲子试玩.html'
            page_path.write_text(lite_file.page(lite_file.SITE),encoding='utf-8')
            chrome = Path('/Applications/Google Chrome.app/Contents/MacOS/Google Chrome')
            browser = pw.chromium.launch(executable_path=str(chrome) if chrome.exists() else None)
            ctx = browser.new_context(offline=True, has_touch=True, viewport={'width':390,'height':844})
            page = ctx.new_page()
            errors = []
            page.on('pageerror',lambda e: errors.append(str(e)))
            page.on('request',lambda r: errors.append(r.url) if r.url.startswith('http') else None)
            page.on('console',lambda m: errors.append(m.text) if m.type=='error' else None)
            page.goto(page_path.as_uri())
            expect(page.locator('#world')).to_be_visible()
            page.locator('#high').tap()
            expect(page.locator('#result')).to_contain_text('叮')
            page.locator('#story').tap()
            for choice in (1,0,1,0):
                page.locator('#options button').nth(choice).tap()
            expect(page.locator('#chapter')).to_have_text("5 / 5")
            expect(page.locator('#star-location')).to_have_attribute('data-place','nest')
            page.locator('#another-ending').tap()
            expect(page.locator('#star-location')).to_have_attribute('data-place','sky')
            page.locator('#restart-story').tap()
            expect(page.locator('#chapter')).to_have_text("1 / 5")
            page.locator('#read').click()
            expect(page.locator('#counts')).to_contain_text('3635')
            expect(page.locator('#cards strong').first).to_have_text('鱼')
            self.assertTrue(page.evaluate('Array.from(document.images).every(i=>i.naturalWidth>0)'))
            self.assertEqual(errors,[])
            browser.close()


if __name__ == '__main__':
    unittest.main()
