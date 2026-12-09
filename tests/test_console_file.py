"""Exercise the theme selector and Connect button from a local file."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main(browser):
    source = Path(__file__).resolve().parents[1] / "console" / "dist"
    with tempfile.TemporaryDirectory(prefix="sonaria-console-") as directory:
        site = Path(directory) / "dist"
        shutil.copytree(source, site)
        entry = site / "index.html"
        # Use the real entry point and browser file-origin rules. Only replace
        # the native chooser so this check also works without a USB device.
        probe = """<script>
          window.addEventListener('load', async () => {
            const theme = document.getElementById('theme');
            const selectTheme = value => {
              theme.value = value;
              theme.dispatchEvent(new Event('change', {bubbles:true}));
            };
            const scope = document.querySelector('.scope');
            if (!location.hash) {
              if (theme.value !== 'classic') throw new Error('Expected the classic default');
              const classic = getComputedStyle(scope).backgroundColor;
              selectTheme('apple');
              if (theme.selectedOptions[0].textContent !== '云白') throw new Error('Expected the renamed light theme');
              if (getComputedStyle(scope).backgroundColor === classic) throw new Error('Scope did not change');
              selectTheme('mocha');
              if (getComputedStyle(scope).colorScheme !== 'dark' ||
                  document.getElementById('signal').getContext('2d').strokeStyle !== '#94e2d5')
                throw new Error('Mocha colors did not reach the monitor');
              location.hash = 'history';
              location.reload();
              return;
            }
            if (theme.value !== 'mocha' || document.getElementById('history').hidden)
              throw new Error('Saved theme was not restored on the history page');
            selectTheme('classic');
            if (document.documentElement.dataset.theme !== 'classic') throw new Error('Classic was not restored');
            document.body.dataset.themeChecked = 'yes';
            document.getElementById('work-tab').click();
            navigator.serial.requestPort = async () => {
              document.body.dataset.chooser = 'requested';
              throw new DOMException('Cancelled', 'NotFoundError');
            };
            document.getElementById('connect').click();
          });
        </script>"""
        html = entry.read_text(encoding="utf-8")
        entry.write_text(html.replace("</body>", probe + "</body>"), encoding="utf-8")
        run = subprocess.run(
            [browser, "--headless", "--disable-gpu", "--disable-dev-shm-usage",
             "--no-first-run", f"--user-data-dir={directory}/profile",
             "--virtual-time-budget=1500", "--dump-dom", entry.as_uri()],
            check=True, capture_output=True, text=True, timeout=20,
        )
        if 'data-theme-checked="yes"' not in run.stdout:
            raise AssertionError("Theme switching or persistence failed")
        if 'data-chooser="requested"' not in run.stdout:
            raise AssertionError("Clicking Connect from file:// did not request a serial port")
        if "已取消选择串口。" not in run.stdout:
            raise AssertionError("Cancelling the chooser did not update the connection notice")


if __name__ == "__main__":
    main(sys.argv[1])
