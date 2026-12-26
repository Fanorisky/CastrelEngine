# Several languages

The `locale` package keeps texts in one JSON file per language. It fills in names and numbers, knows the plural rules of each language and falls back when a text is missing.

```sh
rook add registry:locale@1.0.0
```

## The texts

Save one file per language in `assets`.

```json
{
  "menu": { "start": "Start", "greeting": "Hello, {name}!" },
  "coins": { "one": "{count} coin", "other": "{count} coins" }
}
```

```json
{
  "menu": { "start": "Mulai", "greeting": "Halo, {name}!" },
  "coins": { "other": "{count} koin" }
}
```

The first one is `en.json` and the second one `id.json`. Languages have different plural forms, and Indonesian needs only `other`. A language uses `zero`, `one`, `two`, `few`, `many` and `other` as it needs them.

## Use the player's language

`system.languages()` lists what the player prefers, best first. Take the first one that the game has, and let the player change it in the menu.

```rook ignore
import game
import game.assets as assets
import game.graphics as gfx
import game.save as save
import game.system as system
import game.text as fonts
import locale

class Menu extends App {
    var texts: locale.Catalog = locale.Catalog()
    var font: [fonts.Font] = []
    var prefs: [save.Preferences] = []

    override fn init() {
        for name in ["en", "id"] { this.texts.load(name, assets.readText(name + ".json")) }
        this.font = [fonts.load("DejaVuSans.ttf", 20)]
        this.prefs = [save.Preferences("market")]
        let wanted = [this.prefs[0].getString("language", "")]
        for name in system.languages() { wanted.push(name) }
        for name in wanted {
            if name != "" && this.texts.use(name) { return }
        }
        this.texts.use("en")
    }

    fn choose(language: String) {
        this.texts.use(language)
        this.prefs[0].setString("language", language)
        this.prefs[0].save()
    }

    override fn update(dt: Float) {
        if pressed("1") { this.choose("en") }
        if pressed("2") { this.choose("id") }
    }

    override fn draw() {
        clear(0x171633)
        let white = gfx.Color(0xffffff)
        this.font[0].draw(this.texts.text("menu.greeting", [("name", "Rani")]), 20, 40, white)
        this.font[0].draw(this.texts.plural("coins", 3), 20, 80, white)
    }
}

fn main() { run(Menu(), 320, 180, "Menu", 3) }
```

`use("id-ID")` finds `id-ID` or `id`, and returns `false` when the game has neither.

## Find missing texts

A text that the current language lacks comes from English, so players never see an empty button. A test tells you about it first.

```rook ignore
test "every language is complete" {
    window(64, 64, "Test", 1)
    let texts = locale.Catalog()
    for name in ["en", "id"] { texts.load(name, assets.readText(name + ".json")) }
    assert(texts.missing("id").length == 0, "id.json lacks a text")
}
```

## Leave room

- German and Finnish words can be twice as long as English ones. Give buttons a flexible width with a [layout](/guide/ui-layout), or wrap text with `drawBox`.
- The built-in `text` has only capital Latin letters. [Load a font](/guide/text) that has the letters of every language you offer.
- Never join a sentence from parts such as `"You have " + count`. The order of words differs, so use one text with `{count}`.
- Dates, music and pictures with words in them need a translation too.
