#!/usr/bin/env python3
"""Turn the Chromium source into Ami Browser: name, icon, side tabs. Safe to run again.

usage: apply.py <chromium src> <icon.icns>
"""
import json, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

src, icns = Path(sys.argv[1]), Path(sys.argv[2])


def edit(file, old, new):
    """Replace old with new exactly once; nothing to do if new is already there."""
    path = src / file
    text = path.read_text()
    if new in text:
        return
    assert text.count(old) == 1, f"{file}: expected one {old!r}, found {text.count(old)}"
    path.write_text(text.replace(old, new))


BRANDING = "chrome/app/theme/chromium/BRANDING"
for key, value in {
    "COMPANY_FULLNAME": "Ami Browser authors",
    "COMPANY_SHORTNAME": "Ami Browser authors",
    "PRODUCT_FULLNAME": "Ami Browser",
    "PRODUCT_SHORTNAME": "Ami Browser",
    "PRODUCT_INSTALLER_FULLNAME": "Ami Browser Installer",
    "PRODUCT_INSTALLER_SHORTNAME": "Ami Browser Installer",
    "MAC_BUNDLE_ID": "mn.ami.browser.chromium",
}.items():
    path = src / BRANDING
    text, n = re.subn(rf"^{key}=.*$", f"{key}={value}", path.read_text(), flags=re.M)
    assert n == 1, key
    path.write_text(text)

# Its own data folder and Keychain entry: "Ami Browser" belongs to the 0.1 version.
edit("chrome/common/chrome_paths_mac.mm", 'product_dir_name = "Chromium";', 'product_dir_name = "Ami";')
edit("components/os_crypt/common/keychain_password_mac.mm",
     'kDefaultServiceName[] = "Chromium Safe Storage"', 'kDefaultServiceName[] = "Ami Safe Storage"')

grd = src / "chrome/app/chromium_strings.grd"
text = grd.read_text()
for name in ("IDS_PRODUCT_NAME", "IDS_SHORT_PRODUCT_NAME"):
    text, n = re.subn(rf'(<message name="{name}"[^>]*>\s*)(?:Chromium|Ami Browser)(\s*</message>)', r"\g<1>Ami Browser\2", text)
    assert n == 1, name
for name in ("IDS_APP_MENU_PRODUCT_NAME", "IDS_HELPER_NAME", "IDS_SHORT_HELPER_NAME"):
    text, n = re.subn(rf'(<message name="{name}"[^>]*>\s*)(?:Chromium|Ami Browser)(?=\s)', r"\g<1>Ami Browser", text)
    assert n == 1, name
grd.write_text(text)

# Tabs at the side from the first start; people can still change it in the settings.
edit("chrome/browser/ui/tabs/tab_strip_prefs.cc",
     "RegisterBooleanPref(prefs::kVerticalTabsEnabled, false)",
     "RegisterBooleanPref(prefs::kVerticalTabsEnabled, true)")

# The window: side panel, spaces, colours. ui.patch changes files, src/ has the new ones.
here = Path(__file__).resolve().parent
shutil.copytree(here / "src", src, dirs_exist_ok=True)
patch = ["git", "apply", "-p1", "--whitespace=nowarn"]
# Inside this repository git would skip the files of build/ without a word.
os.environ["GIT_CEILING_DIRECTORIES"] = str(src.resolve().parent)
if subprocess.run([*patch, "--check", "--reverse", here / "ui.patch"], cwd=src, capture_output=True).returncode:
    subprocess.run([*patch, here / "ui.patch"], cwd=src, check=True)

# The mark next to "About" in the settings: the letter of Ami.
LETTER = ('<g id="chrome-product" viewBox="0 0 24 24"><path d="M10.6 4h2.8L20 20h-3l-1.5-4h-7L7 20H4L10.6 4Z'
          'm-1 9.4h4.8L12 7.2Z"></path></g>')
icons = src / "chrome/browser/resources/settings/icons.html.ts"
text, n = re.subn(r'<g id="chrome-product"[^>]*>.*?</g>', LETTER, icons.read_text(), flags=re.S)
assert n, "settings icons"
icons.write_text(text)

theme = src / "chrome/app/theme/chromium"
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    subprocess.run(["iconutil", "-c", "iconset", icns, "-o", tmp / "a.iconset"], check=True)
    big = max((tmp / "a.iconset").glob("*.png"), key=lambda p: p.stat().st_size)

    def png(size, out):
        subprocess.run(["sips", "-z", str(size), str(size), big, "--out", out], check=True, stdout=subprocess.DEVNULL)

    for size in (16, 24, 48, 64, 128, 256):
        png(size, theme / f"product_logo_{size}.png")
    for percent, scale in ((100, 1), (200, 2)):
        for size in (16, 32):
            png(size * scale, src / f"chrome/app/theme/default_{percent}_percent/chromium/product_logo_{size}.png")
    for logo in (theme / "product_logo.svg", src / "ui/webui/resources/images/chrome_logo_dark.svg"):
        shutil.copy(icns.with_suffix(".svg"), logo)
    shutil.copy(icns, theme / "mac/app.icns")

    # macOS takes the icon from Assets.car first, app.icns is only for older systems.
    icon = tmp / "Assets.xcassets/AppIcon.appiconset"
    icon.mkdir(parents=True)
    images = []
    for points in (16, 32, 128, 256, 512):
        for scale in (1, 2):
            name = f"{points}@{scale}.png"
            png(points * scale, icon / name)
            images.append({"filename": name, "idiom": "mac", "scale": f"{scale}x", "size": f"{points}x{points}"})
    info = {"info": {"author": "xcode", "version": 1}}
    (icon / "Contents.json").write_text(json.dumps({"images": images, **info}))
    (icon.parent / "Contents.json").write_text(json.dumps(info))
    (tmp / "out").mkdir()
    subprocess.run(["xcrun", "actool", "--compile", tmp / "out", "--app-icon", "AppIcon", "--platform", "macosx",
                    "--minimum-deployment-target", "12.0", "--output-partial-info-plist", tmp / "p.plist",
                    icon.parent], check=True, stdout=subprocess.DEVNULL)
    shutil.copy(tmp / "out/Assets.car", theme / "mac/Assets.car")
subprocess.run([sys.executable, here / "words.py", src], check=True)
print("Ami changes are in", src)
