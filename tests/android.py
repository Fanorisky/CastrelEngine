"""Test the Android platform tool with stand-ins for the Android SDK, the JDK and adb."""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

tool = Path(sys.argv[1])
PNG = b"\x89PNG\r\n\x1a\nicon"

CLANG = '''
import os, pathlib, sys
args = sys.argv[1:]
source = args[args.index("-c") + 1] if "-c" in args else ""
if source and "broken" in pathlib.Path(source).read_text(): sys.exit("game.c:1: error: broken")
pathlib.Path(args[args.index("-o") + 1]).write_text("code")
open(os.environ["FAKE_LOG"], "a").write(" ".join(args) + "\\n")
'''
SHADER = "shader Look { fragment fn main(input: SpriteInput) -> Vec4 { return input.color } }"

AAPT2 = '''
import pathlib, shutil, sys, zipfile
args = sys.argv[1:]
out = args[args.index("-o") + 1]
if args[0] == "compile":
    root = pathlib.Path(args[args.index("--dir") + 1])
    with zipfile.ZipFile(out, "w") as z:
        for p in sorted(root.rglob("*")):
            if p.is_file(): z.write(p, p.relative_to(root.parent))
elif "--proto-format" in args:
    zipfile.ZipFile(args[-1]).extractall(out)
    shutil.copy(args[args.index("--manifest") + 1], out)
    pathlib.Path(out, "resources.pb").write_text("table")
else:
    shutil.copy(args[-1], out)
    with zipfile.ZipFile(out, "a") as z:
        z.write(args[args.index("--manifest") + 1], "AndroidManifest.xml")
        z.writestr("link.txt", "\\n".join(args))
'''
JAR = '''
import pathlib, sys, zipfile
args = sys.argv[1:]
if args == ["--version"]: sys.exit(print("jar 21"))
root = pathlib.Path(args[args.index("-C") + 1])
kind = zipfile.ZIP_STORED if "--no-compress" in args else zipfile.ZIP_DEFLATED
with zipfile.ZipFile(args[args.index("--file") + 1], "a", kind) as z:
    for p in sorted((root / args[-1]).rglob("*")):
        if p.is_file(): z.write(p, p.relative_to(root))
'''
JAVA = '''
import os, pathlib, shutil, sys, zipfile
args = sys.argv[1:]
if args == ["-version"]: sys.exit(print('openjdk version "%s"' % os.environ.get("FAKE_JAVA", "21.0.1"), file=sys.stderr))
if args[0].endswith("Pack.java"):
    root = pathlib.Path(args[1])
    with zipfile.ZipFile(args[2], "w") as z:
        for p in root.rglob("*"):
            if p.is_file(): z.write(p, p.relative_to(root))
    sys.exit()
if "com.android.tools.r8.D8" in args:
    out = pathlib.Path(args[args.index("--output") + 1])
    (out / "classes.dex").write_text("dex")
    (out / "classes2.dex").write_text("dex")
elif args[2] == "org.gradle.wrapper.GradleWrapperMain":
    root = pathlib.Path(args[args.index("--project-dir") + 1])
    if os.environ.get("FAKE_GRADLE"): sys.exit(os.environ["FAKE_GRADLE"])
    kind, ending = {"assembleDebug": ("apk/debug/app-debug", ".apk"),
                    "bundleRelease": ("bundle/release/app-release", ".aab")}[args[-1]]
    out = root / ("app/build/outputs/" + kind + ending)
    out.parent.mkdir(parents=True)
    with zipfile.ZipFile(out, "w") as z:
        for p in root.rglob("*"):
            if p.is_file() and p != out: z.write(p, p.relative_to(root))
else:
    shutil.copy(args[-1], args[args.index("--out") + 1])
open(os.environ["FAKE_LOG"], "a").write(" ".join(args) + "\\n")
'''
JAVAC = '''
import pathlib, sys
args = sys.argv[1:]
out = pathlib.Path(args[args.index("-d") + 1])
for line in pathlib.Path(args[-1][1:]).read_text().splitlines():
    source = pathlib.Path(line.strip('"'))
    if "broken" in source.read_text(): sys.exit(f"{source.name}:1: error: broken")
    target = out / source.as_posix().split("/android/java/")[1].replace(".java", ".class")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text("class")
'''
JARSIGNER = '''
import os, shutil, sys
args = sys.argv[1:]
shutil.copy(args[-2], args[args.index("-signedjar") + 1])
open(os.environ["FAKE_LOG"], "a").write(" ".join(args) + "\\n")
'''
ZIPALIGN = '''
import shutil, sys
shutil.copy(sys.argv[-2], sys.argv[-1])
'''
KEYTOOL = '''
import pathlib, sys
pathlib.Path(sys.argv[sys.argv.index("-keystore") + 1]).write_text("key")
'''
ADB = '''
import os, sys, time, zipfile
args = sys.argv[1:]
if args == ["version"]: sys.exit(print("adb 1"))
if args == ["devices"]:
    print("List of devices attached")
    for item in filter(None, os.environ.get("FAKE_DEVICES", "").split(";")): print(item.replace("=", "\\t"))
    sys.exit()
open(os.environ["FAKE_LOG"], "a").write(" ".join(args) + "\\n")
args = args[2:]
if args[0] == "install" and os.environ.get("FAKE_INSTALL"):
    sys.exit(os.environ["FAKE_INSTALL"])
if args[0] == "install":
    with zipfile.ZipFile(args[-1]) as apk:
        abis = sorted({n.split("/")[1] for n in apk.namelist() if n.startswith("lib/")})
    open(os.environ["FAKE_LOG"], "a").write(f"lib {abis}\\n")
if args[0] == "push":
    open(os.environ["FAKE_LOG"], "a").write("pushed " + open(args[1]).read(40) + "\\n")
if args[:2] == ["shell", "getprop"]: print("x86_64,arm64-v8a")
if args[:2] == ["shell", "setprop"]: open(os.environ["FAKE_LOG"] + ".test", "w").write(args[3])
if args[:2] == ["shell", "run-as"] and "cat" in args:
    outcomes = os.environ["FAKE_TESTS"].split(";")
    outcome = outcomes[int(open(os.environ["FAKE_LOG"] + ".test").read())]
    if outcome == "crash": sys.exit(1)
    print("done\\n" + outcome)
if args[:2] == ["shell", "pidof"]:
    path = os.environ["FAKE_LOG"] + ".pid"
    count = int(open(path).read()) if os.path.exists(path) else 0
    open(path, "w").write(str(count + 1))
    print("" if count in (0, int(os.environ.get("FAKE_GAP", 0))) or count > int(os.environ.get("FAKE_PIDS", 2)) else "42")
if args[0] == "logcat":
    print("I Castrel: hello from the game", flush=True)
    time.sleep(30)
'''


