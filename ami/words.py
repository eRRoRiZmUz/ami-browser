#!/usr/bin/env python3
"""Say the parts of the interface that people see most in Mongolian. Safe to run again.

Chromium has no Mongolian of its own, so the English source texts are replaced.
A text is found by its English words, whatever message it belongs to.

usage: words.py <chromium src>
"""
import re, sys
from pathlib import Path

app = Path(sys.argv[1]) / "chrome/app"
FILES = ["generated_resources.grd", "chromium_strings.grd", "settings_strings.grdp", "settings_chromium_strings.grdp",
         "bookmarks_strings.grdp", "extensions_strings.grdp", "profiles_strings.grdp", "password_manager_ui_strings.grdp",
         "shared_settings_strings.grdp", "../../components/history_strings.grdp",
         "../../components/history_clusters_strings.grdp", "../../components/page_info_strings.grdp",
         "../../components/privacy_sandbox_strings.grd", "../../components/bookmark_bar_strings.grdp"]
WORDS = {}
for line in (Path(__file__).with_name("words.txt")).read_text().splitlines():
    if line.strip():
        english, mongolian = line.split(" = ")
        assert english.lower() not in WORDS, line
        WORDS[english.lower()] = mongolian
MESSAGE = re.compile(r"(<message\b[^>]*>)(\s*)([^<]*?)(\s*)(</message>)")
used = set()


def say(match):
    text = " ".join(match[3].replace("&amp;", "").replace("&#x2019;", "’").split())
    dots = re.search(r"(\.\.\.|…)$", text)
    key = (text[:dots.start()] if dots else text).lower()
    if key not in WORDS:
        return match[0]
    used.add(key)
    return match[1] + match[2] + WORDS[key] + ("..." if dots else "") + match[4] + match[5]


# Texts with a link or a name inside: the words around it.
PARTS = {
    "password_manager_ui_strings.grdp": [
        ("Saved passwords will appear here. To import passwords to <ph", "Хадгалсан нууц үг энд харагдана. <ph"),
        ('</ph> for <ph name="USER_EMAIL"', '</ph> руу оруулах бүртгэл: <ph name="USER_EMAIL"'),
        ("</ph> on this device, <ph", "</ph> руу оруулах бол <ph"),
        ("</ph> select a CSV file.<ph", "</ph> CSV файл сонгоно уу.<ph")],
    "../../components/privacy_sandbox_strings.grd": [
        ("When you're in Incognito mode, sites can't use third-party cookies. If a site that relies on these cookies "
         "isn't working, you can ", "Нууцлалтай цонхонд сайтууд гуравдагч талын күүки ашиглаж чадахгүй. Сайт ажиллахгүй бол "),
        ("try giving that site temporary access to third-party cookies", "тэр сайтад түр зөвшөөрөл өгөөрэй")],
}

changed = 0
for name in FILES:
    path = app / name
    if path.exists():
        old = path.read_text()
        new = MESSAGE.sub(say, old)
        for english, mongolian in PARTS.get(name, []):
            new = new.replace(english, mongolian)
        if new != old:
            path.write_text(new)
            changed += 1
print(f"{len(used)} of {len(WORDS)} words used in {changed} files")
if changed:
    print("not found:", ", ".join(sorted(WORDS.keys() - used)) or "none")
