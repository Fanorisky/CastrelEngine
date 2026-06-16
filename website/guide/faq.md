# Questions and answers

## About Castrel

**What does it cost?** Nothing. Castrel, Rook and CastleVM use the MIT license. You can sell your games, and you owe no share.

**Do I need to know Rook?** No. If you have used any language with classes and types, [Rook for game code](/guide/language) takes about half an hour.

**Which games fit?** 2D games of every kind, small 3D scenes, and tools. Look at [what Castrel does not do yet](/guide/#what-castrel-does-not-do-yet) before you start a big 3D project.

**Is there an editor?** No. You write code in the editor you like, with help from [`rook lsp`](/guide/debugging#errors-while-you-type), and see changes in the running game. Levels can come from [Tiled or LDtk](/guide/level-editors).

**Can I read and change the engine?** Yes. The modules `game` and `three` are Rook files in the SDK, and the rest is C++ [on GitHub](https://github.com/Fanorisky/CastrelEngine).

## Platforms

**Do I need Android Studio?** No. Google's command-line tools and a JDK are enough. See [Android](/guide/android).

**Do I need a C compiler?** Only for `rook bundle`, `--native` and [plugins](/guide/plugins). Running, testing, Android packages and web pages work without one.

**Can I build for Windows on Linux?** Not with `rook bundle`, which builds for the system it runs on. Android and web builds work from both.

**What about iPhones and Macs?** There are no builds for iOS, and macOS is not supported. A [web build](/guide/web) runs in the browsers of both.

**Does it run on old phones?** It needs Android 9 or newer with OpenGL ES 3. Phones with a 32-bit processor work too, and [`--native`](/guide/android#machine-code-and-plugins) helps there.

**Can players change my game?** As with any engine, someone with enough patience can. Keep secrets on a server.

## Speed

**Is Rook slow because it is not C++?** Your code runs as machine code on desktops and 64-bit phones, and as WebAssembly in browsers. The [reports](/reference/performance) show how much time common scenes take.

**Should I ship a native build?** For most games it makes little difference. [Measure](/guide/performance) before you choose.

**My game is slow on a phone. What now?** Find out whether the graphics card or your code is the reason. Draw into a smaller [render target](/guide/performance#sharpness-that-adapts). If that helps, it is the graphics card. If not, [profile](/guide/debugging#find-slow-code) your code.

## Features

**Can I use physics?** [Collisions](/guide/collisions) covers boxes and tiles. For rigid bodies, add the [Box2D plugin](/guide/plugins).

**Can I make a multiplayer game?** Yes, with rooms on [your own server](/guide/multiplayer).

**Can I show ads or sell things?** Yes, through a small class in Java or Kotlin. [This page](/guide/android-java#a-rewarded-video) has a complete example.

**Can I use my GLSL shaders?** They need a rewrite in [RKSL](/guide/shaders), which is similar. One file then works on desktops, phones and in browsers.

**Can I use the engine from C++?** Yes. The [host example](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/host) runs a game inside another program.

## Something is wrong

See [Troubleshooting](/guide/troubleshooting) for messages and strange behavior, and [open an issue](https://github.com/Fanorisky/CastrelEngine/issues) if it is not there.