def unpack(data):
    assert data[:4] == b"CSTL"
    offset = 8 + int.from_bytes(data[4:8], "little")
    files = {}
    for name, size, _ in json.loads(data[8:offset]):
        files[name] = data[offset:offset + size]
        offset += size
    return files


def script(path, body):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f"#!{sys.executable}\n{body}")
    path.chmod(0o755)


def main(root):
    sdk, jdk, runtime, home = (root / name for name in ("sdk", "jdk", "runtime", "home"))
    for name, body in (("aapt2", AAPT2), ("zipalign", ZIPALIGN), ("lib/apksigner.jar", "")):
        script(sdk / "build-tools/36.0.0" / name, body)
    script(sdk / "build-tools/37.0.0-rc1/aapt2", "")
    script(sdk / "platforms/android-36/android.jar", "")
    script(sdk / "platforms/android-37.0/android.jar", "")
    script(sdk / "platform-tools/adb", ADB)
    for name, body in (("java", JAVA), ("jar", JAR), ("javac", JAVAC), ("keytool", KEYTOOL),
                       ("jarsigner", JARSIGNER)):
        script(jdk / "bin" / name, body)
    for name in ("clang", "clang++"):
        script(sdk / "ndk/30.0.1/toolchains/llvm/prebuilt/host/bin" / name, CLANG)
    for abi in ("arm64-v8a", "x86_64"):
        for name in ("libSDL3.so", "libmain.so"):
            script(runtime / "lib" / abi / name, "")
    for name in ("classes.dex", "classes.jar", "include/rook/castle.h",
                 "gradle/build.gradle", "gradle/app.gradle",
                 "gradle/gradle/wrapper/gradle-wrapper.jar", "licenses/SDL3.txt", "res/mipmap-hdpi/ic_launcher.png",
                 "res/values/styles.xml"):
        script(runtime / name, "")
    repo = Path(__file__).resolve().parents[1]
    (runtime / "AndroidManifest.xml").write_text(
        (repo / "android/project/app/src/main/AndroidManifest.xml").read_text())
    version = next(line.split()[2] for line in (repo / "CMakeLists.txt").read_text().splitlines()
                   if line.startswith("project(CastrelEngine"))
    description = json.dumps({"castrel": version, "abis": ["arm64-v8a", "x86_64"]})
    script(runtime / "lib/armeabi-v7a/libmain.so", "")  # left by an older SDK
    (runtime / "runtime.json").write_text(description)
    game = root / "game folder"
    (game / "assets/art").mkdir(parents=True)
    (game / "assets/art/hero.png").write_text("hero")
    (game / "assets/look.rksl").write_text(SHADER)
    (game / "assets/link").symlink_to(root)
    (game / "icon.png").write_bytes(PNG)
    log = root / "log"
    base = {key: value for key, value in os.environ.items()
            if not key.startswith(("ANDROID_", "CASTREL_ANDROID", "FAKE_"))}
    base |= {"ANDROID_HOME": str(sdk), "JAVA_HOME": str(jdk), "HOME": str(home),
             "CASTREL_ANDROID_RUNTIME": str(runtime), "FAKE_LOG": str(log)}

    def run(command, config=None, code=0, args=(), env=None, files=None, **project):
        log.unlink(missing_ok=True)
        log.with_suffix(".pid").unlink(missing_ok=True)
        stage = Path(tempfile.mkdtemp(dir=root))
        (stage / "game.rbc").write_text("bytecode")
        for name, data in (files or {}).items():
            (stage / name).parent.mkdir(parents=True, exist_ok=True)
            (stage / name).write_text(data)
        (stage / "project.json").write_text(json.dumps({
            "format": 1, "rook": "0.2.1", "name": "demo", "version": "", "root": str(game),
            "assets": str(game / "assets"), "output": "", "release": False, "plugins": [],
            "config": config or {}} | project))
        call = [tool, command] + ([] if command == "doctor" else [stage, *args])
        result = subprocess.run(call, capture_output=True, text=True, env=base | (env or {}),
                                timeout=60)
        assert result.returncode == code, (result.returncode, result.stdout, result.stderr)
        return result.stdout + result.stderr

    assert "Ready to build" in run("doctor")
    text = run("doctor", code=1, env={"ANDROID_HOME": "", "FAKE_JAVA": "1.8.0"})
    assert "MISSING  Android SDK" in text and "platforms;android-36" in text
    everything = 'sdkmanager "build-tools;36.0.0" "platforms;android-36" "platform-tools"'
    assert everything in run("doctor", code=1, env={"ANDROID_HOME": str(home), "PATH": ""})
    assert "Java 1," in run("doctor", code=1, env={"FAKE_JAVA": "1.8.0"})
    (runtime / "runtime.json").write_text('{"castrel": "0.1.0"}')
    assert "it is for Castrel 0.1.0" in run("build", code=1)
    (runtime / "runtime.json").write_text(description)

    # Defaults.
    assert run("build").strip() == str(game / "out/demo.apk")
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        names = set(apk.namelist())
        assert "assets/castrel/debug.txt" in names
        assert {"classes.dex", "assets/castrel/game.rbc", "assets/castrel/game.pak",
                "lib/arm64-v8a/libmain.so", "lib/x86_64/libSDL3.so",
                "assets/licenses/SDL3.txt", "res/mipmap-hdpi/ic_launcher.png"} <= names
        assert apk.getinfo("assets/castrel/game.pak").compress_type == zipfile.ZIP_STORED
        packed = unpack(apk.read("assets/castrel/game.pak"))
        assert packed.keys() == {"assets/art/hero.png", "assets/look.rksl"}
        assert packed["assets/art/hero.png"] == b"hero"
        assert json.loads(packed["assets/look.rksl"])["name"] == "Look"
        assert apk.getinfo("lib/arm64-v8a/libmain.so").compress_type == zipfile.ZIP_STORED
        assert b'package="org.castrel.demo"' in apk.read("AndroidManifest.xml")
        assert b"--debug-mode" in apk.read("link.txt")
    assert (home / ".android/debug.keystore").exists()

    # The compiler for an editor.
    assert "this SDK has no compiler" in run("build", {"compiler": True}, code=1)
    script(runtime / "rook/share/rook/game.rk", "fn main() {}")
    for abi in ("arm64-v8a", "x86_64"):
        script(runtime / "tools" / abi / "librook.so", "")
    run("build", {"compiler": True})
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        assert {"lib/arm64-v8a/librook.so", "lib/x86_64/librook.so"} <= set(apk.namelist())
        assert unpack(apk.read("assets/castrel/rook.pak"))["assets/share/rook/game.rk"].endswith(b"fn main() {}")
        assert b'extractNativeLibs="true"' in apk.read("AndroidManifest.xml")
    run("build")
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        assert not [name for name in apk.namelist() if "rook" in name]

    # Every setting.
    config = {"id": "com.example.demo", "label": "Tom & Jerry's", "versionName": "2.0",
              "versionCode": 7, "orientation": "portrait", "icon": "icon.png",
              "permissions": ["INTERNET", "WRITE_EXTERNAL_STORAGE", "com.example.CUSTOM"], "abis": ["arm64-v8a"]}
    release = {"CASTREL_ANDROID_KEYSTORE": str(root / "my.keystore"),
               "CASTREL_ANDROID_KEYSTORE_PASSWORD": "s3cret", "CASTREL_ANDROID_KEY_ALIAS": "me"}
    assert "keystore not found" in run("build", config, code=1, env=release, release=True)
    (root / "my.keystore").write_text("key")
    output = root / "new/out.apk"
    sound = game / "assets/beep.wav"
    sound.write_bytes(struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 20036, b"WAVE", b"fmt ", 16, 1, 1, 22050, 44100,
                           2, 16, b"data", 20000) + bytes(20000))
    packing = {"packing": {"ogg": True}}
    assert "Largest files" not in run("build", **packing)
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        assert unpack(apk.read("assets/castrel/game.pak"))["assets/beep.wav"] == sound.read_bytes()
    report = run("build", config, env=release, release=True, output=str(output), **packing)
    assert "Largest files" in report, report
    sound.unlink()
    signing = log.read_text()
    assert "s3cret" not in signing and "env:CASTREL_ANDROID_KEYSTORE_PASSWORD" in signing
    with zipfile.ZipFile(output) as apk:
        manifest = apk.read("AndroidManifest.xml").decode()
        assert 'package="com.example.demo"' in manifest and "sensorPortrait" in manifest
        assert "android.permission.INTERNET" in manifest and "com.example.CUSTOM" in manifest
        assert 'requestLegacyExternalStorage="true"' in manifest
        assert "Tom &amp; Jerry\\'s" in apk.read("res/values/strings.xml").decode()
        assert apk.read("res/mipmap-xxxhdpi/ic_launcher.png") == PNG
        assert "res/mipmap-hdpi/ic_launcher.png" not in apk.namelist()
        assert "assets/castrel/debug.txt" not in apk.namelist()
        assert not any(name.startswith("lib/x86_64") for name in apk.namelist())
        assert b"--debug-mode" not in apk.read("link.txt")
        assert unpack(apk.read("assets/castrel/game.pak"))["assets/beep.wav"].startswith(b"OggS")
        assert apk.read("assets/castrel/orientation.txt") == b"portrait"

    # A bundle for the store.
    store = {"id": "com.example.demo", "icon": "icon.png", "iconBackground": "#1a1A2e",
             "abis": ["arm64-v8a"], "meta": {"com.example.ID": 'a"b', "com.example.on": True}}
    output = root / "new/out.aab"
    run("build", store, env=release, release=True, output=str(output))
    signing = log.read_text()
    assert "s3cret" not in signing
    assert "-storepass:env CASTREL_ANDROID_KEYSTORE_PASSWORD" in signing
    with zipfile.ZipFile(output) as bundle:
        assert {"base/dex/classes.dex", "base/lib/arm64-v8a/libmain.so", "base/resources.pb",
                "base/assets/castrel/game.rbc", "base/assets/castrel/game.pak", "base/res/mipmap-anydpi-v26/ic_launcher.xml",
                "base/assets/licenses/SDL3.txt"} <= set(bundle.namelist())
        manifest = bundle.read("base/manifest/AndroidManifest.xml").decode()
        assert 'android:name="com.example.ID" android:value="a\\&quot;b" />' in manifest
        assert 'android:name="com.example.on" android:value="true" />' in manifest
        # These bytes match the ones that bundletool 1.18.2 writes.
        assert bundle.read("BundleConfig.pb") == (
            b"\n\x08\x12\x061.18.2\x12\x06\x12\x04\x08\x01\x10\x02\x1a\x08\n\x06**.pak")
        assert bundle.read("base/native.pb") == (
            b"\n\x15\n\rlib/arm64-v8a\x12\x04\n\x02\x08\x03")
    assert "needs --release" in run("build", store, code=1, output=str(output))

    # Java and libraries go straight into the package.
    bridged = {"id": "com.example.demo", "bridges": {"ads": "com.example.demo.Ads"}}
    assert "android/java/com/example/demo/Ads.java" in run("build", bridged, code=1)
    java = game / "android/java/com/example/demo/Ads.java"
    java.parent.mkdir(parents=True)
    java.write_text("broken")
    assert "Ads.java:1: error" in run("build", bridged, code=1)
    java.write_text("class Ads")
    (game / "android/libs").mkdir()
    (game / "android/libs/extra.jar").write_text("jar")
    run("build", bridged)
    assert "libs/extra.jar" in log.read_text()
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        assert {"classes.dex", "classes2.dex", "classes3.dex"} <= set(apk.namelist())
        manifest = apk.read("AndroidManifest.xml").decode()
        assert "org.castrel.CastrelActivity" in manifest and "SDLActivity" not in manifest
        assert 'name="org.castrel.bridge.ads" android:value="com.example.demo.Ads"' in manifest
    run("run", bridged, env={"FAKE_DEVICES": "one=device"})
    assert "am start -n com.example.demo/org.castrel.CastrelActivity" in log.read_text()

    # Changed files reach the running game.
    log.unlink()
    log.with_suffix(".pid").unlink()
    stage = Path(tempfile.mkdtemp(dir=root))
    (stage / "game.rbc").write_text("bytecode")
    project = {"format": 1, "name": "demo", "version": "", "root": str(game), "plugins": [],
               "assets": str(game / "assets"), "output": "", "release": False, "watch": True,
               "config": {}}
    (stage / "project.json").write_text(json.dumps(project))
    process = subprocess.Popen([tool, "run", stage], stdout=subprocess.PIPE, text=True,
                               stderr=subprocess.STDOUT,
                               env=base | {"FAKE_DEVICES": "one=device", "FAKE_PIDS": "9", "FAKE_GAP": "2"})
    seen = []
    for line in process.stdout:
        seen.append(line)
        if "Watching for changes" in line:
            (game / "assets/art/it's.png").write_text("new")
            (game / "assets/look.rksl").write_text(SHADER.replace("input.color", "input.color * 0.5"))
            (stage / "part").write_text("bytecode 2")
            (stage / "part").rename(stage / "update.rbc")
    assert process.wait(30) == 0, seen
    seen = "".join(seen)
    assert "Sent the changed code" in seen and "Sent art/it's.png" in seen, seen
    assert "Sent look.rksl" in seen and "The game was closed" in seen
    calls = log.read_text()
    assert "run-as org.castrel.demo rm -f files/castrel-app/update.rbc" in calls
    assert "'files/castrel-app/assets/art/it'\\''s.png'" in calls
    assert "pushed bytecode 2" in calls and "pushed {" in calls, calls
    (game / "assets/art/it's.png").unlink()
    assert "leave out --release" in run("run", {"id": "com.example.demo"}, code=1, release=True,
                                        watch=True, env={"FAKE_DEVICES": "one=device"} | release)

    # Kotlin and dependencies need Gradle, with the finished libraries.
    kotlin = bridged | {"dependencies": ["com.example:ads:1.0"], "abis": ["arm64-v8a"]}
    (game / "android/kotlin").mkdir()
    (game / "android/kotlin/More.kt").write_text("class More")
    (game / "android/AndroidManifest.xml").write_text("<manifest />")
    exported = root / "studio project"
    assert run("build", kotlin, args=["--project", exported]).strip() == str(exported)
    assert not log.exists()
    settings = json.loads((exported / "app/game.json").read_text())
    assert settings["dependencies"] == ["com.example:ads:1.0"] and settings["kotlin"]
    assert settings["id"] == "com.example.demo" and settings["compileSdk"] == 36
    for name in ("build.gradle", "game.json", "libs/castrel.jar", "libs/extra.jar",
                 "src/main/jniLibs/arm64-v8a/libmain.so", "src/main/assets/castrel/game.rbc",
                 "src/main/assets/castrel/game.pak",
                 "src/main/java/com/example/demo/Ads.java", "src/main/kotlin/More.kt",
                 "src/debug/AndroidManifest.xml", "src/release/AndroidManifest.xml"):
        assert (exported / "app" / name).is_file(), name
    assert not (exported / "app/src/main/assets/castrel/debug.txt").exists()
    assert "package=" not in (exported / "app/src/main/AndroidManifest.xml").read_text()
    assert "is not empty" in run("build", kotlin, code=1, args=["--project", exported])
    run("build", kotlin)
    assert "assembleDebug" in log.read_text()
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        assert "app/src/main/kotlin/More.kt" in apk.namelist()
    run("build", kotlin, env=release, release=True, output=str(output))
    assert "bundleRelease" in log.read_text()
    assert "no such library" in run("build", kotlin, code=1, env={"FAKE_GRADLE": "no such library"})
    shutil.rmtree(game / "android")

    for config, message in (
            ({"bridges": {"a b": "x.Y"}}, "invalid bridge name"),
            ({"bridges": {"a": "Y"}}, "'bridges.a'"), ({"dependencies": ["a:b"]}, "group:name"),
            ({"iconBackground": "#112233"}, "needs an 'icon'"),
            ({"icon": "icon.png", "iconBackground": "red"}, "a color such as"),
            ({"meta": {"a b": "1"}}, "invalid 'meta' name"), ({"meta": {"a": 1.5}}, "'meta.a'"),
            ({"id": "demo"}, "com.example.game"), ({"name": "x"}, "unknown field"),
            ({"compiler": 1}, "true or false"), ({"versionCode": 0}, "versionCode"), ({"versionCode": "1"}, "integer"),
            ({"orientation": "up"}, "orientation"), ({"icon": "../log"}, "PNG file inside"),
            ({"icon": "assets/art/hero.png"}, "PNG file inside"),
            ({"permissions": ['X"/>']}, "invalid permission"), ({"abis": ["mips"]}, "not in this SDK")):
        assert message in run("build", config, code=1), message
    assert "its own 'id'" in run("build", code=1, release=True)
    assert "your own key" in run("build", {"id": "com.example.demo"}, code=1, release=True)
    assert "--trust-plugins" in run("build", code=1, plugins=["frame"], components={})

    cases = [{"name": name, "function": 5} for name in ("one", "two", "three")]
    fake = {"FAKE_DEVICES": "one=device", "FAKE_TESTS": ";line 1\nline 2;crash"}
    tested = run("run", code=1, env=fake, tests=cases)
    assert "PASS one" in tested and "FAIL two\nline 1\nline 2\n" in tested, tested
    assert "FAIL three\nthe game closed" in tested and "1 passed, 2 failed" in tested, tested
    assert "1 passed, 0 failed" in run("run", env=fake, tests=cases[:1])

    # The NDK compiles games and plugins against the finished runtime.
    parts = {"native": False, "optimize": "-O3", "plugins": ["frame"], "components": {"frame": {
        "sources": ["one.cpp", "two.c"], "includes": ["include"], "defines": ["FAST=1"],
        "targets": ["aarch64-android-bionic28", "x86_64-android-bionic28"]}}}
    files = {"plugins/components/frame/one.cpp": "", "plugins/components/frame/two.c": "",
             "game.c": "int main;"}
    assert "Compiling native code for 2" in run("build", files=files, **parts)
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        assert {"lib/arm64-v8a/libgame.so", "lib/x86_64/libgame.so",
                "assets/castrel/game.rbc"} <= set(apk.namelist())
    lines = log.read_text().splitlines()
    assert sum("one.cpp" in line and "-std=c++20" in line and "-DFAST=1" in line
               for line in lines) == 2
    assert any("--target=x86_64-linux-android28" in line and "-lmain" in line for line in lines)
    run("build", files=files, **parts | {"native": True})
    with zipfile.ZipFile(game / "out/demo.apk") as apk:
        assert "assets/castrel/game.rbc" not in apk.namelist()
    assert "game.c -o" in log.read_text() and "-O3" in log.read_text()
    assert "game.c:1: error" in run("build", code=1, files=files | {"game.c": "broken"},
                                    **parts | {"native": True})
    parts["components"]["frame"]["targets"].pop()
    assert "frame does not support x86_64" in run("build", code=1, files=files, **parts)
    shutil.rmtree(sdk / "ndk")
    assert "need the NDK" in run("build", code=1, files=files, **parts)
    assert "optional NDK" in run("doctor")
    assert "must end in .apk or .aab" in run("build", code=1, output=str(root / "demo.zip"))
    assert "unexpected Android option" in run("build", code=1, args=["--device", "a"])

    # Devices.
    assert "USB debugging" in run("run", code=1)
    assert "phone: unauthorized" in run("run", code=1, env={"FAKE_DEVICES": "phone=unauthorized"})
    two = {"FAKE_DEVICES": "one=device;two=device"}
    assert "choose a device" in run("run", code=1, env=two)
    built = (game / "out/demo.apk").read_bytes()
    text = run("run", env=two, args=["--device", "two"])
    assert "hello from the game" in text and "The game was closed" in text
    calls = log.read_text()
    assert "-s two shell am start -n org.castrel.demo/org.libsdl.app.SDLActivity" in calls
    assert (game / "out/demo.apk").read_bytes() == built
    assert "lib ['x86_64']" in calls
    assert "adb -s one uninstall org.castrel.demo" in run(
        "run", code=1, env={"FAKE_DEVICES": "one=device",
                            "FAKE_INSTALL": "INSTALL_FAILED_UPDATE_INCOMPATIBLE"})


with tempfile.TemporaryDirectory(prefix="castrel-android-") as folder:
    main(Path(folder).resolve())
