# Ami Browser

[English](#english)

Mac-д зориулсан, орон зай бүр өөрийн таб, нэвтрэлттэй вэб браузер. Chromium дээр суурилсан, үнэгүй, нээлттэй эхтэй. Туршилтын хувилбар.

![Ami Browser-ийн цонх](docs/browser.jpg)

## Юу хийдэг вэ

- **Орон зай.** Гэр, ажлаа тусад нь байлгана. Орон зай бүр өөрийн таб, түүх, хавчуурга, нэвтрэлттэй. Доод талын мөрөөс солино, баруун товчоор устгана.
- **Google бүртгэл.** Орон зай бүрт өөр бүртгэлээр нэвтэрч болно. Нэвтэрмэгц нэр, зураг нь орон зай дээр гарна.
- **Зүүн талын таб.** Хаягийн мөр, таб, орон зай бүгд нэг талд байна.
- **Хуудсаа дагах өнгө.** Цонхны өнгө нээсэн хуудастай ижил болно.
- **Монгол цэс.** Гол цэс, тохиргоо монгол хэлтэй. Гүн тохиргооны зарим тайлбар англи хэвээр.

## Суулгах

[Сүүлийн хувилбараас](https://github.com/eRRoRiZmUz/ami-browser/releases/latest) `.dmg` файлыг татаж, Ami Browser-ийг Applications руу чирнэ. Apple silicon (M1 ба түүнээс хойших) Mac, macOS 13-аас дээш.

Апп Apple-аар баталгаажаагүй тул анх нээхэд macOS зөвшөөрөхгүй. System Settings, Privacy & Security хэсэгт орж Open Anyway дарна.

## Мэдэж байх зүйл

- Шинэчлэл автоматаар ирэхгүй. Шинэ хувилбарыг эндээс өөрөө татна.
- Netflix зэрэг хамгаалалттай видео тоглохгүй.
- Windows хувилбар хараахан байхгүй.
- Chrome Web Store-оос өргөтгөл суулгахыг хараахан шалгаагүй.
- Google-д нэвтэрсэн үед браузер нэр, зургийг тань Google-ээс асууна. Энэ мэдээлэл зөвхөн таны компьютерт хадгалагдана.

## Эх кодоос бүтээх

Xcode, 100 GB орчим сул зай, хэдэн цагийн хугацаа хэрэгтэй.

```sh
git clone --recurse-submodules https://github.com/eRRoRiZmUz/ami-browser.git
cd ami-browser
./ami-build.sh
python3.13 ami/apply.py build/src ami/icon.icns
ninja -C build/src/out/Default chrome
```

Ami-гийн өөрчлөлтүүд `ami/` хавтсанд бий: `ui.patch` нь Chromium-ийн файлуудын өөрчлөлт, `src/` нь шинэ файлууд, `words.txt` нь орчуулга.

## English

A web browser for the Mac in which every space has its own tabs and sign-ins. Built on Chromium, free and open source. This is a trial version.

- **Spaces.** Keep home and work apart. Each space has its own tabs, history, bookmarks and sign-ins.
- **Google accounts.** Sign in with a different account in every space. Its name and picture appear on the space.
- **Tabs on the side**, with the address bar and the spaces in the same place.
- **Colours that follow the page.**
- The main menus and settings are in Mongolian; some deeper settings are still in English.

Download the `.dmg` from the [latest release](https://github.com/eRRoRiZmUz/ami-browser/releases/latest). It needs a Mac with Apple silicon and macOS 13 or later. Apple has not notarized the app, so the first time go to System Settings, Privacy & Security and click Open Anyway.

There are no automatic updates, no Windows version yet, and protected video such as Netflix does not play. Installing extensions from the Chrome Web Store has not been tested. When you are signed in to Google, the browser asks Google for your name and picture and keeps them on your computer only.

To build it, use the commands above. You need Xcode, about 100 GB of free space and several hours. Ami's changes are in `ami/`.

## Лиценз, License

BSD 3-Clause, see [LICENSE](LICENSE). Based on [Chromium](https://www.chromium.org/) and [ungoogled-chromium-macos](https://github.com/ungoogled-software/ungoogled-chromium-macos). The licences of all parts are listed in the browser at `chrome://credits`. Ami Browser is not an official version of Chromium, ungoogled-chromium or Google Chrome.
