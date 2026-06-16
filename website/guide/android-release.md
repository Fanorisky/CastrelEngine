# Release on Google Play

You need a key of your own, a version number that grows, and one command.

## Create your key

Create it once and keep a copy in a safe place. Google Play accepts updates only when they are signed with the key you registered.

```sh
mkdir -p ~/keys
keytool -genkeypair -keystore ~/keys/demo.jks -alias demo \
  -keyalg RSA -keysize 4096 -validity 10000
```

## Build

Pass the key through environment variables. Passwords do not belong in `rook.json` or in Git.

```sh
export CASTREL_ANDROID_KEYSTORE=$HOME/keys/demo.jks
export CASTREL_ANDROID_KEY_ALIAS=demo
export CASTREL_ANDROID_KEYSTORE_PASSWORD=...
rook build demo --target android --release -o demo.aab
```

`demo.aab` is the bundle that Google Play expects. Without `-o demo.aab`, the same command writes an APK that you can install on any phone or offer on your own site.

If the password of the alias differs from the one of the file, set `CASTREL_ANDROID_KEY_PASSWORD` too. A release also needs its own [`id`](/guide/manifest#android), because the default one belongs to Castrel.

## Try the release first

```sh
rook run demo --target android --release
```

This installs the signed APK. Uninstall the test version before, because Android refuses to replace an app that has another key. That also deletes its saved data.

## Upload

1. Create the app in the [Play Console](https://play.google.com/console).
2. Accept **Play App Signing**. Google then signs what players receive, and your key only proves that an upload is from you.
3. Open **Testing**, create an internal test and upload `demo.aab`. You can install it from the store after a short while.
4. Fill in the store page, the content rating and the data safety form.
5. Move the same bundle to production when the test went well.

Phones download only the libraries for their own processor. The bundle is prepared for devices with 16 KB memory pages, which Google requires for new apps.

## Update

Raise `versionCode` in `rook.json` for every upload, even for one that you never publish. `version` is the text that players see.

```json
"version": "1.1.0",
"platforms": { "android": { "versionCode": 2 } }
```

Install the old version from the store and update it before you publish. [Saved data](/guide/save-data) stays, so make sure that the new version reads it.

## What the data safety form asks

A Castrel game collects nothing by itself, and has only the [permissions](/guide/manifest#android) that you list. Libraries that you add, such as ads, may collect data. Their documentation says what to declare.

Go through the [release checklist](/guide/checklist) before the last step.
