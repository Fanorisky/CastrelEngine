# rook.json reference

Every project has a `rook.json`. A game needs only a name and an entry file, and everything else has a default.

```json
{
  "name": "demo",
  "version": "1.2.0",
  "entry": "src/main.rook",
  "dependencies": {
    "netplay": "github:Fanorisky/rook-netplay@^1.0.0"
  },
  "platforms": {
    "android": {
      "id": "com.example.demo",
      "label": "My Game",
      "versionCode": 3,
      "icon": "icon.png",
      "iconBackground": "#1a1a2e",
      "orientation": "landscape",
      "permissions": ["VIBRATE", "INTERNET"]
    },
    "web": { "title": "My Game", "icon": "icon.png" }
  }
}
```

## Project

| Field | Meaning | Default |
| --- | --- | --- |
| `name` | Letters, digits and underscores. It names the built files | Required |
| `entry` | The file with `fn main()` | Required |
| `version` | Three numbers, such as `1.2.0` | Needed for releases and packages |
| `type` | `"game"`, `"application"` or `"library"` | None |
| `rook` | Versions of Rook that can build the project, such as `">=0.3.0"` | Any |
| `dependencies` | [Packages](/guide/packages) by import name. `rook add` fills this in | None |
| `assets` | [Smaller sounds and pictures](/guide/desktop#smaller-files) in releases: `ogg`, `png`, `compress` and `keep` | Off |
| `platforms` | The settings below | None |

## Android

| Field | Meaning | Default |
| --- | --- | --- |
| `id` | Unique app ID. It can never change after publishing. Release builds need it | `org.castrel.NAME` |
| `label` | Name under the icon | Project name |
| `versionCode` | Whole number. Raise it for every update | 1 |
| `versionName` | Version shown to players | Project version |
| `icon` | Square PNG of 192 pixels or more, in the project folder | SDL logo |
| `iconBackground` | Color such as `"#1a1a2e"` behind the icon. Launchers then cut it into their own shape | None |
| `orientation` | `"landscape"`, `"portrait"` or `"any"` | `"landscape"` |
| `permissions` | See below | None |
| `abis` | Processor types: `"arm64-v8a"`, `"armeabi-v7a"`, `"x86_64"` | All in the runtime |
| `bridges` | [Java and Kotlin](/guide/android-java) classes by name | None |
| `dependencies` | Android libraries, such as `"com.example:ads:1.0.0"`. The build then uses Gradle | None |
| `meta` | Names and values for `<meta-data>` in the manifest | None |

| Permission | Needed for |
| --- | --- |
| `INTERNET` | `http`, `websocket` and `tcp` |
| `VIBRATE` | [`system.vibrate`](/guide/device#vibration) |

Touch, tilt, sound, gamepads and saved data need no permission.

## Web

| Field | Meaning | Default |
| --- | --- | --- |
| `title` | Name of the browser tab until the game opens its window | Project name |
| `icon` | PNG in the project folder | None |

Passwords and keys do not belong in this file. [Release builds](/guide/android-release) read them from environment variables.
