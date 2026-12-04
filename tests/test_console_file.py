"""Exercise the Connect button when the console is opened as a local file."""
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
        if 'data-chooser="requested"' not in run.stdout:
            raise AssertionError("Clicking Connect from file:// did not request a serial port")
        if "已取消选择串口。" not in run.stdout:
            raise AssertionError("Cancelling the chooser did not update the connection notice")


if __name__ == "__main__":
    main(sys.argv[1])
